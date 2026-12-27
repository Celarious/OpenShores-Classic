#pragma once

#include <cstdio>
#include <QByteArray>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QString>

namespace AuAcctCli {

inline void WriteJson(int httpStatus, const QJsonObject& payload)
{
	QJsonObject envelope = payload;
	envelope.insert(QStringLiteral("httpStatus"), httpStatus);
	const QByteArray json = QJsonDocument(envelope).toJson(QJsonDocument::Compact);
	std::fwrite(json.constData(), 1, static_cast<size_t>(json.size()), stdout);
	std::fputc('\n', stdout);
	std::fflush(stdout);
}

inline void WriteSuccess(const QString& code, const QString& message, const QJsonObject& extra = QJsonObject())
{
	QJsonObject payload = extra;
	payload.insert(QStringLiteral("ok"), true);
	payload.insert(QStringLiteral("code"), code);
	payload.insert(QStringLiteral("message"), message);
	WriteJson(200, payload);
}

inline void WriteError(int httpStatus, const QString& code, const QString& message,
		const QJsonObject& extra = QJsonObject())
{
	QJsonObject payload = extra;
	payload.insert(QStringLiteral("ok"), false);
	payload.insert(QStringLiteral("code"), code);
	payload.insert(QStringLiteral("message"), message);
	WriteJson(httpStatus, payload);
}

inline QJsonObject ReadStdinJson()
{
	QFile in;
	if(!in.open(stdin, QIODevice::ReadOnly))
		return QJsonObject();
	const QByteArray raw = in.read(16384);
	const QJsonDocument doc = QJsonDocument::fromJson(raw);
	return doc.isObject() ? doc.object() : QJsonObject();
}

} // namespace AuAcctCli

