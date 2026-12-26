//-+---+---+---+---+---+---+---+---+---|---+---+---+---+---+---+-==+---+---+---|---+---+---+---+---+---+---+---+---+---+---+---+---|
// $Id: main.cpp,v 1.47 2022/04/08 15:15:36 build Exp $
// Copyright (c) 2022 Hazeron Freehold LLC
// All rights reserved.
//-+---+---+---+---+---+---+---+---+---|---+---+---+---+---+---+-==+---+---+---|---+---+---+---+---+---+---+---+---+---+---+---+---|

#include "../acctcgi.h"
#include "audef.h"
#include "auutil.h"
#include "aulogincheck.h"
#include <iostream>
#include <QCoreApplication>
#include <QCryptographicHash>
#include <QSettings>
#include <QStringList>

//-+---+---+---+---+---+---+---+---+---|---+---+---+---+---+---+-==+---+---+---|---+---+---+---+---+---+---+---+---+---+---+---+---|

// Function Prototypes
int CreateUserAccount(const QString& acctname, const QString& password1, const QString& password2, const QString& email);

int main(int argc, char** argv)
{
	QCoreApplication a(argc, argv);
	if(argc > 1)
	{
		QStringList args = a.arguments();
		if(args.contains("-version") || args.contains("-v"))
		{
			// Display version information and then exit.
			std::cout << "AuAcctNew " << (const char*)AuUtil::VersionFull().toLatin1() << '\n';
			return 0;
		}
	}

	QSettings settings("AuAcctNew.ini", QSettings::IniFormat);
	int isEnabled = settings.value("Settings/enable", 0).toInt();
	if(qEnvironmentVariableIsSet("AU_ACCOUNT_REGISTRATION"))
		isEnabled = qEnvironmentVariableIntValue("AU_ACCOUNT_REGISTRATION");
	if(!isEnabled)
	{
		AuAcctCgi::WriteError(503, "Service Unavailable",
				QStringLiteral("registration_disabled"),
				QStringLiteral("New account registration is currently disabled."));
		return 0;
	}

	if(!AuAcctCgi::RequirePostMethod())
		return 0;

	const QMap<QString, QString> form = AuAcctCgi::ReadPostForm();
	if(!form.isEmpty())
	{
		const QString acctname = form.value(QStringLiteral("acctname")).trimmed();
		const QString password1 = form.value(QStringLiteral("password1"));
		const QString password2 = form.value(QStringLiteral("password2"));
		const QString email = form.value(QStringLiteral("email")).trimmed();

		CreateUserAccount(acctname, password1, password2, email);
	}
	else
	{
		AuAcctCgi::WriteError(400, "Bad Request",
				QStringLiteral("invalid_account_name"),
				QStringLiteral("Account name must be between 1 and 64 characters."));
	}

	return 0;
}

// returns:
// 0 = ok
// 1 = blank/invalid name
// 2 = blank/invalid password
// 3 = password mismatch
// 4 = blank email address
// 5 = bad email address
// 6 = new accounts disabled / unavailable
// 7 = account name already exists
// 8 = unexpected error
int CreateUserAccount(const QString& acctname, const QString& password1, const QString& password2, const QString& email)
{
	// Validate the field contents.
	if(acctname.isEmpty() || acctname.length() > 64)
	{
		AuAcctCgi::WriteError(400, "Bad Request",
				QStringLiteral("invalid_account_name"),
				QStringLiteral("Account name must be between 1 and 64 characters."));
		return 1;
	}
	else if(password1.length() < 6 || password1.length() > 128)
	{
		AuAcctCgi::WriteError(400, "Bad Request",
				QStringLiteral("invalid_password"),
				QStringLiteral("Password must be between 6 and 128 characters."));
		return 2;
	}
	else if(password1 != password2)
	{
		AuAcctCgi::WriteError(400, "Bad Request",
				QStringLiteral("password_mismatch"),
				QStringLiteral("Passwords do not match."));
		return 3;
	}
	else if(email.isEmpty())
	{
		AuAcctCgi::WriteError(400, "Bad Request",
				QStringLiteral("blank_email"),
				QStringLiteral("Email address is required."));
		return 4;
	}
	else if(!AuUtil::IsValidEmailAddress(email))
	{
		QJsonObject extra;
		extra.insert(QStringLiteral("email"), email);
		AuAcctCgi::WriteError(400, "Bad Request",
				QStringLiteral("invalid_email"),
				QStringLiteral("Please enter a valid email address."),
				extra);
		return 5;
	}

	// Login to the login server.
	QString loginName = "WebMaster.Hazeron.com";

	// Create a SHA-1 hash key from the webmaster's password.
	QByteArray loginPassCrypt = qgetenv("AU_WEBMASTER_PASSWORD");
	if(loginPassCrypt.isEmpty())
	{
		AuAcctCgi::WriteError(503, "Service Unavailable",
				QStringLiteral("service_unavailable"),
				QStringLiteral("Account registration is temporarily unavailable. Please try again later."));
		return 6;
	}
	QCryptographicHash loginPassCryptHash(QCryptographicHash::Sha1);
	loginPassCryptHash.addData(loginPassCrypt);
	loginPassCrypt = loginPassCryptHash.result();

	AuLoginCheck login;
	int result = login.LoginTestCredentials(loginName, loginPassCrypt);
	if(!result)
	{
		// Attempt to create the account and wait for a response.
		// Create a SHA-1 hash key from the password.
		QByteArray passCrypt;
		passCrypt.append(password1.toUtf8());
		QCryptographicHash passCryptHash(QCryptographicHash::Sha1);
		passCryptHash.addData(passCrypt);
		passCrypt = passCryptHash.result();
#if defined(Free2Play)
		ACCOUNT status = ACCT_Active;		// Free2Play accounts are created fully active.
#else
		ACCOUNT status = ACCT_Trial;		// Trial accounts are created with a few days of free activation time.
#endif
		result = login.CreateAccount(acctname, passCrypt, email, status);
		switch(result)
		{
		case 0:
		{
			QJsonObject extra;
			extra.insert(QStringLiteral("account"), acctname);
			extra.insert(QStringLiteral("email"), email);
#if defined(Free2Play)
			AuAcctCgi::WriteSuccess(QStringLiteral("account_created"),
					QStringLiteral("Your new login account is ready."),
					extra);
#else
			AuAcctCgi::WriteSuccess(QStringLiteral("account_created"),
					QStringLiteral("Your new login account is set up with a one week free trial."),
					extra);
#endif
			return 0;
		}
		case 1:
			AuAcctCgi::WriteError(503, "Service Unavailable",
					QStringLiteral("service_unavailable"),
					QStringLiteral("Account registration is temporarily unavailable. Please try again later."));
			return 6;
		case 5:
		{
			QJsonObject extra;
			extra.insert(QStringLiteral("account"), acctname);
			AuAcctCgi::WriteError(409, "Conflict",
					QStringLiteral("account_exists"),
					QStringLiteral("That account name is already in use. Please choose a different account name."),
					extra);
			return 7;
		}
		default:
			AuAcctCgi::WriteError(503, "Service Unavailable",
					QStringLiteral("service_unavailable"),
					QStringLiteral("Account registration is temporarily unavailable. Please try again later."));
			return 8;
		}
	}
	else
	{
		AuAcctCgi::WriteError(503, "Service Unavailable",
				QStringLiteral("service_unavailable"),
				QStringLiteral("Account registration is temporarily unavailable. Please try again later."));
		return 6;
	}
}
