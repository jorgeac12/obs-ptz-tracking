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

#include <QWidget>

class TrackingCamera;
class QLabel;
class QPushButton;
class QComboBox;
class QCheckBox;
class QButtonGroup;
class QSlider;
class QBoxLayout;
class QFormLayout;
class WrapRow;

// The control block for a single camera (see mockup): status + big track
// toggle, mode, figure size, auto zoom/tilt, character position, retention.
// The widget is a slave to the camera's real state: user input sends a command
// optimistically, but displayed values are always reconciled from the camera.
class CameraPanel : public QWidget {
	Q_OBJECT

public:
	CameraPanel(TrackingCamera *camera, QWidget *parent = nullptr);

protected:
	void resizeEvent(QResizeEvent *event) override;
	void changeEvent(QEvent *event) override;

private slots:
	void syncFromState();
	void syncOnline(bool online);
	void syncBusy(bool busy);
	void onCommandFinished(bool ok);
	void syncOnAir(bool onAir);

private:
	void buildUi();
	void setControlsEnabled(bool enabled);
	void applyCompactLayout(int width);
	bool commitableRelease(QSlider *slider);
	void revertIfUncommitable(QSlider *slider);

	// Below this inner width the form puts labels above their fields.
	static constexpr int kCompactWidth = 300;

	TrackingCamera *m_camera;

	QBoxLayout *m_header = nullptr;
	QFormLayout *m_form = nullptr;
	QLabel *m_statusDot = nullptr;
	QLabel *m_nameLabel = nullptr;
	QLabel *m_onAirLabel = nullptr;
	QPushButton *m_trackButton = nullptr;
	QComboBox *m_modeCombo = nullptr;
	QButtonGroup *m_figureGroup = nullptr;
	QSlider *m_figureSlider = nullptr;
	QCheckBox *m_autoZoom = nullptr;
	QCheckBox *m_autoTilt = nullptr;
	QButtonGroup *m_positionGroup = nullptr;
	QSlider *m_retentionSlider = nullptr;
	QLabel *m_retentionValue = nullptr;
	WrapRow *m_figureRow = nullptr;
	WrapRow *m_autoRow = nullptr;
	WrapRow *m_positionRow = nullptr;

	bool m_syncing = false; // guard against echoing state->control->command
};
