//-+---+---+---+---+---+---+---+---+---|---+---+---+---+---+---+-==+---+---+---|---+---+---+---+---+---+---+---+---+---+---+---+---|
// $Id: main.cpp,v 1.24 2022/04/08 15:15:11 build Exp $
// Copyright (c) 2022 Hazeron Freehold LLC
// All rights reserved.
//-+---+---+---+---+---+---+---+---+---|---+---+---+---+---+---+-==+---+---+---|---+---+---+---+---+---+---+---+---+---+---+---+---|

#include "../acctcli.h"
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

	const QJsonObject input = AuAcctCli::ReadStdinJson();
	if(!input.isEmpty())
	{
		const QString acctname = input.value(QStringLiteral("acctname")).toString().trimmed();
		const QString password = input.value(QStringLiteral("password")).toString();
		const QString newemail = input.value(QStringLiteral("newemail")).toString().trimmed();

		ChangeEmail(acctname, password, newemail);
	}
	else
	{
		AuAcctCli::WriteError(401,
				QStringLiteral("invalid_credentials"),
				QStringLiteral("The account name does not exist or the password is incorrect."));
	}

	return 0;
}

void ChangeEmail(const QString& acctname, const QString& password, const QString& newemail)
{
	if(acctname.isEmpty() || acctname.length() > 64 || password.isEmpty() || password.length() > 128)
	{
		AuAcctCli::WriteError(401,
				QStringLiteral("invalid_credentials"),
				QStringLiteral("The account name does not exist or the password is incorrect."));
		return;
	}
	if(newemail.isEmpty())
	{
		AuAcctCli::WriteError(400,
				QStringLiteral("blank_email"),
				QStringLiteral("Email address is required."));
		return;
	}
	if(!AuUtil::IsValidEmailAddress(newemail))
	{
		QJsonObject extra;
		extra.insert(QStringLiteral("email"), newemail);
		AuAcctCli::WriteError(400,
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
			AuAcctCli::WriteSuccess(QStringLiteral("email_changed"),
					QStringLiteral("Your account email address has been updated."),
					extra);
		}
		else
		{
			AuAcctCli::WriteError(401,
					QStringLiteral("invalid_credentials"),
					QStringLiteral("The account name does not exist or the password is incorrect."));
		}
	}
	else
	{
		AuAcctCli::WriteError(401,
				QStringLiteral("invalid_credentials"),
				QStringLiteral("The account name does not exist or the password is incorrect."));
	}
}
