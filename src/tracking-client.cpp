/*
PTZ Tracking Control for OBS Studio
Copyright (C) 2026 Jorge Oliveira

This program is free software; you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation; either version 2 of the License, or
(at your option) any later version.
*/

#include "tracking-client.hpp"
#include "tracking-protocol.hpp"

#include <QNetworkAccessManager>
#include <QNetworkRequest>
#include <QNetworkReply>
#include <QAuthenticator>
#include <QUrl>
#include <QUrlQuery>

using namespace ptztrack;

TrackingClient::TrackingClient(QObject *parent) : QObject(parent)
{
	m_nam = new QNetworkAccessManager(this);
	connect(m_nam, &QNetworkAccessManager::authenticationRequired, this,
		&TrackingClient::onAuthRequired);
}

TrackingClient::~TrackingClient() = default;

void TrackingClient::setEndpoint(const QString &host, const QString &user, const QString &password)
{
	m_host = host;
	m_user = user;
	m_password = password;
}

void TrackingClient::onAuthRequired(QNetworkReply *, QAuthenticator *authenticator)
{
	// Supply credentials once per challenge. QNAM performs the Digest
	// handshake (MD5, qop=auth) and retries the request automatically.
	// Only set if not already tried, to avoid an infinite auth loop on bad
	// credentials.
	if (authenticator->user().isEmpty()) {
		authenticator->setUser(m_user);
		authenticator->setPassword(m_password);
	}
}

QString TrackingClient::urlFor(const QString &query) const
{
	return QStringLiteral("http://%1/cgi-bin/%2").arg(m_host, query);
}

QMap<QString, QString> TrackingClient::parse(const QByteArray &body)
{
	// Lines of the form  key="value"  (quotes optional). Unknown keys are
	// kept; malformed lines are skipped. Never throws.
	QMap<QString, QString> out;
	const QString text = QString::fromUtf8(body);
	const QStringList lines = text.split('\n', Qt::SkipEmptyParts);
	for (const QString &raw : lines) {
		const QString line = raw.trimmed();
		int eq = line.indexOf('=');
		if (eq <= 0)
			continue;
		QString k = line.left(eq).trimmed();
		QString v = line.mid(eq + 1).trimmed();
		if (v.startsWith('"') && v.endsWith('"') && v.size() >= 2)
			v = v.mid(1, v.size() - 2);
		out.insert(k, v);
	}
	return out;
}

QByteArray TrackingClient::formEncode(const QMap<QString, QString> &keys)
{
	// The web UI always sends cururl=http:// first, then path=/data/track.conf,
	// then the changed keys. We mirror that byte-for-byte.
	QUrlQuery q;
	q.addQueryItem("cururl", "http://");
	if (!keys.contains("path"))
		q.addQueryItem("path", "/data/track.conf");
	for (auto it = keys.constBegin(); it != keys.constEnd(); ++it)
		q.addQueryItem(it.key(), it.value());
	return q.toString(QUrl::FullyEncoded).toUtf8();
}

void TrackingClient::readTracking(std::function<void(bool, QMap<QString, QString>)> cb)
{
	Operation op;
	op.steps.append({Operation::StepKind::Get, "param.cgi?getfulltrack", {}});
	op.done = [cb](bool ok, QByteArray body) {
		cb(ok, ok ? parse(body) : QMap<QString, QString>{});
	};
	enqueue(std::move(op));
}

void TrackingClient::writeTracking(const QMap<QString, QString> &keys, bool applyTrack,
				   std::function<void(bool)> cb)
{
	Operation op;
	// 1. write the config keys
	op.steps.append({Operation::StepKind::Post, "param.cgi?postfulltrack", formEncode(keys)});

	// 2. (only for track on/off) apply the track state
	if (applyTrack) {
		QUrlQuery vq;
		vq.addQueryItem("cururl", "http://");
		vq.addQueryItem("len", ApplyTrackLen);
		vq.addQueryItem("visca", ApplyTrackBytes);
		op.steps.append({Operation::StepKind::Post, "param.cgi?viscafulltrack",
				 vq.toString(QUrl::FullyEncoded).toUtf8()});
	}

	// 3. reload/apply the config
	QUrlQuery cq;
	cq.addQueryItem("cururl", "http://");
	cq.addQueryItem("len", ApplyConfigLen);
	cq.addQueryItem("visca", ApplyConfigBytes);
	op.steps.append({Operation::StepKind::Post, "param.cgi?viscafulltrack",
			 cq.toString(QUrl::FullyEncoded).toUtf8()});

	op.done = [cb](bool ok, QByteArray) { cb(ok); };
	enqueue(std::move(op));
}

void TrackingClient::enqueue(Operation op)
{
	m_queue.enqueue(std::move(op));
	pump();
}

void TrackingClient::pump()
{
	if (m_busy || m_queue.isEmpty())
		return;
	m_busy = true;
	m_current = m_queue.dequeue();
	m_current.index = 0;
	runStep();
}

void TrackingClient::runStep()
{
	if (m_current.index >= m_current.steps.size()) {
		finishCurrent(true);
		return;
	}
	const Operation::Step &step = m_current.steps[m_current.index];

	QNetworkRequest req{QUrl(urlFor(step.query))};
	req.setTransferTimeout(kTimeoutMs);

	QNetworkReply *reply = nullptr;
	if (step.kind == Operation::StepKind::Get) {
		reply = m_nam->get(req);
	} else {
		req.setHeader(QNetworkRequest::ContentTypeHeader,
			      "application/x-www-form-urlencoded;charset=utf-8");
		reply = m_nam->post(req, step.body);
	}

	connect(reply, &QNetworkReply::finished, this, [this, reply]() {
		reply->deleteLater();
		if (reply->error() != QNetworkReply::NoError) {
			finishCurrent(false);
			return;
		}
		// A transport-level success can still carry an HTTP error status (this
		// firmware answers some unsupported calls with a 4xx, or a 200 whose
		// body is "405 method not allow"). Treat >=400 and that body as failure
		// so a command the camera rejected is never reported as applied.
		int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
		QByteArray body = reply->readAll();
		if (status >= 400 || body.contains("method not allow")) {
			finishCurrent(false);
			return;
		}
		m_current.lastBody = body;
		m_current.index++;
		runStep();
	});
}

void TrackingClient::finishCurrent(bool ok)
{
	auto done = m_current.done;
	QByteArray body = m_current.lastBody;
	m_busy = false;
	if (done)
		done(ok, body);
	pump();
}
