/*
PTZ Tracking Control for OBS Studio
Copyright (C) 2026 Jorge Oliveira

This program is free software; you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation; either version 2 of the License, or
(at your option) any later version.
*/

#pragma once

#include "tracking-protocol.hpp"
#include "tracking-client.hpp"
#include "config.hpp"

#include <QObject>
#include <QTimer>

#include <functional>

// One camera: owns a TrackingClient, polls state, exposes high-level setters,
// and enforces the track on/off guard (only sends the toggle VISCA when the
// desired state differs from what the camera reports).
class TrackingCamera : public QObject {
	Q_OBJECT

public:
	explicit TrackingCamera(const CameraConfig &cfg, QObject *parent = nullptr);

	const CameraConfig &config() const { return m_cfg; }
	const ptztrack::TrackingState &state() const { return m_state; }
	bool online() const { return m_online; }
	bool busy() const { return m_inflight > 0; }

	void startPolling(int intervalMs = 3000);
	void stopPolling();
	void refresh(); // one-shot read

	// High-level actions (each is one serialized write transaction).
	void setTrack(bool on);
	void toggleTrack();
	void setMode(ptztrack::Mode mode);
	void setFigure(ptztrack::Figure figure, int customThresh = -1);
	void setAutoZoom(bool on);
	void setAutoTilt(bool on);
	void setPosition(ptztrack::Position pos);
	void setRetention(int seconds);

	// Detection boxes (common.osd_mode). The firmware draws them for a few
	// seconds after a config apply when osd_mode is 1. Every write carries the
	// osd value we want: on only if the operator allows it (dock checkbox,
	// shared by all cameras) AND this camera is not on air in OBS.
	static bool allowOsd() { return s_allowOsd; }
	static void setAllowOsd(bool allow) { s_allowOsd = allow; }
	bool onAir() const { return m_onAir; }
	void setOnAir(bool onAir);
	// If the camera still has osd_mode on but should not, turn it off now
	// (only off air, idle and online). Used when the operator unticks the box.
	void enforceOsdOff();

signals:
	void stateChanged();
	void onlineChanged(bool online);
	void busyChanged(bool busy);
	// Emitted when a write transaction settles. ok=false means the camera did
	// not accept the command; the UI must not present it as applied.
	void commandFinished(bool ok);
	void onAirChanged(bool onAir);

private:
	QString wantedOsd() const { return (s_allowOsd && !m_onAir) ? QStringLiteral("1") : QStringLiteral("0"); }
	static inline bool s_allowOsd = false;
	bool m_onAir = false;

	void applyWrite(const QMap<QString, QString> &keysIn, bool applyTrack);
	void refreshThen(std::function<void(bool ok)> done);
	void confirmThenEndInflight();
	void confirmSince(quint64 okCountAtWrite);
	void beginInflight();
	void endInflight();
	void setOnline(bool online);

	CameraConfig m_cfg;
	TrackingClient *m_client = nullptr;
	QTimer m_pollTimer;
	ptztrack::TrackingState m_state;
	bool m_online = false;
	int m_failCount = 0;
	int m_inflight = 0;
	quint64 m_readOkCount = 0; // successful reads so far (confirms writes)

	static constexpr int kMaxFailBeforeOffline = 2;
	static constexpr int kConfirmRetryMs = 500;
};
