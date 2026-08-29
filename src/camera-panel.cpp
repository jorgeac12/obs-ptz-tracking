/*
PTZ Tracking Control for OBS Studio
Copyright (C) 2026 Jorge Oliveira

This program is free software; you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation; either version 2 of the License, or
(at your option) any later version.
*/

#include "camera-panel.hpp"
#include "tracking-camera.hpp"

#include <obs-module.h>

#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QGridLayout>
#include <QLabel>
#include <QPushButton>
#include <QComboBox>
#include <QCheckBox>
#include <QButtonGroup>
#include <QSlider>
#include <QFrame>
#include <QSignalBlocker>
#include <QFont>
#include <QTimer>

using namespace ptztrack;

static QString T(const char *key)
{
	return QString::fromUtf8(obs_module_text(key));
}

CameraPanel::CameraPanel(TrackingCamera *camera, QWidget *parent)
	: QWidget(parent), m_camera(camera)
{
	buildUi();

	connect(m_camera, &TrackingCamera::stateChanged, this, &CameraPanel::syncFromState);
	connect(m_camera, &TrackingCamera::onlineChanged, this, &CameraPanel::syncOnline);
	connect(m_camera, &TrackingCamera::busyChanged, this, &CameraPanel::syncBusy);
	connect(m_camera, &TrackingCamera::commandFinished, this, &CameraPanel::onCommandFinished);

	syncOnline(m_camera->online());
	syncFromState();
}

void CameraPanel::buildUi()
{
	auto *root = new QVBoxLayout(this);
	root->setContentsMargins(8, 8, 8, 8);
	root->setSpacing(6);

	// --- header: status dot + name + big track toggle ---
	auto *header = new QHBoxLayout();
	m_statusDot = new QLabel(QStringLiteral("●"));
	m_statusDot->setToolTip(T("Camera.Status"));
	m_nameLabel = new QLabel(m_camera->config().name);
	QFont nameFont = m_nameLabel->font();
	nameFont.setBold(true);
	m_nameLabel->setFont(nameFont);

	m_trackButton = new QPushButton(T("Track.Off"));
	m_trackButton->setCheckable(true);
	m_trackButton->setMinimumHeight(34);
	m_trackButton->setMinimumWidth(120);
	connect(m_trackButton, &QPushButton::clicked, this, [this]() {
		if (m_syncing)
			return;
		// Do NOT let the button commit to the clicked state: a live operator
		// must never see "ON" unless the camera confirmed it. Snap the button
		// back to the last confirmed state and fire the command; syncFromState
		// will turn it green only once a poll confirms the camera changed.
		bool desired = m_trackButton->isChecked();
		{
			QSignalBlocker b(m_trackButton);
			m_trackButton->setChecked(m_camera->state().track);
		}
		m_camera->setTrack(desired);
	});

	header->addWidget(m_statusDot);
	header->addWidget(m_nameLabel);
	header->addStretch(1);
	header->addWidget(m_trackButton);
	root->addLayout(header);

	auto *grid = new QGridLayout();
	grid->setHorizontalSpacing(8);
	grid->setVerticalSpacing(6);
	int r = 0;

	// --- mode ---
	grid->addWidget(new QLabel(T("Mode")), r, 0);
	m_modeCombo = new QComboBox();
	m_modeCombo->addItem(T("Mode.Presenter"), (int)Mode::Presenter);
	m_modeCombo->addItem(T("Mode.Zone"), (int)Mode::Zone);
	m_modeCombo->addItem(T("Mode.AutoFrame"), (int)Mode::AutoFrame);
	connect(m_modeCombo, &QComboBox::currentIndexChanged, this, [this](int) {
		if (m_syncing)
			return;
		m_camera->setMode((Mode)m_modeCombo->currentData().toInt());
	});
	grid->addWidget(m_modeCombo, r, 1);
	r++;

	// --- figure size ---
	grid->addWidget(new QLabel(T("Figure")), r, 0);
	auto *figRow = new QHBoxLayout();
	m_figureGroup = new QButtonGroup(this);
	struct FigDef {
		Figure f;
		const char *key;
	};
	const FigDef figs[] = {{Figure::Full, "Figure.Full"},
			       {Figure::Upper, "Figure.Upper"},
			       {Figure::Close, "Figure.Close"},
			       {Figure::Custom, "Figure.Custom"}};
	for (const auto &fd : figs) {
		auto *b = new QPushButton(T(fd.key));
		b->setCheckable(true);
		m_figureGroup->addButton(b, (int)fd.f);
		figRow->addWidget(b);
	}
	connect(m_figureGroup, &QButtonGroup::idClicked, this, [this](int id) {
		if (m_syncing)
			return;
		Figure f = (Figure)id;
		m_figureSlider->setEnabled(f == Figure::Custom);
		m_camera->setFigure(f, m_figureSlider->value());
	});
	grid->addLayout(figRow, r, 1);
	r++;

	// custom-figure slider (only enabled for Custom)
	m_figureSlider = new QSlider(Qt::Horizontal);
	m_figureSlider->setRange(FigureThreshMin, FigureThreshMax);
	m_figureSlider->setEnabled(false);
	connect(m_figureSlider, &QSlider::sliderReleased, this, [this]() {
		if (m_syncing)
			return;
		m_camera->setFigure(Figure::Custom, m_figureSlider->value());
	});
	grid->addWidget(m_figureSlider, r, 1);
	r++;

	// --- auto zoom / auto tilt ---
	auto *autoRow = new QHBoxLayout();
	m_autoZoom = new QCheckBox(T("AutoZoom"));
	m_autoTilt = new QCheckBox(T("AutoTilt"));
	connect(m_autoZoom, &QCheckBox::toggled, this, [this](bool on) {
		if (m_syncing)
			return;
		m_camera->setAutoZoom(on);
	});
	connect(m_autoTilt, &QCheckBox::toggled, this, [this](bool on) {
		if (m_syncing)
			return;
		m_camera->setAutoTilt(on);
	});
	autoRow->addWidget(m_autoZoom);
	autoRow->addWidget(m_autoTilt);
	autoRow->addStretch(1);
	grid->addLayout(autoRow, r, 1);
	r++;

	// --- character position ---
	grid->addWidget(new QLabel(T("Position")), r, 0);
	auto *posRow = new QHBoxLayout();
	m_positionGroup = new QButtonGroup(this);
	struct PosDef {
		Position p;
		const char *key;
	};
	const PosDef poss[] = {{Position::Left, "Position.Left"},
			       {Position::Middle, "Position.Middle"},
			       {Position::Right, "Position.Right"}};
	for (const auto &pd : poss) {
		auto *b = new QPushButton(T(pd.key));
		b->setCheckable(true);
		m_positionGroup->addButton(b, (int)pd.p);
		posRow->addWidget(b);
	}
	connect(m_positionGroup, &QButtonGroup::idClicked, this, [this](int id) {
		if (m_syncing)
			return;
		m_camera->setPosition((Position)id);
	});
	grid->addLayout(posRow, r, 1);
	r++;

	// --- target retention time ---
	grid->addWidget(new QLabel(T("Retention")), r, 0);
	auto *retRow = new QHBoxLayout();
	m_retentionSlider = new QSlider(Qt::Horizontal);
	m_retentionSlider->setRange(RetentionMin, RetentionMax);
	m_retentionValue = new QLabel();
	m_retentionValue->setMinimumWidth(36);
	connect(m_retentionSlider, &QSlider::valueChanged, this, [this](int v) {
		m_retentionValue->setText(QStringLiteral("%1s").arg(v));
	});
	connect(m_retentionSlider, &QSlider::sliderReleased, this, [this]() {
		if (m_syncing)
			return;
		m_camera->setRetention(m_retentionSlider->value());
	});
	retRow->addWidget(m_retentionSlider);
	retRow->addWidget(m_retentionValue);
	grid->addLayout(retRow, r, 1);
	r++;

	root->addLayout(grid);
}

void CameraPanel::syncFromState()
{
	const TrackingState &s = m_camera->state();
	if (!s.valid)
		return;

	m_syncing = true;
	QSignalBlocker b1(m_trackButton), b2(m_modeCombo), b3(m_autoZoom), b4(m_autoTilt),
		b5(m_retentionSlider);

	// track button
	m_trackButton->setChecked(s.track);
	m_trackButton->setText(s.track ? T("Track.On") : T("Track.Off"));
	m_trackButton->setStyleSheet(
		s.track ? "QPushButton{background:#2e7d32;color:white;font-weight:bold;}"
			: "");

	// mode
	int mi = m_modeCombo->findData((int)s.mode);
	if (mi >= 0)
		m_modeCombo->setCurrentIndex(mi);

	// figure
	if (auto *fb = m_figureGroup->button((int)s.figure)) {
		QSignalBlocker fb1(fb);
		fb->setChecked(true);
	}
	m_figureSlider->setEnabled(s.figure == Figure::Custom);
	{
		QSignalBlocker fs(m_figureSlider);
		m_figureSlider->setValue(s.figureThresh);
	}

	// auto zoom/tilt
	m_autoZoom->setChecked(s.autoZoom);
	m_autoTilt->setChecked(s.autoTilt);

	// position
	if (auto *pb = m_positionGroup->button((int)s.position)) {
		QSignalBlocker pb1(pb);
		pb->setChecked(true);
	}

	// retention
	m_retentionSlider->setValue(s.retention);
	m_retentionValue->setText(QStringLiteral("%1s").arg(s.retention));

	m_syncing = false;
}

void CameraPanel::syncOnline(bool online)
{
	m_statusDot->setStyleSheet(online ? "color:#2e7d32;" : "color:#9e9e9e;");
	m_nameLabel->setText(online ? m_camera->config().name
				    : m_camera->config().name + "  " + T("Offline"));
	setControlsEnabled(online);
}

void CameraPanel::syncBusy(bool busy)
{
	// While a command is in flight, briefly disable this camera's controls so
	// the user can't stack conflicting writes (mirrors the web UI).
	if (m_camera->online())
		setControlsEnabled(!busy);
}

void CameraPanel::onCommandFinished(bool ok)
{
	if (ok)
		return;
	// A command the camera rejected must be visible, not silent. Flash the
	// status dot red with a tooltip; the next poll restores it via syncOnline.
	m_statusDot->setStyleSheet("color:#c62828;");
	m_statusDot->setToolTip(T("Command.Failed"));
	QTimer::singleShot(1500, this, [this]() { syncOnline(m_camera->online()); });
}

void CameraPanel::setControlsEnabled(bool enabled)
{
	m_trackButton->setEnabled(enabled);
	m_modeCombo->setEnabled(enabled);
	for (auto *b : m_figureGroup->buttons())
		b->setEnabled(enabled);
	m_figureSlider->setEnabled(enabled && m_camera->state().figure == Figure::Custom);
	m_autoZoom->setEnabled(enabled);
	m_autoTilt->setEnabled(enabled);
	for (auto *b : m_positionGroup->buttons())
		b->setEnabled(enabled);
	m_retentionSlider->setEnabled(enabled);
}
