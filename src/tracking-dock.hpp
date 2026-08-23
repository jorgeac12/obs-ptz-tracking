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

class TrackingCamera;

// The dock content: one CameraPanel per configured camera, stacked vertically.
// Owns the TrackingCamera objects and their polling.
class TrackingDock : public QWidget {
	Q_OBJECT

public:
	explicit TrackingDock(QWidget *parent = nullptr);
	~TrackingDock() override;

	const QList<TrackingCamera *> &cameras() const { return m_cameras; }

private:
	QList<TrackingCamera *> m_cameras;
};
