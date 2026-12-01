// SPDX-License-Identifier: GPL-3.0-or-later
// UZBloom Advanced Level Design Director (FASE 1.4): navigation, progression
// and sight on the finished Doom map. Not part of Obsidian v20.
//
// The model reads the classic binary map that the loader receives:
//   - sectors joined by two-sided lines; a player (radius ignored) climbs at
//     most 24 units and needs 56 units of headroom;
//   - moving sectors (doors, lifts, floors, ceilings, stair builders, vanilla
//     and Boom generalised specials, families from UZDoom's xlat/base.txt)
//     take their moved position only when something can move them: a manual
//     line (with its key, when locked) or a tag whose activating line is
//     reachable (with its key);
//   - player teleports join their line's front sector to the tagged sector.
// Progress() repeats the walk, collecting keys and activated tags, until
// nothing changes: the stages of the level's progression. Sight() tests a
// ray against the static geometry (closed doors block, middle textures such
// as bars and fences do not, as in Doom's sight check).
#pragma once

#include "csg/doom_output.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <deque>
#include <initializer_list>
#include <map>
#include <set>
#include <unordered_map>
#include <vector>

namespace BloomProc::Obsidian::V20::DirectorNav
{
using namespace Csg::Doom;

constexpr double MaxStep = 24;
constexpr double PlayerHeight = 56;

inline bool IsIn(int v, std::initializer_list<int> list) { return std::find(list.begin(), list.end(), v) != list.end(); }

// Doom-format specials by family, from UZDoom's wadsrc/static/xlat/base.txt
inline const std::initializer_list<int> ManualDoors = { 1, 26, 27, 28, 31, 32, 33, 34, 117, 118 };
inline const std::initializer_list<int> TaggedDoors = { 2, 3, 4, 16, 29, 42, 46, 50, 61, 63, 75, 76, 86, 90, 99, 103, 105, 106, 107, 108, 109, 110,
														111, 112, 113, 114, 115, 116, 133, 134, 135, 136, 137, 175, 196 };
inline const std::initializer_list<int> TaggedFloors = { 5, 9, 10, 14, 15, 18, 19, 20, 21, 22, 23, 24, 30, 36, 37, 38, 45, 47, 53, 54, 55, 56, 58, 59,
														 60, 62, 64, 65, 66, 67, 68, 69, 70, 71, 78, 82, 83, 84, 87, 88, 89, 91, 92, 93, 94, 95, 96, 98, 101,
														 102, 119, 120, 121, 122, 123, 128, 129, 130, 131, 132, 140, 142, 143, 144, 146, 147, 148, 149, 151,
														 153, 154, 155, 158, 159, 160, 161, 162, 163, 166, 176, 177, 178, 179, 180, 181, 182, 186, 189, 190,
														 191, 211, 212, 219, 220, 221, 222, 227, 228, 229, 230, 231, 232, 233, 234, 235, 236, 237, 238, 239,
														 240, 241, 338, 339, 434, 435, 436, 437, 438, 439 };
inline const std::initializer_list<int> TaggedCeilings = { 6, 25, 40, 41, 43, 44, 49, 57, 72, 73, 74, 77, 141, 145, 150, 152, 164, 165, 167, 168, 183,
														   184, 185, 187, 188, 199, 200, 201, 202, 203, 204, 205, 206 };
inline const std::initializer_list<int> Stairs8 = { 7, 8, 256, 257 }, Stairs16 = { 100, 127, 258, 259 };
// player teleports to a tagged sector (125, 126, 268 and 269 are for monsters)
inline const std::initializer_list<int> Teleports = { 39, 97, 174, 195, 207, 208, 209, 210 };
inline const std::initializer_list<int> Exits = { 11, 51, 52, 124, 197, 198 };
inline const std::initializer_list<int> Monsters = { 7, 9, 16, 58, 64, 65, 66, 67, 68, 69, 71, 72, 84, 3001, 3002, 3003, 3004, 3005, 3006 };

// keys: 0 red, 1 blue, 2 yellow; requirements: -1 none, 0..2 a colour,
// 3 any key, 4 all keys
enum { KeyNone = -1, KeyRed = 0, KeyBlue = 1, KeyYellow = 2, KeyAny = 3, KeyAll = 4 };

inline int KeyOfThing(int type)
{
	if (type == 13 || type == 38) return KeyRed;
	if (type == 5 || type == 40) return KeyBlue;
	if (type == 6 || type == 39) return KeyYellow;
	return KeyNone;
}

// the key a line special needs (vanilla locked doors and switches, Boom
// generalised locked doors, 0x3800-0x3BFF in xlat/base.txt; 0x3C00-0x3FFF
// are the generalised doors without a lock)
inline int KeyOfLine(int t)
{
	if (t == 26 || t == 32 || t == 99 || t == 133) return KeyBlue;
	if (t == 27 || t == 34 || t == 136 || t == 137) return KeyYellow;
	if (t == 28 || t == 33 || t == 134 || t == 135) return KeyRed;
	if (t >= 0x3800 && t < 0x3C00)
	{
		switch ((t >> 6) & 7)
		{
		case 0: return KeyAny;
		case 1: case 4: return KeyRed;
		case 2: case 5: return KeyBlue;
		case 3: case 6: return KeyYellow;
		default: return KeyAll;
		}
	}
	return KeyNone;
}

struct Keys
{
	std::array<bool, 3> have{ false, false, false };
	bool Meets(int need) const
	{
		if (need == KeyNone) return true;
		if (need == KeyAny) return have[0] || have[1] || have[2];
		if (need == KeyAll) return have[0] && have[1] && have[2];
		return have[need];
	}
	int Count() const { return int(have[0]) + int(have[1]) + int(have[2]); }
	bool operator==(const Keys& o) const { return have == o.have; }
};

struct Stage
{
	Keys keys;
	std::set<int> tags;
	std::vector<char> reach;  // by sector
	std::vector<char> nreach; // by region (Nav::nodeSector)
};

struct Nav
{
	const MapOutput& m;
	size_t ns = 0;
	// static geometry, the moved position, and the state of the current walk
	std::vector<double> floor0, ceil0;
	// sloped floors (Plane_Align): the floor spans [slopeLo, slopeHi]
	std::vector<double> slopeLo, slopeHi;
	std::vector<double> floorM, floorHiM, ceilM;
	std::vector<double> floor, floorHi, ceil;
	std::vector<std::vector<std::pair<int, int>>> links; // sector -> (other sector, linedef)
	std::vector<std::vector<int>> teleports;			   // sector -> destination sectors
	struct Opener
	{
		int key = KeyNone;
		int tag = 0; // 0: manual (the line itself moves it)
	};
	std::vector<std::vector<Opener>> openers;
	struct Activator
	{
		int line;
		int key;
		bool gun = false; // shot (Boom triggers 4 and 5, vanilla 24, 46, 47)
	};
	std::unordered_map<int, std::vector<Activator>> activators; // tag -> lines
	// lines by row and by cell, for SectorAt and Sight
	double minX = 0, minY = 0, maxX = 0, maxY = 0;
	static constexpr double Row = 64, Cell = 128;
	std::vector<std::vector<int>> rows;
	int cellsW = 0, cellsH = 0;
	std::vector<std::vector<int>> cells;
	mutable std::vector<uint32_t> stamp;
	mutable uint32_t stampNow = 0;
	// regions: the CSG backend merges sectors with the same properties even
	// when they lie apart (a monster depot and a room, two courtyards), so
	// the walk runs over the connected regions of each sector (a 32-unit
	// grid of sample points), not over sector numbers
	static constexpr double Grid = 32;
	int gridW = 0, gridH = 0;
	std::vector<int> gridSector, gridNode;
	std::vector<int> nodeSector;
	std::vector<std::vector<int>> sectorNodes;
	std::vector<std::array<int, 2>> lineNodes; // front and back region of each line
	std::vector<std::vector<std::pair<int, int>>> nodeLinks; // region -> (region, linedef)
	std::vector<std::vector<int>> nodeTeleports;
	std::vector<std::pair<int, int>> teleportLines; // (line, destination sector)

	int FrontSector(const raw_linedef_t& l) const { return l.sidedef1 < m.sidedefs.size() ? m.sidedefs[l.sidedef1].sector : -1; }
	int BackSector(const raw_linedef_t& l) const { return l.sidedef2 < m.sidedefs.size() ? m.sidedefs[l.sidedef2].sector : -1; }

	explicit Nav(const MapOutput& map) : m(map)
	{
		ns = m.sectors.size();
		floor0.resize(ns);
		ceil0.resize(ns);
		links.resize(ns);
		teleports.resize(ns);
		openers.resize(ns);
		std::vector<double> lowestFloor(ns, 1e9), lowestCeil(ns, 1e9), highestCeil(ns, -1e9), highestFloor(ns, -1e9);
		for (size_t i = 0; i < ns; ++i)
		{
			floor0[i] = m.sectors[i].floor_h;
			ceil0[i] = m.sectors[i].ceil_h;
		}
		floorM = floor0;
		floorHiM = floor0;
		ceilM = ceil0;
		slopeLo = floor0;
		slopeHi = floor0;
		// slopes (xlat/base.txt 340-347, Plane_Align): the sloped floor meets
		// the other sector's floor at the line
		for (const auto& l : m.linedefs)
		{
			if (l.type < 340 || l.type > 347) continue;
			const int f = FrontSector(l), b = BackSector(l);
			if (f < 0 || b < 0) continue;
			int sloped = -1, other = -1;
			if (l.type == 340 || l.type == 342 || l.type == 347) sloped = f, other = b;
			if (l.type == 343 || l.type == 345 || l.type == 346) sloped = b, other = f;
			if (sloped < 0) continue;
			slopeLo[sloped] = std::min(slopeLo[sloped], floor0[other]);
			slopeHi[sloped] = std::max(slopeHi[sloped], floor0[other]);
		}
		// solid 3D floors (Sector_Set3DFloor type 1): the top of the control
		// sector is a second floor of the tagged sectors (approximated as a
		// range, like a lift between both levels)
		{
			std::unordered_map<int, std::vector<int>> tagged;
			for (size_t i = 0; i < ns; ++i)
				if (m.sectors[i].tag) tagged[m.sectors[i].tag].push_back(int(i));
			for (const auto& l : m.linedefs)
			{
				if (!IsIn(l.type, { 281, 289, 300, 306, 400, 401, 402, 413, 414, 415, 416, 417 }) || !l.tag) continue;
				const int ctrl = FrontSector(l);
				if (ctrl < 0) continue;
				const double top = ceil0[ctrl];
				for (int t : tagged[l.tag])
					if (top > floor0[t] && ceil0[t] - top >= PlayerHeight) slopeHi[t] = std::max(slopeHi[t], top);
			}
		}
		for (size_t li = 0; li < m.linedefs.size(); ++li)
		{
			const auto& l = m.linedefs[li];
			const int f = FrontSector(l), b = BackSector(l);
			if (f < 0 || b < 0 || f == b) continue;
			links[f].push_back({ b, int(li) });
			links[b].push_back({ f, int(li) });
			lowestFloor[f] = std::min(lowestFloor[f], double(m.sectors[b].floor_h));
			lowestFloor[b] = std::min(lowestFloor[b], double(m.sectors[f].floor_h));
			lowestCeil[f] = std::min(lowestCeil[f], double(m.sectors[b].ceil_h));
			lowestCeil[b] = std::min(lowestCeil[b], double(m.sectors[f].ceil_h));
			highestCeil[f] = std::max(highestCeil[f], double(m.sectors[b].ceil_h));
			highestCeil[b] = std::max(highestCeil[b], double(m.sectors[f].ceil_h));
			highestFloor[f] = std::max(highestFloor[f], double(m.sectors[b].floor_h));
			highestFloor[b] = std::max(highestFloor[b], double(m.sectors[f].floor_h));
		}
		auto open_door = [&](int s) {
			if (s >= 0 && lowestCeil[s] < 1e8) ceilM[s] = std::max(ceilM[s], lowestCeil[s] - 4);
		};
		// lifts, stairs and floors: anywhere between the neighbouring floors
		auto move_floor = [&](int s) {
			if (s < 0) return;
			if (lowestFloor[s] < 1e8) floorM[s] = std::min(floorM[s], lowestFloor[s]);
			if (highestFloor[s] > -1e8) floorHiM[s] = std::max(floorHiM[s], highestFloor[s]);
		};
		auto raise_ceil = [&](int s) {
			if (s >= 0 && highestCeil[s] > -1e8) ceilM[s] = std::max(ceilM[s], highestCeil[s]);
		};
		std::unordered_map<int, std::vector<int>> byTag;
		for (size_t i = 0; i < ns; ++i)
			if (m.sectors[i].tag) byTag[m.sectors[i].tag].push_back(int(i));
		for (size_t li = 0; li < m.linedefs.size(); ++li)
		{
			const auto& l = m.linedefs[li];
			const int t = l.type;
			if (!t) continue;
			enum { None, GenFloor, GenCeil, GenDoor, GenLift, GenStairs } gen = None;
			if (t >= 0x6000) gen = GenFloor;
			else if (t >= 0x4000) gen = GenCeil;
			else if (t >= 0x3800) gen = GenDoor;
			else if (t >= 0x3400) gen = GenLift;
			else if (t >= 0x3000) gen = GenStairs;
			const int key = KeyOfLine(t);
			// stairs (EV_BuildStairs): from each tagged sector, the next step is
			// the back sector of a two-sided line whose front is the current
			// step, with the same floor flat unless the special ignores it
			const bool vanillaStairs = IsIn(t, Stairs8) || IsIn(t, Stairs16);
			if ((gen == GenStairs || vanillaStairs) && l.tag)
			{
				static constexpr double genStep[4] = { 4, 8, 16, 24 };
				const double step = gen == GenStairs ? genStep[(t >> 6) & 3] : (IsIn(t, Stairs16) ? 16 : 8);
				const bool up = gen == GenStairs ? (t & 0x100) != 0 : true;
				const bool ignoreTex = gen == GenStairs && (t & 0x200);
				activators[l.tag].push_back({ int(li), key, gen != None && ((t & 7) == 4 || (t & 7) == 5) });
				for (int s : byTag[l.tag])
				{
					double h = floorM[s] + (up ? step : -step);
					std::vector<char> seen(ns, 0);
					int cur = s;
					while (cur >= 0 && !seen[cur])
					{
						seen[cur] = 1;
						floorM[cur] = std::min(floorM[cur], h);
						floorHiM[cur] = std::max(floorHiM[cur], h);
						openers[cur].push_back({ KeyNone, l.tag });
						int next = -1;
						for (const auto& l2 : m.linedefs)
						{
							if (!(l2.flags & 4)) continue;
							if (FrontSector(l2) != cur) continue;
							const int b = BackSector(l2);
							if (b < 0 || seen[b]) continue;
							if (!ignoreTex && m.sectors[b].floor_tex != m.sectors[cur].floor_tex) continue;
							next = b;
							break;
						}
						cur = next;
						h += up ? step : -step;
					}
				}
				continue;
			}
			const bool manual = gen != None ? ((t & 7) == 6 || (t & 7) == 7) : IsIn(t, ManualDoors);
			std::vector<int> targets;
			int tag = 0;
			if (manual)
			{
				targets.push_back(BackSector(l));
				if (gen == None || gen == GenDoor) open_door(BackSector(l));
			}
			else if (l.tag)
			{
				targets = byTag[l.tag];
				tag = l.tag;
			}
			bool moves = manual && (gen == None || gen == GenDoor);
			for (int s : targets)
			{
				if (s < 0) continue;
				if (gen == GenDoor || IsIn(t, TaggedDoors)) open_door(s), moves = true;
				if (gen == GenFloor || gen == GenLift || IsIn(t, TaggedFloors)) move_floor(s), moves = true;
				if (gen == GenCeil || IsIn(t, TaggedCeilings)) raise_ceil(s), moves = true;
				if (IsIn(t, Teleports))
				{
					const int from = FrontSector(l);
					if (from >= 0) teleports[from].push_back(s);
					teleportLines.push_back({ int(li), s });
				}
			}
			if (!moves) continue;
			if (tag) activators[tag].push_back({ int(li), key, gen != None ? ((t & 7) == 4 || (t & 7) == 5) : IsIn(t, { 24, 46, 47 }) });
			for (int s : targets)
				if (s >= 0) openers[s].push_back({ manual ? key : KeyNone, tag });
		}
		SetAllOpen();
		BuildIndex();
		BuildNodes();
	}

	// regions: the boundary loops of each sector (lines with the sector on
	// their right). An outer loop (clockwise) and the holes inside it are one
	// connected region; separate outer loops of a sector are separate
	// regions, even when the backend merged them into one sector
	std::vector<std::vector<std::pair<double, double>>> regionPoly; // outer loop of each region
	std::vector<double> regionArea;
	// a crack: narrower than the player and lower than every neighbour
	// across a passable line; the player's box stays on the higher floor
	// around it, so it is never entered
	std::vector<char> regionCrack;

	static double LoopArea(const std::vector<std::pair<double, double>>& pts)
	{
		double a = 0;
		for (size_t i = 0; i < pts.size(); ++i)
		{
			const auto& p = pts[i];
			const auto& q = pts[(i + 1) % pts.size()];
			a += p.first * q.second - q.first * p.second;
		}
		return a / 2;
	}
	static bool InPoly(const std::vector<std::pair<double, double>>& pts, double x, double y)
	{
		bool in = false;
		for (size_t i = 0, j = pts.size() - 1; i < pts.size(); j = i++)
		{
			const double xi = pts[i].first, yi = pts[i].second, xj = pts[j].first, yj = pts[j].second;
			if ((yi > y) != (yj > y) && x < (xj - xi) * (y - yi) / (yj - yi) + xi) in = !in;
		}
		return in;
	}

	void BuildNodes()
	{
		struct Edge
		{
			int from, to, line, side;
		};
		std::vector<std::vector<Edge>> edges(ns);
		for (size_t li = 0; li < m.linedefs.size(); ++li)
		{
			const auto& l = m.linedefs[li];
			const int f = FrontSector(l), b = BackSector(l);
			if (f == b) continue; // not a boundary
			if (f >= 0) edges[f].push_back({ int(l.start), int(l.end), int(li), 0 });
			if (b >= 0) edges[b].push_back({ int(l.end), int(l.start), int(li), 1 });
		}
		lineNodes.assign(m.linedefs.size(), { -1, -1 });
		sectorNodes.assign(ns, {});
		for (size_t sct = 0; sct < ns; ++sct)
		{
			const auto& es = edges[sct];
			std::unordered_map<int, std::vector<int>> out; // vertex -> outgoing edges
			for (size_t i = 0; i < es.size(); ++i) out[es[i].from].push_back(int(i));
			std::vector<char> used(es.size(), 0);
			struct Loop
			{
				std::vector<int> edges;
				std::vector<std::pair<double, double>> pts;
				double area = 0;
			};
			std::vector<Loop> loops;
			for (size_t st = 0; st < es.size(); ++st)
			{
				if (used[st]) continue;
				Loop lp;
				int cur = int(st);
				for (int guard = 0; guard < 100000 && cur >= 0 && !used[cur]; ++guard)
				{
					used[cur] = 1;
					lp.edges.push_back(cur);
					const auto& v = m.vertexes[es[cur].from];
					lp.pts.push_back({ double(v.x), double(v.y) });
					// next: the unused edge leaving the end vertex that turns
					// most to the right (keeps the sector on the right side)
					const auto& A = m.vertexes[es[cur].from];
					const auto& B = m.vertexes[es[cur].to];
					const double back = std::atan2(double(A.y - B.y), double(A.x - B.x));
					int next = -1;
					double best = 1e9;
					for (int cand : out[es[cur].to])
					{
						if (used[cand]) continue;
						const auto& C = m.vertexes[es[cand].to];
						double ang = std::atan2(double(C.y - B.y), double(C.x - B.x));
						// clockwise angle from the way back to the candidate
						double cw = back - ang;
						while (cw <= 1e-9) cw += 2 * 3.14159265358979323846;
						while (cw > 2 * 3.14159265358979323846) cw -= 2 * 3.14159265358979323846;
						if (cw < best) { best = cw; next = cand; }
					}
					cur = next;
				}
				lp.area = LoopArea(lp.pts);
				loops.push_back(std::move(lp));
			}
			// outer loops are clockwise (negative area) with the sector on the
			// right; each hole belongs to the smallest outer loop containing it
			std::vector<int> regionOfLoop(loops.size(), -1);
			for (size_t i = 0; i < loops.size(); ++i)
				if (loops[i].area < 0)
				{
					regionOfLoop[i] = int(nodeSector.size());
					nodeSector.push_back(int(sct));
					sectorNodes[sct].push_back(regionOfLoop[i]);
					regionPoly.push_back(loops[i].pts);
					regionArea.push_back(-loops[i].area);
				}
			for (size_t i = 0; i < loops.size(); ++i)
			{
				if (regionOfLoop[i] >= 0) continue;
				int best = -1;
				double bestArea = 1e300;
				for (size_t j = 0; j < loops.size(); ++j)
				{
					if (regionOfLoop[j] < 0 || loops[j].area >= 0 || loops[i].pts.empty()) continue;
					if (-loops[j].area < bestArea && InPoly(loops[j].pts, loops[i].pts[0].first, loops[i].pts[0].second))
					{
						bestArea = -loops[j].area;
						best = regionOfLoop[j];
					}
				}
				if (best < 0)
				{
					// an open or degenerate boundary: a region of its own
					best = int(nodeSector.size());
					nodeSector.push_back(int(sct));
					sectorNodes[sct].push_back(best);
					regionPoly.push_back(loops[i].pts);
					regionArea.push_back(std::fabs(loops[i].area));
				}
				regionOfLoop[i] = best;
			}
			for (size_t i = 0; i < loops.size(); ++i)
				for (int e : loops[i].edges) lineNodes[es[e].line][es[e].side] = regionOfLoop[i];
		}
		for (size_t sct = 0; sct < ns; ++sct)
			if (sectorNodes[sct].empty())
			{
				sectorNodes[sct].push_back(int(nodeSector.size()));
				nodeSector.push_back(int(sct));
				regionPoly.push_back({});
				regionArea.push_back(0);
			}
		// lines inside a sector (same sector on both sides): its region there
		for (size_t li = 0; li < m.linedefs.size(); ++li)
		{
			const auto& l = m.linedefs[li];
			const int f = FrontSector(l);
			if (f < 0 || f != BackSector(l)) continue;
			const auto& a = m.vertexes[l.start];
			const auto& e = m.vertexes[l.end];
			const int r = RegionNear((a.x + e.x) / 2.0, (a.y + e.y) / 2.0, f);
			lineNodes[li] = { r, r };
		}
		// grid of regions (for the sampled walks such as gun lines)
		gridW = int((maxX - minX) / Grid) + 1;
		gridH = int((maxY - minY) / Grid) + 1;
		gridSector.assign(size_t(gridW) * gridH, -1);
		gridNode.assign(size_t(gridW) * gridH, -1);
		for (int gy = 0; gy < gridH; ++gy)
			for (int gx = 0; gx < gridW; ++gx)
			{
				const double x = minX + (gx + 0.5) * Grid, y = minY + (gy + 0.5) * Grid;
				const int sct = SectorAt(x, y);
				gridSector[size_t(gy) * gridW + gx] = sct;
				if (sct >= 0) gridNode[size_t(gy) * gridW + gx] = RegionNear(x, y, sct);
			}
		nodeLinks.assign(nodeSector.size(), {});
		nodeTeleports.assign(nodeSector.size(), {});
		for (size_t li = 0; li < m.linedefs.size(); ++li)
		{
			const int a = lineNodes[li][0], b = lineNodes[li][1];
			if (a < 0 || b < 0 || a == b) continue;
			nodeLinks[a].push_back({ b, int(li) });
			nodeLinks[b].push_back({ a, int(li) });
		}
		// gaps narrower than the player: Doom keeps the player on the highest
		// floor under its 32x32 box (P_CheckPosition), so a strip of lower
		// floor narrower than 32 units between two regions (the lip between
		// the top step of a v20 stair prefab and the floor above, a crack
		// along a trim) is crossed as if both regions touched
		{
			const size_t direct = nodeSector.size();
			std::vector<std::vector<std::pair<int, int>>> extra(direct);
			for (size_t g = 0; g < direct; ++g)
			{
				const auto& ls = nodeLinks[g];
				if (ls.size() < 2 || ls.size() > 400) continue;
				const double fg = floor0[nodeSector[g]];
				for (size_t i = 0; i < ls.size(); ++i)
				{
					const auto [a1, la] = ls[i];
					if (m.linedefs[la].flags & 1 || floor0[nodeSector[a1]] <= fg) continue;
					const auto& A1 = m.vertexes[m.linedefs[la].start];
					const auto& A2 = m.vertexes[m.linedefs[la].end];
					for (size_t j = i + 1; j < ls.size(); ++j)
					{
						const auto [b1, lb] = ls[j];
						if (b1 == a1 || m.linedefs[lb].flags & 1 || floor0[nodeSector[b1]] <= fg) continue;
						const auto& B1 = m.vertexes[m.linedefs[lb].start];
						const auto& B2 = m.vertexes[m.linedefs[lb].end];
						const double dist = std::min({ PointSeg(A1.x, A1.y, B1, B2), PointSeg(A2.x, A2.y, B1, B2), PointSeg(B1.x, B1.y, A1, A2), PointSeg(B2.x, B2.y, A1, A2) });
						if (dist >= 32) continue;
						extra[a1].push_back({ b1, la });
						extra[b1].push_back({ a1, lb });
					}
				}
			}
			for (size_t r = 0; r < direct; ++r)
				for (const auto& e : extra[r])
					if (std::find(nodeLinks[r].begin(), nodeLinks[r].end(), e) == nodeLinks[r].end()) nodeLinks[r].push_back(e);
		}
		// cracks (P_CheckPosition keeps the highest floor under the box)
		{
			std::vector<std::vector<int>> sides(nodeSector.size());
			for (size_t li = 0; li < m.linedefs.size(); ++li)
				for (int side = 0; side < 2; ++side)
					if (lineNodes[li][side] >= 0) sides[lineNodes[li][side]].push_back(int(li));
			regionCrack.assign(nodeSector.size(), 0);
			for (size_t r = 0; r < nodeSector.size(); ++r)
			{
				const double f = floor0[nodeSector[r]];
				bool lowest = !nodeLinks[r].empty();
				for (auto [o, li] : nodeLinks[r])
					if (!(m.linedefs[li].flags & 1) && floor0[nodeSector[o]] <= f) lowest = false;
				if (!lowest || sides[r].empty()) continue;
				// does a circle of radius 16 fit somewhere inside?
				double x0 = 1e18, y0 = 1e18, x1 = -1e18, y1 = -1e18;
				for (int li : sides[r])
					for (int v : { int(m.linedefs[li].start), int(m.linedefs[li].end) })
					{
						x0 = std::min(x0, double(m.vertexes[v].x));
						x1 = std::max(x1, double(m.vertexes[v].x));
						y0 = std::min(y0, double(m.vertexes[v].y));
						y1 = std::max(y1, double(m.vertexes[v].y));
					}
				bool fits = false;
				for (double y = y0 + 16; y <= y1 - 16 && !fits; y += 8)
					for (double x = x0 + 16; x <= x1 - 16 && !fits; x += 8)
					{
						if (!regionPoly[r].empty() && !InPoly(regionPoly[r], x, y)) continue;
						bool clear = true;
						for (int li : sides[r])
							if (PointSeg(x, y, m.vertexes[m.linedefs[li].start], m.vertexes[m.linedefs[li].end]) < 16) { clear = false; break; }
						if (clear) fits = true;
					}
				regionCrack[r] = !fits;
			}
		}
		// teleports: to the region of a destination thing in the sector
		for (auto [li, dest] : teleportLines)
		{
			const int from = lineNodes[li][0];
			if (from < 0) continue;
			bool found = false;
			for (const auto& t : m.things)
				if (t.type == 14 && SectorAt(t.x, t.y) == dest)
				{
					const int r = RegionNear(t.x, t.y, dest);
					if (r >= 0) nodeTeleports[from].push_back(r), found = true;
				}
			if (!found)
				for (int r : sectorNodes[dest]) nodeTeleports[from].push_back(r);
		}
	}

	// the region of a sector containing a point (the smallest outer loop of
	// the sector around it), else the region of the sector's nearest side
	int RegionNear(double x, double y, int sct) const
	{
		if (sct < 0 || sct >= int(ns)) return -1;
		const auto& rs = sectorNodes[sct];
		if (rs.size() == 1) return rs[0];
		int best = -1;
		double bestArea = 1e300;
		for (int r : rs)
			if (!regionPoly[r].empty() && regionArea[r] < bestArea && InPoly(regionPoly[r], x, y))
			{
				bestArea = regionArea[r];
				best = r;
			}
		if (best >= 0) return best;
		double bestD = 1e18;
		const int row = std::clamp(int((y - minY) / Row), 0, int(rows.size()) - 1);
		for (int rr = std::max(0, row - 2); rr <= std::min(int(rows.size()) - 1, row + 2); ++rr)
			for (int li : rows[rr])
				for (int side = 0; side < 2; ++side)
				{
					const auto& l = m.linedefs[li];
					if ((side == 0 ? FrontSector(l) : BackSector(l)) != sct || lineNodes[li][side] < 0) continue;
					const double dd = PointSeg(x, y, m.vertexes[l.start], m.vertexes[l.end]);
					if (dd < bestD) { bestD = dd; best = lineNodes[li][side]; }
				}
		return best >= 0 ? best : rs[0];
	}
	int RegionAt(double x, double y) const { return RegionNear(x, y, SectorAt(x, y)); }

	// regions reachable from some starting regions, in the current state;
	// 'allowRegion' and 'allowLine' restrict the walk
	template <class FR, class FL>
	std::vector<char> ReachRegionsIf(const std::vector<int>& starts, FR allowRegion, FL allowLine) const
	{
		std::vector<char> seen(nodeSector.size(), 0);
		std::deque<int> q;
		for (int st : starts)
			if (st >= 0 && !seen[st]) seen[st] = 1, q.push_back(st);
		while (!q.empty())
		{
			const int a = q.front();
			q.pop_front();
			for (auto [b, line] : nodeLinks[a])
				if (!seen[b] && !regionCrack[b] && allowRegion(b) && allowLine(line) && Pass(nodeSector[a], nodeSector[b], line)) seen[b] = 1, q.push_back(b);
			for (int b : nodeTeleports[a])
				if (!seen[b] && allowRegion(b)) seen[b] = 1, q.push_back(b);
		}
		return seen;
	}
	std::vector<char> ReachRegions(const std::vector<int>& starts) const
	{
		return ReachRegionsIf(starts, [](int) { return true; }, [](int) { return true; });
	}

	// regions from which a target region can be reached
	std::vector<char> ReachRegionsBack(const std::vector<int>& targets) const
	{
		std::vector<char> seen(nodeSector.size(), 0);
		std::vector<std::vector<int>> into(nodeSector.size());
		for (size_t a = 0; a < nodeSector.size(); ++a)
			for (int b : nodeTeleports[a]) into[b].push_back(int(a));
		std::deque<int> q;
		for (int t : targets)
			if (t >= 0 && !seen[t]) seen[t] = 1, q.push_back(t);
		while (!q.empty())
		{
			const int b = q.front();
			q.pop_front();
			for (auto [a, line] : nodeLinks[b])
				if (!seen[a] && !regionCrack[b] && Pass(nodeSector[a], nodeSector[b], line)) seen[a] = 1, q.push_back(a);
			for (int a : into[b])
				if (!seen[a]) seen[a] = 1, q.push_back(a);
		}
		return seen;
	}

	std::vector<char> SectorsOf(const std::vector<char>& regions) const
	{
		std::vector<char> out(ns, 0);
		for (size_t r = 0; r < regions.size(); ++r)
			if (regions[r]) out[nodeSector[r]] = 1;
		return out;
	}

	// every mechanism at its moved position (the routes of the level, as
	// the per-loop checks need them)
	void SetAllOpen()
	{
		floor = floorM;
		floorHi = floorHiM;
		ceil = ceilM;
		ApplySlopes();
	}

	void ApplySlopes()
	{
		for (size_t s = 0; s < ns; ++s)
		{
			floor[s] = std::min(floor[s], slopeLo[s]);
			floorHi[s] = std::max(floorHi[s], slopeHi[s]);
		}
	}

	// moved only what the keys and the activated tags can move
	void SetState(const Keys& keys, const std::set<int>& tags)
	{
		floor = floor0;
		floorHi = floor0;
		ceil = ceil0;
		for (size_t s = 0; s < ns; ++s)
		{
			bool moved = false;
			for (const Opener& o : openers[s])
				if ((o.tag == 0 || tags.count(o.tag)) && keys.Meets(o.key)) moved = true;
			if (!moved) continue;
			floor[s] = floorM[s];
			floorHi[s] = floorHiM[s];
			ceil[s] = ceilM[s];
		}
		ApplySlopes();
	}

	bool Pass(int from, int to, int line) const
	{
		if (m.linedefs[line].flags & 1) return false; // impassable
		// control sectors of the CSG backend (floor and ceiling at +-16000)
		if (floor0[to] <= -8000 || ceil0[to] >= 8000) return false;
		if (floor[to] - floorHi[from] > MaxStep) return false;
		if (std::min(ceil[from], ceil[to]) - std::max(floor[from], floor[to]) < PlayerHeight) return false;
		if (ceil[to] - floor[to] < PlayerHeight) return false;
		return true;
	}

	void BuildIndex()
	{
		if (m.vertexes.empty()) return;
		minX = maxX = m.vertexes[0].x;
		minY = maxY = m.vertexes[0].y;
		for (const auto& v : m.vertexes)
		{
			minX = std::min(minX, double(v.x));
			maxX = std::max(maxX, double(v.x));
			minY = std::min(minY, double(v.y));
			maxY = std::max(maxY, double(v.y));
		}
		rows.assign(size_t((maxY - minY) / Row) + 2, {});
		cellsW = int((maxX - minX) / Cell) + 2;
		cellsH = int((maxY - minY) / Cell) + 2;
		cells.assign(size_t(cellsW) * cellsH, {});
		stamp.assign(m.linedefs.size(), 0);
		for (size_t li = 0; li < m.linedefs.size(); ++li)
		{
			const auto& l = m.linedefs[li];
			const auto& v1 = m.vertexes[l.start];
			const auto& v2 = m.vertexes[l.end];
			const int r1 = int((std::min(v1.y, v2.y) - minY) / Row), r2 = int((std::max(v1.y, v2.y) - minY) / Row);
			for (int r = r1; r <= r2; ++r) rows[r].push_back(int(li));
			// cells crossed by the segment (its bounding box, which is enough)
			const int cx1 = int((std::min(v1.x, v2.x) - minX) / Cell), cx2 = int((std::max(v1.x, v2.x) - minX) / Cell);
			const int cy1 = int((std::min(v1.y, v2.y) - minY) / Cell), cy2 = int((std::max(v1.y, v2.y) - minY) / Cell);
			for (int cy = cy1; cy <= cy2; ++cy)
				for (int cx = cx1; cx <= cx2; ++cx) cells[size_t(cy) * cellsW + cx].push_back(int(li));
		}
	}

	// sector containing a point: the side of the nearest line the point is
	// on (front: right of the line), as the BSP would answer; an even-odd
	// test is not reliable where the backend leaves a boundary open
	int SectorAt(double x, double y) const
	{
		if (cells.empty() || y < minY || y > maxY || x < minX || x > maxX) return -1;
		const int cx = std::clamp(int((x - minX) / Cell), 0, cellsW - 1), cy = std::clamp(int((y - minY) / Cell), 0, cellsH - 1);
		int best = -1;
		double bestD = 1e18;
		for (int ring = 0; ring <= 3 && (best < 0 || bestD > ring * Cell); ++ring)
			for (int dy = -ring; dy <= ring; ++dy)
				for (int dx = -ring; dx <= ring; ++dx)
				{
					if (std::max(std::abs(dx), std::abs(dy)) != ring) continue;
					const int gx = cx + dx, gy = cy + dy;
					if (gx < 0 || gy < 0 || gx >= cellsW || gy >= cellsH) continue;
					for (int li : cells[size_t(gy) * cellsW + gx])
					{
						const auto& l = m.linedefs[li];
						if (FrontSector(l) == BackSector(l)) continue;
						const double d = PointSegD(x, y, m.vertexes[l.start], m.vertexes[l.end]);
						// equal distances (a shared vertex): the line whose
						// direction points most at the point decides
						if (d < bestD - 1e-6 || (std::fabs(d - bestD) <= 1e-6 && best >= 0 && Facing(li, x, y) > Facing(best, x, y)))
						{
							bestD = d;
							best = li;
						}
					}
				}
		if (best < 0) return -1;
		const auto& l = m.linedefs[best];
		const auto& a = m.vertexes[l.start];
		const auto& e = m.vertexes[l.end];
		const double cross = double(e.x - a.x) * (y - a.y) - double(e.y - a.y) * (x - a.x);
		return cross <= 0 ? FrontSector(l) : BackSector(l);
	}
	static double PointSegD(double x, double y, const raw_vertex_t& a, const raw_vertex_t& b)
	{
		const double dx = b.x - a.x, dy = b.y - a.y;
		const double len2 = dx * dx + dy * dy;
		const double u = len2 > 0 ? std::clamp(((x - a.x) * dx + (y - a.y) * dy) / len2, 0.0, 1.0) : 0;
		return std::hypot(a.x + u * dx - x, a.y + u * dy - y);
	}
	// how squarely a line faces a point (|sin| of the angle between the line
	// and the direction from its middle to the point)
	double Facing(int li, double x, double y) const
	{
		const auto& l = m.linedefs[li];
		const auto& a = m.vertexes[l.start];
		const auto& e = m.vertexes[l.end];
		const double lx = e.x - a.x, ly = e.y - a.y, px = x - (a.x + e.x) / 2.0, py = y - (a.y + e.y) / 2.0;
		const double ll = std::hypot(lx, ly), pl = std::hypot(px, py);
		if (ll <= 0 || pl <= 0) return 0;
		return std::fabs(lx * py - ly * px) / (ll * pl);
	}

	// sectors reachable from 'from'; 'allowSector' and 'allowLine' restrict the walk
	template <class FS, class FL>
	std::vector<char> Reach(int from, FS allowSector, FL allowLine) const
	{
		std::vector<char> seen(ns, 0);
		if (from < 0) return seen;
		std::deque<int> q{ from };
		seen[from] = 1;
		while (!q.empty())
		{
			const int s = q.front();
			q.pop_front();
			for (auto [t, line] : links[s])
				if (!seen[t] && allowSector(t) && allowLine(line) && Pass(s, t, line))
				{
					seen[t] = 1;
					q.push_back(t);
				}
			for (int t : teleports[s])
				if (!seen[t] && allowSector(t))
				{
					seen[t] = 1;
					q.push_back(t);
				}
		}
		return seen;
	}
	std::vector<char> Reach(int from) const
	{
		return Reach(from, [](int) { return true; }, [](int) { return true; });
	}

	// sectors from which 'to' can be reached in the current state
	std::vector<char> ReachBack(int to) const
	{
		std::vector<char> seen(ns, 0);
		if (to < 0) return seen;
		std::vector<std::vector<int>> into(ns);
		for (size_t s = 0; s < ns; ++s)
			for (int t : teleports[s]) into[t].push_back(int(s));
		std::deque<int> q{ to };
		seen[to] = 1;
		while (!q.empty())
		{
			const int t = q.front();
			q.pop_front();
			for (auto [s, line] : links[t])
				if (!seen[s] && Pass(s, t, line))
				{
					seen[s] = 1;
					q.push_back(s);
				}
			for (int s : into[t])
				if (!seen[s])
				{
					seen[s] = 1;
					q.push_back(s);
				}
		}
		return seen;
	}

	static double PointSeg(double x, double y, const raw_vertex_t& a, const raw_vertex_t& b)
	{
		const double dx = b.x - a.x, dy = b.y - a.y;
		const double len2 = dx * dx + dy * dy;
		const double u = len2 > 0 ? std::clamp(((x - a.x) * dx + (y - a.y) * dy) / len2, 0.0, 1.0) : 0;
		return std::hypot(a.x + u * dx - x, a.y + u * dy - y);
	}

	// a thing can be picked up from its region, or from a reached region
	// next to it: Doom touches items by their boxes (player radius 16, item
	// radius 20) when the item is at most 56 units above the player's feet
	// (P_TouchSpecialThing), as on the pedestals of v20's key prefabs
	bool Touchable(double x, double y, const std::vector<char>& nreach) const
	{
		const int r = RegionAt(x, y);
		if (r < 0) return false;
		if (nreach[r]) return true;
		const int sct = nodeSector[r];
		for (auto [o, li] : nodeLinks[r])
		{
			if (!nreach[o] || floor0[sct] - floorHi[nodeSector[o]] > PlayerHeight) continue;
			const auto& l = m.linedefs[li];
			if (PointSeg(x, y, m.vertexes[l.start], m.vertexes[l.end]) <= 36) return true;
		}
		return false;
	}

	// keys that can be picked up from reached regions
	Keys KeysIn(const std::vector<char>& nreach) const
	{
		Keys k;
		for (const auto& t : m.things)
		{
			const int key = KeyOfThing(t.type);
			if (key == KeyNone) continue;
			if (Touchable(t.x, t.y, nreach)) k.have[key] = true;
		}
		return k;
	}

	// a line can be used (switch, walk line) from a reached side, or pressed
	// from a reached region next to its own when it is within the use range
	// (64 units plus the player's radius), as a switch at the back of an
	// alcove closed by a blocking line
	bool Usable(int li, const std::vector<char>& nreach) const
	{
		const int f = lineNodes[li][0], b = lineNodes[li][1];
		if ((f >= 0 && nreach[f]) || (b >= 0 && nreach[b])) return true;
		if (f < 0) return false;
		const auto& l = m.linedefs[li];
		const auto& a1 = m.vertexes[l.start];
		const auto& a2 = m.vertexes[l.end];
		for (auto [o, li2] : nodeLinks[f])
		{
			if (!nreach[o]) continue;
			const auto& b1 = m.vertexes[m.linedefs[li2].start];
			const auto& b2 = m.vertexes[m.linedefs[li2].end];
			const double dist = std::min({ PointSeg(a1.x, a1.y, b1, b2), PointSeg(a2.x, a2.y, b1, b2), PointSeg(b1.x, b1.y, a1, a2), PointSeg(b2.x, b2.y, a1, a2) });
			if (dist <= 80) return true;
		}
		return false;
	}

	// a gun line is activated by a hitscan crossing it: the line must be
	// seen from a reached place (P_ShootSpecialLine)
	bool Shootable(int li, const std::vector<char>& nreach) const
	{
		const auto& l = m.linedefs[li];
		const int f = FrontSector(l), b = BackSector(l);
		if (f < 0) return false;
		const auto& a = m.vertexes[l.start];
		const auto& e = m.vertexes[l.end];
		const double mx = (a.x + e.x) / 2.0, my = (a.y + e.y) / 2.0;
		const double lo = b >= 0 ? std::max(floor0[f], floor0[b]) : floor0[f];
		const double hi = b >= 0 ? std::min(ceil0[f], ceil0[b]) : ceil0[f];
		const double mz = b >= 0 && hi > lo ? (lo + hi) / 2 : (floor0[f] + ceil0[f]) / 2;
		for (int gy = 0; gy < gridH; gy += 2)
			for (int gx = 0; gx < gridW; gx += 2)
			{
				const size_t i = size_t(gy) * gridW + gx;
				const int r = gridNode[i];
				if (r < 0 || !nreach[r]) continue;
				const double x = minX + (gx + 0.5) * Grid, y = minY + (gy + 0.5) * Grid;
				if (std::hypot(x - mx, y - my) > 2048) continue;
				const int sct = gridSector[i];
				if (Sight(x, y, floor0[sct] + 41, mx, my, mz, li)) return true;
			}
		return false;
	}

	// tags whose activating line is usable with its key
	std::set<int> TagsFrom(const std::vector<char>& nreach, const Keys& keys) const
	{
		std::set<int> tags;
		for (const auto& [tag, list] : activators)
			for (const Activator& a : list)
				if (keys.Meets(a.key) && (a.gun ? Shootable(a.line, nreach) : Usable(a.line, nreach)))
				{
					tags.insert(tag);
					break;
				}
		return tags;
	}

	// the progression from some regions: walk, take keys, use switches, repeat
	std::vector<Stage> Progress(const std::vector<int>& start, Keys keys = {}, std::set<int> tags = {}, int maxStages = 16)
	{
		std::vector<Stage> stages;
		for (int i = 0; i < maxStages; ++i)
		{
			SetState(keys, tags);
			Stage st{ keys, tags, {}, ReachRegions(start) };
			st.reach = SectorsOf(st.nreach);
			const Keys k2 = KeysIn(st.nreach);
			Keys merged = keys;
			for (int c = 0; c < 3; ++c) merged.have[c] = merged.have[c] || k2.have[c];
			std::set<int> t2 = TagsFrom(st.nreach, merged);
			t2.insert(tags.begin(), tags.end());
			stages.push_back(std::move(st));
			if (merged == keys && t2 == tags) break;
			keys = merged;
			tags = std::move(t2);
		}
		return stages;
	}

	bool ExitIn(const std::vector<char>& nreach) const
	{
		for (size_t li = 0; li < m.linedefs.size(); ++li)
			if (IsIn(m.linedefs[li].type, Exits) && Usable(int(li), nreach)) return true;
		return false;
	}

	// a ray between two points at given heights, against the static map
	bool Sight(double x1, double y1, double z1, double x2, double y2, double z2, int ignoreLine = -1) const
	{
		if (cells.empty()) return false;
		++stampNow;
		const double dx = x2 - x1, dy = y2 - y1;
		auto cellOf = [&](double x, double y) {
			return std::pair<int, int>{ std::clamp(int((x - minX) / Cell), 0, cellsW - 1), std::clamp(int((y - minY) / Cell), 0, cellsH - 1) };
		};
		auto [cx, cy] = cellOf(x1, y1);
		const auto [ex, ey] = cellOf(x2, y2);
		const int stepX = dx > 0 ? 1 : -1, stepY = dy > 0 ? 1 : -1;
		const double inf = 1e30;
		double tMaxX = dx != 0 ? ((minX + (cx + (dx > 0 ? 1 : 0)) * Cell) - x1) / dx : inf;
		double tMaxY = dy != 0 ? ((minY + (cy + (dy > 0 ? 1 : 0)) * Cell) - y1) / dy : inf;
		const double tDX = dx != 0 ? Cell / std::fabs(dx) : inf, tDY = dy != 0 ? Cell / std::fabs(dy) : inf;
		for (int guard = 0; guard < 4096; ++guard)
		{
			for (int li : cells[size_t(cy) * cellsW + cx])
			{
				if (stamp[li] == stampNow || li == ignoreLine) continue;
				stamp[li] = stampNow;
				const auto& l = m.linedefs[li];
				const auto& a = m.vertexes[l.start];
				const auto& b = m.vertexes[l.end];
				const double sx = b.x - a.x, sy = b.y - a.y;
				const double den = dx * sy - dy * sx;
				if (den == 0) continue;
				const double t = ((a.x - x1) * sy - (a.y - y1) * sx) / den;
				const double u = ((a.x - x1) * dy - (a.y - y1) * dx) / den;
				if (t <= 1e-6 || t >= 1 - 1e-6 || u < 0 || u > 1) continue;
				const int f = FrontSector(l), bk = BackSector(l);
				if (f < 0 || bk < 0) return false;
				const double z = z1 + (z2 - z1) * t;
				const double low = std::max(floor0[f], floor0[bk]), high = std::min(ceil0[f], ceil0[bk]);
				if (z <= low || z >= high) return false;
			}
			if (cx == ex && cy == ey) break;
			if (tMaxX < tMaxY)
			{
				if (tMaxX > 1) break;
				tMaxX += tDX;
				cx += stepX;
			}
			else
			{
				if (tMaxY > 1) break;
				tMaxY += tDY;
				cy += stepY;
			}
			if (cx < 0 || cy < 0 || cx >= cellsW || cy >= cellsH) break;
		}
		return true;
	}
};
}
