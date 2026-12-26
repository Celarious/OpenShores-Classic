#pragma once

#include <cstdio>
#include <QByteArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMap>
#include <QString>
#include <QStringList>
#include <QTextStream>
#include <QUrl>

namespace AuAcctCgi {

inline void WriteJsonResponse(int statusCode, const char* statusText, const QJsonObject& payload)
{
	const QByteArray json = QJsonDocument(payload).toJson(QJsonDocument::Compact);
	std::printf("Status: %d %s\r\n", statusCode, statusText);
	std::printf("Content-Type: application/json; charset=UTF-8\r\n");
	std::printf("Cache-Control: no-store\r\n");
	std::printf("\r\n");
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
	WriteJsonResponse(200, "OK", payload);
}

inline void WriteError(int statusCode, const char* statusText, const QString& code, const QString& message,
		const QJsonObject& extra = QJsonObject())
{
	QJsonObject payload = extra;
	payload.insert(QStringLiteral("ok"), false);
	payload.insert(QStringLiteral("code"), code);
	payload.insert(QStringLiteral("message"), message);
	WriteJsonResponse(statusCode, statusText, payload);
}

inline bool RequirePostMethod()
{
	const QByteArray method = qgetenv("REQUEST_METHOD");
	if(!method.isEmpty() && method != "POST")
	{
		QJsonObject payload;
		payload.insert(QStringLiteral("ok"), false);
		payload.insert(QStringLiteral("code"), QStringLiteral("method_not_allowed"));
		payload.insert(QStringLiteral("message"), QStringLiteral("Method not allowed."));
		const QByteArray json = QJsonDocument(payload).toJson(QJsonDocument::Compact);
		std::printf("Status: 405 Method Not Allowed\r\n");
		std::printf("Allow: POST\r\n");
		std::printf("Content-Type: application/json; charset=UTF-8\r\n");
		std::printf("Cache-Control: no-store\r\n");
		std::printf("\r\n");
		std::fwrite(json.constData(), 1, static_cast<size_t>(json.size()), stdout);
		std::fputc('\n', stdout);
		std::fflush(stdout);
		return false;
	}
	return true;
}

inline QMap<QString, QString> ReadPostForm()
{
	QMap<QString, QString> form;
	QTextStream stream(stdin);
	const QString line = stream.readLine();
	if(line.isEmpty())
		return form;

	const QStringList fields = line.split('&');
	for(QStringList::const_iterator fit = fields.constBegin(); fit != fields.constEnd(); ++fit)
	{
		// Preserve '=' characters inside field values (e.g. passwords).
		const int eq = fit->indexOf('=');
		if(eq > 0)
		{
			const QString name = fit->left(eq);
			QString val = fit->mid(eq + 1);
			val = QUrl::fromPercentEncoding(val.replace('+', ' ').toUtf8());
			form.insert(name, val);
		}
	}
	return form;
}

} // namespace AuAcctCgi
