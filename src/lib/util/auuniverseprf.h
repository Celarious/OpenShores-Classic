//-+---+---+---+---+---+---+---+---+---|---+---+---+---+---+---+-==+---+---+---|---+---+---+---+---+---+---+---+---+---+---+---+---|
// Copyright (c) 2026 Hazeron Freehold LLC
// All rights reserved.
//-+---+---+---+---+---+---+---+---+---|---+---+---+---+---+---+-==+---+---+---|---+---+---+---+---+---+---+---+---+---+---+---+---|

#ifndef AuUniversePrf_H
#define AuUniversePrf_H

#include "auutil.h"
#include <QByteArray>

// Server-side keyed cryptographic PRF helpers (HMAC-SHA256) used to derive
// deterministic yet unpredictable sector layouts, solar system seeds, and
// homeworld retry seeds from a server-only 256-bit universe secret.
class AUUTIL_DLL AuUniversePrf
{
public:
	static const int SecretSize = 32;	// 256-bit HMAC key.

	// Generates a fresh cryptographically random 256-bit universe secret.
	static QByteArray GenerateSecret();

	// Fixed deterministic 256-bit secret used only in solo / offline designer mode.
	static const QByteArray& SoloSecret();

	// Derives a 256-bit per-sector key deterministically from the server-only
	// universe secret, galaxy enum, and canonical deciparsec sector coordinates.
	static QByteArray DeriveSectorKey(const QByteArray& universeSecret, quint32 galaxy,
			qint64 sectorX10, qint64 sectorY10, qint64 sectorZ10);

	// Derives an independent non-zero 32-bit solar system seed (planets, worlds,
	// and resources) from a sector key and zero-based system index within that sector.
	static quint32 DeriveSystemSeed(const QByteArray& sectorKey, quint32 systemIndex);

	// Derives an independent non-zero 32-bit observatory star seed (stars only)
	// from a sector key and zero-based system index within that sector.
	// Cryptographically independent of DeriveSystemSeed().
	static quint32 DeriveStarSeed(const QByteArray& sectorKey, quint32 systemIndex);

	// Derives an independent non-zero 32-bit retry seed for CreateHomeWorld()
	// without chaining via AuNoise.
	static quint32 DeriveHomeWorldRetrySeed(const QByteArray& universeSecret, quint32 galaxy,
			qint64 galaxyX10, qint64 galaxyY10, qint64 galaxyZ10,
			quint32 initialSeed, quint32 retryAttempt);

	// Derives an independent non-zero 32-bit star retry seed for CreateHomeWorld()
	// without chaining via AuNoise. Cryptographically independent of DeriveHomeWorldRetrySeed().
	static quint32 DeriveHomeWorldRetryStarSeed(const QByteArray& universeSecret, quint32 galaxy,
			qint64 galaxyX10, qint64 galaxyY10, qint64 galaxyZ10,
			quint32 initialStarSeed, quint32 retryAttempt);
};

// Counter-mode HMAC-SHA256 pseudorandom stream keyed by a 256-bit key and a
// domain separation label. Used for server-side sector layout and counts.
class AUUTIL_DLL AuUniversePrfStream
{
private:
	QByteArray m_Key;
	QByteArray m_Domain;
	quint64 m_Counter;
	QByteArray m_Block;
	int m_Offset;

public:
	AuUniversePrfStream(const QByteArray& key, const char* domain);

	// Returns the next uniformly distributed 32-bit unsigned integer.
	quint32 NextUInt32();

	// Unbiased dice roll matching AuDice::Roll(count, faces, modifier).
	qint32 Roll(unsigned int count, unsigned int faces, int modifier = 0);

private:
	void RefillBlock();
};

#endif // AuUniversePrf_H
