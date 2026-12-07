// SPDX-License-Identifier: GPL-3.0-or-later
#include "prefab_geom.h"
#include "prefab_specials.h"

#include <algorithm>
#include <cmath>
#include <deque>
#include <sstream>

namespace BloomProc::Prefab
{
namespace
{
double Cross(Vec2 o, Vec2 a, Vec2 b) { return (a.x - o.x) * (b.y - o.y) - (a.y - o.y) * (b.x - o.x); }

double PointSegment(Vec2 p, Vec2 a, Vec2 b)
{
	const double dx = b.x - a.x, dy = b.y - a.y;
	const double l2 = dx * dx + dy * dy;
	double t = l2 > 0 ? ((p.x - a.x) * dx + (p.y - a.y) * dy) / l2 : 0;
	t = std::clamp(t, 0.0, 1.0);
	return std::hypot(p.x - (a.x + t * dx), p.y - (a.y + t * dy));
}

std::vector<int> ParseIds(const Block& b)
{
	std::vector<int> ids;
	if (const int id = b.Int("id", 0)) ids.push_back(id);
	std::istringstream more(b.Str("moreids"));
	int v;
	while (more >> v)
		if (v) ids.push_back(v);
	return ids;
}
}

bool SegmentsCross(Vec2 a, Vec2 b, Vec2 c, Vec2 d)
{
	const double d1 = Cross(c, d, a), d2 = Cross(c, d, b), d3 = Cross(a, b, c), d4 = Cross(a, b, d);
	return ((d1 > 1e-9 && d2 < -1e-9) || (d1 < -1e-9 && d2 > 1e-9)) && ((d3 > 1e-9 && d4 < -1e-9) || (d3 < -1e-9 && d4 > 1e-9));
}

double SegmentDistance(Vec2 a, Vec2 b, Vec2 c, Vec2 d)
{
	if (SegmentsCross(a, b, c, d)) return 0;
	return std::min({PointSegment(a, c, d), PointSegment(b, c, d), PointSegment(c, a, b), PointSegment(d, a, b)});
}

MapGeom::MapGeom(const UdmfDoc& doc, double pass, double jump) : passHeight(pass), jumpHeight(jump)
{
	verts.reserve(doc.vertices.size());
	for (const auto& v : doc.vertices) verts.push_back({v.Num("x"), v.Num("y")});
	sectors.resize(doc.sectors.size());
	for (size_t i = 0; i < doc.sectors.size(); ++i)
	{
		const auto& s = doc.sectors[i];
		sectors[i].floor = s.Num("heightfloor");
		sectors[i].ceil = s.Num("heightceiling");
		sectors[i].ids = ParseIds(s);
		sectors[i].acsCopy = s.Int("user_uzbacs", 0);
		// sector specials of the zdoom UDMF namespace (src/playsim/p_lnspec.h)
		const int special = s.Int("special"), base = special & 0xff, amount = s.Int("damageamount");
		if (base == 115 || amount >= 1000) sectors[i].hazard = 2;
		else if ((special & 0x300) || amount > 0 || base == 69 || base == 71 || base == 75 || base == 80 || base == 82 || base == 83 || base == 84 ||
			base == 85 || base == 105 || base == 116)
			sectors[i].hazard = 1;
		for (int id : sectors[i].ids) tagged[id].push_back(int(i));
	}
	auto sideSector = [&](int side) {
		if (side < 0 || size_t(side) >= doc.sides.size()) return -1;
		const int s = doc.sides[size_t(side)].Int("sector", -1);
		return s >= 0 && size_t(s) < sectors.size() ? s : -1;
	};
	lines.reserve(doc.lines.size());
	for (const auto& l : doc.lines)
	{
		GLine g;
		g.v1 = l.Int("v1");
		g.v2 = l.Int("v2");
		if (g.v1 < 0 || g.v2 < 0 || size_t(g.v1) >= verts.size() || size_t(g.v2) >= verts.size()) g.v1 = g.v2 = 0;
		g.front = sideSector(l.Int("sidefront", -1));
		g.back = l.Has("sideback") ? sideSector(l.Int("sideback", -1)) : -1;
		g.special = l.Int("special");
		for (int a = 0; a < 5; ++a) g.args[a] = l.Int("arg" + std::to_string(a));
		g.blocking = l.Flag("blocking") || l.Flag("blockplayers") || l.Flag("blockeverything");
		g.use = l.Flag("playeruse") || l.Flag("playeruseback");
		g.cross = l.Flag("playercross") || l.Flag("anycross");
		g.impact = l.Flag("impact") || l.Flag("playerpush");
		g.repeat = l.Flag("repeatspecial");
		g.ids = ParseIds(l);
		g.acsCopy = l.Int("user_uzbacs", 0);
		const auto& info = FindSpecial(g.special);
		g.lock = l.Int("locknumber", 0);
		if (!g.lock && info.lockArg >= 0) g.lock = g.args[info.lockArg];
		lines.push_back(g);
	}
	for (size_t i = 0; i < lines.size(); ++i)
	{
		const auto& g = lines[i];
		if (g.front >= 0 && g.front != g.back) sectors[size_t(g.front)].boundary.push_back(int(i));
		if (g.back >= 0 && g.back != g.front) sectors[size_t(g.back)].boundary.push_back(int(i));
		const Vec2 a = verts[size_t(g.v1)], b = verts[size_t(g.v2)];
		for (int s : {g.front, g.back})
			if (s >= 0)
			{
				auto& S = sectors[size_t(s)];
				S.minX = std::min({S.minX, a.x, b.x});
				S.maxX = std::max({S.maxX, a.x, b.x});
				S.minY = std::min({S.minY, a.y, b.y});
				S.maxY = std::max({S.maxY, a.y, b.y});
			}
		const int x0 = int(std::floor(std::min(a.x, b.x) / Cell)), x1 = int(std::floor(std::max(a.x, b.x) / Cell));
		const int y0 = int(std::floor(std::min(a.y, b.y) / Cell)), y1 = int(std::floor(std::max(a.y, b.y) / Cell));
		for (int x = x0; x <= x1; ++x)
			for (int y = y0; y <= y1; ++y) grid[{x, y}].push_back(int(i));
	}
	// signed area of each sector from its boundary (front side on the right)
	for (size_t s = 0; s < sectors.size(); ++s)
	{
		double a2 = 0;
		for (int li : sectors[s].boundary)
		{
			const auto& g = lines[size_t(li)];
			Vec2 a = verts[size_t(g.v1)], b = verts[size_t(g.v2)];
			if (g.back == int(s)) std::swap(a, b);
			a2 += a.x * b.y - b.x * a.y;
		}
		sectors[s].area = std::fabs(a2) / 2;
		const auto& S = sectors[s];
		if (S.boundary.empty()) continue;
		for (int x = int(std::floor(S.minX / Cell)); x <= int(std::floor(S.maxX / Cell)); ++x)
			for (int y = int(std::floor(S.minY / Cell)); y <= int(std::floor(S.maxY / Cell)); ++y) sectorGrid[{x, y}].push_back(int(s));
	}
	for (const auto& t : doc.things) things.push_back({t.Num("x"), t.Num("y"), t.Int("type"), t.Int("id"), t.Int("angle")});

	// heights at each line: explicit planes, vertex heights of triangular
	// sectors, and Plane_Align (the sloped side meets the other at the line)
	auto planeAt = [&](size_t s, const char* plane, Vec2 q, double fallback) {
		const auto& S = doc.sectors[s];
		const std::string P = plane;
		if (!S.Has(P + "plane_c") || S.Num(P + "plane_c") == 0) return fallback;
		return -(S.Num(P + "plane_a") * q.x + S.Num(P + "plane_b") * q.y + S.Num(P + "plane_d")) / S.Num(P + "plane_c");
	};
	auto heightAt = [&](int s, int v, bool ceiling) {
		const auto& S = sectors[size_t(s)];
		const double base = ceiling ? S.ceil : S.floor;
		const Vec2 q = verts[size_t(v)];
		double h = planeAt(size_t(s), ceiling ? "ceiling" : "floor", q, base);
		const char* key = ceiling ? "zceiling" : "zfloor";
		if (S.boundary.size() == 3 && doc.vertices[size_t(v)].Has(key)) h = doc.vertices[size_t(v)].Num(key);
		return h;
	};
	for (auto& l : lines)
	{
		if (l.front >= 0)
		{
			l.floorF = (heightAt(l.front, l.v1, false) + heightAt(l.front, l.v2, false)) / 2;
			l.ceilF = (heightAt(l.front, l.v1, true) + heightAt(l.front, l.v2, true)) / 2;
		}
		if (l.back >= 0)
		{
			l.floorB = (heightAt(l.back, l.v1, false) + heightAt(l.back, l.v2, false)) / 2;
			l.ceilB = (heightAt(l.back, l.v1, true) + heightAt(l.back, l.v2, true)) / 2;
		}
		if (l.special == 181 && l.front >= 0 && l.back >= 0)
		{
			if (l.args[0] == 1) l.floorF = l.floorB;
			if (l.args[0] == 2) l.floorB = l.floorF;
			if (l.args[1] == 1) l.ceilF = l.ceilB;
			if (l.args[1] == 2) l.ceilB = l.ceilF;
		}
	}

	// 3D floors (Sector_Set3DFloor): solid ones split a sector into spaces,
	// swimmable ones let the player rise to the surface of the water
	std::vector<std::vector<std::pair<double, double>>> solids(sectors.size());
	for (const auto& l : lines)
	{
		if (l.special != 160 || l.front < 0) continue;
		const auto& ctl = sectors[size_t(l.front)];
		// as MapLoader::Set3DFloor: type 0 is a Vavoom 3D floor (solid, planes swapped), 4 a rendering fix (not
		// solid); otherwise the low two bits: 1 solid, 2 swimmable
		const int param = l.args[1] & ~8;
		const bool vavoom = param == 0, solid = vavoom || (param != 4 && (param & 3) == 1);
		const double bottom = std::min(ctl.floor, ctl.ceil), top = std::max(ctl.floor, ctl.ceil);
		for (int t : TaggedSectors(l.args[0] + 256 * l.args[4]))
		{
			if (solid) solids[size_t(t)].push_back({bottom, top});
			else if (param != 4 && (param & 3) == 2) sectors[size_t(t)].swimTop = std::max(sectors[size_t(t)].swimTop, top);
		}
	}
	for (size_t s = 0; s < sectors.size(); ++s)
	{
		auto& S = sectors[s];
		auto& list = solids[s];
		std::sort(list.begin(), list.end());
		double z = S.floor;
		bool onFloor = true;
		for (const auto& [bottom, top] : list)
		{
			if (top <= z || bottom >= S.ceil) continue;
			if (bottom > z) S.spaces.push_back({z, bottom, onFloor, false});
			z = std::max(z, top);
			onFloor = false;
		}
		if (z < S.ceil) S.spaces.push_back({z, S.ceil, onFloor, true});
		if (S.spaces.empty()) S.spaces.push_back({S.floor, S.floor, true, true});
		S.main = 0;
		// a sector that kills (Damage_InstantDeath) does so only on its own floor (P_ActorInSpecialSector checks
		// LowestFloorAt): a solid 3D floor over it is a safe walkway, as the bridges of BlooM over its chasms. The
		// player stands on the first such space.
		if (S.hazard >= 2)
			for (size_t k = 0; k < S.spaces.size(); ++k)
				if (!S.spaces[k].onFloor && S.spaces[k].ceil - S.spaces[k].floor >= passHeight)
				{
					S.main = int(k);
					break;
				}
	}
}

const std::vector<int>& MapGeom::TaggedSectors(int tag) const
{
	static const std::vector<int> none;
	auto it = tagged.find(tag);
	return it == tagged.end() ? none : it->second;
}

bool MapGeom::PointInSector(int s, double x, double y) const
{
	const auto& S = sectors[size_t(s)];
	if (x < S.minX || x > S.maxX || y < S.minY || y > S.maxY) return false;
	bool inside = false;
	for (int li : S.boundary)
	{
		const auto& g = lines[size_t(li)];
		const Vec2 a = verts[size_t(g.v1)], b = verts[size_t(g.v2)];
		if ((a.y > y) != (b.y > y))
		{
			const double xi = a.x + (y - a.y) * (b.x - a.x) / (b.y - a.y);
			if (xi > x) inside = !inside;
		}
	}
	return inside;
}

int MapGeom::SectorAt(double x, double y) const
{
	int best = -1;
	double bestArea = 1e300;
	auto it = sectorGrid.find({int(std::floor(x / Cell)), int(std::floor(y / Cell))});
	if (it == sectorGrid.end()) return -1;
	for (int s : it->second)
		if (sectors[size_t(s)].area < bestArea && PointInSector(s, x, y))
		{
			best = s;
			bestArea = sectors[size_t(s)].area;
		}
	return best;
}

void MapGeom::LinesNear(double minX, double minY, double maxX, double maxY, std::vector<int>& out) const
{
	out.clear();
	const int x0 = int(std::floor(minX / Cell)), x1 = int(std::floor(maxX / Cell));
	const int y0 = int(std::floor(minY / Cell)), y1 = int(std::floor(maxY / Cell));
	for (int x = x0; x <= x1; ++x)
		for (int y = y0; y <= y1; ++y)
		{
			auto it = grid.find({x, y});
			if (it != grid.end()) out.insert(out.end(), it->second.begin(), it->second.end());
		}
	std::sort(out.begin(), out.end());
	out.erase(std::unique(out.begin(), out.end()), out.end());
}

double MapGeom::Clearance(double x, double y) const
{
	double best = 1e18;
	std::vector<int> near;
	for (double r = 128; r <= 4096 && best > r - 1; r *= 2)
	{
		LinesNear(x - r, y - r, x + r, y + r, near);
		for (int li : near)
		{
			const auto& g = lines[size_t(li)];
			best = std::min(best, PointSegment({x, y}, verts[size_t(g.v1)], verts[size_t(g.v2)]));
		}
	}
	return best;
}

std::vector<std::pair<int, int>> MapGeom::Crossings(size_t maxReport) const
{
	std::vector<std::pair<int, int>> out;
	for (const auto& [cell, list] : grid)
		for (size_t i = 0; i < list.size(); ++i)
			for (size_t j = i + 1; j < list.size(); ++j)
			{
				const auto& a = lines[size_t(list[i])];
				const auto& b = lines[size_t(list[j])];
				if (a.v1 == b.v1 || a.v1 == b.v2 || a.v2 == b.v1 || a.v2 == b.v2) continue;
				if (SegmentsCross(verts[size_t(a.v1)], verts[size_t(a.v2)], verts[size_t(b.v1)], verts[size_t(b.v2)]))
				{
					std::pair<int, int> p{std::min(list[i], list[j]), std::max(list[i], list[j])};
					if (std::find(out.begin(), out.end(), p) == out.end()) out.push_back(p);
					if (out.size() >= maxReport) return out;
				}
			}
	return out;
}

std::vector<int> MapGeom::OpenSectors() const
{
	std::vector<int> open;
	for (size_t s = 0; s < sectors.size(); ++s)
	{
		std::map<int, int> degree;
		for (int li : sectors[s].boundary)
		{
			++degree[lines[size_t(li)].v1];
			++degree[lines[size_t(li)].v2];
		}
		for (const auto& [v, d] : degree)
			if (d % 2)
			{
				open.push_back(int(s));
				break;
			}
	}
	return open;
}

bool MapGeom::InteriorPoint(int s, double minClear, Vec2& out) const
{
	const auto& S = sectors[size_t(s)];
	if (S.boundary.empty()) return false;
	const double cx = (S.minX + S.maxX) / 2, cy = (S.minY + S.maxY) / 2;
	const double step = std::max(8.0, std::min(32.0, std::min(S.maxX - S.minX, S.maxY - S.minY) / 8));
	double best = 1e300;
	bool found = false;
	for (double y = S.minY + step / 2; y < S.maxY; y += step)
		for (double x = S.minX + step / 2; x < S.maxX; x += step)
		{
			const double d = (x - cx) * (x - cx) + (y - cy) * (y - cy);
			if (d >= best || SectorAt(x, y) != s) continue;
			if (Clearance(x, y) < minClear) continue;
			best = d;
			out = {x, y};
			found = true;
		}
	return found;
}

ProgressResult Explore(const MapGeom& g, Vec2 start, const std::vector<KeyLocks>& keys, bool allKeys, const std::set<int>& held)
{
	return ExploreFrom(g, g.SectorAt(start.x, start.y), keys, allKeys, held);
}


ProgressResult ExploreFrom(const MapGeom& g, int startSector, const std::vector<KeyLocks>& keys, bool allKeys, const std::set<int>& held)
{
	ProgressResult r;
	r.keys = held;
	const size_t ns = g.sectors.size();
	r.reached.assign(ns, 0);
	std::vector<char> moved(ns, 0);
	r.startSector = startSector >= 0 && size_t(startSector) < ns ? startSector : -1;
	if (r.startSector < 0) return r;
	// one node per space of each sector
	std::vector<int> base(ns + 1, 0);
	for (size_t s = 0; s < ns; ++s) base[s + 1] = base[s] + int(g.sectors[s].spaces.size());
	std::vector<char> reachedNode(size_t(base[ns]), 0);
	std::vector<std::vector<int>> lineOf(ns);
	for (size_t i = 0; i < g.lines.size(); ++i)
	{
		const auto& l = g.lines[i];
		if (l.front >= 0) lineOf[size_t(l.front)].push_back(int(i));
		if (l.back >= 0 && l.back != l.front) lineOf[size_t(l.back)].push_back(int(i));
	}
	std::map<int, std::vector<int>> tidSector;
	for (const auto& t : g.things)
		if (t.tid) tidSector[t.tid].push_back(g.SectorAt(t.x, t.y));
	std::vector<int> keySector;
	for (const auto& t : g.things) keySector.push_back(-2);
	std::vector<char> done(g.lines.size(), 0);
	auto haveLock = [&](int lock) {
		if (!lock || allKeys) return true;
		for (const auto& k : keys)
			if (r.keys.count(k.type) && std::find(k.locks.begin(), k.locks.end(), lock) != k.locks.end()) return true;
		return false;
	};
	std::deque<std::pair<int, int>> queue;
	auto reach = [&](int s, int i) {
		if (s < 0) return;
		// a death pit is never a way; a solid 3D floor over it is (the pit kills only on its own floor)
		if (g.sectors[size_t(s)].hazard >= 2 && s != r.startSector && g.sectors[size_t(s)].spaces[size_t(i)].onFloor) return;
		const int n = base[size_t(s)] + i;
		if (reachedNode[size_t(n)]) return;
		reachedNode[size_t(n)] = 1;
		r.reached[size_t(s)] = 1;
		queue.push_back({s, i});
	};
	// heights of a space at a line, on the side of sector s
	auto at = [&](const GLine& l, int s, int i, double& floor, double& ceil, bool leaving) {
		const auto& S = g.sectors[size_t(s)];
		const auto& sp = S.spaces[size_t(i)];
		const bool front = l.front == s;
		floor = sp.onFloor ? (front ? l.floorF : l.floorB) : sp.floor;
		ceil = sp.underCeiling ? (front ? l.ceilF : l.ceilB) : sp.ceil;
		if (leaving && i == S.main && S.swimTop > floor) floor = std::min(S.swimTop, ceil - g.passHeight); // out of the water, at the surface
	};
	auto passable = [&](int from, int i, const GLine& l, int to, int j) {
		if (l.blocking || to < 0) return false;
		const auto& T = g.sectors[size_t(to)];
		if ((moved[size_t(to)] && j == T.main) || (moved[size_t(from)] && i == g.sectors[size_t(from)].main)) return true;
		double fa, ca, fb, cb, bottom, unused;
		at(l, from, i, fa, ca, true);
		at(l, from, i, bottom, unused, false);
		at(l, to, j, fb, cb, false);
		const auto& sp = T.spaces[size_t(j)];
		if (sp.ceil - sp.floor < g.passHeight && cb - fb < g.passHeight) return false;
		// in water the player can leave at the surface or along the bottom
		for (const double f : {fa, bottom})
		{
			if (std::min(ca, cb) - std::max(f, fb) < g.passHeight) continue;
			// a step, or a ledge reached by jumping (standing room above it, under both ceilings)
			const double climb = fb - f;
			if (climb <= 24 || (climb <= g.jumpHeight && std::min(ca, cb) - fb >= 56)) return true;
		}
		return false;
	};
	// Line portals (Line_SetPortal, 156) the player crosses (teleport, interactive and linked types, args[2] 1-3), as
	// UZDoom does (src/playsim/portal.cpp): only with a sector behind the line (otherwise the engine makes the portal
	// visual only) and a destination line (args[0], its line id; the first other line with that id). The player walks
	// over the line from its front and comes out in front of the destination line; the sector behind is never entered.
	auto portalDest = [&](int li) {
		const auto& l = g.lines[size_t(li)];
		if (l.special != 156 || l.args[2] < 1 || l.args[2] > 3 || !l.args[0] || l.front < 0 || l.back < 0) return -1;
		for (size_t i = 0; i < g.lines.size(); ++i)
			if (int(i) != li && std::find(g.lines[i].ids.begin(), g.lines[i].ids.end(), l.args[0]) != g.lines[i].ids.end()) return int(i);
		return -1;
	};
	std::vector<int> portalOf(g.lines.size(), -2);
	auto dest = [&](int li) { return portalOf[size_t(li)] == -2 ? (portalOf[size_t(li)] = portalDest(li)) : portalOf[size_t(li)]; };
	auto expand = [&](int s, int i) {
		for (int li : lineOf[size_t(s)])
		{
			const auto& l = g.lines[size_t(li)];
			if (const int d = l.special == 156 ? dest(li) : -1; d >= 0)
			{
				const auto& D = g.lines[size_t(d)];
				const int to = D.front;
				if (l.front != s || to < 0) continue;
				const int j = g.sectors[size_t(to)].main;
				if (reachedNode[size_t(base[size_t(to)] + j)]) continue;
				double fa, ca, fb, cb;
				at(l, s, i, fa, ca, true);
				at(D, to, j, fb, cb, false);
				// a teleport portal aligned to the floors (args[3] 1) puts the player on the floor at the other side;
				// the others keep the height (an interactive portal always does)
				const bool aligned = l.args[2] == 1 && l.args[3] == 1;
				if (aligned)
				{
					if (cb - fb >= g.passHeight) reach(to, j);
				}
				else if (std::min(ca, cb) - std::max(fa, fb) >= g.passHeight)
				{
					const double climb = fb - fa;
					if (climb <= 24 || (climb <= g.jumpHeight && std::min(ca, cb) - fb >= 56)) reach(to, j);
				}
				continue;
			}
			if (l.front < 0 || l.back < 0) continue;
			const int other = l.front == s ? l.back : l.front;
			for (int j = 0; j < int(g.sectors[size_t(other)].spaces.size()); ++j)
				if (!reachedNode[size_t(base[size_t(other)] + j)] && passable(s, i, l, other, j)) reach(other, j);
		}
	};
	reach(r.startSector, g.sectors[size_t(r.startSector)].main);
	for (bool changed = true; changed;)
	{
		changed = false;
		while (!queue.empty())
		{
			const auto [s, i] = queue.front();
			queue.pop_front();
			++r.steps;
			expand(s, i);
		}
		for (size_t ti = 0; ti < g.things.size(); ++ti)
		{
			const auto& t = g.things[ti];
			for (const auto& k : keys)
				if (t.type == k.type && !r.keys.count(k.type))
				{
					if (keySector[ti] == -2) keySector[ti] = g.SectorAt(t.x, t.y);
					const int s = keySector[ti];
					if (s >= 0 && r.reached[size_t(s)])
					{
						r.keys.insert(k.type);
						changed = true;
					}
				}
		}
		for (size_t i = 0; i < g.lines.size(); ++i)
		{
			const auto& l = g.lines[i];
			if (done[i] || !l.special) continue;
			if (!(l.use || l.cross || l.impact)) continue;
			if (!((l.front >= 0 && r.reached[size_t(l.front)]) || (l.back >= 0 && r.reached[size_t(l.back)]))) continue;
			if (!haveLock(l.lock)) continue;
			const auto& info = FindSpecial(l.special);
			done[i] = 1;
			changed = true;
			switch (info.effect)
			{
			case Effect::Door:
			case Effect::Move:
				if (l.args[0] == 0)
				{
					// manual: the sector behind the line (used from its front)
					if (l.back >= 0) moved[size_t(l.back)] = 1;
				}
				else
					for (int s : g.TaggedSectors(l.args[0])) moved[size_t(s)] = 1;
				// spaces next to moved sectors may open
				for (size_t s = 0; s < ns; ++s)
					for (int k = 0; k < int(g.sectors[s].spaces.size()); ++k)
						if (reachedNode[size_t(base[s] + k)]) expand(int(s), k);
				break;
			case Effect::Script:
				// what a script does is not known: it may move any tagged sector of its piece (FASE 1.6, part 2)
				for (size_t s = 0; s < ns; ++s)
					if (!g.sectors[s].ids.empty() && g.sectors[s].acsCopy == l.acsCopy) moved[s] = 1;
				for (size_t s = 0; s < ns; ++s)
					for (int k = 0; k < int(g.sectors[s].spaces.size()); ++k)
						if (reachedNode[size_t(base[s] + k)]) expand(int(s), k);
				break;
			case Effect::Teleport:
			{
				const int tid = info.tidArg >= 0 ? l.args[info.tidArg] : 0;
				const int tag = info.tagArg >= 0 ? l.args[info.tagArg] : 0;
				if (tid)
				{
					auto it = tidSector.find(tid);
					if (it != tidSector.end())
						for (int s : it->second)
							if (s >= 0 && (!tag || std::find(g.sectors[size_t(s)].ids.begin(), g.sectors[size_t(s)].ids.end(), tag) != g.sectors[size_t(s)].ids.end()))
								reach(s, g.sectors[size_t(s)].main);
				}
				else if (tag)
					for (int s : g.TaggedSectors(tag)) reach(s, g.sectors[size_t(s)].main);
				break;
			}
			case Effect::Exit: r.exit = true; break;
			default: break;
			}
		}
		if (!queue.empty()) changed = true;
	}
	return r;
}
}
