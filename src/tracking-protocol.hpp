/*
PTZ Tracking Control for OBS Studio
Copyright (C) 2026 Jorge Oliveira

This program is free software; you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation; either version 2 of the License, or
(at your option) any later version.

--------------------------------------------------------------------------
Camera protocol (ValueHD V63XS platform, sold as RUNPU / SMTAV, fw X8.02.xx).
Reverse-engineered from the camera's own web UI JS and validated live against
two units. Full notes in docs/PROTOCOL.md.

  GET  /cgi-bin/param.cgi?getfulltrack           -> key="value" lines
  POST /cgi-bin/param.cgi?postfulltrack          -> write config keys
  POST /cgi-bin/param.cgi?viscafulltrack         -> apply (VISCA passthrough)

Every write is: postfulltrack(keys) then viscafulltrack(APPLY_CONFIG).
Track on/off inserts viscafulltrack(APPLY_TRACK) in between, and MUST only be
sent when the desired state differs from the current one (the same VISCA byte
string toggles both ways).
--------------------------------------------------------------------------
*/

#pragma once

#include <QString>
#include <QMap>

namespace ptztrack {

// Config keys (as they appear in getfulltrack / postfulltrack).
namespace key {
inline constexpr auto Track = "common.track";              // "1" / "0"
inline constexpr auto Mode = "common.track_mode";          // tracking|region|autoframe
inline constexpr auto OsdMode = "common.osd_mode";         // "1" / "0"
inline constexpr auto AutoZoom = "tracking.auto_zoom";     // "1" / "0"
inline constexpr auto AutoTilt = "tracking.auto_tilt";     // "1" / "0"
inline constexpr auto Body = "tracking.body";              // always "customized" on this fw
inline constexpr auto BodyMode = "tracking.body_mode";     // "0" preset / "1" custom
inline constexpr auto BodyThresh = "tracking.body_thresh"; // 80..290
inline constexpr auto StopDirection = "tracking.stop_direction"; // left|median|right
inline constexpr auto StartPreset = "tracking.preset";     // "-1" = current location
inline constexpr auto RetentionTime = "tracking.target_retention_time"; // 10..60
inline constexpr auto ReturnPresetTime = "tracking.return_preset_time"; // 5..15
inline constexpr auto RegionPreset = "region.preset";      // 186..189 (A..D)
} // namespace key

// VISCA apply strings (len, bytes) used via viscafulltrack.
inline constexpr auto ApplyConfigLen = "7";
inline constexpr auto ApplyConfigBytes = "0x81,0x0a,0x01,0x04,0x1d,0x17,0xff";
inline constexpr auto ApplyTrackLen = "6";
inline constexpr auto ApplyTrackBytes = "0x81,0x0A,0x11,0x54,0xFF,0xFF";

enum class Mode { Presenter, Zone, AutoFrame, Unknown };
enum class Figure { Full, Upper, Close, Custom, Unknown };
enum class Position { Left, Middle, Right, Unknown };

// Figure size is encoded as body_mode + body_thresh, NOT the "body" field
// (which is always "customized"). These are the exact thresholds the web UI uses.
inline constexpr int FigureFullThresh = 80;
inline constexpr int FigureUpperThresh = 141;
inline constexpr int FigureCloseThresh = 290;
inline constexpr int FigureThreshMin = 80;
inline constexpr int FigureThreshMax = 290;
inline constexpr int RetentionMin = 10;
inline constexpr int RetentionMax = 60;

inline Mode modeFromString(const QString &s)
{
	if (s == "tracking")
		return Mode::Presenter;
	if (s == "region")
		return Mode::Zone;
	if (s == "autoframe")
		return Mode::AutoFrame;
	return Mode::Unknown;
}

inline const char *modeToString(Mode m)
{
	switch (m) {
	case Mode::Presenter:
		return "tracking";
	case Mode::Zone:
		return "region";
	case Mode::AutoFrame:
		return "autoframe";
	default:
		return "tracking";
	}
}

inline Position positionFromString(const QString &s)
{
	if (s == "left")
		return Position::Left;
	if (s == "right")
		return Position::Right;
	if (s == "median")
		return Position::Middle;
	return Position::Unknown;
}

inline const char *positionToString(Position p)
{
	switch (p) {
	case Position::Left:
		return "left";
	case Position::Right:
		return "right";
	default:
		return "median";
	}
}

// A snapshot of a camera's tracking state, parsed from getfulltrack.
struct TrackingState {
	bool valid = false; // false until a successful read
	bool track = false;
	Mode mode = Mode::Unknown;
	Figure figure = Figure::Unknown;
	int figureThresh = FigureUpperThresh;
	bool autoZoom = true;
	bool autoTilt = true;
	Position position = Position::Middle;
	int retention = RetentionMax; // target_retention_time
	int startPreset = -1;
	bool osd = false; // common.osd_mode: detection boxes drawn on the video

	static Figure figureFrom(const QString &bodyMode, int thresh)
	{
		// body_mode == "1" means the custom slider is in use.
		if (bodyMode == "1")
			return Figure::Custom;
		if (thresh == FigureFullThresh)
			return Figure::Full;
		if (thresh == FigureUpperThresh)
			return Figure::Upper;
		if (thresh == FigureCloseThresh)
			return Figure::Close;
		return Figure::Custom;
	}

	static TrackingState fromMap(const QMap<QString, QString> &m)
	{
		TrackingState s;
		// Only a reply that carries the track flag is a reading: an HTML page or
		// a partial body would otherwise read as "track off" and steer the
		// toggle guard the wrong way.
		s.valid = m.contains(key::Track);
		s.track = m.value(key::Track) == "1";
		s.mode = modeFromString(m.value(key::Mode));
		int thresh = m.value(key::BodyThresh, "141").toInt();
		s.figureThresh = thresh;
		s.figure = figureFrom(m.value(key::BodyMode, "0"), thresh);
		s.autoZoom = m.value(key::AutoZoom, "1") == "1";
		s.autoTilt = m.value(key::AutoTilt, "1") == "1";
		s.position = positionFromString(m.value(key::StopDirection, "median"));
		bool ok = false;
		int ret = m.value(key::RetentionTime).toInt(&ok);
		if (ok)
			s.retention = ret;
		s.startPreset = m.value(key::StartPreset, "-1").toInt();
		s.osd = m.value(key::OsdMode, "0") == "1";
		return s;
	}
};

} // namespace ptztrack
