//-+---+---+---+---+---+---+---+---+---|---+---+---+---+---+---+-==+---+---+---|---+---+---+---+---+---+---+---+---+---+---+---+---|
// $Id: dtmailserver.cpp,v 1.82 2022/04/07 21:51:57 daveh Exp $
// Copyright (c) 2022 Hazeron Freehold LLC
// All rights reserved.
//-+---+---+---+---+---+---+---+---+---|---+---+---+---+---+---+-==+---+---+---|---+---+---+---+---+---+---+---+---+---+---+---+---|

#include "dtmailserver.h"
//
#include <auglobal.h>
#include "aumailserverapp.h"
#include <QHostAddress>

namespace
{
bool ValidatePlayerMail(const AuId idUnits[6], AuMailMsg& msg)
{
	if(msg.Type() != AuMailMsg::MSG_Mail || msg.m_idFrom.IsNull())
		return false;
	bool ownsSender = false;
	for(int i = 0; i < 6; ++i)
	{
		if(msg.m_idFrom == idUnits[i])
		{
			ownsSender = true;
			break;
		}
	}
	if(!ownsSender)
		return false;

	// Player mail cannot carry system/world hierarchy metadata.
	msg.m_fromSystemId = AuId();
	msg.m_fromSystem.clear();
	msg.m_fromWorldId = AuId();
	msg.m_fromWorld.clear();
	msg.m_fromGalaxy = GALAXY_Count;
	msg.m_fromGalaxyX = 0.0f;
	msg.m_fromGalaxyY = 0.0f;
	msg.m_fromGalaxyZ = 0.0f;
	return true;
}
}

DtMailServer::DtMailServer(int socketDesc, QObject* parent) : QThread(parent)
{
	m_BadPackets = 0;
	m_BytesRx = 0;
	m_BytesTx = 0;
	m_idPlayer = 0;
	m_LocalClient = false;
	m_MailMsgsReady = false;
	m_PacketSize = 0;
	m_PacketSizeBytesLeft = 0;
	m_socketDescriptor = socketDesc;
}

void DtMailServer::run()
{
	// Creating the socket on the stack automatically associates it with the
	// thread's event loop. This ensures that Qt will not try to deliver events
	// to our socket from the main thread while we are accessing it from
	// DtMailServer::run().
	QTcpSocket tcpSocket;
	if(!tcpSocket.setSocketDescriptor(m_socketDescriptor))
	{
		emit error(tcpSocket.error());
		return;
	}
	static const quint32 c_MaxMailPacketSize = 4 * 1024 * 1024;
	tcpSocket.setReadBufferSize(c_MaxMailPacketSize + 4);
	//connect(&tcpSocket, SIGNAL(readyRead()), SLOT(RxData()));
	//connect(&tcpSocket, SIGNAL(error(QAbstractSocket::SocketError)),
			//SLOT(NetworkError(QAbstractSocket::SocketError)));

	//qDebug("DtMailServer::run - Connection established.");
	m_PeerAddr = tcpSocket.peerAddress().toString();
	QString peerAddr = m_PeerAddr;
	if(peerAddr.left(8) == "192.168." || peerAddr == "127.0.0.1" || peerAddr.left(15) == "::ffff:192.168.")
		m_LocalClient = true;	// This is cheesy but it works for my internal purposes.
	QString logmsg;
	logmsg = QObject::tr("%1 Incoming connection from %2.")
			.arg((unsigned long)currentThreadId()).arg(peerAddr);
	g_Au.Log(logmsg);

	AuElapsedTimer tmActivity;
	tmActivity.start();
	static const qint64 c_MailIdleTimeoutMs = 15000;

	tcpSocket.waitForReadyRead(10000);
	while(!isInterruptionRequested() &&
			(tcpSocket.state() == QAbstractSocket::ConnectedState ||
			tcpSocket.bytesAvailable()))
	{
		// Pull in any data that is waiting for us.
		// Note: If we wait for the signal, it appears to come from the gui
		// thread, which causes us grief. It's better for us to get the data
		// when it's there.
		const quint32 prevRx = m_BytesRx;
		const quint32 prevTx = m_BytesTx;
		RxData(tcpSocket);
		TxData(tcpSocket);
		if(m_BytesRx != prevRx || m_BytesTx != prevTx)
			tmActivity.restart();
		else if(tmActivity.elapsed() > c_MailIdleTimeoutMs)
		{
			g_Au.Log(QObject::tr("%1 Closing idle mail connection from %2.")
					.arg((unsigned long)currentThreadId()).arg(peerAddr));
			tcpSocket.disconnectFromHost();
			break;
		}
		if(tcpSocket.state() == QAbstractSocket::ConnectedState)
			tcpSocket.waitForDisconnected(10);
	}

	logmsg = QObject::tr("%1 Connection with %2 terminated.")
			.arg((unsigned long)currentThreadId()).arg(peerAddr);
	g_Au.Log(logmsg);
}

void DtMailServer::RxData(QTcpSocket& tcpSocket)
{
	while(tcpSocket.bytesAvailable())
	{
		if(!m_PacketSize || m_PacketSizeBytesLeft)
		{
			int packetSizeBytesRead = AuUtil::ReadPacketSize(tcpSocket, m_PacketSize, m_PacketSizeBytesLeft);
			if(m_PacketSizeBytesLeft)
			{
				if(tcpSocket.bytesAvailable() >= m_PacketSizeBytesLeft)
					continue;				// Remaining size bytes are already buffered.
				break;						// Wait for remaining packet size bytes.
			}
			m_BytesRx += packetSizeBytesRead;
			if(m_PacketSize == 0)
				continue;
			static const quint32 c_MaxMailPacketSize = 4 * 1024 * 1024;
			if(m_PacketSize > c_MaxMailPacketSize)
			{
				g_Au.Log(QObject::tr("%1 ERROR! Rejected oversized mail packet size %2 from %3. Hacker?")
						.arg((unsigned long)currentThreadId()).arg(m_PacketSize).arg(m_PeerAddr));
				m_BadPackets++;
				m_PacketSize = 0;
				tcpSocket.abort();
				return;
			}
		}

		// Wait until all of the bytes arrive.
		if(tcpSocket.bytesAvailable() < m_PacketSize)
			break;

		// Accumulate data until the entire packet arrives.
		QByteArray block = tcpSocket.read(m_PacketSize);
		m_BytesRx += m_PacketSize;
		m_PacketSize = 0;
		ReadPacket(block, tcpSocket);
	}
	//qDebug("DtMailServer::RxData - done");
}

void DtMailServer::ReadPacket(const QByteArray& ba, QTcpSocket& tcpSocket, bool internalAuth)
{
	//qDebug("DtMailServer::ReadPacket - %d bytes rx'd", ba.count());
	if(ba.isEmpty())
	{
		m_BadPackets++;
		return;
	}
	QDataStream block(ba);
	block.setVersion(QDataStream::Qt_4_1);

	// The first byte is always the packet type.
	QString logmsg;
	unsigned char type = 0;
	block >> type;
	if(block.status() != QDataStream::Ok)
	{
		m_BadPackets++;
		return;
	}
	switch(type)
	{
	case P_InternalPacket:
		{
			if(internalAuth)
			{
				m_BadPackets++;
				break;
			}
			QByteArray innerBa;
			if(AuUtil::UnwrapInternalPacket(block, QByteArrayLiteral("mail"), innerBa))
			{
				ReadPacket(innerBa, tcpSocket, true);
			}
			else
			{
				logmsg = QObject::tr("%1 ERROR! Rejected invalid or unauthenticated P_InternalPacket size %2. Hacker?")
					.arg((unsigned long)currentThreadId()).arg(ba.count());
				g_Au.Log(logmsg);
				m_BadPackets++;
				tcpSocket.disconnectFromHost();
			}
		}
		break;
	case P_StatusQuery:
		// Sent by AuServerStatus to get master's current status. An immediate reply is expected.
		{
			// Collect status values.
			quint8 status = 0;	// Status type.
			QDateTime tmUp = auMailServerApp->TimeUp();
			quint8 workers = auMailServerApp->WorkerCount();

			// Reply with the status packet.
			QByteArray ba;
			QDataStream out(&ba, QIODevice::WriteOnly);
			out.setVersion(QDataStream::Qt_4_1);
			out << (quint8)P_StatusQuery;
			out << status;
			out << tmUp;
			out << workers;
			m_BytesTx += AuUtil::WritePacketSize(tcpSocket, ba.size());
			m_BytesTx += tcpSocket.write(ba);
			tcpSocket.waitForBytesWritten();
		}
		break;

	case P_Message:	// Client sent us a mail message.
		//qDebug("DtMailServer::ReadPacket - P_Message");
		{
			// Read client version from packet.
			// NOTE: Only client inserts version into P_Message packet.
			QString clientVer;
			block >> clientVer;
			if(clientVer == QString(AuUtil::LoginVersion()))
			{
				// Version matches.
				if(g_Au.IsMailWorker())
				{
					// Read player id and login confirmation number from packet.
					// NOTE: The P_Message packet only contains this information when
					// sent from client to server. The server does not put the id and
					// confirmation number into P_Message packets sent to the client.
					quint32 idPlayer, confirmNum;
					QByteArray sessionToken;
					block >> idPlayer;
					block >> confirmNum;
					block >> sessionToken;
					AuId idUnits[6];
					if(block.status() == QDataStream::Ok &&
							auMailServerApp->IsLoggedIn(idPlayer, confirmNum, sessionToken, idUnits))
					{
						// User id, confirmation number, and session token matched.
						// Read the mail message record from the packet.
						AuMailMsg msg;
						msg.Rx(block);
						if(block.status() == QDataStream::Ok && msg.m_id == 0)
						{
							if(!internalAuth && !ValidatePlayerMail(idUnits, msg))
							{
								logmsg = QObject::tr("%1 ERROR! Rejected spoofed mail message from player %2 (from %3 type %4). Hacker?")
										.arg((unsigned long)currentThreadId()).arg(idPlayer).arg(msg.m_idFrom.GetID()).arg(msg.m_msgType);
								g_Au.Log(logmsg);
								m_BadPackets++;
								tcpSocket.disconnectFromHost();
							}
							else
								emit MailMessageReceived(idPlayer, msg, internalAuth);
						}
						else
						{
							logmsg = QObject::tr("%1 ERROR! Message received with id %2. "
									"New messages submitted by clients should have id "
									"= 0. Hacker?").arg((unsigned long)currentThreadId()).arg(msg.m_id);
							g_Au.Log(logmsg);
						}
					}
					else
					{
						logmsg = QObject::tr("%1 ERROR! Message received with invalid login "
								"player %2. Hacker?").arg((unsigned long)currentThreadId())
								.arg(idPlayer);
						g_Au.Log(logmsg);
						tcpSocket.disconnectFromHost();
					}
				}
				else
				{
					logmsg = QObject::tr("%1 ERROR! Message received by Master server. "
							"Hacker?").arg((unsigned long)currentThreadId());
					g_Au.Log(logmsg);
				}
			}
			else
			{
				// Version doesn't match.
				// The message is ignored.
				// The client should already know the version is bad due to our reply
				// to the P_Request. This is worth logging. It might indicate a hacker.
				logmsg = QObject::tr("%1 ERROR! Message received with invalid version '%2'. "
						"Version should have been rejected during the client's initial "
						"request for mail. Hacker?").arg((unsigned long)currentThreadId()).arg(clientVer);
				g_Au.Log(logmsg);
			}
		}
		//qDebug("DtMailServer::ReadPacket - P_Message - done");
		break;

	case P_BulkMessage:	// Client sent us a mail message.
		//qDebug("DtMailServer::ReadPacket - P_Message");
		{
			// Read client version from packet.
			// NOTE: Only client inserts version into P_Message packet.
			QString clientVer;
			block >> clientVer;
			if(clientVer == QString(AuUtil::LoginVersion()))
			{
				// Version matches.
				if(g_Au.IsMailWorker())
				{
					// Read player id and login confirmation number from packet.
					// NOTE: The P_Message packet only contains this information when
					// sent from client to server. The server does not put the id and
					// confirmation number into P_Message packets sent to the client.
					quint32 idPlayer, confirmNum;
					QByteArray sessionToken;
					block >> idPlayer;
					block >> confirmNum;
					block >> sessionToken;
					AuId idUnits[6];
					if(block.status() == QDataStream::Ok &&
							auMailServerApp->IsLoggedIn(idPlayer, confirmNum, sessionToken, idUnits))
					{
						// User id, confirmation number, and session token matched.
						// Read the mail message record from the packet.
						AuMailMsg msg;
						msg.Rx(block);
						if(block.status() == QDataStream::Ok && msg.m_id == 0)
						{
							AuIdList recipients;
							recipients << block;
							if(block.status() == QDataStream::Ok)
							{
								if(!internalAuth && (!ValidatePlayerMail(idUnits, msg) || recipients.isEmpty() || recipients.size() > 100))
								{
									logmsg = QObject::tr("%1 ERROR! Rejected spoofed/oversized bulk mail from player %2 (from %3 type %4 rcpts %5). Hacker?")
											.arg((unsigned long)currentThreadId()).arg(idPlayer).arg(msg.m_idFrom.GetID()).arg(msg.m_msgType).arg(recipients.size());
									g_Au.Log(logmsg);
									m_BadPackets++;
									tcpSocket.disconnectFromHost();
								}
								else
									emit MailMessageReceivedBulk(idPlayer, msg, recipients, internalAuth);
							}
						}
						else
						{
							logmsg = QObject::tr("%1 ERROR! Message received with id %2. "
									"New messages submitted by clients should have id "
									"= 0. Hacker?").arg((unsigned long)currentThreadId()).arg(msg.m_id);
							g_Au.Log(logmsg);
						}
					}
					else
					{
						logmsg = QObject::tr("%1 ERROR! Message received with invalid login "
								"player %2. Hacker?").arg((unsigned long)currentThreadId())
								.arg(idPlayer);
						g_Au.Log(logmsg);
						tcpSocket.disconnectFromHost();
					}
				}
				else
				{
					logmsg = QObject::tr("%1 ERROR! Message received by Master server. "
							"Hacker?").arg((unsigned long)currentThreadId());
					g_Au.Log(logmsg);
				}
			}
			else
			{
				// Version doesn't match.
				// The message is ignored.
				// The client should already know the version is bad due to our reply
				// to the P_Request. This is worth logging. It might indicate a hacker.
				logmsg = QObject::tr("%1 ERROR! Message received with invalid version '%2'. "
						"Version should have been rejected during the client's initial "
						"request for mail. Hacker?").arg((unsigned long)currentThreadId()).arg(clientVer);
				g_Au.Log(logmsg);
			}
		}
		//qDebug("DtMailServer::ReadPacket - P_Message - done");
		break;

	case P_Request:	// Client wants their mail.
		//qDebug("DtMailServer::ReadPacket - P_Request");
		{
			// Read client version from packet.
			QString clientVer;
			block >> clientVer;
			if(clientVer == QString(AuUtil::LoginVersion()))
			{
				// Version matches.
				if(g_Au.IsMailWorker())
				{
					// Read player id, login confirmation number, and session token from packet.
					quint32 reqPlayerId = 0;
					quint32 confirmNum = 0;
					QByteArray sessionToken;
					AuId idPerson;

					block >> reqPlayerId;
					block >> confirmNum;
					block >> sessionToken;
					block >> idPerson;							// person whose mail is requested. 0 when only making contact.

					AuId idUnit[6];
					if(block.status() == QDataStream::Ok &&
							auMailServerApp->IsLoggedIn(reqPlayerId, confirmNum, sessionToken, idUnit))
					{
						if(!idPerson.IsNull())
						{
							// They want to get mail for a specific person id.
							bool idok = false;
							for(int iu=0; iu<6; iu++)
								if(idUnit[iu] == idPerson)
								{
									idok = true;
									break;
								}

							// Send all messages addressed to idPerson to the client.
							if(idok)
							{
								// User id, confirmation number, and session token matched.
								// Determine what they need.
								quint32 maxMsgId = 0;
								block >> maxMsgId;	// max message id already cached by client

								AuIdList SquelchIds;
								SquelchIds << block;

								// Get their auto delete settings.
								quint8 cityRptAutoDel = 0;
								quint32 cityRptOldAge = 0;
								block >> cityRptAutoDel;
								if(cityRptAutoDel)
									block >> cityRptOldAge;

								quint8 fleetRptAutoDel = 0;
								quint32 fleetRptOldAge = 0;
								block >> fleetRptAutoDel;
								if(fleetRptAutoDel)
									block >> fleetRptOldAge;

								quint8 officerRptAutoDel = 0;
								quint32 officerRptOldAge = 0;
								block >> officerRptAutoDel;
								if(officerRptAutoDel)
									block >> officerRptOldAge;

								if(block.status() == QDataStream::Ok)
								{
									m_idPlayer = reqPlayerId;
									emit RequestMailMessages(m_idPlayer, idPerson, maxMsgId, SquelchIds, cityRptAutoDel, cityRptOldAge,
											fleetRptAutoDel, fleetRptOldAge, officerRptAutoDel, officerRptOldAge);
								}
								else
								{
									m_idPlayer = 0;
									m_BadPackets++;
									tcpSocket.disconnectFromHost();
								}
							}
							else
							{
								m_idPlayer = 0;
								logmsg = QObject::tr("%1 ERROR! Request received with invalid unit id %3 "
										"player %2. Hacker?").arg((unsigned long)currentThreadId())
										.arg(reqPlayerId).arg(idPerson.GetID());
								g_Au.Log(logmsg);

								QByteArray ba;
								QDataStream out(&ba, QIODevice::WriteOnly);
								out.setVersion(QDataStream::Qt_4_1);
								out << (quint8)P_LoginError;
								m_BytesTx += AuUtil::WritePacketSize(tcpSocket, ba.size());
								m_BytesTx += tcpSocket.write(ba);
								tcpSocket.waitForBytesWritten(10000);
								tcpSocket.disconnectFromHost();
							}
						}
						else
						{
							// Authenticated contact check: send "done" packet to terminate the transaction.
							QByteArray ba;
							QDataStream out(&ba, QIODevice::WriteOnly);
							out.setVersion(QDataStream::Qt_4_1);
							out << (quint8)P_DoneOk;
							m_BytesTx += AuUtil::WritePacketSize(tcpSocket, ba.size());
							m_BytesTx += tcpSocket.write(ba);
							tcpSocket.waitForBytesWritten(10000);
						}
					}
					else
					{
						m_idPlayer = 0;
						logmsg = QObject::tr("%1 ERROR! Request received with invalid login "
								"player %2. Hacker?").arg((unsigned long)currentThreadId())
								.arg(reqPlayerId);
						g_Au.Log(logmsg);

						// Send the client an error packet to terminate the transaction.
						QByteArray ba;
						QDataStream out(&ba, QIODevice::WriteOnly);
						out.setVersion(QDataStream::Qt_4_1);
						out << (quint8)P_LoginError;
						m_BytesTx += AuUtil::WritePacketSize(tcpSocket, ba.size());
						m_BytesTx += tcpSocket.write(ba);
						tcpSocket.waitForBytesWritten(10000);
						tcpSocket.disconnectFromHost();
					}
				}
				else
				{
					// Running as mail master; defer them to another server.
					Defer(tcpSocket);
				}
			}
			else
			{
				// Version doesn't match.
				// Send the client an error packet to terminate the transaction.
				// This is not a problem so it is not logged. The client will need to
				// get an update to their software.
				QByteArray ba;
				QDataStream out(&ba, QIODevice::WriteOnly);
				out.setVersion(QDataStream::Qt_4_1);
				out << (quint8)P_VersionError;
				m_BytesTx += AuUtil::WritePacketSize(tcpSocket, ba.size());
				m_BytesTx += tcpSocket.write(ba);

				logmsg = QObject::tr("%1 Request received with invalid version '%2'. "
						"VersionError sent to client.").arg((unsigned long)currentThreadId())
						.arg(clientVer);
				g_Au.Log(logmsg);
				tcpSocket.waitForBytesWritten(10000);
			}
		}
		break;

	case P_Delete:	// Client order to delete messages(s).
		//qDebug("DtMailServer::ReadPacket - P_Delete");
		{
			// Read client version from packet.
			QString clientVer;
			block >> clientVer;
			if(clientVer == QString(AuUtil::LoginVersion()))
			{
				// Version matches.
				if(g_Au.IsMailWorker())
				{
					// Read player id and login confirmation number from packet.
					quint32 idPlayer, confirmNum;
					QByteArray sessionToken;
					block >> idPlayer;
					block >> confirmNum;
					block >> sessionToken;
					AuId idUnit[6];
					if(block.status() == QDataStream::Ok &&
							auMailServerApp->IsLoggedIn(idPlayer, confirmNum, sessionToken, idUnit))
					{
						AuId idPerson;
						idPerson << block;	// person whose mail is requested
						bool idok = false;
						for(int iu=0; iu<6; iu++)
							if(idUnit[iu] == idPerson)
							{
								idok = true;
								break;
							}

						if(idok)
						{
							// User id, confirmation number, and session token matched.
							quint32 numids = 0;
							block >> numids;
							static const quint32 c_MaxDeleteIds = 100000;
							if(numids > c_MaxDeleteIds)
								numids = c_MaxDeleteIds;
							AuMailMsgIdList delids;
							for(unsigned int d=0; d<numids && block.status() == QDataStream::Ok && !block.atEnd(); d++)
							{
								quint32 delid;
								block >> delid;
								if(block.status() == QDataStream::Ok)
									delids.append(delid);
							}

							if(!delids.empty())
								emit DeleteMailMessages(idPlayer, idPerson, delids);
						}
						else
						{
							logmsg = QObject::tr("%1 ERROR! Delete received with invalid unit id %3 "
									"player %2. Hacker?").arg((unsigned long)currentThreadId())
									.arg(idPlayer).arg(idPerson.GetID());
							g_Au.Log(logmsg);
							tcpSocket.disconnectFromHost();
						}
					}
					else
					{
						logmsg = QObject::tr("%1 ERROR! Delete received with invalid login "
								"player %2. Hacker?").arg((unsigned long)currentThreadId())
								.arg(idPlayer);
						g_Au.Log(logmsg);
						tcpSocket.disconnectFromHost();
					}
				}
				else
				{
					logmsg = QObject::tr("%1 ERROR! Delete received by Master server. "
							"Hacker?").arg((unsigned long)currentThreadId());
					g_Au.Log(logmsg);
				}
			}
			else
			{
				// Version doesn't match.
				// The delete request is ignored.
				// The client should already know the version is bad due to our reply
				// to the P_Request. This is worth logging. It might indicate a hacker.
				logmsg = QObject::tr("%1 ERROR! Delete received with invalid version '%2'. "
						"Version should have been rejected during the client's initial "
						"request for mail. Hacker?").arg((unsigned long)currentThreadId()).arg(clientVer);
				g_Au.Log(logmsg);
			}
		}
		break;

	case P_DoneOk:
		logmsg = QObject::tr("%1 ERROR! Received mail packet type P_DoneOk size %2. Client "
				"should never send this to the server. Hacker?").arg((unsigned long)currentThreadId()).arg(ba.count());
		g_Au.Log(logmsg);
		m_BadPackets++;
		break;

	case P_LoginError:
		logmsg = QObject::tr("%1 ERROR! Received mail packet type P_LoginError "
				"size %2. Client should never send this to the server. Hacker?")
				.arg((unsigned long)currentThreadId()).arg(ba.count());
		g_Au.Log(logmsg);
		m_BadPackets++;
		break;

	case P_CheckIn:			// Send by MailServer to MailMaster. No reply needed.
		if(!internalAuth)
		{
			logmsg = QObject::tr("%1 ERROR! Rejected unauthenticated mail P_CheckIn size %2. Hacker?")
				.arg((unsigned long)currentThreadId()).arg(ba.count());
			g_Au.Log(logmsg);
			m_BadPackets++;
			break;
		}
		if(!g_Au.IsMailWorker())
		{
			// MailMaster app keeps track of live MailServers.
			QString serverName = m_PeerAddr.isEmpty() ? tcpSocket.peerAddress().toString() : m_PeerAddr;
			if(!serverName.isEmpty())
			{
				DhMailServer srv;
				srv.m_PeerAddr = serverName;
				block >> srv.m_NetName;
				block >> srv.m_NetPort;
				if(block.status() != QDataStream::Ok || srv.m_NetName.isEmpty() || srv.m_NetPort == 0)
				{
					m_BadPackets++;
					break;
				}
				srv.m_CheckIn = g_Au.CurrentUTC();

				QString serverKey = QString("%1:%2").arg(srv.m_PeerAddr).arg(srv.m_NetPort);
				QMap<QString,DhMailServer>& serverMap = auMailServerApp->LockServerMap();
				if(serverMap.contains(serverKey) || serverMap.size() < 256)
					serverMap.insert(serverKey, srv);
				auMailServerApp->UnlockServerMap();

				logmsg = QObject::tr("%1 CheckIn %2 name %3:%4")
						.arg((unsigned long)currentThreadId()).arg(serverName)
						.arg(srv.m_NetName).arg(srv.m_NetPort);
				g_Au.Log(logmsg);
			}
			else
			{
				logmsg = QObject::tr("%1 ERROR! Received mail packet type "
						"P_CheckIn size %2 but peerAddress is empty. Hacker?")
						.arg((unsigned long)currentThreadId()).arg(ba.count());
				g_Au.Log(logmsg);
				m_BadPackets++;
			}
		}
		else
		{
			// MailServer should not get this message.
			logmsg = QObject::tr("%1 ERROR! Received mail packet type P_CheckIn "
					"size %2. MailServer should never receive this. Hacker?")
					.arg((unsigned long)currentThreadId()).arg(ba.count());
			g_Au.Log(logmsg);
			m_BadPackets++;
		}
		break;

	case P_VersionError:
		logmsg = QObject::tr("%1 ERROR! Received mail packet type P_VersionError "
				"size %2. Client should never send this to the server. Hacker?")
				.arg((unsigned long)currentThreadId()).arg(ba.count());
		g_Au.Log(logmsg);
		m_BadPackets++;
		break;

	default:
		logmsg = QObject::tr("%1 ERROR! Unknown mail packet type %2 size %3. Hacker?")
				.arg((unsigned long)currentThreadId()).arg(type).arg(ba.count());
		g_Au.Log(logmsg);
		m_BadPackets++;
		break;
	}
}

// Defer the caller to a server on our server list.
void DtMailServer::Defer(QTcpSocket& tcpSocket)
{
	// Key value is calculated to defer to a mail server based on the peer
	// address.
	QString peerAddr = tcpSocket.peerAddress().toString();
	unsigned int key = 0;
	unsigned int plen = peerAddr.count();
	if(plen == 1)
		key = peerAddr[0].unicode();
	else if(plen > 1)
		key = (peerAddr[plen-2].unicode()<<16)|peerAddr[plen-1].unicode();

	// Select an address from the array.
	QMap<QString,DhMailServer>& serverMap = auMailServerApp->LockServerMap();
	if(serverMap.count())
	{
		// Select an address from the map.
		QMap<QString,DhMailServer>::const_iterator it = serverMap.cbegin();
		unsigned int server = key % serverMap.size();
		it += server;
		QString toServer;
		if(m_LocalClient && !qEnvironmentVariableIsSet("AU_PUBLIC_ENDPOINTS"))
			toServer = (*it).m_PeerAddr;	// use peer address on LAN
		else
			toServer = (*it).m_NetName;		// use configured public endpoint
		quint16 toPort = (*it).m_NetPort;
		auMailServerApp->UnlockServerMap();

		// Send the defer notification to the client.
		QByteArray ba;
		QDataStream out(&ba, QIODevice::WriteOnly);
		out.setVersion(QDataStream::Qt_4_1);
		out << (quint8)P_Deferred;
		out << toServer;
		out << toPort;
		m_BytesTx += AuUtil::WritePacketSize(tcpSocket, ba.size());
		m_BytesTx += tcpSocket.write(ba);
		tcpSocket.waitForBytesWritten(10000);

		QString logmsg;
		logmsg = QObject::tr("%1 Deferred to %2:%3")
				.arg((unsigned long)currentThreadId()).arg(toServer).arg(toPort);
		g_Au.Log(logmsg);
	}
	else
	{
		auMailServerApp->UnlockServerMap();

		// Notify the client of the defer failure.
		QByteArray ba;
		QDataStream out(&ba, QIODevice::WriteOnly);
		out.setVersion(QDataStream::Qt_4_1);
		out << (quint8)P_DeferFailed;
		m_BytesTx += AuUtil::WritePacketSize(tcpSocket, ba.size());
		m_BytesTx += tcpSocket.write(ba);
		tcpSocket.waitForBytesWritten(10000);

		QString logmsg;
		logmsg = QObject::tr("%1 ERROR - Defer failed: No servers.")
				.arg((unsigned long)currentThreadId());
		g_Au.Log(logmsg);
	}
}

// Used to notify master that this worker is alive and ready for work.
// static
void DtMailServer::CheckIn()
{
	// Connect to the master server.
	QTcpSocket tcpSocket;
	tcpSocket.connectToHost(g_Au.MailMasterName(), AuUtil::MailMasterPort());
	tcpSocket.waitForConnected(10000);
	if(tcpSocket.state() == QAbstractSocket::ConnectedState)
	{
		// The connection attempt succeeded.
		const QString masterIp = tcpSocket.peerAddress().toString();
		const quint16 masterPort = tcpSocket.peerPort();
		QString netName = g_Au.InternetName();
		quint16 netPort = auMailServerApp->AdvertisedPort();

		// Transmit the authenticated check-in envelope to the master server.
		QByteArray innerBa;
		{
			QDataStream out(&innerBa, QIODevice::WriteOnly);
			out.setVersion(QDataStream::Qt_4_1);
			out << (quint8)P_CheckIn;
			out << netName;
			out << netPort;
		}
		QByteArray ba = AuUtil::WrapInternalPacket((quint8)P_InternalPacket, QByteArrayLiteral("mail"), innerBa);
		if(ba.isEmpty())
		{
			g_Au.Log(QObject::tr("ERROR! AU_INTERNAL_SECRET is not set; cannot check in with mail master."));
			tcpSocket.disconnectFromHost();
			return;
		}
		AuUtil::WritePacketSize(tcpSocket, ba.size());
		tcpSocket.write(ba);
		tcpSocket.waitForBytesWritten(10000);

		// Close the tcp connection.
		if(tcpSocket.state() == QAbstractSocket::ConnectedState)
		{
			tcpSocket.disconnectFromHost();
			if(tcpSocket.state() == QAbstractSocket::ConnectedState)
				tcpSocket.waitForDisconnected(10000);
		}

		QString logmsg;
		logmsg = QObject::tr("Checked in with master server %1:%2.")
				.arg(masterIp.contains(':') ? QString("[%1]").arg(masterIp) : masterIp)
				.arg(masterPort);
		g_Au.Log(logmsg);
	}
	else
	{
		QString logmsg;
		logmsg = QObject::tr("ERROR! Could not check in with master server %1.")
				.arg(g_Au.MailMasterName());
		g_Au.Log(logmsg);

		// Quit now so shutting down the master shuts down the workers too.
		auMailServerApp->quit();
	}
}

void DtMailServer::DeliverMailMessages(const AuMailMsgArray& msgs)
{
	QMutexLocker lock(&m_MailMsgsLock);
	m_MailMsgsToGo.append(msgs);
	m_MailMsgsReady = true;
}

void DtMailServer::TxData(QTcpSocket& tcpSocket)
{
	if(tcpSocket.state() != QAbstractSocket::ConnectedState)
		return;
	m_MailMsgsLock.lock();
	if(!m_MailMsgsReady)
	{
		m_MailMsgsLock.unlock();
		return;
	}

	// Send the messages to the client, if any.
	int presend = m_BytesTx;
	int msgCount = m_MailMsgsToGo.size();
	m_BytesTx += m_MailMsgsToGo.Tx(tcpSocket);
	m_MailMsgsToGo.clear();
	m_MailMsgsReady = false;
	m_MailMsgsLock.unlock();

	// Client needs a "done" packet to terminate the transaction.
	QByteArray ba;
	QDataStream out(&ba, QIODevice::WriteOnly);
	out.setVersion(QDataStream::Qt_4_1);
	out << (quint8)P_DoneOk;
	m_BytesTx += AuUtil::WritePacketSize(tcpSocket, ba.size());
	m_BytesTx += tcpSocket.write(ba);
	tcpSocket.waitForBytesWritten(10000);

	QString logmsg = QObject::tr("%1 Request: Player %2 received %3 messages, %4 bytes.")
		.arg((unsigned long)currentThreadId())
		.arg(m_idPlayer)
		.arg(msgCount)
		.arg(m_BytesTx - presend);
	g_Au.Log(logmsg);
}
