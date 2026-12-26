//-+---+---+---+---+---+---+---+---+---|---+---+---+---+---+---+-==+---+---+---|---+---+---+---+---+---+---+---+---+---+---+---+---|
// $Id: main.cpp,v 1.18 2022/04/08 15:16:42 build Exp $
// Copyright (c) 2022 Hazeron Freehold LLC
// All rights reserved.
//-+---+---+---+---+---+---+---+---+---|---+---+---+---+---+---+-==+---+---+---|---+---+---+---+---+---+---+---+---+---+---+---+---|

#include "auutil.h"
#include "aulogincheck.h"
#include <iostream>
#include <QByteArray>
#include <QCoreApplication>
#include <QCryptographicHash>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QStringList>
#include <QTextStream>

//-+---+---+---+---+---+---+---+---+---|---+---+---+---+---+---+-==+---+---+---|---+---+---+---+---+---+---+---+---+---+---+---+---|

static void WriteJson(const QJsonObject& obj)
{
	QTextStream out(stdout);
	out.setCodec("UTF-8");
	out << QString::fromUtf8(QJsonDocument(obj).toJson(QJsonDocument::Compact)) << '\n';
}

static QJsonObject ReadStdinJson()
{
	QFile in;
	if(!in.open(stdin, QIODevice::ReadOnly))
		return QJsonObject();
	const QByteArray raw = in.read(16384);
	const QJsonDocument doc = QJsonDocument::fromJson(raw);
	return doc.isObject() ? doc.object() : QJsonObject();
}

int main(int argc, char** argv)
{
	QCoreApplication a(argc, argv);
	const QStringList args = a.arguments();
	if(args.contains("-version") || args.contains("-v"))
	{
		std::cout << "AuAcctSendPassword " << (const char*)AuUtil::VersionFull().toLatin1() << '\n';
		return 0;
	}

	// Internal CLI helper invoked by reset-api.php (never exposed directly via CGI).
	const QJsonObject input = ReadStdinJson();
	const QString acctname = input.value(QStringLiteral("account")).toString().trimmed();

	if(args.contains("--lookup"))
	{
		QJsonObject reply;
		if(acctname.isEmpty() || acctname.length() > 64)
		{
			reply.insert(QStringLiteral("ok"), true);
			reply.insert(QStringLiteral("found"), false);
			WriteJson(reply);
			return 0;
		}

		AuLoginCheck login;
		QString resolvedName, email;
		const bool found = login.LookupAccountForReset(acctname, resolvedName, email);
		reply.insert(QStringLiteral("ok"), true);
		reply.insert(QStringLiteral("found"), found);
		if(found)
		{
			reply.insert(QStringLiteral("account"), resolvedName);
			reply.insert(QStringLiteral("email"), email);
		}
		WriteJson(reply);
		return 0;
	}

	if(args.contains("--apply"))
	{
		const QString newPassword = input.value(QStringLiteral("password")).toString();
		QJsonObject reply;
		if(acctname.isEmpty() || acctname.length() > 64 || newPassword.length() < 6 || newPassword.length() > 128)
		{
			reply.insert(QStringLiteral("ok"), false);
			WriteJson(reply);
			return 1;
		}

		QCryptographicHash passHash(QCryptographicHash::Sha1);
		passHash.addData(newPassword.toUtf8());
		const QByteArray newPassCrypt = passHash.result();

		AuLoginCheck login;
		QString resolvedName;
		const bool ok = login.ApplyPasswordReset(acctname, newPassCrypt, resolvedName);
		reply.insert(QStringLiteral("ok"), ok);
		if(ok)
			reply.insert(QStringLiteral("account"), resolvedName);
		WriteJson(reply);
		return ok ? 0 : 1;
	}

	std::cerr << "usage: AuAcctSendPassword (--lookup | --apply | -version)\n";
	return 2;
}
