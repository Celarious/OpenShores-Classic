//-+---+---+---+---+---+---+---+---+---|---+---+---+---+---+---+-==+---+---+---|---+---+---+---+---+---+---+---+---+---+---+---+---|
// $Id: main.cpp,v 1.24 2022/04/08 15:15:11 build Exp $
// Copyright (c) 2022 Hazeron Freehold LLC
// All rights reserved.
//-+---+---+---+---+---+---+---+---+---|---+---+---+---+---+---+-==+---+---+---|---+---+---+---+---+---+---+---+---+---+---+---+---|

//
#include "aulogincheck.h"
#include <iostream>
#include <QCoreApplication>
#include <QCryptographicHash>
#include <QStringList>
#include <QTextStream>
#include <QUrl>
#include <QVariant>

//-+---+---+---+---+---+---+---+---+---|---+---+---+---+---+---+-==+---+---+---|---+---+---+---+---+---+---+---+---+---+---+---+---|

// Commonly used HTML fragments.
static const char* s_htmlHeader = "<html>";
static const char* s_bodyStart = "<body style=\"color: rgb(112, 127, 255); background-color: rgb(0, 0, 0); font-family: Helvetica, Arial, sans-serif;\" alink=\"#ffffff\" lang=\"EN-US\" link=\"#a0b3f9\" vlink=\"#a0a0a0\">"

// This part is the contents of sohpageheader.html. The php include did not work here. Hm.
"<table border=\"0\" cellpadding=\"0\" cellspacing=\"0\">"
"<tbody>"
"<tr>"
"<td>"
"<a href=\"https://Hazeron.com\" target=\"_top\"><img align=\"left\" title=\"Shores of Hazeron Home\" alt=\"Shores of Hazeron\" src=\"https://hazeron.com/images/HSSPageHeader.png\" style=\"border: 0px solid; width: 1000px;\"></a>"
"</td>"
"<tr>"
"</tbody>"
"</table><br>";
static const char* s_htmlFooter = "</body></html>\n";

// Function Prototypes
void ChangeEmail(const QString& acctname, const QString& password,
		const QString& newemail);
void ErrorBadAddress(const QString& address);
void ErrorBlankAddress();
void ErrorLogin();
void GoodReply(const QString& acctname, const QString& email);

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
			exit(0);
		}
	}

	const QByteArray method = qgetenv("REQUEST_METHOD");
	if(!method.isEmpty() && method != "POST")
	{
		printf("Status: 405 Method Not Allowed\r\nAllow: POST\r\nContent-Type: text/plain\r\n\r\nMethod not allowed.\n");
		return 0;
	}

	// Read the POST data from standard input.
	QTextStream stream(stdin);
	QString line;
	line = stream.readLine();
	if(!line.isEmpty())
	{
		// Parse the line into "a=b" fields. They are delimited with ampersands.
		// e.g. "a=b&name=Bob%20Jones&state=CO"
		QString acctname, password, newemail;
		QStringList fields = line.split('&');
		for(QStringList::const_iterator fit = fields.constBegin();
				fit != fields.constEnd(); fit++)
		{
			// Parse the "a=b" field into two values.
			const int eq = (*fit).indexOf('=');
			if(eq > 0)
			{
				QString name = (*fit).left(eq);	// field name
				QString val = (*fit).mid(eq + 1);	// field value
				val = QUrl::fromPercentEncoding(val.replace("+", " ").toUtf8());

				// Collect field values.
				if(name == "acctname")
					acctname = val.trimmed();
				else if(name == "password")
					password = val;
				else if(name == "newemail")
					newemail = val.trimmed();
			}
		}

		// This guy will validate the field contents and spit out the
		// appropriate response.
		ChangeEmail(acctname, password, newemail);
	}
	else
	{
		ErrorLogin();
	}

	return 0;
}

void ChangeEmail(const QString& acctname, const QString& password,
		const QString& newemail)
{
	if(acctname.isEmpty() || acctname.length() > 64 || password.isEmpty() || password.length() > 128)
	{
		ErrorLogin();
		return;
	}
	if(newemail.isEmpty())
	{
		ErrorBlankAddress();
		return;
	}
	if(!AuUtil::IsValidEmailAddress(newemail))
	{
		ErrorBadAddress(newemail);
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
			GoodReply(acctname, newemail);
		else
			ErrorLogin();
	}
	else
	{
		ErrorLogin();
	}
}

void GoodReply(const QString& acctname, const QString& email)
{
	// This HTML header is required to be the first output to stdout from our
	// cgi program. The HTML header(s) must terminate with a blank line.
	printf("Content-Type: text/html; charset=UTF-8\r\nCache-Control: no-store\r\n\r\n");

	// The following code simply constructs a web page.
	const char* titleBar = "<head><meta http-equiv=\"Content-Type\" content=\"text/html; charset=UTF-8\"><title>Shores of Hazeron - E-mail Address Changed</title><meta content=\"Haxus\" name=\"author\"></head>\n<link rel=\"shortcut icon\" href=\"https://hazeron.com/favicon.png\" type=\"image/png\">";
	const char* pageTitle = "<div style=\"text-align: center;\"><big style=\"font-weight: bold;\">E-mail Address Changed</big></div><br>\n";

	//printf(s_htmlHeader);
	//printf(titleBar);
	//printf(s_bodyStart);
	//printf(pageTitle);
	puts(s_htmlHeader);
	puts(titleBar);
	puts(s_bodyStart);
	puts(pageTitle);

	printf("Your login account e-mail address has been changed. Here is your updated login information.<p>\n");
	printf("<b>Print this page and retain a copy for your records.</b><p>\n");
	printf("<div style=\"margin-left: 40px;\">Account Name: <b>%s</b><br>",
			acctname.toHtmlEscaped().toUtf8().constData());
	printf("E-mail Address: <b>%s</b><p></div>", email.toHtmlEscaped().toUtf8().constData());

	//printf(s_htmlFooter);
	puts(s_htmlFooter);
}

void ErrorBadAddress(const QString& address)
{
	// This HTML header is required to be the first output to stdout from our
	// cgi program. The HTML header(s) must terminate with a blank line.
	printf("Content-Type: text/html; charset=UTF-8\r\nCache-Control: no-store\r\n\r\n");

	// The following code simply constructs a web page.
	const char* titleBar = "<head><meta http-equiv=\"Content-Type\" content=\"text/html; charset=UTF-8\"><title>Shores of Hazeron - Bad E-mail Address</title><meta content=\"Haxus\" name=\"author\"></head>\n<link rel=\"shortcut icon\" href=\"https://hazeron.com/favicon.png\" type=\"image/png\">\n";
	const char* pageTitle = "<div style=\"text-align: center;\"><big style=\"font-weight: bold;\">Bad E-mail Address</big></div><br>\n";

	puts(s_htmlHeader);
	puts(titleBar);
	puts(s_bodyStart);
	puts(pageTitle);

	printf("There was a problem with the e-mail address entered.<p>\n");
	printf("<div style=\"margin-left: 40px;\">E-mail Address: <b>%s</b><p></div>", address.toHtmlEscaped().toUtf8().constData());
	printf("Please go back and enter a valid e-mail address.<p>\n");

	puts(s_htmlFooter);
}

void ErrorBlankAddress()
{
	// This HTML header is required to be the first output to stdout from our
	// cgi program. The HTML header(s) must terminate with a blank line.
	printf("Content-Type: text/html; charset=UTF-8\r\nCache-Control: no-store\r\n\r\n");

	// The following code simply constructs a web page.
	const char* titleBar = "<head><meta http-equiv=\"Content-Type\" content=\"text/html; charset=UTF-8\"><title>Shores of Hazeron - Blank E-mail Address</title><meta content=\"Haxus\" name=\"author\"></head>\n<link rel=\"shortcut icon\" href=\"https://hazeron.com/favicon.png\" type=\"image/png\">\n";
	const char* pageTitle = "<div style=\"text-align: center;\"><big style=\"font-weight: bold;\">Blank E-mail Address</big></div><br>\n";

	//printf(s_htmlHeader);
	//printf(titleBar);
	//printf(s_bodyStart);
	//printf(pageTitle);
	puts(s_htmlHeader);
	puts(titleBar);
	puts(s_bodyStart);
	puts(pageTitle);

	printf("The e-mail address must not be blank. Your e-mail address is needed so we can communicate with you regarding your account. This is especially helpful if you ever forget your password.<p>\n");
	printf("Please go back and enter a valid e-mail address.<p>\n");

	//printf(s_htmlFooter);
	puts(s_htmlFooter);
}

void ErrorLogin()
{
	// This HTML header is required to be the first output to stdout from our
	// cgi program. The HTML header(s) must terminate with a blank line.
	printf("Content-Type: text/html; charset=UTF-8\r\nCache-Control: no-store\r\n\r\n");

	// The following code simply constructs a web page.
	const char* titleBar = "<head><meta http-equiv=\"Content-Type\" content=\"text/html; charset=UTF-8\"><title>Shores of Hazeron - Login Error</title><meta content=\"Haxus\" name=\"author\"></head>\n<link rel=\"shortcut icon\" href=\"https://hazeron.com/favicon.png\" type=\"image/png\">\n";
	const char* pageTitle = "<div style=\"text-align: center;\"><big style=\"font-weight: bold;\">Login Error</big></div><br>\n";

	//printf(s_htmlHeader);
	//printf(titleBar);
	//printf(s_bodyStart);
	//printf(pageTitle);
	puts(s_htmlHeader);
	puts(titleBar);
	puts(s_bodyStart);
	puts(pageTitle);

	printf("The account name does not exist or the password is incorrect.<p>\n");
	printf("Please go back and try again.<p>\n");

	//printf(s_htmlFooter);
	puts(s_htmlFooter);
}
