// SPDX-License-Identifier: GPL-3.0-or-later
// Geometry and navigation over a UDMF document (FASE 1.5): sectors, point
// location, segment tests, closed contours and a progression check with the
// movement rules of Doom (steps of 24, 56 units of headroom, drops), doors,
// lifts, teleports, keys and exits. Used by the prefab validator and by the
// check of the assembled map.
#pragma once

#include "prefab_udmf.h"

#include <map>
#include <set>
#include <string>
#include <vector>

namespace BloomProc::Prefab
{
struct Vec2
{
	double x = 0, y = 0;
};

struct GLine
{
	int v1 = 0, v2 = 0;
	int front = -1, back = -1; // sectors
	int special = 0;
	int args[5] = {0, 0, 0, 0, 0};
	int lock = 0;
	std::vector<int> ids; // line ids (id, moreids)
	int acsCopy = 0;	  // the copy of a piece with scripts the line belongs to (user_uzbacs; 0: the piece itself)
	bool blocking = false, use = false, cross = false, impact = false, repeat = false;
	// floor and ceiling heights at the line on each side (slopes, vertex
	// heights and Plane_Align taken into account)
	double floorF = 0, floorB = 0, ceilF = 0, ceilB = 0;
};

// A vertical space of a sector where the player can stand: between the floor
// (or the top of a solid 3D floor) and the ceiling (or the bottom of the next
// solid 3D floor).
struct GSpace
{
	double floor = 0, ceil = 0;
	bool onFloor = false, underCeiling = false; // bounded by the sector's own planes
};

struct GSector
{
	double floor = 0, ceil = 0;
	std::vector<GSpace> spaces;
	int main = 0;		   // the space on the sector floor
	double swimTop = -1e18; // top of the water (swimmable 3D floors)
	int hazard = 0;			// 0 safe, 1 hurts (nukage, lava...), 2 kills at once (Damage_InstantDeath)
	std::vector<int> ids;
	int acsCopy = 0; // as GLine::acsCopy
	std::vector<int> boundary; // lines with this sector on exactly one side
	double minX = 1e18, minY = 1e18, maxX = -1e18, maxY = -1e18;
	double area = 0;
};

struct GThing
{
	double x = 0, y = 0;
	int type = 0, tid = 0, angle = 0;
};

class MapGeom
{
public:
	// passHeight: the smallest gap the player gets through. 28 when crouching is allowed (crouchfactor 0.5 of the
	// 56 units of the player, the default of the engine), 56 when a mod forbids it (PROCINFO crouch = 0).
	// jumpHeight: the highest ledge the player climbs by jumping (0: no jumping; steps of 24 only). Doom's player
	// (JumpZ 8) reaches 36 units, so 32; a mod with a stronger jump sets more (PROCINFO jump).
	explicit MapGeom(const UdmfDoc& doc, double passHeight = 28, double jumpHeight = 0);
	double passHeight = 28;
	double jumpHeight = 0;

	std::vector<Vec2> verts;
	std::vector<GLine> lines;
	std::vector<GSector> sectors;
	std::vector<GThing> things;

	// the innermost sector containing a point, or -1
	int SectorAt(double x, double y) const;
	// the distance from a point to the nearest line
	double Clearance(double x, double y) const;
	// lines crossing each other away from shared ends: pairs of line indices
	std::vector<std::pair<int, int>> Crossings(size_t maxReport = 8) const;
	// sectors whose boundary does not close (odd vertex degree)
	std::vector<int> OpenSectors() const;
	// a point inside a sector with clearance >= minClear, or false
	bool InteriorPoint(int sector, double minClear, Vec2& out) const;
	// lines near a box
	void LinesNear(double minX, double minY, double maxX, double maxY, std::vector<int>& out) const;
	// sectors with tag
	const std::vector<int>& TaggedSectors(int tag) const;

private:
	static constexpr double Cell = 256;
	std::map<std::pair<int, int>, std::vector<int>> grid, sectorGrid;
	std::map<int, std::vector<int>> tagged;
	bool PointInSector(int sector, double x, double y) const;
};

struct KeyLocks
{
	int type = 0;			// thing type of the key
	std::vector<int> locks; // lock numbers it opens
};

struct ProgressResult
{
	std::vector<char> reached; // per sector
	std::set<int> keys;		   // key thing types collected
	bool exit = false;
	int startSector = -1;
	int steps = 0;
};

// Explores the map from a point: sectors reached, keys collected (key things
// in reached sectors), exits activated. Lines with specials are activated when
// one of their sectors is reached and their lock is satisfied; moved sectors
// become passable at any height (as a door, lift or stairs).
// allKeys: every lock opens (the sectors a player could reach at all).
// held: key types the player already has.
ProgressResult Explore(const MapGeom& g, Vec2 start, const std::vector<KeyLocks>& keys, bool allKeys = false, const std::set<int>& held = {});
ProgressResult ExploreFrom(const MapGeom& g, int startSector, const std::vector<KeyLocks>& keys, bool allKeys = false, const std::set<int>& held = {});

double SegmentDistance(Vec2 a, Vec2 b, Vec2 c, Vec2 d);
bool SegmentsCross(Vec2 a, Vec2 b, Vec2 c, Vec2 d);
}
