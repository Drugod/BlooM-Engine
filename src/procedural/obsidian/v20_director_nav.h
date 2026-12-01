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
// generalised locked doors)
inline int KeyOfLine(int t)
{
	if (t == 26 || t == 32 || t == 99 || t == 133) return KeyBlue;
	if (t == 27 || t == 34 || t == 136 || t == 137) return KeyYellow;
	if (t == 28 || t == 33 || t == 134 || t == 135) return KeyRed;
	if (t >= 0x3C00 && t < 0x4000)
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
	std::vector<char> reach;
};

struct Nav
{
	const MapOutput& m;
	size_t ns = 0;
	// static geometry, the moved position, and the state of the current walk
	std::vector<double> floor0, ceil0;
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
				activators[l.tag].push_back({ int(li), key });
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
				}
			}
			if (!moves) continue;
			if (tag) activators[tag].push_back({ int(li), key });
			for (int s : targets)
				if (s >= 0) openers[s].push_back({ manual ? key : KeyNone, tag });
		}
		SetAllOpen();
		BuildIndex();
	}

	// every mechanism at its moved position (the routes of the level, as
	// the per-loop checks need them)
	void SetAllOpen()
	{
		floor = floorM;
		floorHi = floorHiM;
		ceil = ceilM;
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
	}

	bool Pass(int from, int to, int line) const
	{
		if (m.linedefs[line].flags & 1) return false; // impassable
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

	// sector containing a point (even-odd over the sector's boundary lines)
	int SectorAt(double x, double y) const
	{
		if (rows.empty() || y < minY || y > maxY || x < minX || x > maxX) return -1;
		const int r = int((y - minY) / Row);
		std::unordered_map<int, int> parity;
		for (int li : rows[r])
		{
			const auto& l = m.linedefs[li];
			const int f = FrontSector(l), b = BackSector(l);
			if (f == b) continue;
			const auto& v1 = m.vertexes[l.start];
			const auto& v2 = m.vertexes[l.end];
			const double x1 = v1.x, y1 = v1.y, x2 = v2.x, y2 = v2.y;
			if ((y1 > y) == (y2 > y)) continue;
			const double xi = x1 + (y - y1) * (x2 - x1) / (y2 - y1);
			if (xi <= x) continue;
			if (f >= 0) parity[f] ^= 1;
			if (b >= 0) parity[b] ^= 1;
		}
		int best = -1;
		for (const auto& [s, p] : parity)
			if (p && (best < 0 || s < best)) best = s;
		return best;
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

	// keys lying in reached sectors
	Keys KeysIn(const std::vector<char>& reach) const
	{
		Keys k;
		for (const auto& t : m.things)
		{
			const int key = KeyOfThing(t.type);
			if (key == KeyNone) continue;
			const int s = SectorAt(t.x, t.y);
			if (s >= 0 && reach[s]) k.have[key] = true;
		}
		return k;
	}

	// tags whose activating line has a reached side and its key
	std::set<int> TagsFrom(const std::vector<char>& reach, const Keys& keys) const
	{
		std::set<int> tags;
		for (const auto& [tag, list] : activators)
			for (const Activator& a : list)
			{
				const auto& l = m.linedefs[a.line];
				const int f = FrontSector(l), b = BackSector(l);
				if (((f >= 0 && reach[f]) || (b >= 0 && reach[b])) && keys.Meets(a.key))
				{
					tags.insert(tag);
					break;
				}
			}
		return tags;
	}

	// the progression from a sector: walk, take keys, use switches, repeat
	std::vector<Stage> Progress(int start, Keys keys = {}, std::set<int> tags = {}, int maxStages = 16)
	{
		std::vector<Stage> stages;
		for (int i = 0; i < maxStages; ++i)
		{
			SetState(keys, tags);
			Stage st{ keys, tags, Reach(start) };
			const Keys k2 = KeysIn(st.reach);
			Keys merged = keys;
			for (int c = 0; c < 3; ++c) merged.have[c] = merged.have[c] || k2.have[c];
			std::set<int> t2 = TagsFrom(st.reach, merged);
			t2.insert(tags.begin(), tags.end());
			stages.push_back(std::move(st));
			if (merged == keys && t2 == tags) break;
			keys = merged;
			tags = std::move(t2);
		}
		return stages;
	}

	bool ExitIn(const std::vector<char>& reach) const
	{
		for (const auto& l : m.linedefs)
			if (IsIn(l.type, Exits))
			{
				const int f = FrontSector(l), b = BackSector(l);
				if ((f >= 0 && reach[f]) || (b >= 0 && reach[b])) return true;
			}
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
