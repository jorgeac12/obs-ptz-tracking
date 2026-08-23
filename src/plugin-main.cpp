/*
PTZ Tracking Control for OBS Studio
Copyright (C) 2026 Jorge Oliveira

This program is free software; you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation; either version 2 of the License, or
(at your option) any later version.

Adds a "PTZ Tracking" dock to OBS for controlling the AI auto-tracking of
ValueHD-platform PTZ cameras (RUNPU / SMTAV, fw X8.02.xx) directly, plus
per-camera hotkeys (Toggle / On / Off) usable from a Stream Deck.
*/

#include "tracking-dock.hpp"
#include "tracking-camera.hpp"
#include "plugin-support.h"

#include <obs-module.h>
#include <obs-frontend-api.h>

#include <QMainWindow>
#include <QString>
#include <vector>

OBS_DECLARE_MODULE()
OBS_MODULE_USE_DEFAULT_LOCALE(PLUGIN_NAME, "en-US")

static constexpr const char *kDockId = "ptz-tracking-dock";

static TrackingDock *g_dock = nullptr;
static std::vector<obs_hotkey_id> g_hotkeys;

namespace {

// Hotkey callbacks. `data` is the TrackingCamera. Frontend hotkeys fire on the
// UI thread, so touching the camera object here is safe.
void hkToggle(void *data, obs_hotkey_id, obs_hotkey_t *, bool pressed)
{
	if (pressed)
		static_cast<TrackingCamera *>(data)->toggleTrack();
}
void hkOn(void *data, obs_hotkey_id, obs_hotkey_t *, bool pressed)
{
	if (pressed)
		static_cast<TrackingCamera *>(data)->setTrack(true);
}
void hkOff(void *data, obs_hotkey_id, obs_hotkey_t *, bool pressed)
{
	if (pressed)
		static_cast<TrackingCamera *>(data)->setTrack(false);
}

void registerHotkeys()
{
	if (!g_dock)
		return;
	for (TrackingCamera *cam : g_dock->cameras()) {
		const QString cid = cam->config().id;
		const QString cname = cam->config().name;

		auto reg = [&](const char *suffix, const char *descKey,
			       obs_hotkey_func func) {
			const QString name = QStringLiteral("ptz_tracking.%1.%2").arg(cid, suffix);
			const QString desc =
				QString::fromUtf8(obs_module_text(descKey)).arg(cname);
			obs_hotkey_id id = obs_hotkey_register_frontend(
				name.toUtf8().constData(), desc.toUtf8().constData(), func,
				cam);
			if (id != OBS_INVALID_HOTKEY_ID)
				g_hotkeys.push_back(id);
		};

		reg("toggle", "Hotkey.Toggle", hkToggle);
		reg("on", "Hotkey.On", hkOn);
		reg("off", "Hotkey.Off", hkOff);
	}
}

} // namespace

bool obs_module_load(void)
{
	// Needs the Qt main window to exist. Modules load after it is created.
	void *mainWindow = obs_frontend_get_main_window();
	if (!mainWindow) {
		obs_log(LOG_WARNING, "no frontend main window; dock not added");
		return true;
	}

	g_dock = new TrackingDock();
	g_dock->setObjectName("ptzTrackingDock");

	if (!obs_frontend_add_dock_by_id(kDockId, obs_module_text("Dock.Title"), g_dock)) {
		obs_log(LOG_WARNING, "failed to add PTZ Tracking dock");
		delete g_dock;
		g_dock = nullptr;
		return true;
	}

	registerHotkeys();

	obs_log(LOG_INFO, "PTZ Tracking loaded (version %s)", PLUGIN_VERSION);
	return true;
}

void obs_module_unload(void)
{
	for (obs_hotkey_id id : g_hotkeys)
		obs_hotkey_unregister(id);
	g_hotkeys.clear();

	if (g_dock) {
		// Removes and deletes the dock widget owned by the frontend.
		obs_frontend_remove_dock(kDockId);
		g_dock = nullptr;
	}
	obs_log(LOG_INFO, "PTZ Tracking unloaded");
}
