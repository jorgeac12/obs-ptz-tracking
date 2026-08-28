/*
PTZ Tracking Control for OBS Studio
Copyright (C) 2026 Jorge Oliveira

This program is free software; you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation; either version 2 of the License, or
(at your option) any later version.
*/

#include "config.hpp"
#include "plugin-support.h"

#include <obs-module.h>
#include <util/config-file.h>
#include <util/platform.h>

#include <QByteArray>

// Passwords are stored lightly obfuscated (XOR + base64). This is NOT security
// -- it is a LAN camera with admin/admin -- it just keeps the password out of
// plain sight in a file that might sync to cloud storage.
static QString obfuscate(const QString &s)
{
	QByteArray b = s.toUtf8();
	for (int i = 0; i < b.size(); ++i)
		b[i] = b[i] ^ (char)(0x5A + (i & 0x0F));
	return QString::fromLatin1(b.toBase64());
}

static QString deobfuscate(const QString &s)
{
	QByteArray b = QByteArray::fromBase64(s.toLatin1());
	for (int i = 0; i < b.size(); ++i)
		b[i] = b[i] ^ (char)(0x5A + (i & 0x0F));
	return QString::fromUtf8(b);
}

QList<CameraConfig> ptzconfig::defaultCameras()
{
	return {
		{"ptz01", "PTZ Camera 1", "192.168.1.101", "admin", "admin"},
		{"ptz02", "PTZ Camera 2", "192.168.1.102", "admin", "admin"},
	};
}

static QString configPath()
{
	char *p = obs_module_config_path("cameras.json");
	QString path = QString::fromUtf8(p ? p : "");
	bfree(p);
	return path;
}

QList<CameraConfig> ptzconfig::loadCameras()
{
	const QString path = configPath();
	if (path.isEmpty())
		return defaultCameras();

	obs_data_t *root = obs_data_create_from_json_file(path.toUtf8().constData());
	if (!root)
		return defaultCameras();

	QList<CameraConfig> out;
	obs_data_array_t *arr = obs_data_get_array(root, "cameras");
	size_t count = arr ? obs_data_array_count(arr) : 0;
	for (size_t i = 0; i < count; ++i) {
		obs_data_t *item = obs_data_array_item(arr, i);
		CameraConfig c;
		c.id = QString::fromUtf8(obs_data_get_string(item, "id"));
		c.name = QString::fromUtf8(obs_data_get_string(item, "name"));
		c.host = QString::fromUtf8(obs_data_get_string(item, "host"));
		c.user = QString::fromUtf8(obs_data_get_string(item, "user"));
		// "pw" is the obfuscated form written by saveCameras. A hand-edited
		// file may instead use a plaintext "password" field -- accept both.
		QString pw = QString::fromUtf8(obs_data_get_string(item, "pw"));
		QString plain = QString::fromUtf8(obs_data_get_string(item, "password"));
		c.password = !plain.isEmpty() ? plain : deobfuscate(pw);
		if (!c.host.isEmpty())
			out.append(c);
		obs_data_release(item);
	}
	if (arr)
		obs_data_array_release(arr);
	obs_data_release(root);

	return out.isEmpty() ? defaultCameras() : out;
}

void ptzconfig::saveCameras(const QList<CameraConfig> &cameras)
{
	// Ensure the module config dir exists.
	char *dir = obs_module_config_path("");
	if (dir) {
		os_mkdirs(dir);
		bfree(dir);
	}

	obs_data_t *root = obs_data_create();
	obs_data_array_t *arr = obs_data_array_create();
	for (const CameraConfig &c : cameras) {
		obs_data_t *item = obs_data_create();
		obs_data_set_string(item, "id", c.id.toUtf8().constData());
		obs_data_set_string(item, "name", c.name.toUtf8().constData());
		obs_data_set_string(item, "host", c.host.toUtf8().constData());
		obs_data_set_string(item, "user", c.user.toUtf8().constData());
		obs_data_set_string(item, "pw", obfuscate(c.password).toUtf8().constData());
		obs_data_array_push_back(arr, item);
		obs_data_release(item);
	}
	obs_data_set_array(root, "cameras", arr);

	const QString path = configPath();
	if (!path.isEmpty())
		obs_data_save_json_safe(root, path.toUtf8().constData(), "tmp", "bak");

	obs_data_array_release(arr);
	obs_data_release(root);
}
