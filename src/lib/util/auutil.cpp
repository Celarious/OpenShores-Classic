//-+---+---+---+---+---+---+---+---+---|---+---+---+---+---+---+-==+---+---+---|---+---+---+---+---+---+---+---+---+---+---+---+---|
// $Id: auutil.cpp,v 1.7 2022/02/19 18:42:39 daveh Exp $
// Copyright (c) 2022 Hazeron Freehold LLC
// All rights reserved.
//-+---+---+---+---+---+---+---+---+---|---+---+---+---+---+---+-==+---+---+---|---+---+---+---+---+---+---+---+---+---+---+---+---|

#include "auutil.h"
//
#include "auversion.h"
#include <QByteArray>
#include <QCryptographicHash>
#include <QDataStream>
#include <QDateTime>
#include <QDebug>
#include <QHash>
#include <QMessageAuthenticationCode>
#include <QMutex>
#include <QMutexLocker>
#include <QRandomGenerator>
#include <QHostAddress>
#include <QTcpSocket>
#include <algorithm>
#include <zlib.h>
#if defined(Q_OS_UNIX)
#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <unistd.h>
#endif

AuUtil::AuUtil()
{
	//qDebug() << "AuUtil::AuUtil Init";
	Q_INIT_RESOURCE(AuUtil);
	//qDebug() << "AuUtil::AuUtil Ready";
}

//static
const char* AuUtil::LoginVersion()
{
	return g_LoginVersion;
}

//static
const char* AuUtil::SceneVersion()
{
	return g_SceneVersion;
}

//static
const char* AuUtil::Version()
{
	return g_Version;
}

//static
QString AuUtil::VersionFull()
{
	return QString("Version %1%2%3, %4").arg(Version()).arg(LoginVersion()).arg(SceneVersion()).arg(__DATE__);
}

//static
const char* AuUtil::CopyrightYear()
{
	return g_CopyrightYear;
}

//static
bool AuUtil::ConstantTimeEquals(const QByteArray& a, const QByteArray& b)
{
	if(a.size() != b.size())
		return false;
	unsigned char diff = 0;
	for(int i = 0; i < a.size(); ++i)
		diff |= static_cast<unsigned char>(a[i] ^ b[i]);
	return diff == 0;
}

//static
QByteArray AuUtil::RandomBytes(int count)
{
	if(count <= 0)
		return QByteArray();
	QByteArray bytes(count, 0);
	for(int i = 0; i < count; ++i)
		bytes[i] = static_cast<char>(QRandomGenerator::system()->bounded(256));
	return bytes;
}

//static
QByteArray AuUtil::GenerateSessionToken()
{
	return RandomBytes(32);
}

//static
QByteArray AuUtil::HashSessionToken(const QByteArray& token)
{
	if(!IsValidSessionToken(token))
		return QByteArray();
	return QCryptographicHash::hash(token, QCryptographicHash::Sha256);
}

//static
bool AuUtil::IsValidSessionToken(const QByteArray& token)
{
	return token.size() == 32;
}

//static
QByteArray AuUtil::ComputeUdpPacketMac(const QByteArray& sessionToken, quint32 playerId, const QByteArray& packet)
{
	if(!IsValidSessionToken(sessionToken) || packet.isEmpty())
		return QByteArray();
	QByteArray msg;
	QDataStream macStream(&msg, QIODevice::WriteOnly);
	macStream.setVersion(QDataStream::Qt_4_1);
	macStream.writeRawData("OpenShores-UDP-v1:", 18);
	macStream << playerId;
	macStream << packet;
	return HmacSha256(sessionToken, msg);
}

//static
QByteArray AuUtil::HmacSha256(const QByteArray& key, const QByteArray& message)
{
	if(key.isEmpty())
		return QByteArray();
	return QMessageAuthenticationCode::hash(message, key, QCryptographicHash::Sha256);
}

//static
QByteArray AuUtil::ManagerChannelSecret()
{
	return qgetenv("AU_MGR_SECRET").trimmed();
}

//static
QByteArray AuUtil::ComputeManagerAuthProof(const QByteArray& secret, const QByteArray& nonce)
{
	if(secret.isEmpty() || nonce.isEmpty())
		return QByteArray();
	QByteArray msg;
	msg.reserve(22 + nonce.size());
	msg.append("OpenShores-MgrAuth-v1:");
	msg.append(nonce);
	return HmacSha256(secret, msg);
}

static QByteArray ComputeInternalEnvelopeMac(const QByteArray& key, const QByteArray& domain,
		qint64 timestampSec, const QByteArray& nonce, const QByteArray& innerPacket)
{
	QByteArray msg;
	QDataStream macStream(&msg, QIODevice::WriteOnly);
	macStream.setVersion(QDataStream::Qt_4_1);
	macStream.writeRawData("OpenShores-Internal-v1:", 23);
	macStream << domain;
	macStream << timestampSec;
	macStream << nonce;
	macStream << innerPacket;
	return AuUtil::HmacSha256(key, msg);
}

//static
QByteArray AuUtil::InternalClusterSecret()
{
	return qgetenv("AU_INTERNAL_SECRET").trimmed();
}

//static
QString AuUtil::DatabasePassword()
{
	return qEnvironmentVariable("AU_DB_PASSWORD");
}

//static
QByteArray AuUtil::WrapInternalPacket(quint8 envelopePacketType, const QByteArray& domain,
		const QByteArray& innerPacket, const QByteArray& secret)
{
	const QByteArray key = secret.isEmpty() ? InternalClusterSecret() : secret;
	if(key.isEmpty() || domain.isEmpty() || innerPacket.isEmpty())
		return QByteArray();

	const qint64 timestampSec = QDateTime::currentSecsSinceEpoch();
	const QByteArray nonce = RandomBytes(16);
	const QByteArray mac = ComputeInternalEnvelopeMac(key, domain, timestampSec, nonce, innerPacket);
	if(nonce.size() != 16 || mac.size() != 32)
		return QByteArray();

	QByteArray wrapped;
	QDataStream out(&wrapped, QIODevice::WriteOnly);
	out.setVersion(QDataStream::Qt_4_1);
	out << envelopePacketType;
	out << timestampSec;
	out << nonce;
	out << innerPacket;
	out << mac;
	return wrapped;
}

//static
bool AuUtil::UnwrapInternalPacket(QDataStream& in, const QByteArray& domain,
		QByteArray& innerPacketOut, const QByteArray& secret)
{
	innerPacketOut.clear();
	const QByteArray key = secret.isEmpty() ? InternalClusterSecret() : secret;
	if(key.isEmpty() || domain.isEmpty())
		return false;

	qint64 timestampSec = 0;
	QByteArray nonce;
	QByteArray innerPacket;
	QByteArray mac;
	in >> timestampSec;
	in >> nonce;
	in >> innerPacket;
	in >> mac;

	if(in.status() != QDataStream::Ok ||
		nonce.size() != 16 ||
		mac.size() != 32 ||
		innerPacket.isEmpty() ||
		innerPacket.size() > 1024 * 1024)
	{
		return false;
	}

	const qint64 nowSec = QDateTime::currentSecsSinceEpoch();
	if(qAbs(nowSec - timestampSec) > 60)
		return false;

	const QByteArray expectedMac = ComputeInternalEnvelopeMac(key, domain, timestampSec, nonce, innerPacket);
	if(expectedMac.size() != 32 || !ConstantTimeEquals(mac, expectedMac))
		return false;

	// Bounded replay-protection cache for recently accepted nonces within the timestamp window.
	static QMutex s_ReplayMutex;
	static QHash<QByteArray, qint64> s_ReplayCache;
	QByteArray cacheKey;
	cacheKey.reserve(domain.size() + 1 + nonce.size());
	cacheKey.append(domain);
	cacheKey.append(':');
	cacheKey.append(nonce);

	{
		QMutexLocker locker(&s_ReplayMutex);
		if(s_ReplayCache.size() >= 512)
		{
			const qint64 cutoff = nowSec - 65;
			for(QHash<QByteArray, qint64>::iterator it = s_ReplayCache.begin(); it != s_ReplayCache.end(); )
			{
				if(it.value() < cutoff)
					it = s_ReplayCache.erase(it);
				else
					++it;
			}
		}
		if(s_ReplayCache.contains(cacheKey))
			return false;
		if(s_ReplayCache.size() >= 16384)
			return false;
		s_ReplayCache.insert(cacheKey, nowSec);
	}

	innerPacketOut = innerPacket;
	return true;
}

//static
bool AuUtil::IsValidEmailAddress(const QString& email)
{
	const int len = email.size();
	if(len < 6 || len > 254)
		return false;

	const int atPos = email.indexOf('@');
	if(atPos <= 0 || atPos > 64 || atPos != email.lastIndexOf('@') || atPos >= len - 1)
		return false;

	// Local part: strict ASCII allowlist [A-Za-z0-9._+-], no leading '-', no leading/trailing/consecutive '.'.
	if(email[0] == QLatin1Char('.') || email[0] == QLatin1Char('-') || email[atPos - 1] == QLatin1Char('.'))
		return false;
	for(int i = 0; i < atPos; ++i)
	{
		const ushort ch = email[i].unicode();
		const bool isAlphaNum = (ch >= 'A' && ch <= 'Z') || (ch >= 'a' && ch <= 'z') || (ch >= '0' && ch <= '9');
		const bool isAllowedPunct = (ch == '.' || ch == '_' || ch == '+' || ch == '-');
		if(!isAlphaNum && !isAllowedPunct)
			return false;
		if(ch == '.' && i > 0 && email[i - 1] == QLatin1Char('.'))
			return false;
	}

	// Domain part: dot-separated labels [A-Za-z0-9-], each 1..63 chars, not starting/ending with '-'.
	const int domainStart = atPos + 1;
	const int domainLen = len - domainStart;
	if(domainLen < 3 || domainLen > 253)
		return false;
	if(email[domainStart] == QLatin1Char('.') || email[len - 1] == QLatin1Char('.'))
		return false;

	int labelLen = 0;
	int labelCount = 0;
	int lastLabelStart = domainStart;
	bool lastLabelHasAlpha = false;
	for(int i = domainStart; i < len; ++i)
	{
		const ushort ch = email[i].unicode();
		if(ch == '.')
		{
			if(labelLen == 0 || labelLen > 63 || email[i - 1] == QLatin1Char('-'))
				return false;
			++labelCount;
			labelLen = 0;
			lastLabelStart = i + 1;
			lastLabelHasAlpha = false;
			continue;
		}
		const bool isAlpha = (ch >= 'A' && ch <= 'Z') || (ch >= 'a' && ch <= 'z');
		const bool isDigit = (ch >= '0' && ch <= '9');
		if(!isAlpha && !isDigit && ch != '-')
			return false;
		if(labelLen == 0 && ch == '-')
			return false;
		if(isAlpha)
			lastLabelHasAlpha = true;
		++labelLen;
		if(labelLen > 63)
			return false;
	}

	// Validate final TLD label.
	if(labelLen < 2 || labelLen > 63 || email[len - 1] == QLatin1Char('-'))
		return false;
	++labelCount;
	if(labelCount < 2 || !lastLabelHasAlpha || lastLabelStart >= len)
		return false;

	return true;
}

//static
QByteArray AuUtil::UncompressBounded(const QByteArray& bcomp, int maxOutputBytes)
{
	if(maxOutputBytes <= 0 || bcomp.size() < 5)
		return QByteArray();

	const quint32 declared =
		(quint32(quint8(bcomp[0])) << 24) |
		(quint32(quint8(bcomp[1])) << 16) |
		(quint32(quint8(bcomp[2])) << 8) |
		quint32(quint8(bcomp[3]));
	if(declared == 0 || declared > quint32(maxOutputBytes))
		return QByteArray();

	z_stream stream;
	memset(&stream, 0, sizeof(stream));
	stream.next_in = reinterpret_cast<Bytef*>(const_cast<char*>(bcomp.constData() + 4));
	stream.avail_in = static_cast<uInt>(bcomp.size() - 4);
	if(inflateInit(&stream) != Z_OK)
		return QByteArray();

	QByteArray out;
	const int initialReserve = std::min<int>(int(std::min<quint32>(declared, quint32(maxOutputBytes))), 256 * 1024);
	out.reserve(initialReserve);

	char chunk[16384];
	int ret = Z_OK;
	while(ret == Z_OK)
	{
		const int remaining = maxOutputBytes - out.size();
		if(remaining <= 0)
		{
			// Allow zlib to finish if no more output bytes remain; otherwise reject bomb.
			stream.next_out = reinterpret_cast<Bytef*>(chunk);
			stream.avail_out = 1;
			ret = inflate(&stream, Z_NO_FLUSH);
			if(stream.avail_out == 0)
				ret = Z_DATA_ERROR;
			break;
		}
		const uInt toRead = static_cast<uInt>(std::min<int>(remaining, int(sizeof(chunk))));
		stream.next_out = reinterpret_cast<Bytef*>(chunk);
		stream.avail_out = toRead;
		ret = inflate(&stream, Z_NO_FLUSH);
		const int produced = int(toRead - stream.avail_out);
		if(produced > 0)
			out.append(chunk, produced);
		if(ret == Z_BUF_ERROR)
			break;
	}
	inflateEnd(&stream);
	if(ret != Z_STREAM_END || out.size() > maxOutputBytes)
		return QByteArray();
	return out;
}

//static
quint16 AuUtil::NetCryptKey(quint16 keyBase)
{
	quint16 cryptKey;
	if(keyBase)
	{
		// A non-zero base value was passed. This is used to muddle the version-based key.
		cryptKey = keyBase + (quint16)((*g_LoginVersion << 8) | *g_Version);
		if(!cryptKey)
			cryptKey = keyBase;
	}
	else
	{
		// No base value was passed. Use the pure version-based key.
		cryptKey = (quint16)((*g_LoginVersion << 8) | *g_Version);
		if(!cryptKey)
			cryptKey = (quint16)(('a' << 8) | 'u');
	}
	return cryptKey;
}

//static
int AuUtil::WritePacketSize(QDataStream& ds, quint32 pktSize)
{
	switch(PacketSizeBytes(pktSize))
	{
	case 1:
		ds << (quint8)pktSize;
		return 1;
	case 2:
		{
			quint8 B1 = (quint8)((pktSize >> 8) | 0x40);		// 1 extra size byte.
			quint8 B2 = (quint8)(pktSize & 0xff);
			ds << B1;
			ds << B2;
		}
		return 2;
	case 3:
		{
			quint8 B1 = (quint8)((pktSize >> 16) | 0x80);		// 2 extra size bytes.
			quint8 B2 = (quint8)((pktSize >> 8) & 0xff);
			quint8 B3 = (quint8)(pktSize & 0xff);
			ds << B1;
			ds << B2;
			ds << B3;
		}
		return 3;
	case 4:
	default:
		{
			quint8 B1 = (quint8)((pktSize >> 24) | 0xc0);		// 3 extra size bytes.
			quint8 B2 = (quint8)((pktSize >> 16) & 0xff);
			quint8 B3 = (quint8)((pktSize >> 8) & 0xff);
			quint8 B4 = (quint8)(pktSize & 0xff);
			ds << B1;
			ds << B2;
			ds << B3;
			ds << B4;
		}
		return 4;
	}
}

//static
int AuUtil::WritePacketSize(QByteArray& buffer, quint32 pktSize)
{
	QDataStream ds(&buffer, QIODevice::ReadWrite);
	ds.setVersion(QDataStream::Qt_4_1);
	ds.skipRawData(buffer.size());								// Position to the end of any data already in the buffer.
	return WritePacketSize(ds, pktSize);
}

//static
int AuUtil::WritePacketSize(QTcpSocket& socket, quint32 pktSize)
{
	QByteArray ba;
	WritePacketSize(ba, pktSize);
	return socket.write(ba);
}

//static
int AuUtil::ReadPacketSize(QDataStream& in, quint32& pktSize, int& pktSizeBytesLeft)
{
	if(pktSizeBytesLeft)
	{
		// We are waiting for the remaining bytes of a multibyte block size to arrive. We have already read the first byte.
		// All of the remaining bytes of the packet size value are ready to be read.
		if(pktSizeBytesLeft == 1)
		{
			// Read the second byte.
			quint8 B2;
			in >> B2;
			pktSize = (pktSize << 8) | B2;
			pktSizeBytesLeft = 0;
			return 2;				// We read 2 total bytes.
		}
		else if(pktSizeBytesLeft == 2)
		{
			// Read the second and third bytes.
			quint8 B2, B3;
			in >> B2;
			in >> B3;
			pktSize = (pktSize << 16) | ((quint32)B2 << 8) | B3;
			pktSizeBytesLeft = 0;
			return 3;				// We read 3 total bytes.
		}
		else
		{
			// Read the second, third and fourth bytes.
			quint8 B2, B3, B4;
			in >> B2;
			in >> B3;
			in >> B4;
			pktSize = (pktSize << 24) | ((quint32)B2 << 16) | ((quint32)B3 << 8) | B4;
			pktSizeBytesLeft = 0;
			return 4;				// We read 4 total bytes.
		}
	}
	else
	{
		// Read the first byte of the packet size. There can be 1 to 4 packet size bytes.
		quint8 B1;
		in >> B1;
		pktSize = B1 & 0x3f;			// Mask off top two bits to get the first packet size byte; there could be up to three more.
		pktSizeBytesLeft = B1 >> 6;		// Top two bits tell us how many additional packet size bytes remain to be read.
		return 1;						// We read one byte.
	}
}

//static
int AuUtil::ReadPacketSize(QTcpSocket& socket, quint32& pktSize, int& pktSizeBytesLeft)
{
	//qDebug() << "AuUtil::ReadPacketSize" << pktSize << pktSizeBytesLeft << "avail" << socket.bytesAvailable();
	QDataStream in(&socket);
	in.setVersion(QDataStream::Qt_4_1);
	if(pktSizeBytesLeft)
	{
		// We are waiting for the remaining bytes of a multibyte block size to arrive. We have already read the first byte.
		// Insure the bytes available are enough to read the remaining bytes of the block size.
		if(socket.bytesAvailable() < pktSizeBytesLeft)
			return 1;					// We have still only read one byte so far.
		else
		{
			// All of the remaining bytes of the packet size value are ready to be read.
			if(pktSizeBytesLeft == 1)
			{
				// Read the second byte.
				quint8 B2;
				in >> B2;
				pktSize = (pktSize << 8) | B2;
				pktSizeBytesLeft = 0;
				return 2;				// We read 2 total bytes.
			}
			else if(pktSizeBytesLeft == 2)
			{
				// Read the second and third bytes.
				quint8 B2, B3;
				in >> B2;
				in >> B3;
				pktSize = (pktSize << 16) | ((quint32)B2 << 8) | B3;
				pktSizeBytesLeft = 0;
				return 3;				// We read 3 total bytes.
			}
			else
			{
				// Read the second, third and fourth bytes.
				quint8 B2, B3, B4;
				in >> B2;
				in >> B3;
				in >> B4;
				pktSize = (pktSize << 24) | ((quint32)B2 << 16) | ((quint32)B3 << 8) | B4;
				pktSizeBytesLeft = 0;
				return 4;				// We read 4 total bytes.
			}
		}
	}
	else
	{
		// Read the first byte of the packet size. There can be 1 to 4 packet size bytes.
		quint8 B1;
		in >> B1;
		pktSize = B1 & 0x3f;			// Mask off top two bits to get the first packet size byte; there could be up to three more.
		pktSizeBytesLeft = B1 >> 6;		// Top two bits tell us how many additional packet size bytes remain to be read.
		//qDebug() << "AuUtil::ReadPacketSize B1" << B1 << pktSize << pktSizeBytesLeft << "bytes" << socket.bytesAvailable();
		return 1;						// We read one byte.
	}
}

namespace
{
bool IsPrivateOrLoopbackAddress(const QHostAddress& addr)
{
	if(addr.isNull())
		return false;
	if(addr.isLoopback())
		return true;
	bool ok = false;
	const quint32 v4 = addr.toIPv4Address(&ok);
	if(ok)
	{
		const quint8 b0 = (v4 >> 24) & 0xff;
		const quint8 b1 = (v4 >> 16) & 0xff;
		if(b0 == 127 || b0 == 10)
			return true;
		if(b0 == 172 && b1 >= 16 && b1 <= 31)
			return true;
		if(b0 == 192 && b1 == 168)
			return true;
		return false;
	}
	if(addr.protocol() == QAbstractSocket::IPv6Protocol)
	{
		const Q_IPV6ADDR a6 = addr.toIPv6Address();
		if((a6[0] & 0xfe) == 0xfc)	// fc00::/7 ULA
			return true;
		if(a6[0] == 0xfe && (a6[1] & 0xc0) == 0x80)	// fe80::/10 link-local
			return true;
	}
	return false;
}

bool QueryPeerAddressFromDescriptor(qintptr socketDescriptor, QHostAddress& addrOut)
{
#if defined(Q_OS_UNIX)
	struct sockaddr_storage ss;
	socklen_t len = sizeof(ss);
	if(::getpeername(int(socketDescriptor), reinterpret_cast<struct sockaddr*>(&ss), &len) != 0)
		return false;
	if(ss.ss_family == AF_INET)
	{
		const struct sockaddr_in* sin = reinterpret_cast<const struct sockaddr_in*>(&ss);
		addrOut = QHostAddress(ntohl(sin->sin_addr.s_addr));
		return true;
	}
	if(ss.ss_family == AF_INET6)
	{
		const struct sockaddr_in6* sin6 = reinterpret_cast<const struct sockaddr_in6*>(&ss);
		addrOut.setAddress(sin6->sin6_addr.s6_addr);
		return true;
	}
	return false;
#else
	Q_UNUSED(socketDescriptor);
	Q_UNUSED(addrOut);
	return false;
#endif
}
}

AuConnectionLimiter::AuConnectionLimiter(int maxTotal, int maxPerPublicIp, int maxPerPrivateIp) :
	m_MaxTotal(maxTotal),
	m_MaxPerPublicIp(maxPerPublicIp),
	m_MaxPerPrivateIp(maxPerPrivateIp),
	m_Total(0)
{
}

bool AuConnectionLimiter::TryAcquire(qintptr socketDescriptor, QString& peerKeyOut, QString* reasonOut)
{
	QHostAddress peerAddr;
	const bool haveAddr = QueryPeerAddressFromDescriptor(socketDescriptor, peerAddr);
	bool isPrivate = false;
	if(haveAddr)
	{
		isPrivate = IsPrivateOrLoopbackAddress(peerAddr);
		bool ok = false;
		const quint32 v4 = peerAddr.toIPv4Address(&ok);
		peerKeyOut = ok ? QHostAddress(v4).toString() : peerAddr.toString();
	}
	else
		peerKeyOut = QStringLiteral("unknown");

	const int perIpLimit = isPrivate ? m_MaxPerPrivateIp : m_MaxPerPublicIp;

	QMutexLocker lock(&m_Mutex);
	if(m_Total >= m_MaxTotal)
	{
		if(reasonOut)
			*reasonOut = QString("total limit %1/%2").arg(m_Total).arg(m_MaxTotal);
		return false;
	}
	const int curIp = m_PerIp.value(peerKeyOut, 0);
	if(curIp >= perIpLimit)
	{
		if(reasonOut)
			*reasonOut = QString("per-IP limit %1/%2").arg(curIp).arg(perIpLimit);
		return false;
	}
	m_Total++;
	m_PerIp.insert(peerKeyOut, curIp + 1);
	return true;
}

void AuConnectionLimiter::Release(const QString& peerKey)
{
	QMutexLocker lock(&m_Mutex);
	if(m_Total > 0)
		m_Total--;
	QHash<QString, int>::iterator it = m_PerIp.find(peerKey);
	if(it != m_PerIp.end())
	{
		if(it.value() <= 1)
			m_PerIp.erase(it);
		else
			it.value()--;
	}
}

//static
void AuConnectionLimiter::CloseDescriptor(qintptr socketDescriptor)
{
#if defined(Q_OS_UNIX)
	::close(int(socketDescriptor));
#else
	QTcpSocket s;
	if(s.setSocketDescriptor(socketDescriptor))
		s.abort();
#endif
}
