//-+---+---+---+---+---+---+---+---+---|---+---+---+---+---+---+-==+---+---+---|---+---+---+---+---+---+---+---+---+---+---+---+---|
// Copyright (c) 2026 Hazeron Freehold LLC
// All rights reserved.
//-+---+---+---+---+---+---+---+---+---|---+---+---+---+---+---+-==+---+---+---|---+---+---+---+---+---+---+---+---+---+---+---+---|

#include "auuniverseprf.h"
//
#include <QCryptographicHash>
#include <QMessageAuthenticationCode>
#include <QRandomGenerator>
#include <QtEndian>
#include <cstring>

namespace
{
	void AppendTag(QByteArray& out, const char* tag)
	{
		// Include trailing NUL byte for explicit domain separation.
		const int len = static_cast<int>(std::strlen(tag)) + 1;
		out.append(tag, len);
	}

	void AppendBE32(QByteArray& out, quint32 value)
	{
		uchar buf[4];
		qToBigEndian(value, buf);
		out.append(reinterpret_cast<const char*>(buf), 4);
	}

	void AppendBE64(QByteArray& out, quint64 value)
	{
		uchar buf[8];
		qToBigEndian(value, buf);
		out.append(reinterpret_cast<const char*>(buf), 8);
	}

	quint32 ReadBE32(const QByteArray& bytes, int offset)
	{
		Q_ASSERT(offset >= 0 && offset + 4 <= bytes.size());
		return qFromBigEndian<quint32>(reinterpret_cast<const uchar*>(bytes.constData() + offset));
	}
	quint32 DeriveIndexedNonZero32(const QByteArray& key, const char* tag, quint32 index)
	{
		Q_ASSERT(key.size() == AuUniversePrf::SecretSize);

		for(quint32 attempt = 0; ; ++attempt)
		{
			QByteArray msg;
			msg.reserve(40);
			AppendTag(msg, tag);
			AppendBE32(msg, index);
			AppendBE32(msg, attempt);

			const QByteArray digest = QMessageAuthenticationCode::hash(msg, key, QCryptographicHash::Sha256);
			const quint32 seed = ReadBE32(digest, 0);
			if(seed != 0)
				return seed;
		}
	}

	quint32 DeriveHomeWorldRetryNonZero32(const QByteArray& universeSecret, const char* tag, quint32 galaxy,
			qint64 galaxyX10, qint64 galaxyY10, qint64 galaxyZ10,
			quint32 initialSeed, quint32 retryAttempt)
	{
		Q_ASSERT(universeSecret.size() == AuUniversePrf::SecretSize);

		for(quint32 nonZeroAttempt = 0; ; ++nonZeroAttempt)
		{
			QByteArray msg;
			msg.reserve(80);
			AppendTag(msg, tag);
			AppendBE32(msg, galaxy);
			AppendBE64(msg, static_cast<quint64>(galaxyX10));
			AppendBE64(msg, static_cast<quint64>(galaxyY10));
			AppendBE64(msg, static_cast<quint64>(galaxyZ10));
			AppendBE32(msg, initialSeed);
			AppendBE32(msg, retryAttempt);
			AppendBE32(msg, nonZeroAttempt);

			const QByteArray digest = QMessageAuthenticationCode::hash(msg, universeSecret, QCryptographicHash::Sha256);
			const quint32 seed = ReadBE32(digest, 0);
			if(seed != 0)
				return seed;
		}
	}
}

const int AuUniversePrf::SecretSize;

QByteArray AuUniversePrf::GenerateSecret()
{
	QByteArray secret(SecretSize, 0);
	for(int i = 0; i < SecretSize; ++i)
		secret[i] = static_cast<char>(QRandomGenerator::system()->bounded(256));
	return secret;
}

const QByteArray& AuUniversePrf::SoloSecret()
{
	static const QByteArray s_SoloSecret = QCryptographicHash::hash(
			QByteArrayLiteral("Hazeron/SoloUniverseSecret/v1:42"),
			QCryptographicHash::Sha256);
	return s_SoloSecret;
}

QByteArray AuUniversePrf::DeriveSectorKey(const QByteArray& universeSecret, quint32 galaxy,
		qint64 sectorX10, qint64 sectorY10, qint64 sectorZ10)
{
	Q_ASSERT(universeSecret.size() == SecretSize);

	QByteArray msg;
	msg.reserve(64);
	AppendTag(msg, "Hazeron/SectorKey/v1");
	AppendBE32(msg, galaxy);
	AppendBE64(msg, static_cast<quint64>(sectorX10));
	AppendBE64(msg, static_cast<quint64>(sectorY10));
	AppendBE64(msg, static_cast<quint64>(sectorZ10));

	return QMessageAuthenticationCode::hash(msg, universeSecret, QCryptographicHash::Sha256);
}

quint32 AuUniversePrf::DeriveSystemSeed(const QByteArray& sectorKey, quint32 systemIndex)
{
	return DeriveIndexedNonZero32(sectorKey, "Hazeron/SystemSeed/v1", systemIndex);
}

quint32 AuUniversePrf::DeriveStarSeed(const QByteArray& sectorKey, quint32 systemIndex)
{
	return DeriveIndexedNonZero32(sectorKey, "Hazeron/StarSeed/v1", systemIndex);
}

quint32 AuUniversePrf::DeriveHomeWorldRetrySeed(const QByteArray& universeSecret, quint32 galaxy,
		qint64 galaxyX10, qint64 galaxyY10, qint64 galaxyZ10,
		quint32 initialSeed, quint32 retryAttempt)
{
	return DeriveHomeWorldRetryNonZero32(universeSecret, "Hazeron/HomeWorldRetry/v1",
			galaxy, galaxyX10, galaxyY10, galaxyZ10, initialSeed, retryAttempt);
}

quint32 AuUniversePrf::DeriveHomeWorldRetryStarSeed(const QByteArray& universeSecret, quint32 galaxy,
		qint64 galaxyX10, qint64 galaxyY10, qint64 galaxyZ10,
		quint32 initialStarSeed, quint32 retryAttempt)
{
	return DeriveHomeWorldRetryNonZero32(universeSecret, "Hazeron/HomeWorldRetryStar/v1",
			galaxy, galaxyX10, galaxyY10, galaxyZ10, initialStarSeed, retryAttempt);
}

//-+---+---+---+---+---+---+---+---+---|---+---+---+---+---+---+-==+---+---+---|---+---+---+---+---+---+---+---+---+---+---+---+---|

AuUniversePrfStream::AuUniversePrfStream(const QByteArray& key, const char* domain)
	: m_Key(key)
	, m_Domain(domain ? QByteArray(domain) : QByteArray())
	, m_Counter(0)
	, m_Offset(AuUniversePrf::SecretSize)
{
	Q_ASSERT(m_Key.size() == AuUniversePrf::SecretSize);
}

void AuUniversePrfStream::RefillBlock()
{
	QByteArray msg;
	msg.reserve(32 + m_Domain.size());
	AppendTag(msg, "Hazeron/Stream/v1");
	AppendBE32(msg, static_cast<quint32>(m_Domain.size()));
	msg.append(m_Domain);
	AppendBE64(msg, m_Counter);
	++m_Counter;

	m_Block = QMessageAuthenticationCode::hash(msg, m_Key, QCryptographicHash::Sha256);
	m_Offset = 0;
}

quint32 AuUniversePrfStream::NextUInt32()
{
	if(m_Offset + 4 > m_Block.size())
		RefillBlock();
	const quint32 value = ReadBE32(m_Block, m_Offset);
	m_Offset += 4;
	return value;
}

qint32 AuUniversePrfStream::Roll(unsigned int count, unsigned int faces, int modifier)
{
	if(count == 0)
		return 0;

	qint32 result = 0;
	if(faces == 0)
	{
		result = 0;
	}
	else if(faces == 1)
	{
		result = static_cast<qint32>(count);
	}
	else
	{
		const quint32 faces32 = static_cast<quint32>(faces);
		const quint32 rejectBelow = (static_cast<quint32>(0) - faces32) % faces32;
		for(unsigned int die = 0; die < count; ++die)
		{
			quint32 sample = 0;
			do
			{
				sample = NextUInt32();
			}
			while(sample < rejectBelow);
			result += 1 + static_cast<qint32>(sample % faces32);
		}
	}

	if(modifier != 0)
		result += modifier;

	return result;
}
