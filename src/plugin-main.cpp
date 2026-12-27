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
#include <util/config-file.h>

#include <QByteArray>
#include <QTimer>

#include <QDockWidget>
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

void createDock()
{
	if (g_dock)
		return;

	g_dock = new TrackingDock();
	g_dock->setObjectName("ptzTrackingDock");

	if (!obs_frontend_add_dock_by_id(kDockId, obs_module_text("Dock.Title"), g_dock)) {
		obs_log(LOG_WARNING, "failed to add PTZ Tracking dock");
		delete g_dock;
		g_dock = nullptr;
		return;
	}

	registerHotkeys();
	obs_log(LOG_INFO, "PTZ Tracking dock added");

	// The dock is added at FINISHED_LOADING (so the locale is ready), which is
	// after OBS already ran QMainWindow::restoreState() for the saved layout.
	// Qt keeps the saved placement of dock widgets it did not find at that time;
	// restoreDockWidget() applies it now (docked area, floating geometry and
	// visibility), so the dock reopens where the user left it instead of
	// floating or hidden on every start.
	// restoreDockWidget() alone reported success but left the dock out of
	// place, so after the other FINISHED_LOADING handlers have run we re-apply
	// the whole saved layout ([BasicWindow] DockState), exactly what OBS does at
	// startup, now that this dock exists and can take its saved slot.
	auto *mainWindow = static_cast<QMainWindow *>(obs_frontend_get_main_window());
	auto *frame = qobject_cast<QDockWidget *>(g_dock->parentWidget());
	if (mainWindow && frame) {
		mainWindow->restoreDockWidget(frame);
		QTimer::singleShot(0, mainWindow, [mainWindow]() {
			config_t *cfg = obs_frontend_get_user_config();
			const char *state = cfg ? config_get_string(cfg, "BasicWindow", "DockState") : nullptr;
			if (!state || !*state) {
				obs_log(LOG_INFO, "PTZ Tracking dock layout: no saved layout (first run)");
				return;
			}
			const bool ok = mainWindow->restoreState(QByteArray::fromBase64(QByteArray(state)));
			obs_log(LOG_INFO, "PTZ Tracking dock layout %s", ok ? "restored" : "restore failed");
		});
	}
}

void onFrontendEvent(enum obs_frontend_event event, void *)
{
	// Build the dock only once the frontend has fully loaded. Doing it during
	// obs_module_load ran before the module locale was ready, so the dock title
	// (and any obs_module_text lookup) came back as the raw key, e.g.
	// "Dock.Title". By FINISHED_LOADING the locale and main window are ready.
	// createDock() then re-applies the saved dock placement (see there).
	if (event == OBS_FRONTEND_EVENT_FINISHED_LOADING)
		createDock();
}

} // namespace

bool obs_module_load(void)
{
	obs_frontend_add_event_callback(onFrontendEvent, nullptr);
	obs_log(LOG_INFO, "PTZ Tracking loaded (version %s)", PLUGIN_VERSION);
	return true;
}

void obs_module_unload(void)
{
	obs_frontend_remove_event_callback(onFrontendEvent, nullptr);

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
