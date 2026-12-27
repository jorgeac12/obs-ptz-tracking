/*
PTZ Tracking Control for OBS Studio
Copyright (C) 2026 Jorge Oliveira

This program is free software; you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation; either version 2 of the License, or
(at your option) any later version.
*/

#pragma once

#include <QWidget>
#include <QList>
#include <QHash>
#include <QSet>
#include <QTimer>

class TrackingCamera;
class QCheckBox;

// The dock content: one CameraPanel per configured camera, stacked vertically.
// Owns the TrackingCamera objects and their polling, the "show detection boxes"
// option, and the on-air watch (which camera is in OBS's program output).
class TrackingDock : public QWidget {
	Q_OBJECT

public:
	explicit TrackingDock(QWidget *parent = nullptr);
	~TrackingDock() override;

	const QList<TrackingCamera *> &cameras() const { return m_cameras; }

private:
	void updateOnAir();

	QList<TrackingCamera *> m_cameras;
	QCheckBox *m_osdCheck = nullptr;
	QTimer m_onAirTimer;
	QHash<TrackingCamera *, qint64> m_lastSeenOnAirMs; // grace after leaving program
	QSet<TrackingCamera *> m_neverFound;               // logged once: no OBS source for it
};
