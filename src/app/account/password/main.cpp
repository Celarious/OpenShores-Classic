//-+---+---+---+---+---+---+---+---+---|---+---+---+---+---+---+-==+---+---+---|---+---+---+---+---+---+---+---+---+---+---+---+---|
// $Id: main.cpp,v 1.25 2022/04/08 15:16:04 build Exp $
// Copyright (c) 2022 Hazeron Freehold LLC
// All rights reserved.
//-+---+---+---+---+---+---+---+---+---|---+---+---+---+---+---+-==+---+---+---|---+---+---+---+---+---+---+---+---+---+---+---+---|

#include "../acctcgi.h"
#include "auutil.h"
#include "aulogincheck.h"
#include <iostream>
#include <QCoreApplication>
#include <QCryptographicHash>
#include <QStringList>

//-+---+---+---+---+---+---+---+---+---|---+---+---+---+---+---+-==+---+---+---|---+---+---+---+---+---+---+---+---+---+---+---+---|

// Function Prototypes
void ChangePassword(const QString& acctname, const QString& password, const QString& newpassword1, const QString& newpassword2);

int main(int argc, char** argv)
{
	QCoreApplication a(argc, argv);
	if(argc > 1)
	{
		QStringList args = a.arguments();
		if(args.contains("-version") || args.contains("-v"))
		{
			// Display version information and then exit.
			std::cout << "AuAcctPassword " << (const char*)AuUtil::VersionFull().toLatin1() << '\n';
			return 0;
		}
	}

	if(!AuAcctCgi::RequirePostMethod())
		return 0;

	const QMap<QString, QString> form = AuAcctCgi::ReadPostForm();
	if(!form.isEmpty())
	{
		const QString acctname = form.value(QStringLiteral("acctname")).trimmed();
		const QString password = form.value(QStringLiteral("password"));
		const QString newpassword1 = form.value(QStringLiteral("newpassword1"));
		const QString newpassword2 = form.value(QStringLiteral("newpassword2"));

		ChangePassword(acctname, password, newpassword1, newpassword2);
	}
	else
	{
		AuAcctCgi::WriteError(401, "Unauthorized",
				QStringLiteral("invalid_credentials"),
				QStringLiteral("The account name does not exist or the password is incorrect."));
	}

	return 0;
}

void ChangePassword(const QString& acctname, const QString& password, const QString& newpassword1, const QString& newpassword2)
{
	if(acctname.isEmpty() || acctname.length() > 64 || password.isEmpty() || password.length() > 128)
	{
		AuAcctCgi::WriteError(401, "Unauthorized",
				QStringLiteral("invalid_credentials"),
				QStringLiteral("The account name does not exist or the password is incorrect."));
		return;
	}
	if(newpassword1.length() < 6 || newpassword1.length() > 128)
	{
		AuAcctCgi::WriteError(400, "Bad Request",
				QStringLiteral("invalid_password"),
				QStringLiteral("New password must be between 6 and 128 characters."));
		return;
	}
	else if(newpassword1 != newpassword2)
	{
		AuAcctCgi::WriteError(400, "Bad Request",
				QStringLiteral("password_mismatch"),
				QStringLiteral("New passwords do not match."));
		return;
	}

	// Create a SHA-1 hash key from the password.
	QByteArray passCrypt;
	passCrypt.append(password.toUtf8());
	QCryptographicHash passCryptHash(QCryptographicHash::Sha1);
	passCryptHash.addData(passCrypt);
	passCrypt = passCryptHash.result();

	// Login to the login server.
	AuLoginCheck login;
	int result = login.LoginTestCredentials(acctname, passCrypt);
	if(!result)
	{
		// Create a SHA-1 hash key from the password.
		QByteArray newPassCrypt;
		newPassCrypt.append(newpassword1.toUtf8());
		QCryptographicHash newPassCryptHash(QCryptographicHash::Sha1);
		newPassCryptHash.addData(newPassCrypt);
		newPassCrypt = newPassCryptHash.result();

		// Tell the server to change the password and verify it was acknowledged.
		if(login.ChangePassword(acctname, passCrypt, newPassCrypt))
		{
			QJsonObject extra;
			extra.insert(QStringLiteral("account"), acctname);
			AuAcctCgi::WriteSuccess(QStringLiteral("password_changed"),
					QStringLiteral("Your account password has been updated."),
					extra);
		}
		else
		{
			AuAcctCgi::WriteError(401, "Unauthorized",
					QStringLiteral("invalid_credentials"),
					QStringLiteral("The account name does not exist or the password is incorrect."));
		}
	}
	else
	{
		AuAcctCgi::WriteError(401, "Unauthorized",
				QStringLiteral("invalid_credentials"),
				QStringLiteral("The account name does not exist or the password is incorrect."));
	}
}
