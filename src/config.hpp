/*
PTZ Tracking Control for OBS Studio
Copyright (C) 2026 Jorge Oliveira

This program is free software; you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation; either version 2 of the License, or
(at your option) any later version.
*/

#pragma once

#include <QString>
#include <QList>

struct CameraConfig {
	QString id;   // stable id used for hotkey names + persistence
	QString name; // display name
	QString host; // IP or hostname
	QString user;
	QString password;
};

namespace ptzconfig {

// The two Lagoinha cameras, pre-loaded so the plugin opens working.
QList<CameraConfig> defaultCameras();

// Load from <module config>/cameras.json; returns defaults if absent/empty.
QList<CameraConfig> loadCameras();

// Persist to <module config>/cameras.json (created atomically).
void saveCameras(const QList<CameraConfig> &cameras);

} // namespace ptzconfig
