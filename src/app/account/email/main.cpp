//-+---+---+---+---+---+---+---+---+---|---+---+---+---+---+---+-==+---+---+---|---+---+---+---+---+---+---+---+---+---+---+---+---|
// $Id: main.cpp,v 1.24 2022/04/08 15:15:11 build Exp $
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
void ChangeEmail(const QString& acctname, const QString& password, const QString& newemail);

int main(int argc, char** argv)
{
	QCoreApplication a(argc, argv);
	if(argc > 1)
	{
		QStringList args = a.arguments();
		if(args.contains("-version") || args.contains("-v"))
		{
			// Display version information and then exit.
			std::cout << "AuAcctEmail " << (const char*)AuUtil::VersionFull().toLatin1() << '\n';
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
		const QString newemail = form.value(QStringLiteral("newemail")).trimmed();

		ChangeEmail(acctname, password, newemail);
	}
	else
	{
		AuAcctCgi::WriteError(401, "Unauthorized",
				QStringLiteral("invalid_credentials"),
				QStringLiteral("The account name does not exist or the password is incorrect."));
	}

	return 0;
}

void ChangeEmail(const QString& acctname, const QString& password, const QString& newemail)
{
	if(acctname.isEmpty() || acctname.length() > 64 || password.isEmpty() || password.length() > 128)
	{
		AuAcctCgi::WriteError(401, "Unauthorized",
				QStringLiteral("invalid_credentials"),
				QStringLiteral("The account name does not exist or the password is incorrect."));
		return;
	}
	if(newemail.isEmpty())
	{
		AuAcctCgi::WriteError(400, "Bad Request",
				QStringLiteral("blank_email"),
				QStringLiteral("Email address is required."));
		return;
	}
	if(!AuUtil::IsValidEmailAddress(newemail))
	{
		QJsonObject extra;
		extra.insert(QStringLiteral("email"), newemail);
		AuAcctCgi::WriteError(400, "Bad Request",
				QStringLiteral("invalid_email"),
				QStringLiteral("Please enter a valid email address."),
				extra);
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
		// Tell the server to change the email address and verify it was acknowledged.
		if(login.ChangeEmail(acctname, passCrypt, newemail))
		{
			QJsonObject extra;
			extra.insert(QStringLiteral("account"), acctname);
			extra.insert(QStringLiteral("email"), newemail);
			AuAcctCgi::WriteSuccess(QStringLiteral("email_changed"),
					QStringLiteral("Your account email address has been updated."),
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
