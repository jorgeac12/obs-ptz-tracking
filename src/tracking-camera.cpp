/*
PTZ Tracking Control for OBS Studio
Copyright (C) 2026 Jorge Oliveira

This program is free software; you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation; either version 2 of the License, or
(at your option) any later version.
*/

#include "tracking-camera.hpp"
#include "plugin-support.h"

#include <obs-module.h>

using namespace ptztrack;

TrackingCamera::TrackingCamera(const CameraConfig &cfg, QObject *parent)
	: QObject(parent), m_cfg(cfg)
{
	m_client = new TrackingClient(this);
	m_client->setEndpoint(cfg.host, cfg.user, cfg.password);
	connect(&m_pollTimer, &QTimer::timeout, this, [this]() { refresh(); });
}

void TrackingCamera::startPolling(int intervalMs)
{
	refresh();
	m_pollTimer.start(intervalMs);
}

void TrackingCamera::stopPolling()
{
	m_pollTimer.stop();
}

void TrackingCamera::setOnline(bool online)
{
	if (m_online != online) {
		m_online = online;
		emit onlineChanged(online);
	}
}

void TrackingCamera::refresh()
{
	refreshThen(nullptr);
}

void TrackingCamera::refreshThen(std::function<void(bool ok)> done)
{
	m_client->readTracking([this, done](bool ok, QMap<QString, QString> values) {
		ptztrack::TrackingState st;
		if (ok) {
			st = TrackingState::fromMap(values);
			// A 200 with nothing parseable (e.g. while the camera boots) is
			// not a reading: keep the last confirmed state, count a failure.
			ok = st.valid;
		}
		if (!ok) {
			if (++m_failCount >= kMaxFailBeforeOffline)
				setOnline(false);
		} else {
			m_failCount = 0;
			m_readOkCount++;
			m_state = st;
			setOnline(true);
			emit stateChanged();
		}
		if (done)
			done(ok);
	});
}

void TrackingCamera::confirmThenEndInflight()
{
	confirmSince(m_readOkCount);
}

void TrackingCamera::confirmSince(quint64 okCountAtWrite)
{
	// After a successful write, only release the controls once a read has
	// confirmed the new state. A failed read leaves m_state stale (e.g. track
	// still OFF while the camera is ON), and a click then would be compared
	// against it and could re-send the toggle. Retry until a read succeeds or
	// the camera is declared offline (which disables the controls anyway).
	// Any successful read after the write counts, including a poll that landed
	// in between (otherwise an unlucky ok/timeout rhythm could keep retrying).
	refreshThen([this, okCountAtWrite](bool) {
		if (m_readOkCount > okCountAtWrite || !m_online) {
			endInflight();
			return;
		}
		QTimer::singleShot(kConfirmRetryMs, this, [this, okCountAtWrite]() { confirmSince(okCountAtWrite); });
	});
}

void TrackingCamera::beginInflight()
{
	if (m_inflight++ == 0)
		emit busyChanged(true);
}

void TrackingCamera::endInflight()
{
	if (--m_inflight <= 0) {
		m_inflight = 0;
		emit busyChanged(false);
	}
}

void TrackingCamera::setOnAir(bool onAir)
{
	if (m_onAir == onAir)
		return;
	m_onAir = onAir;
	obs_log(LOG_INFO, "[%s] %s", m_cfg.name.toUtf8().constData(), onAir ? "on air" : "off air");
	emit onAirChanged(onAir);
}

void TrackingCamera::enforceOsdOff()
{
	// Off air only: an apply on an on-air camera is exactly what we avoid; its
	// next real command will carry osd_mode=0 anyway.
	if (m_onAir || !m_online || busy() || !m_state.valid || !m_state.osd || wantedOsd() == "1")
		return;
	applyWrite({}, false);
}

void TrackingCamera::applyWrite(const QMap<QString, QString> &keysIn, bool applyTrack)
{
	// Every apply makes the firmware redraw its detection boxes for a while when
	// osd_mode is 1, so the osd value rides along in the same postfulltrack.
	QMap<QString, QString> keys = keysIn;
	keys.insert(key::OsdMode, wantedOsd());
	beginInflight();
	m_client->writeTracking(keys, applyTrack, [this](bool ok) {
		emit commandFinished(ok);
		// Reconcile the UI with the camera's real state after a successful
		// write. On failure we deliberately do NOT refresh: the last known
		// state is still the truth, so the UI keeps showing what the camera
		// actually is rather than the change the user attempted.
		if (!ok) {
			endInflight();
			return;
		}
		// Stay busy until that read lands. Ending here left a window where the
		// controls were enabled again but m_state still held the pre-command
		// value, so a quick second click was compared against stale state (a
		// correction could be dropped, or a track toggle re-sent).
		confirmThenEndInflight();
	});
}

void TrackingCamera::setTrack(bool on)
{
	// Guard: the toggle VISCA is identical for on and off, so only send it
	// when the state actually changes, compared against a CONFIRMED state:
	// - while a command is in flight m_state predates it (a second press of a
	//   hotkey, or Toggle after a panel click, would send the toggle again and
	//   undo the first one): ignore the request;
	// - with no valid state yet (first read pending or failed) we cannot know
	//   which way the toggle goes: ignore it rather than toggle blind.
	// - offline, m_state is the last value before contact was lost and the
	//   camera may have changed since (web UI, IR remote, reboot).
	if (!busy() && m_online && m_state.valid && m_state.track == on)
		return; // already in that state
	if (busy() || !m_online || !m_state.valid) {
		// Hotkeys bypass the panel's disabled controls; say why nothing happened.
		obs_log(LOG_INFO, "[%s] track %s ignored: %s", m_cfg.name.toUtf8().constData(), on ? "on" : "off",
			busy()      ? "a command is in flight"
			: !m_online ? "camera offline"
				    : "state not read yet");
		return;
	}
	QMap<QString, QString> keys;
	keys.insert(key::Track, on ? "1" : "0");
	applyWrite(keys, /*applyTrack=*/true);
}

void TrackingCamera::toggleTrack()
{
	setTrack(!m_state.track);
}

void TrackingCamera::setMode(Mode mode)
{
	QMap<QString, QString> keys;
	keys.insert(key::Mode, modeToString(mode));
	applyWrite(keys, false);
}

void TrackingCamera::setFigure(Figure figure, int customThresh)
{
	QMap<QString, QString> keys;
	keys.insert(key::Body, "customized");
	switch (figure) {
	case Figure::Full:
		keys.insert(key::BodyMode, "0");
		keys.insert(key::BodyThresh, QString::number(FigureFullThresh));
		break;
	case Figure::Upper:
		keys.insert(key::BodyMode, "0");
		keys.insert(key::BodyThresh, QString::number(FigureUpperThresh));
		break;
	case Figure::Close:
		keys.insert(key::BodyMode, "0");
		keys.insert(key::BodyThresh, QString::number(FigureCloseThresh));
		break;
	case Figure::Custom: {
		int t = customThresh;
		if (t < FigureThreshMin)
			t = FigureThreshMin;
		if (t > FigureThreshMax)
			t = FigureThreshMax;
		keys.insert(key::BodyMode, "1");
		keys.insert(key::BodyThresh, QString::number(t));
		break;
	}
	default:
		return;
	}
	applyWrite(keys, false);
}

void TrackingCamera::setAutoZoom(bool on)
{
	QMap<QString, QString> keys;
	keys.insert(key::AutoZoom, on ? "1" : "0");
	applyWrite(keys, false);
}

void TrackingCamera::setAutoTilt(bool on)
{
	QMap<QString, QString> keys;
	keys.insert(key::AutoTilt, on ? "1" : "0");
	applyWrite(keys, false);
}

void TrackingCamera::setPosition(Position pos)
{
	QMap<QString, QString> keys;
	keys.insert(key::StopDirection, positionToString(pos));
	applyWrite(keys, false);
}

void TrackingCamera::setRetention(int seconds)
{
	if (seconds < RetentionMin)
		seconds = RetentionMin;
	if (seconds > RetentionMax)
		seconds = RetentionMax;
	QMap<QString, QString> keys;
	keys.insert(key::RetentionTime, QString::number(seconds));
	applyWrite(keys, false);
}
