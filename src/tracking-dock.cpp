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

#include <QVBoxLayout>
#include <QScrollArea>
#include <QFrame>

TrackingDock::TrackingDock(QWidget *parent) : QWidget(parent)
{
	auto *outer = new QVBoxLayout(this);
	outer->setContentsMargins(0, 0, 0, 0);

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
		m_cameras.append(cam);
		layout->addWidget(new CameraPanel(cam, content));
		cam->startPolling(3000);
	}
	layout->addStretch(1);

	scroll->setWidget(content);
	outer->addWidget(scroll);
}

TrackingDock::~TrackingDock()
{
	for (TrackingCamera *cam : m_cameras)
		cam->stopPolling();
}
