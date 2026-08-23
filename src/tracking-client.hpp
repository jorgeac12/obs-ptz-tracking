/*
PTZ Tracking Control for OBS Studio
Copyright (C) 2026 Jorge Oliveira

This program is free software; you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation; either version 2 of the License, or
(at your option) any later version.
*/

#pragma once

#include <QObject>
#include <QString>
#include <QMap>
#include <QQueue>
#include <QByteArray>
#include <functional>

class QNetworkAccessManager;
class QNetworkReply;
class QAuthenticator;

// Low-level transport to one camera's CGI API.
//
//  - HTTP Digest auth (QNetworkAccessManager + QAuthenticator do MD5/qop=auth).
//  - All work is asynchronous; nothing ever blocks the OBS/Qt main thread.
//  - Operations are SERIALIZED: a write transaction (postfulltrack + VISCA
//    apply) never interleaves with another write or a poll. Each UI action is
//    one transaction on the queue.
class TrackingClient : public QObject {
	Q_OBJECT

public:
	explicit TrackingClient(QObject *parent = nullptr);
	~TrackingClient() override;

	void setEndpoint(const QString &host, const QString &user, const QString &password);

	// GET getfulltrack -> parsed key/value map. ok=false on any transport error.
	void readTracking(std::function<void(bool ok, QMap<QString, QString> values)> cb);

	// Write config keys, then apply. If applyTrack is true, the track-toggle
	// VISCA is sent between the write and the config-apply (used only when
	// common.track actually changes).
	void writeTracking(const QMap<QString, QString> &keys, bool applyTrack,
			   std::function<void(bool ok)> cb);

private slots:
	void onAuthRequired(QNetworkReply *reply, QAuthenticator *authenticator);

private:
	// One queued unit of work. Runs its HTTP steps in order; any step failing
	// aborts the rest and reports failure through `done`.
	struct Operation {
		enum class StepKind { Get, Post };
		struct Step {
			StepKind kind;
			QString query;   // e.g. "param.cgi?getfulltrack"
			QByteArray body; // for Post
		};
		QList<Step> steps;
		int index = 0;
		QByteArray lastBody;                       // body of the last GET
		std::function<void(bool, QByteArray)> done; // final callback
	};

	void enqueue(Operation op);
	void pump();          // start next operation if idle
	void runStep();       // run steps[index] of the current op
	void finishCurrent(bool ok);

	static QMap<QString, QString> parse(const QByteArray &body);
	static QByteArray formEncode(const QMap<QString, QString> &keys); // for postfulltrack
	QString urlFor(const QString &query) const;

	QNetworkAccessManager *m_nam = nullptr;
	QString m_host;
	QString m_user;
	QString m_password;

	QQueue<Operation> m_queue;
	bool m_busy = false;
	Operation m_current;

	static constexpr int kTimeoutMs = 2500;
};
