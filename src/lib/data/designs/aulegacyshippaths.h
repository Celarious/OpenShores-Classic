#ifndef AuLegacyShipPaths_H
#define AuLegacyShipPaths_H

#include "aulegacyship.h"
#include "aupoint.h"
#include <QBitArray>
#include <QHash>
#include <QSet>
#include <functional>

class AuDoorStateHash;
class AuScRoute;

namespace AuLegacyShip
{
namespace Paths
{
// AuOpening after the original room/detail opening extraction. Endpoints and
// center are in feet; cellType and flags retain AuPath's original numbers.
struct Opening
{
	quint32 detailId = 0;
	QPointF first;
	QPointF second;
	QPointF center;
	int deck = 0;
	int cellType = 3;
	quint16 flags = 0;
	quint16 room1 = 0;
	quint16 room2 = 0;
	bool large = false;
	bool firstEmbedded = false;
	bool secondEmbedded = false;
	// Original AuPath references opening-array indices independently of detail
	// IDs. Building routes retain those three namespaces in their waypoints.
	qint16 doorIndex = -1;
	qint32 holeIndex = -1;
	qint32 railingIndex = -1;
};

bool ExtractOpenings(const Design& design, QVector<Opening>& openings, QString& error);
bool AppendVerticalOpenings(const Design& design, QVector<Opening>& openings, QString& error);

class Graph
{
public:
	struct CellSnapshot
	{
		quint32 directions = 0x200;
		quint16 flags = 0, room1 = 0, room2 = 0;
		quint8 type = 0, stairs = 0;
		qint16 doorIndex = -1;
		qint32 holeIndex = -1, railingIndex = -1;
		quint32 doorDetailId = 0;
	};
	// Progress returns false to cancel. A failed build leaves no usable graph.
	bool Build(const Design& design, QString& error,
		const std::function<bool(int, int)>& progress = {});
	// AuPath::CreateBuilding shares the original painting routines, but uses
	// constructed limits and PaintLevelTerrain rather than ship hull extents.
	bool BuildBuilding(const Design& design, int minimumDeck, int maximumDeck,
		double siteRadius, QString& error);
	QHash<quint32, CellSnapshot> PathableCells() const;
	const QHash<quint32, quint8>& ExtantCells() const { return m_Extant; }
	const QHash<quint32, QVector<quint16>>& ExtantRooms() const { return m_ExtantRooms; }
	const QSet<quint32>& PortalCells() const { return m_Portals; }
	bool CanReach(const QPointF& from, int fromDeck, const QPointF& to,
		int toDeck, bool crew = true) const;
	bool CanReachOutside(const QPointF& from, int fromDeck, bool crew = true) const;
	bool IsInGravityWell(const AuPoint& authorLoc) const;
	// Runtime routes use live door states and native part IDs. The graph remains
	// immutable, so ships sharing a deck plan can request routes concurrently.
	bool Route(AuScRoute& route, const AuPoint& fromAuthor, const AuPoint& toAuthor,
		const AuPoint& authorCenter, bool canUnlockDoors, const AuDoorStateHash& doorStates,
		const QHash<quint32, quint16>& doorPartIds, double bodyHeight = 4, bool hasGravity = true) const;
	bool IsEmpty() const { return m_Cells.isEmpty(); }
	void SetCancelCheck(const std::function<bool()>& cancel) { m_CancelCheck = cancel; m_Canceled = false; }
	bool WasCanceled() const { return m_Canceled; }

private:
	struct Cell
	{
		quint32 directions = 0x200;
		quint16 flags = 0;
		quint16 room1 = 0;
		quint16 room2 = 0;
		quint8 type = 0;
		quint8 stairs = 0;
		quint8 wallAxis = 0;
		quint32 doorDetailId = 0;
		qint16 doorIndex = -1;
		qint32 holeIndex = -1, railingIndex = -1;
		int index = -1;
	};
	struct ReachCache
	{
		QBitArray cells;
		quint64 used = 0;
	};
	QHash<quint32, Cell> m_Cells;
	QHash<quint32, quint8> m_Extant;
	QHash<quint32, QVector<quint16>> m_ExtantRooms;
	QHash<quint16, QPolygonF> m_RoomBoundaries;
	QHash<quint16, quint8> m_RoomTypes;
	QHash<quint16, int> m_RoomDecks;
	QSet<quint32> m_Entrances;
	QSet<quint32> m_PortalFootprint;
	QSet<quint32> m_Portals;
	QVector<quint32> m_CellKeys;
	mutable QHash<quint64, ReachCache> m_ReachCache;
	mutable quint64 m_CacheClock = 0;
	std::function<bool()> m_CancelCheck;
	mutable bool m_Canceled = false;
	int m_MinimumDeck = 0;
	int m_MaximumDeck = 0;
	bool m_Building = false;
	int m_BuildingMinimumDeck = 0, m_BuildingMaximumDeck = 0;
	double m_BuildingSiteRadius = 0;
	void ConnectOpening(quint32 key);
	void ConnectBelow(quint32 key);
	void RemoveCell(quint32 key);
	void PaintStairs(const Detail& detail, QByteArray* floor, int pass);
	void TrimVerticalConnections();
	QVector<quint32> TerminalCells(const QPointF& point, int deck, bool crew,
		bool& outside, const std::function<bool(const Cell&)>& usable = {}) const;
	bool Reach(quint32 from, const QSet<quint32>& targets, bool crew) const;
};
}
}

#endif
