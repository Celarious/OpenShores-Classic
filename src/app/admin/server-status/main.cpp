//-+---+---+---+---+---+---+---+---+---|---+---+---+---+---+---+-==+---+---+---|---+---+---+---+---+---+---+---+---+---+---+---+---|
// $Id: main.cpp,v 1.74 2022/03/04 16:39:15 build Exp $
// Copyright (c) 2022 Hazeron Freehold LLC
// All rights reserved.
//-+---+---+---+---+---+---+---+---+---|---+---+---+---+---+---+-==+---+---+---|---+---+---+---+---+---+---+---+---+---+---+---+---|

//
#include "auutil.h"
#include "auplayeronlinestatus.h"
#include "dtloginserver.h"
#include "dtmailserver.h"
#include "dtmcpacket.h"
#include "dtsspacket.h"
#include <iostream>
#include <QCoreApplication>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTcpSocket>
#include <QTextStream>

//-+---+---+---+---+---+---+---+---+---+---+---+---+---+---+---+-==+---+---+---|---+---+---+---+---+---+---+---+---+---+---+---+---|

void DoTest();
void PrintUsage();
void PrintVersion();
void PollLoginServer();
void PollMailServer();
void PollSceneServer(int dbLoadTime);
bool PollServerManager(int dbLoadTime, bool chatOnly = false);
bool ReportGalacticChat(const QList<AuTime>& posted, const QList<quint8>& galaxies, const QStringList& senders,
		const QStringList& msgs);
bool ReportPlayersOnline();

//-+---+---+---+---+---+---+---+---+---+---+---+---+---+---+---+-==+---+---+---|---+---+---+---+---+---+---+---+---+---+---+---+---|

int main(int argc, char** argv)
{
	bool didSomething = false;
	QCoreApplication a(argc, argv);
	QStringList args = a.arguments();

	// Keep the machine-readable query separate from status HTML output.
	if(args.contains("-c"))
		return PollServerManager(60, true) ? 0 : 1;
	if(args.contains("-p"))
		return ReportPlayersOnline() ? 0 : 1;

	// Extract my path from arg 0.
	QFileInfo fileInfo(args.first());
	QString dataPath = fileInfo.path();

	if(args.contains("-v"))
	{
		PrintVersion();
		didSomething = true;
	}

	if(args.contains("-l"))
	{
		PollLoginServer();
		didSomething = true;
	}

	if(args.contains("-m"))
	{
		PollMailServer();
		didSomething = true;
	}

	if(args.contains("-t"))
	{
		DoTest();
		didSomething = true;
	}

	if(args.contains("-s"))
	{
		PollSceneServer(60);
		didSomething = true;
	}
	else
	{
		// Look for a '-sNN' argument.
		for(QStringList::const_iterator ai = args.constBegin(); ai != args.constEnd(); ai++)
		{
			if((*ai).left(2) == "-s")
			{
				int dbLoadTime = QVariant((*ai).mid(2)).toInt();
				if(dbLoadTime > 1)
					PollSceneServer(dbLoadTime);
				else
					PollSceneServer(1);
				didSomething = true;
				break;
			}
		}
	}

	if(args.contains("-g"))
	{
		PollServerManager(60);
		didSomething = true;
	}
	else
	{
		// Look for a '-gNN' argument.
		for(QStringList::const_iterator ai = args.constBegin(); ai != args.constEnd(); ai++)
		{
			if((*ai).left(2) == "-g")
			{
				int dbLoadTime = QVariant((*ai).mid(2)).toInt();
				if(dbLoadTime > 1)
					PollServerManager(dbLoadTime);
				else
					PollServerManager(1);
				didSomething = true;
				break;
			}
		}
	}

	if(!didSomething)
		PrintUsage();
}

void PrintUsage()
{
	QTextStream out(stdout);
	out << "Shores of Hazeron Server Status\n";
	out << " Usage: AuServerStatus [-l] [-m] [-s] [-g] [-p] [-c] [-v] [-?]\n";
	out << "  -l      Poll login master server for status. \n";
	out << "  -m      Poll mail master server for status. \n";
	out << "  -s[nn]  Poll scene master server for status on scene channel. 'nn' is estimated database load time in minutes, default 60.\n";
	out << "  -g[nn]  Poll scene master server for status on manager channel. 'nn' is estimated database load time in minutes, default 60.\n";
	out << "  -c      Output recent public galactic chat as JSON.\n";
	out << "  -p      Output the online avatar list as JSON.\n";
	out << "  -v      Outputs the program version.\n";
	out << "  -?      Outputs this program usage information.\n";
}

void PrintVersion()
{
	QJsonObject payload;
	payload.insert(QStringLiteral("version"), AuUtil::VersionFull());
	QTextStream out(stdout);
	out.setCodec("UTF-8");
	out << QString::fromUtf8(QJsonDocument(payload).toJson(QJsonDocument::Compact)) << '\n';
}

static void WriteJsonLine(const QJsonObject& payload)
{
	QTextStream out(stdout);
	out.setCodec("UTF-8");
	out << QString::fromUtf8(QJsonDocument(payload).toJson(QJsonDocument::Compact)) << '\n';
}

static QString FormatIsoUtc(const QDateTime& dt)
{
	return dt.isValid() ? dt.toUTC().toString(Qt::ISODate) : QString();
}

static void WriteSimpleServerStatusJson(const QString& service, quint8 status, const QDateTime& tmUp, quint8 workers)
{
	QString state;
	switch(status)
	{
	case 0:
		state = QStringLiteral("up");
		break;
	case 100:
		state = QStringLiteral("confused");
		break;
	case 101:
		state = QStringLiteral("down");
		break;
	case 255:
		state = QStringLiteral("not_up");
		break;
	default:
		state = QStringLiteral("unknown");
		break;
	}

	QJsonObject payload;
	payload.insert(QStringLiteral("service"), service);
	payload.insert(QStringLiteral("statusCode"), static_cast<int>(status));
	payload.insert(QStringLiteral("state"), state);
	payload.insert(QStringLiteral("online"), status == 0 && workers > 0);
	if(status == 0 && tmUp.isValid())
		payload.insert(QStringLiteral("upSince"), FormatIsoUtc(tmUp));
	payload.insert(QStringLiteral("workers"), static_cast<int>(workers));
	WriteJsonLine(payload);
}

static void WriteSceneServerStatusJson(quint8 status, const QDateTime& tmUp, int dbLoadTime,
		quint16 managers, quint16 workers, quint16 workerCores, quint32 players, bool legacyStatusCodes)
{
	QString state;
	bool isUp = false;
	bool isLoading = false;

	if(legacyStatusCodes)
	{
		switch(status)
		{
		case 0:
			if(tmUp.isValid() && tmUp.toLocalTime().secsTo(QDateTime::currentDateTime()) / 60 < dbLoadTime)
			{
				state = QStringLiteral("loading");
				isLoading = true;
			}
			else
			{
				state = QStringLiteral("up");
				isUp = true;
			}
			break;
		case 100:
			state = QStringLiteral("confused");
			break;
		case 101:
			state = QStringLiteral("down");
			break;
		case 255:
			state = QStringLiteral("not_up");
			break;
		default:
			state = QStringLiteral("unknown");
			break;
		}
	}
	else
	{
		switch(status)
		{
		case 0:
			state = QStringLiteral("loading");
			isLoading = true;
			break;
		case 1:
		case 2:
			state = QStringLiteral("up");
			isUp = true;
			break;
		case 3:
			state = QStringLiteral("db_open_failed");
			break;
		case 4:
			state = QStringLiteral("sql_driver_failed");
			break;
		case 100:
			state = QStringLiteral("confused");
			break;
		case 101:
			state = QStringLiteral("down");
			break;
		case 255:
			state = QStringLiteral("not_up");
			break;
		default:
			state = QStringLiteral("unknown");
			break;
		}
	}

	QJsonObject payload;
	payload.insert(QStringLiteral("service"), QStringLiteral("scene"));
	payload.insert(QStringLiteral("statusCode"), static_cast<int>(status));
	payload.insert(QStringLiteral("state"), state);
	payload.insert(QStringLiteral("online"), isUp && managers > 0 && workers > 0 && workerCores > 0);
	if((isUp || isLoading) && tmUp.isValid())
		payload.insert(QStringLiteral("upSince"), FormatIsoUtc(tmUp));
	if(isLoading && tmUp.isValid())
		payload.insert(QStringLiteral("estimatedReady"), FormatIsoUtc(tmUp.addSecs(dbLoadTime * 60)));
	payload.insert(QStringLiteral("managers"), static_cast<int>(managers));
	payload.insert(QStringLiteral("workers"), static_cast<int>(workers));
	payload.insert(QStringLiteral("atomManagers"), static_cast<int>(workerCores));
	payload.insert(QStringLiteral("players"), static_cast<qint64>(players));
	WriteJsonLine(payload);
}

void PollLoginServer()
{
	// Values we will get from the server on successful status query.
	quint8 status = 255;
	QDateTime tmUp;
	quint8 workers = 0;

	QTcpSocket tcpSocket;
	tcpSocket.connectToHost(QStringLiteral("login-master"), AuUtil::LoginMasterPort());
	tcpSocket.waitForConnected(10000);
	if(tcpSocket.state() == QAbstractSocket::ConnectedState)
	{
		// The connection attempt succeeded.
		// Transmit the status query packet to the server and wait for a reply.
		QByteArray ba;
		QDataStream out(&ba, QIODevice::WriteOnly);
		out.setVersion(QDataStream::Qt_4_1);
		out << (quint8)DtLoginServer::P_StatusQuery;
		AuUtil::WritePacketSize(tcpSocket, ba.size());
		tcpSocket.write(ba);
		tcpSocket.waitForBytesWritten(10000);

		// The server will send back a reply, good or bad.
		quint32 packetSize = 0;
		int packetSizeBytesLeft = 0;
		tcpSocket.waitForReadyRead(10000);
		while(tcpSocket.state() == QAbstractSocket::ConnectedState || tcpSocket.bytesAvailable())
		{
			// Pull in any data that is waiting for us.
			while(tcpSocket.bytesAvailable())
			{
				if(!packetSize || packetSizeBytesLeft)
				{
					AuUtil::ReadPacketSize(tcpSocket, packetSize, packetSizeBytesLeft);
					if(packetSizeBytesLeft)
						break;					// We don't have all of the packet size bytes yet.
				}

				// Wait until all of the bytes arrive.
				if(tcpSocket.bytesAvailable() < packetSize)
					break;

				// It is now safe to read our data packet from the socket buffer.
				QByteArray ba = tcpSocket.read(packetSize);
				packetSize = 0;

				// Read the contents of the packet.
				QDataStream block(ba);
				block.setVersion(QDataStream::Qt_4_1);

				// The first byte is always the packet type.
				quint8 ptype;
				block >> ptype;
				switch(ptype)
				{
				case DtLoginServer::P_StatusQuery:
					block >> status;	// Actual response from server.
					block >> tmUp;
					block >> workers;
					break;

				default:
					status = 100;		// Invalid response from server.
					break;
				}

				// Close the socket.
				if(tcpSocket.state() == QAbstractSocket::ConnectedState)
					tcpSocket.disconnectFromHost();
			}

			if(tcpSocket.state() == QAbstractSocket::ConnectedState)
				tcpSocket.waitForDisconnected(100);
		}
	}
	else
		status = 101;		// Could not connect to server.

	WriteSimpleServerStatusJson(QStringLiteral("login"), status, tmUp, workers);
}

void PollMailServer()
{
	// Values we will get from the server on successful status query.
	quint8 status = 255;
	QDateTime tmUp;
	quint8 workers = 0;

	QTcpSocket tcpSocket;
	tcpSocket.connectToHost(QStringLiteral("mail-master"), AuUtil::MailMasterPort());
	tcpSocket.waitForConnected(10000);
	if(tcpSocket.state() == QAbstractSocket::ConnectedState)
	{
		// The connection attempt succeeded.
		// Transmit the status query packet to the server and wait for a reply.
		QByteArray ba;
		QDataStream out(&ba, QIODevice::WriteOnly);
		out.setVersion(QDataStream::Qt_4_1);
		out << (quint8)DtMailServer::P_StatusQuery;
		AuUtil::WritePacketSize(tcpSocket, ba.size());
		tcpSocket.write(ba);
		tcpSocket.waitForBytesWritten(10000);

		// The server will send back a reply, good or bad.
		quint32 packetSize = 0;
		int packetSizeBytesLeft = 0;
		tcpSocket.waitForReadyRead(10000);
		while(tcpSocket.state() == QAbstractSocket::ConnectedState || tcpSocket.bytesAvailable())
		{
			// Pull in any data that is waiting for us.
			while(tcpSocket.bytesAvailable())
			{
				if(!packetSize || packetSizeBytesLeft)
				{
					AuUtil::ReadPacketSize(tcpSocket, packetSize, packetSizeBytesLeft);
					if(packetSizeBytesLeft)
						break;					// We don't have all of the packet size bytes yet.
				}

				// Wait until all of the bytes arrive.
				if(tcpSocket.bytesAvailable() < packetSize)
					break;

				// It is now safe to read our data packet from the socket buffer.
				QByteArray ba = tcpSocket.read(packetSize);
				packetSize = 0;

				// Read the contents of the packet.
				QDataStream block(ba);
				block.setVersion(QDataStream::Qt_4_1);

				// The first byte is always the packet type.
				quint8 ptype;
				block >> ptype;
				switch(ptype)
				{
				case DtMailServer::P_StatusQuery:
					block >> status;	// Actual response from server.
					block >> tmUp;
					block >> workers;
					break;

				default:
					status = 100;		// Invalid response from server.
					qWarning("PollMailStatus received unexpected packet type %d reply", ptype);
					break;
				}

				// Close the socket.
				if(tcpSocket.state() == QAbstractSocket::ConnectedState)
					tcpSocket.disconnectFromHost();
			}

			if(tcpSocket.state() == QAbstractSocket::ConnectedState)
				tcpSocket.waitForDisconnected(100);
		}
	}
	else
		status = 101;		// Could not connect to server.

	WriteSimpleServerStatusJson(QStringLiteral("mail"), status, tmUp, workers);
}

void PollSceneServer(int dbLoadTime)
{
	// Values we will get from the server on successful status query.
	quint8 status = 255;
	QDateTime tmUp;
	quint16 managers = 0;
	quint16 workers = 0;
	quint16 workerCores = 0;
	quint32 players = 0;
	QList<AuTime> posted;
	QList<quint8> galaxies;
	QStringList senders;
	QStringList msgs;

	QTcpSocket tcpSocket;
	tcpSocket.connectToHost(QStringLiteral("scene-master"), AuUtil::SceneMasterPort());
	tcpSocket.waitForConnected(10000);
	if(tcpSocket.state() == QAbstractSocket::ConnectedState)
	{
		// The connection attempt succeeded.
		// Transmit the status query packet to the server and wait for a reply.
		QByteArray ba;
		QDataStream out(&ba, QIODevice::WriteOnly);
		out.setVersion(QDataStream::Qt_4_1);
		out << (quint8)DtSceneServerPacket::PZ_StatusQuery;
		AuUtil::WritePacketSize(tcpSocket, ba.size());
		tcpSocket.write(ba);
		tcpSocket.waitForBytesWritten(10000);

		// The server will send back a reply, good or bad.
		quint32 packetSize = 0;
		int packetSizeBytesLeft = 0;
		tcpSocket.waitForReadyRead(10000);
		while(tcpSocket.state() == QAbstractSocket::ConnectedState || tcpSocket.bytesAvailable())
		{
			// Pull in any data that is waiting for us.
			while(tcpSocket.bytesAvailable())
			{
				if(!packetSize || packetSizeBytesLeft)
				{
					AuUtil::ReadPacketSize(tcpSocket, packetSize, packetSizeBytesLeft);
					if(packetSizeBytesLeft)
						break;					// We don't have all of the packet size bytes yet.
				}

				// Wait until all of the bytes arrive.
				if(tcpSocket.bytesAvailable() < packetSize)
					break;

				// It is now safe to read our data packet from the socket buffer.
				QByteArray ba = tcpSocket.read(packetSize);
				packetSize = 0;

				// Read the contents of the packet.
				QDataStream block(ba);
				block.setVersion(QDataStream::Qt_4_1);

				// The first byte is always the packet type.
				quint8 ptype;
				block >> ptype;
				switch(ptype)
				{
				case DtSceneServerPacket::PZ_StatusQuery:
					block >> status;	// Actual response from server.
					block >> tmUp;
					block >> managers;
					block >> workers;
					block >> players;
					block >> workerCores;
					block >> posted;
					block >> galaxies;
					block >> senders;
					block >> msgs;
					break;

				default:
					status = 100;		// Invalid response from server.
					qWarning("PollSceneServer received unexpected packet type %d reply", ptype);
					break;
				}

				// Close the socket.
				if(tcpSocket.state() == QAbstractSocket::ConnectedState)
					tcpSocket.disconnectFromHost();
			}

			if(tcpSocket.state() == QAbstractSocket::ConnectedState)
				tcpSocket.waitForDisconnected(100);
		}
	}
	else
		status = 101;		// Could not connect to server.

	WriteSceneServerStatusJson(status, tmUp, dbLoadTime, managers, workers, workerCores, players, true);
}

bool PollServerManager(int dbLoadTime, bool chatOnly)
{
	bool received = false;
	// Values we will get from the server on successful status query.
	quint8 status = 255;
	QDateTime tmUp;
	quint16 managers = 0;
	quint16 workers = 0;
	quint16 workerCores = 0;
	quint32 players = 0;
	QList<AuTime> posted;
	QList<quint8> galaxies;
	QStringList senders;
	QStringList msgs;

	const QByteArray mgrSecret = AuUtil::ManagerChannelSecret();
	QTcpSocket tcpSocket;
	if(mgrSecret.isEmpty())
	{
		qWarning("PollServerManager: AU_MGR_SECRET is not set.");
		status = 101;
	}
	else
	{
		tcpSocket.connectToHost(QStringLiteral("scene-master"), 16762);
		tcpSocket.waitForConnected(10000);
	}
	if(tcpSocket.state() == QAbstractSocket::ConnectedState)
	{
		// Wait for P_Challenge, reply with HMAC P_Connect + P_StatusQuery, then read P_StatusQuery reply.
		quint32 packetSize = 0;
		int packetSizeBytesLeft = 0;
		bool authenticated = false;
		QElapsedTimer deadline;
		deadline.start();

		while((tcpSocket.state() == QAbstractSocket::ConnectedState || tcpSocket.bytesAvailable()) && deadline.elapsed() < 10000)
		{
			if(!tcpSocket.bytesAvailable())
				tcpSocket.waitForReadyRead(100);

			// Pull in any data that is waiting for us.
			while(tcpSocket.bytesAvailable())
			{
				if(!packetSize || packetSizeBytesLeft)
				{
					AuUtil::ReadPacketSize(tcpSocket, packetSize, packetSizeBytesLeft);
					if(packetSizeBytesLeft)
						break;					// We don't have all of the packet size bytes yet.
				}

				// Wait until all of the bytes arrive.
				if(tcpSocket.bytesAvailable() < packetSize)
					break;

				// It is now safe to read our data packet from the socket buffer.
				QByteArray ba = tcpSocket.read(packetSize);
				packetSize = 0;

				// Read the contents of the packet.
				QDataStream block(ba);
				block.setVersion(QDataStream::Qt_4_1);

				// The first byte is always the packet type.
				quint8 ptype = 0;
				block >> ptype;
				switch(ptype)
				{
				case DtMgrChannelPacket::P_Challenge:
					{
						if(authenticated)
						{
							status = 100;
							tcpSocket.disconnectFromHost();
							break;
						}
						QByteArray nonce;
						block >> nonce;
						const QByteArray proof = AuUtil::ComputeManagerAuthProof(mgrSecret, nonce);
						if(block.status() != QDataStream::Ok || nonce.size() != 32 || proof.isEmpty())
						{
							status = 100;
							tcpSocket.disconnectFromHost();
							break;
						}

						// Transmit HMAC-authenticated connect packet.
						{
							QByteArray connectBa;
							QDataStream out(&connectBa, QIODevice::WriteOnly);
							out.setVersion(QDataStream::Qt_4_1);
							out << (quint8)DtMgrChannelPacket::P_Connect;
							out << proof;
							AuUtil::WritePacketSize(tcpSocket, connectBa.size());
							tcpSocket.write(connectBa);
						}

						// Transmit the status query packet and wait for a reply.
						{
							QByteArray queryBa;
							QDataStream out(&queryBa, QIODevice::WriteOnly);
							out.setVersion(QDataStream::Qt_4_1);
							out << (quint8)DtMgrChannelPacket::P_StatusQuery;
							AuUtil::WritePacketSize(tcpSocket, queryBa.size());
							tcpSocket.write(queryBa);
						}
						tcpSocket.waitForBytesWritten(10000);
						authenticated = true;
					}
					break;

				case DtMgrChannelPacket::P_StatusQuery:
					block >> status;	// Actual response from server is DtDb::DBSTATUS enum.
					block >> tmUp;
					block >> managers;
					block >> workers;
					block >> players;
					block >> workerCores;
					block >> posted;
					block >> galaxies;
					block >> senders;
					block >> msgs;
					received = block.status() == QDataStream::Ok;
					if(tcpSocket.state() == QAbstractSocket::ConnectedState)
						tcpSocket.disconnectFromHost();
					break;

				default:
					status = 100;		// Invalid response from server.
					qWarning("PollSceneServer received unexpected packet type %d reply", ptype);
					if(tcpSocket.state() == QAbstractSocket::ConnectedState)
						tcpSocket.disconnectFromHost();
					break;
				}
			}

			if(received && tcpSocket.state() == QAbstractSocket::ConnectedState)
				tcpSocket.waitForDisconnected(100);
		}
	}
	else
		status = 101;		// Could not connect to server.

	if(chatOnly)
	{
		if(!received)
		{
			qWarning("Galactic chat query failed or returned an invalid response.");
			return false;
		}
		return ReportGalacticChat(posted, galaxies, senders, msgs);
	}

	WriteSceneServerStatusJson(status, tmUp, dbLoadTime, managers, workers, workerCores, players, false);
	return received;
}

bool ReportPlayersOnline()
{
	// Values we will get from the server on successful players query.
	AuPlayerOnlineStatusVector playersList;
	bool received = false;

	const QByteArray mgrSecret = AuUtil::ManagerChannelSecret();
	if(mgrSecret.isEmpty())
	{
		qWarning("AuServerStatus::ReportPlayersOnline - AU_MGR_SECRET is not set.");
		return false;
	}
	const QByteArray authEnvelope = AuUtil::WrapInternalPacket(0, QByteArrayLiteral("scene-players"),
			QByteArrayLiteral("players"), mgrSecret);
	if(authEnvelope.isEmpty())
		return false;

	QTcpSocket tcpSocket;
	tcpSocket.connectToHost(QStringLiteral("scene-master"), AuUtil::SceneMasterPort());
	tcpSocket.waitForConnected(10000);
	if(tcpSocket.state() == QAbstractSocket::ConnectedState)
	{
		// The connection attempt succeeded.
		// Transmit the players query packet to the server and wait for a reply.
		QByteArray ba;
		QDataStream out(&ba, QIODevice::WriteOnly);
		out.setVersion(QDataStream::Qt_4_1);
		out << (quint8)DtSceneServerPacket::PZ_PlayersQuery;
		out << (quint32)0;			// server-status query (not a player session)
		out << (quint32)0;
		out << authEnvelope;		// signed AU_MGR_SECRET envelope
		AuUtil::WritePacketSize(tcpSocket, ba.size());
		tcpSocket.write(ba);
		tcpSocket.waitForBytesWritten(10000);

		// The server will send back a reply, good or bad.
		quint32 packetSize = 0;
		int packetSizeBytesLeft = 0;
		tcpSocket.waitForReadyRead(10000);
		while(tcpSocket.state() == QAbstractSocket::ConnectedState || tcpSocket.bytesAvailable())
		{
			// Pull in any data that is waiting for us.
			while(tcpSocket.bytesAvailable())
			{
				if(!packetSize || packetSizeBytesLeft)
				{
					AuUtil::ReadPacketSize(tcpSocket, packetSize, packetSizeBytesLeft);
					if(packetSizeBytesLeft)
						break;					// We don't have all of the packet size bytes yet.
				}

				// Wait until all of the bytes arrive.
				if(tcpSocket.bytesAvailable() < packetSize)
					break;

				// It is now safe to read our data packet from the socket buffer.
				QByteArray ba = tcpSocket.read(packetSize);
				packetSize = 0;

				// Read the contents of the packet.
				QDataStream block(ba);
				block.setVersion(QDataStream::Qt_4_1);

				// The first byte is always the packet type.
				quint8 ptype;
				block >> ptype;
				switch(ptype)
				{
				case DtSceneServerPacket::PZ_PlayersQuery:
					playersList << block;
					received = block.status() == QDataStream::Ok;
					break;

				default:
					qWarning("ReportPlayersOnline received unexpected packet type %d reply", ptype);
					break;
				}

				// Close the socket.
				if(tcpSocket.state() == QAbstractSocket::ConnectedState)
					tcpSocket.disconnectFromHost();
			}

			if(tcpSocket.state() == QAbstractSocket::ConnectedState)
				tcpSocket.waitForDisconnected(100);
		}
	}

	if(!received)
	{
		qWarning("Online avatar query failed or returned an invalid response.");
		return false;
	}

	// Preserve the report's ordering, deduplication and incognito filtering.
	QMultiMap<QString, AuPlayerOnlineStatus> playersOn;
	QSet<AuId> playersListed;
	for(const auto& player : playersList)
	{
		if(player.m_Id.IsNull() || playersListed.contains(player.m_Id))
			continue;
		playersListed.insert(player.m_Id);
		if(player.IsIncognito() && player.m_Id == AuId::Haxus())
			continue;
		playersOn.insert(player.m_Name.toUpper(), player);
	}

	QJsonArray avatars;
	for(const auto& player : playersOn)
	{
		QJsonObject avatar;
		avatar.insert("name", player.m_Name);
		avatar.insert("id", player.m_Id.StringId());
		avatar.insert("empireId", static_cast<qint64>(player.m_EmpireId));
		avatar.insert("afk", player.IsAFK());
		avatars.append(avatar);
	}
	QTextStream output(stdout);
	output.setCodec("UTF-8");
	output << QString::fromUtf8(QJsonDocument(avatars).toJson(QJsonDocument::Compact)) << '\n';
	return true;
}

void DoTest()
{
	QList<AuTime> posted;
	QList<quint8> galaxies;
	QStringList senders;
	QStringList msgs;

	posted << AuTime::Now();
	galaxies << VeilOfTargoss;
	senders << "Haxus";
	msgs << "Is there anybody out there?";

	posted << AuTime::Now();
	galaxies << FallenLegionsOfMuturon;
	senders << "Targoss";
	msgs << "No";

	ReportGalacticChat(posted, galaxies, senders, msgs);
}

bool ReportGalacticChat(const QList<AuTime>& posted, const QList<quint8>& galaxies, const QStringList& senders,
		const QStringList& msgs)
{
	if(posted.size() != galaxies.size() || posted.size() != senders.size() || posted.size() != msgs.size())
	{
		qWarning("Galactic chat response contains mismatched message lists.");
		return false;
	}
	QJsonArray messages;
	for(int i = 0; i < posted.size(); ++i)
	{
		const QDateTime timestamp = posted.at(i).UTC().toUTC();
		if(!timestamp.isValid())
		{
			qWarning("Galactic chat response contains an invalid timestamp.");
			return false;
		}
		const bool broadcast = galaxies.at(i) >= GALAXY_Count;
		QJsonObject message;
		message.insert("posted", timestamp.toString(Qt::ISODate));
		message.insert("galaxy", broadcast ? QString("System broadcast") : GalaxyName(GALAXY(galaxies.at(i))));
		message.insert("broadcast", broadcast);
		message.insert("sender", senders.at(i));
		message.insert("text", msgs.at(i));
		messages.append(message);
	}
	QTextStream output(stdout);
	output.setCodec("UTF-8");
	output << QString::fromUtf8(QJsonDocument(messages).toJson(QJsonDocument::Compact)) << '\n';
	return true;
}
