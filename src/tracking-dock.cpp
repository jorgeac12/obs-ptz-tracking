/*
PTZ Tracking Control for OBS Studio
Copyright (C) 2026 Jorge Oliveira

This program is free software; you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation; either version 2 of the License, or
(at your option) any later version.
*/

#include "tracking-dock.hpp"
#include "tracking-camera.hpp"
#include "camera-panel.hpp"
#include "config.hpp"
#include "plugin-support.h"

#include <obs-module.h>
#include <obs-frontend-api.h>
#include <util/config-file.h>

#include <QCheckBox>
#include <QDateTime>
#include <QFrame>
#include <QRegularExpression>
#include <QScrollArea>
#include <QToolButton>
#include <QVBoxLayout>

namespace {

constexpr const char *kCfgSection = "PTZTracking";
constexpr const char *kCfgShowOsd = "ShowDetectionBoxes";
// A camera that just left program is still treated as on air for this long,
// covering the transition (both scenes are visible while it runs).
constexpr qint64 kOnAirGraceMs = 3000;
constexpr int kOnAirPollMs = 300;

QString T(const char *key)
{
	return QString::fromUtf8(obs_module_text(key));
}

// Does any string in the source's settings mention this host as a whole IP?
// NDI sources carry it in ndi_source_name ("CAMERA1 (NDI HX2,192.168.1.101)"),
// RTSP/media sources in their URL.
bool sourceMentionsHost(obs_source_t *source, const QString &host)
{
	if (!source || host.isEmpty())
		return false;
	obs_data_t *settings = obs_source_get_settings(source);
	if (!settings)
		return false;
	const QString json = QString::fromUtf8(obs_data_get_json(settings));
	obs_data_release(settings);
	const QRegularExpression re(QStringLiteral("(?<![0-9.])%1(?![0-9])").arg(QRegularExpression::escape(host)));
	return re.match(json).hasMatch();
}

struct WalkCtx {
	const QList<TrackingCamera *> *cameras;
	QSet<TrackingCamera *> *found;
	int depth;
};

void walkScene(obs_scene_t *scene, WalkCtx ctx);

bool walkItem(obs_scene_t *, obs_sceneitem_t *item, void *param)
{
	auto *ctx = static_cast<WalkCtx *>(param);
	if (!obs_sceneitem_visible(item))
		return true;
	obs_source_t *src = obs_sceneitem_get_source(item);
	for (TrackingCamera *cam : *ctx->cameras)
		if (sourceMentionsHost(src, cam->config().host))
			ctx->found->insert(cam);
	if (ctx->depth < 8) {
		obs_scene_t *nested = obs_group_or_scene_from_source(src);
		if (nested)
			walkScene(nested, {ctx->cameras, ctx->found, ctx->depth + 1});
	}
	return true;
}

void walkScene(obs_scene_t *scene, WalkCtx ctx)
{
	obs_scene_enum_items(scene, walkItem, &ctx);
}

struct AnyCtx {
	TrackingCamera *cam;
	bool found;
};

bool anySourceForCamera(void *param, obs_source_t *src)
{
	auto *ctx = static_cast<AnyCtx *>(param);
	if (sourceMentionsHost(src, ctx->cam->config().host)) {
		ctx->found = true;
		return false;
	}
	return true;
}

} // namespace

TrackingDock::TrackingDock(QWidget *parent) : QWidget(parent)
{
	auto *outer = new QVBoxLayout(this);
	outer->setContentsMargins(0, 0, 0, 0);
	outer->setSpacing(0);

	// --- detection boxes option (all cameras) ---
	config_t *ucfg = obs_frontend_get_user_config();
	if (ucfg)
		config_set_default_bool(ucfg, kCfgSection, kCfgShowOsd, false);
	TrackingCamera::setAllowOsd(ucfg ? config_get_bool(ucfg, kCfgSection, kCfgShowOsd) : false);

	m_osdCheck = new QCheckBox(T("Osd.Allow"), this);
	m_osdCheck->setToolTip(T("Osd.Tooltip"));
	m_osdCheck->setChecked(TrackingCamera::allowOsd());
	m_osdCheck->setFocusPolicy(Qt::NoFocus); // never pull the scroll area around
	connect(m_osdCheck, &QCheckBox::toggled, this, [this](bool on) {
		TrackingCamera::setAllowOsd(on);
		if (config_t *c = obs_frontend_get_user_config()) {
			config_set_bool(c, kCfgSection, kCfgShowOsd, on);
			config_save_safe(c, "tmp", nullptr);
		}
		obs_log(LOG_INFO, "detection boxes %s", on ? "allowed (off air only)" : "disabled");
		if (!on)
			for (TrackingCamera *cam : m_cameras)
				cam->enforceOsdOff();
	});
	// Rarely used, so kept out of the way (what is used all the time stays in
	// reach, the rest further off): it sits after the camera panels, inside a
	// collapsed "Advanced options" section that starts closed on every launch.
	auto *osdRow = new QWidget(this);
	auto *osdLayout = new QVBoxLayout(osdRow);
	osdLayout->setContentsMargins(16, 0, 8, 6);
	osdLayout->addWidget(m_osdCheck);
	osdRow->setVisible(false);

	auto *advButton = new QToolButton(this);
	advButton->setText(T("Advanced"));
	advButton->setCheckable(true);
	advButton->setChecked(false);
	advButton->setAutoRaise(true);
	advButton->setFocusPolicy(Qt::NoFocus);
	advButton->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
	advButton->setArrowType(Qt::RightArrow);
	connect(advButton, &QToolButton::toggled, this, [advButton, osdRow](bool open) {
		advButton->setArrowType(open ? Qt::DownArrow : Qt::RightArrow);
		osdRow->setVisible(open);
	});
	auto *advLine = new QFrame(this);
	advLine->setFrameShape(QFrame::HLine);
	advLine->setFrameShadow(QFrame::Sunken);

	// --- camera panels ---
	auto *scroll = new QScrollArea(this);
	scroll->setWidgetResizable(true);
	scroll->setFrameShape(QFrame::NoFrame);
	// Panels wrap to the dock width instead of scrolling sideways.
	scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);

	auto *content = new QWidget(scroll);
	auto *layout = new QVBoxLayout(content);
	layout->setContentsMargins(0, 0, 0, 0);
	layout->setSpacing(0);

	const QList<CameraConfig> configs = ptzconfig::loadCameras();
	bool first = true;
	for (const CameraConfig &cfg : configs) {
		if (!first) {
			auto *line = new QFrame();
			line->setFrameShape(QFrame::HLine);
			line->setFrameShadow(QFrame::Sunken);
			layout->addWidget(line);
		}
		first = false;

		auto *cam = new TrackingCamera(cfg, this);
		// Until the first on-air check runs, assume the worst.
		cam->setOnAir(true);
		m_cameras.append(cam);
		layout->addWidget(new CameraPanel(cam, content));
		cam->startPolling(3000);
	}
	layout->addWidget(advLine);
	layout->addWidget(advButton, 0, Qt::AlignLeft);
	layout->addWidget(osdRow);
	layout->addStretch(1);

	scroll->setWidget(content);
	outer->addWidget(scroll, 1);

	connect(&m_onAirTimer, &QTimer::timeout, this, &TrackingDock::updateOnAir);
	m_onAirTimer.start(kOnAirPollMs);
	updateOnAir();
}

TrackingDock::~TrackingDock()
{
	m_onAirTimer.stop();
	for (TrackingCamera *cam : m_cameras)
		cam->stopPolling();
}

void TrackingDock::updateOnAir()
{
	QSet<TrackingCamera *> inProgram;
	obs_source_t *program = obs_frontend_get_current_scene(); // program, also in studio mode
	if (program) {
		if (obs_scene_t *scene = obs_scene_from_source(program))
			walkScene(scene, {&m_cameras, &inProgram, 0});
		obs_source_release(program);
	}
	// While a transition runs, its destination is visible too.
	obs_source_t *transition = obs_frontend_get_current_transition();
	if (transition) {
		if (obs_transition_get_time(transition) > 0.0f && obs_transition_get_time(transition) < 1.0f) {
			for (auto target : {OBS_TRANSITION_SOURCE_A, OBS_TRANSITION_SOURCE_B}) {
				obs_source_t *s = obs_transition_get_source(transition, target);
				if (!s)
					continue;
				if (obs_scene_t *scene = obs_scene_from_source(s))
					walkScene(scene, {&m_cameras, &inProgram, 0});
				obs_source_release(s);
			}
		}
		obs_source_release(transition);
	}

	const qint64 now = QDateTime::currentMSecsSinceEpoch();
	for (TrackingCamera *cam : m_cameras) {
		if (inProgram.contains(cam)) {
			m_lastSeenOnAirMs[cam] = now;
			cam->setOnAir(true);
			continue;
		}
		// No OBS source shows this camera's IP at all: we cannot tell, so keep
		// treating it as on air (boxes stay off). Logged once.
		AnyCtx any{cam, false};
		obs_enum_sources(anySourceForCamera, &any);
		if (!any.found) {
			if (!m_neverFound.contains(cam)) {
				m_neverFound.insert(cam);
				obs_log(LOG_WARNING, "[%s] no OBS source mentions %s; treated as on air",
					cam->config().name.toUtf8().constData(), cam->config().host.toUtf8().constData());
			}
			cam->setOnAir(true);
			continue;
		}
		m_neverFound.remove(cam);
		const qint64 last = m_lastSeenOnAirMs.value(cam, 0);
		cam->setOnAir(now - last < kOnAirGraceMs);
	}
}
