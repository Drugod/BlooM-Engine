// SPDX-License-Identifier: GPL-3.0-or-later
#include "prefab.h"
#include "prefab_specials.h"

#include <algorithm>
#include <cmath>
#include <memory>
#include <map>
#include <set>
#include <sstream>
#include <stdexcept>

namespace BloomProc::Prefab
{
namespace
{
constexpr double Pi = 3.14159265358979323846;

const std::set<std::string> AssembledKinds = {"room", "section", "hallway", "junction", "decor", "skybox"};
const std::set<std::string> LaterKinds = {"entrance", "wall", "corner", "window", "stair", "lift", "courtyard", "arena", "landmark", "secret"};

std::string Lower(std::string s)
{
	for (auto& c : s)
		if (c >= 'A' && c <= 'Z') c = char(c - 'A' + 'a');
	return s;
}

std::vector<std::string> SplitList(const std::string& text)
{
	std::vector<std::string> out;
	std::string cur;
	for (char c : text + ",")
	{
		if (c == ',' || c == ' ' || c == ';')
		{
			if (!cur.empty()) out.push_back(Lower(cur));
			cur.clear();
		}
		else
			cur += c;
	}
	return out;
}

std::vector<int> Ids(const Block& b)
{
	std::vector<int> ids;
	if (const int id = b.Int("id", 0)) ids.push_back(id);
	std::istringstream more(b.Str("moreids"));
	int v;
	while (more >> v)
		if (v) ids.push_back(v);
	return ids;
}

struct Checker
{
	Prefab& p;
	void Add(const char* code, bool error, const std::string& message) { p.diags.push_back({code, error, p.id, message}); }
};
}

std::string Join(const std::vector<std::string>& v, const char* sep)
{
	std::string out;
	for (const auto& s : v) out += (out.empty() ? "" : sep) + s;
	return out;
}

int DoomThingClass(int type)
{
	switch (type)
	{
	case 1: case 2: case 3: case 4: case 11: return PlayerStart;
	case 5: case 6: case 13: case 38: case 39: case 40: return Key | Pickup;
	case 7: case 9: case 16: case 58: case 64: case 65: case 66: case 67: case 68: case 69: case 71: case 72: case 84: case 88:
	case 3001: case 3002: case 3003: case 3004: case 3005: case 3006: return Monster;
	case 8: case 17: case 82: case 83: case 2001: case 2002: case 2003: case 2004: case 2005: case 2006: case 2007: case 2008:
	case 2010: case 2011: case 2012: case 2013: case 2014: case 2015: case 2018: case 2019: case 2022: case 2023: case 2024:
	case 2025: case 2026: case 2045: case 2046: case 2047: case 2048: case 2049: return Pickup;
	default: return Decoration;
	}
}

Vec2 Xform::Turn(Vec2 v) const
{
	switch (rot & 3)
	{
	case 1: return {-v.y, v.x};
	case 2: return {-v.x, -v.y};
	case 3: return {v.y, -v.x};
	default: return v;
	}
}

Vec2 Xform::Apply(Vec2 p) const
{
	const Vec2 r = Turn(p);
	return {r.x + dx, r.y + dy};
}

Prefab MakePrefab(const std::string& source, const std::string& map, const std::string& textmap, const PrefabEnv& env,
	const std::vector<uint8_t>* behavior)
{
	Prefab p;
	p.source = source;
	p.map = map;
	p.id = source + ":" + map;
	p.hash = Fnv1a(textmap.data(), textmap.size());
	Checker c{p};
	if (behavior && !behavior->empty())
	{
		p.behavior = std::make_shared<const std::vector<uint8_t>>(*behavior);
		p.hash = Fnv1a(behavior->data(), behavior->size(), p.hash);
		p.acs = ReadAcsObject(*behavior);
		if (!p.acs.ok) c.Add("BadBehavior", true, "BEHAVIOR: " + p.acs.error);
	}
	try
	{
		p.doc = ParseUdmf(textmap);
	}
	catch (const std::exception& e)
	{
		c.Add("ParseError", true, e.what());
		return p;
	}
	if (p.doc.ns != "zdoom" && p.doc.ns != "gzdoom") c.Add("BadNamespace", true, "namespace \"" + p.doc.ns + "\" (zdoom expected)");
	// "sideback = -1" is the UDMF default written out (some tools do): a line without a back side.
	// Everything below tells one-sided lines by the absence of the field.
	for (auto& l : p.doc.lines)
		if (l.Has("sideback") && l.Int("sideback", -1) < 0) l.Erase("sideback");

	// markers
	int infos = 0;
	std::vector<Block> kept;
	for (auto& t : p.doc.things)
	{
		const int type = t.Int("type");
		const Vec2 at{t.Num("x"), t.Num("y")};
		if (type == InfoThing)
		{
			++infos;
			p.anchor = at;
			p.kind = Lower(t.Str("user_kind"));
			p.zone = Lower(t.Str("user_zone", "neutral"));
			p.role = Lower(t.Str("user_role", "any"));
			p.targets = SplitList(t.Str("user_target", "any"));
			p.weight = t.Num("user_weight", 1);
			p.minLevel = t.Int("user_minlevel", 1);
			p.maxLevel = t.Int("user_maxlevel", 99);
			p.keepThings = t.Flag("user_keepthings");
			p.noRotate = t.Flag("user_norotate");
			p.size = t.Num("user_size", 0);
			continue;
		}
		if (type == SlotThing)
		{
			Slot s;
			s.p = at;
			s.angle = t.Int("angle");
			s.place = Lower(t.Str("user_place", "floor"));
			s.size = t.Num("user_size", 32);
			s.zone = Lower(t.Str("user_zone"));
			if (s.place != "floor" && s.place != "wall" && s.place != "ceiling") c.Add("BadSlot", true, "user_place \"" + s.place + "\"");
			p.slots.push_back(s);
			continue;
		}
		if (type == SpotThing)
		{
			Spot s;
			s.p = at;
			s.angle = t.Int("angle");
			s.kind = Lower(t.Str("user_spot"));
			s.count = std::max(1, t.Int("user_count", 1));
			if (s.kind != "start" && s.kind != "key" && s.kind != "monster" && s.kind != "item") c.Add("BadSpot", true, "user_spot \"" + s.kind + "\"");
			p.spots.push_back(s);
			continue;
		}
		kept.push_back(std::move(t));
	}
	p.doc.things = std::move(kept);
	if (infos != 1) c.Add("NoInfo", true, infos ? "more than one UZBPrefabInfo (32740)" : "no UZBPrefabInfo (32740)");
	if (AssembledKinds.count(p.kind)) {}
	else if (LaterKinds.count(p.kind)) c.Add("LaterKind", false, "user_kind \"" + p.kind + "\" is not assembled by version 1");
	else if (infos == 1) c.Add("BadKind", true, "user_kind \"" + p.kind + "\"");
	if (p.zone.empty() || p.zone.find_first_of(", ") != std::string::npos) c.Add("BadZone", true, "user_zone \"" + p.zone + "\"");
	if (!(p.weight > 0)) c.Add("BadKind", true, "user_weight must be greater than 0");
	if (p.role != "start" && p.role != "exit" && p.role != "any") c.Add("BadKind", true, "user_role \"" + p.role + "\"");

	// bounds and segments
	p.geometry = !p.doc.lines.empty();
	p.minX = p.minY = 1e18;
	p.maxX = p.maxY = -1e18;
	auto grow = [&](double x, double y) {
		p.minX = std::min(p.minX, x);
		p.maxX = std::max(p.maxX, x);
		p.minY = std::min(p.minY, y);
		p.maxY = std::max(p.maxY, y);
	};
	for (const auto& v : p.doc.vertices) grow(v.Num("x"), v.Num("y"));
	for (const auto& t : p.doc.things) grow(t.Num("x"), t.Num("y"));
	if (p.minX > p.maxX) p.minX = p.maxX = p.minY = p.maxY = 0;

	const MapGeom g(p.doc, env.crouch ? 28 : 56, env.jump);
	// references inside the prefab
	std::set<int> tags, lineIds, tids;
	for (const auto& s : p.doc.sectors)
		for (int id : Ids(s)) tags.insert(id);
	for (const auto& l : p.doc.lines)
		for (int id : Ids(l)) lineIds.insert(id);
	for (const auto& t : p.doc.things)
		if (const int id = t.Int("id")) tids.insert(id);
	// polyobjects (FASE 1.6, part 2): the number is the angle of the anchor (9300) and of the start spot (9301-9303)
	std::map<int, int> polyAnchors, polySpots;
	std::set<int> polys;
	for (const auto& t : p.doc.things)
	{
		const int type = t.Int("type");
		if (type == 9300) ++polyAnchors[t.Int("angle")];
		if (type >= 9301 && type <= 9303) ++polySpots[t.Int("angle")];
		if (type >= 9300 && type <= 9303) polys.insert(t.Int("angle"));
	}
	auto checkSpecial = [&](const Block& b, const std::string& where) {
		const int special = b.Int("special");
		if (!special) return;
		const auto& info = FindSpecial(special);
		if (info.support != Support::Yes)
		{
			c.Add("UnsupportedSpecial", true, where + ": special " + std::to_string(special) + " (" + SupportName(info.support) + ")");
			return;
		}
		for (int a = 0; a < 5; ++a)
		{
			const int v = b.Int("arg" + std::to_string(a));
			if (!v) continue;
			const Ref r = info.args[a];
			if (r == Ref::Script) continue; // below
			const bool ok = r == Ref::None || (r == Ref::Tag && tags.count(v)) || (r == Ref::Line && lineIds.count(v)) || (r == Ref::Tid && tids.count(v)) ||
				(r == Ref::Poly && polys.count(v));
			if (!ok)
				c.Add("DanglingReference", true,
					where + ": special " + std::to_string(special) + " arg" + std::to_string(a) + " = " + std::to_string(v) + " has no " +
						(r == Ref::Tag ? "sector tag" : r == Ref::Line ? "line id" : r == Ref::Poly ? "polyobject" : "thing id") + " in the prefab");
		}
		// a script of the piece (FASE 1.6, part 2): by number, or by name in arg0str
		if (info.args[0] == Ref::Script)
		{
			const bool named = b.Has("arg0str");
			const std::string what = named ? "script \"" + b.Str("arg0str") + "\"" : "script " + std::to_string(b.Int("arg0"));
			if (!p.HasScripts())
				c.Add("ScriptMissing", true, where + ": special " + std::to_string(special) + " runs " + what + ", but the piece has no compiled scripts (BEHAVIOR)");
			else if (named ? !p.acs.Find(b.Str("arg0str")) : !p.acs.Find(b.Int("arg0")))
				c.Add("ScriptMissing", true, where + ": special " + std::to_string(special) + " runs " + what + ", which is not in the BEHAVIOR of the piece");
			if (info.mapArg >= 0 && b.Int("arg" + std::to_string(info.mapArg)))
				c.Add("ScriptOtherMap", true,
					where + ": special " + std::to_string(special) + " runs a script of map " + std::to_string(b.Int("arg" + std::to_string(info.mapArg))) +
						"; a piece runs only its own scripts (map 0)");
		}
		const int lock = b.Int("locknumber", 0) ? b.Int("locknumber", 0) : info.lockArg >= 0 ? b.Int("arg" + std::to_string(info.lockArg)) : 0;
		if (lock) c.Add("UnsupportedSpecial", true, where + ": locked special (lock " + std::to_string(lock) + "); the assembler places locks and keys");
		if (b.Has("arg0str") && info.args[0] != Ref::Script) c.Add("UnsupportedSpecial", true, where + ": arg0str (named ACS script)");
		if (info.effect == Effect::Exit) p.hasExit = true;
	};
	for (size_t i = 0; i < p.doc.lines.size(); ++i) checkSpecial(p.doc.lines[i], "line " + std::to_string(i));
	// a player start the author left (since 2026-12-05) is where the player begins, as a start spot, when the piece
	// has no start spot of its own: the first one of player 1, else the first of any player; it is removed all the same
	const bool ownStart = std::any_of(p.spots.begin(), p.spots.end(), [](const Spot& s) { return s.kind == "start"; });
	int startThing = -1;
	for (size_t i = 0; i < p.doc.things.size(); ++i)
	{
		const auto& t = p.doc.things[i];
		const int type = t.Int("type");
		checkSpecial(t, "thing " + std::to_string(i));
		if (type >= 9070 && type <= 9075) c.Add("UnsupportedThing", true, "thing " + std::to_string(i) + ": type " + std::to_string(type) + " (camera path)");
		// SkyPicker: the SkyViewpoint of its sector, by thing id (0: the sky of the map)
		if (type == 9081 && t.Int("arg0") && !tids.count(t.Int("arg0")))
			c.Add("DanglingReference", true, "thing " + std::to_string(i) + ": SkyPicker arg0 = " + std::to_string(t.Int("arg0")) + " has no thing id in the prefab");
		const int cls = env.classify ? env.classify(type) : Decoration;
		if (cls & PlayerStart)
		{
			if (!ownStart && (startThing < 0 || (type == 1 && p.doc.things[size_t(startThing)].Int("type") != 1))) startThing = int(i);
			c.Add("RemovedThing", false, "thing " + std::to_string(i) + ": player start removed" + std::string(ownStart ? " (the start spot is used)" : " (its place is the start)"));
		}
		else if (cls & Key) c.Add("RemovedThing", false, "thing " + std::to_string(i) + ": key removed (the assembler places keys)");
	}
	if (startThing >= 0)
	{
		const auto& t = p.doc.things[size_t(startThing)];
		Spot s;
		s.p = {t.Num("x"), t.Num("y")};
		s.angle = t.Int("angle");
		s.kind = "start";
		p.spots.push_back(s);
	}
	// An exit the player only triggers by walking over it (since 2026-12-05): the centre of the player (a square of
	// 32 x 32) has to get onto the line somewhere, so a wall closer than 16 units all along it (a line squeezed between
	// a ledge and a pillar) makes it an exit that never fires. Walls here: one-sided lines and lines that block players.
	for (size_t i = 0; i < p.doc.lines.size(); ++i)
	{
		const Block& L = p.doc.lines[i];
		const int special = L.Int("special");
		if (!special || FindSpecial(special).effect != Effect::Exit) continue;
		if (!L.Flag("playercross") || L.Flag("playeruse") || L.Flag("playerpush") || L.Flag("impact")) continue;
		auto at = [&](long v) { return Vec2{p.doc.vertices[size_t(v)].Num("x"), p.doc.vertices[size_t(v)].Num("y")}; };
		const long v1 = L.Int("v1", -1), v2 = L.Int("v2", -1);
		if (v1 < 0 || v2 < 0 || size_t(v1) >= p.doc.vertices.size() || size_t(v2) >= p.doc.vertices.size()) continue;
		const Vec2 a = at(v1), b = at(v2);
		const double len = std::hypot(b.x - a.x, b.y - a.y);
		// a segment through the open square around q (half side r)
		auto hits = [](Vec2 q, double r, Vec2 s0, Vec2 s1) {
			double t0 = 0, t1 = 1;
			const double dx = s1.x - s0.x, dy = s1.y - s0.y;
			const double P[4] = {-dx, dx, -dy, dy}, Q[4] = {s0.x - (q.x - r), (q.x + r) - s0.x, s0.y - (q.y - r), (q.y + r) - s0.y};
			for (int k = 0; k < 4; ++k)
			{
				if (std::fabs(P[k]) < 1e-12)
				{
					if (Q[k] <= 0) return false;
					continue;
				}
				const double t = Q[k] / P[k];
				if (P[k] < 0) t0 = std::max(t0, t);
				else t1 = std::min(t1, t);
				if (t0 >= t1) return false;
			}
			return true;
		};
		bool free = false;
		const int steps = std::max(1, int(std::ceil(len)));
		for (int k = 0; k <= steps && !free; ++k)
		{
			const double u = double(k) / steps;
			const Vec2 q{a.x + (b.x - a.x) * u, a.y + (b.y - a.y) * u};
			bool blocked = false;
			for (size_t j = 0; j < p.doc.lines.size() && !blocked; ++j)
			{
				if (j == i) continue;
				const Block& W = p.doc.lines[j];
				const bool wall = W.Int("sideback", -1) < 0 || W.Flag("blocking") || W.Flag("blockplayers") || W.Flag("blockeverything");
				if (!wall) continue;
				const long w1 = W.Int("v1", -1), w2 = W.Int("v2", -1);
				if (w1 < 0 || w2 < 0 || size_t(w1) >= p.doc.vertices.size() || size_t(w2) >= p.doc.vertices.size()) continue;
				blocked = hits(q, 16 - 0.01, at(w1), at(w2));
			}
			free = !blocked;
		}
		if (!free)
			c.Add("BlockedExit", true, "line " + std::to_string(i) + ": an exit the player walks over, but a wall closer than 16 units all along it keeps the player off it (make it a use line, or move it)");
	}

	// connectors: the marked walls; marked walls one after another in a straight
	// row (a wall cut in pieces by the sectors behind it, a step) are one connector,
	// when their floors are at most 24 apart, a step the player climbs (since
	// 2026-12-05: a ledge and the pit below it on one wall are two connectors)
	std::vector<int> marked;
	std::set<int> doors;
	for (size_t i = 0; i < p.doc.lines.size(); ++i)
	{
		const auto& l = p.doc.lines[i];
		if (!l.Has("user_conn")) continue;
		const std::string type = Lower(l.Str("user_conn"));
		const std::string where = "connector line " + std::to_string(i);
		if (type != "open" && type != "door")
		{
			c.Add("BadConnector", true, where + ": user_conn \"" + type + "\" (open or door)");
			continue;
		}
		const auto& gl = g.lines[i];
		if (l.Has("sideback")) c.Add("BadConnector", true, where + " has two sides");
		if (gl.front < 0)
		{
			c.Add("BadConnector", true, where + " has no front sector");
			continue;
		}
		if (gl.special) c.Add("ConnectorSpecial", false, where + " has a special (it is removed where the joint opens)");
		if (l.Has("sideback")) continue;
		marked.push_back(int(i));
		if (type == "door") doors.insert(int(i));
	}
	std::vector<std::vector<int>> rows;
	{
		auto unit = [&](int i) {
			const Vec2 a = g.verts[size_t(g.lines[size_t(i)].v1)], b = g.verts[size_t(g.lines[size_t(i)].v2)];
			const double d = std::max(1e-9, std::hypot(b.x - a.x, b.y - a.y));
			return Vec2{(b.x - a.x) / d, (b.y - a.y) / d};
		};
		std::map<int, std::vector<int>> starting; // vertex -> marked lines that start there
		for (int i : marked) starting[g.lines[size_t(i)].v1].push_back(i);
		std::map<int, int> next;
		std::set<int> hasPrev;
		for (int i : marked)
		{
			const Vec2 u = unit(i);
			for (int j : starting[g.lines[size_t(i)].v2])
			{
				const Vec2 w = unit(j);
				if (j == i || hasPrev.count(j) || std::fabs(u.x * w.y - u.y * w.x) > 1e-3 || u.x * w.x + u.y * w.y <= 0) continue;
				if (std::fabs(g.lines[size_t(i)].floorF - g.lines[size_t(j)].floorF) > 24) continue;
				next[i] = j;
				hasPrev.insert(j);
				break;
			}
		}
		for (int i : marked)
		{
			if (hasPrev.count(i)) continue;
			std::vector<int> row{i};
			for (auto it = next.find(i); it != next.end() && row.size() <= marked.size(); it = next.find(row.back())) row.push_back(it->second);
			rows.push_back(std::move(row));
		}
	}
	for (const auto& row : rows)
	{
		Connector k;
		k.lines = row;
		k.door = std::any_of(row.begin(), row.end(), [&](int i) { return doors.count(i) > 0; });
		k.a = g.verts[size_t(g.lines[size_t(row.front())].v1)];
		k.b = g.verts[size_t(g.lines[size_t(row.back())].v2)];
		k.len = std::hypot(k.b.x - k.a.x, k.b.y - k.a.y);
		if (k.len < 1) continue;
		// the piece at the middle gives the sector, the heights and the wall
		{
			double along = 0;
			k.line = row.front();
			for (int i : row)
			{
				const Vec2 a = g.verts[size_t(g.lines[size_t(i)].v1)], b = g.verts[size_t(g.lines[size_t(i)].v2)];
				const double len = std::hypot(b.x - a.x, b.y - a.y);
				if (along + len >= k.len / 2)
				{
					k.line = i;
					break;
				}
				along += len;
			}
		}
		const size_t i = size_t(k.line);
		const auto& l = p.doc.lines[i];
		const auto& gl = g.lines[i];
		const std::string where = "connector line " + std::to_string(i);
		if (k.len < 32) c.Add("NarrowConnector", false, where + ": length " + FormatNumber(k.len) + " (under 32: the player does not fit, the connector is not used)");
		else if (k.len < 64) c.Add("NarrowConnector", false, where + ": length " + FormatNumber(k.len) + " (under 64: a narrow joint)");
		else if (k.len > 512) c.Add("WideConnector", false, where + ": length " + FormatNumber(k.len) + " (over 512: a wide connector)");
		k.n = {-(k.b.y - k.a.y) / k.len, (k.b.x - k.a.x) / k.len};
		k.axis = k.a.x == k.b.x || k.a.y == k.b.y;
		k.sector = gl.front;
		// where the player stands at the connector: on a solid 3D floor that
		// covers the sector floor, if there is one
		{
			const auto& S = g.sectors[size_t(k.sector)];
			const auto& sp = S.spaces[size_t(S.main)];
			k.floor = sp.floor;
			k.ceil = sp.ceil;
		}
		// headroom: under the passage height nobody gets through; under 72 the joint is low (crouching under 56): a warning
		if (k.ceil - k.floor < g.passHeight)
			c.Add("LowConnector", false, where + ": headroom " + FormatNumber(k.ceil - k.floor) + " (under " + FormatNumber(g.passHeight) + ": nobody gets through, the connector is not used)");
		else if (k.ceil - k.floor < 72)
			c.Add("LowConnector", false, where + ": headroom " + FormatNumber(k.ceil - k.floor) + " (under 72" + (k.ceil - k.floor < 56 ? ", the player crouches)" : ")"));
		// a deadly sector kills on its own floor only: with a solid 3D floor the connector stands on it; without one the
		// author decides (the joint is at the floor of the sector), with a warning
		if (g.sectors[size_t(k.sector)].hazard >= 2 && g.sectors[size_t(k.sector)].spaces[size_t(g.sectors[size_t(k.sector)].main)].onFloor)
			c.Add("DeadlyConnector", false, where + ": in front of a sector that kills (Damage_InstantDeath) with no solid 3D floor to walk on");
		const int side = l.Int("sidefront", -1);
		k.wall = side >= 0 && size_t(side) < p.doc.sides.size() ? p.doc.sides[size_t(side)].Str("texturemiddle", "-") : "-";
		// the wall the connector continues gives the texture of the joint (a cut edge of Prefab Forge carries a
		// stand-in texture)
		{
			const std::set<int> markedSet(marked.begin(), marked.end());
			// past the other connectors and the cut edges, which are no walls of the map either
			const WallSource src = FindWallSource(p.doc, row.front(),
				[&](int i) { return markedSet.count(i) > 0 || p.doc.lines[size_t(i)].Flag("user_cut"); });
			const long s2 = src.line >= 0 ? p.doc.lines[size_t(src.line)].Int("sidefront", -1) : -1;
			if (s2 >= 0 && size_t(s2) < p.doc.sides.size() && p.doc.sides[size_t(s2)].Str("texturemiddle", "-") != "-")
				k.wall = p.doc.sides[size_t(s2)].Str("texturemiddle", "-");
		}
		// nothing within 32 units outside the connector
		const Vec2 d{(k.b.x - k.a.x) / k.len, (k.b.y - k.a.y) / k.len};
		auto local = [&](Vec2 q) { return Vec2{(q.x - k.a.x) * d.x + (q.y - k.a.y) * d.y, (q.x - k.a.x) * k.n.x + (q.y - k.a.y) * k.n.y}; };
		// the strip outside the connector, including its ends: a line there
		// (a recess wall, for instance) would meet the joint
		bool clear = true;
		for (size_t j = 0; j < g.lines.size(); ++j)
		{
			if (std::find(row.begin(), row.end(), int(j)) != row.end()) continue;
			const Vec2 p0 = local(g.verts[size_t(g.lines[j].v1)]), p1 = local(g.verts[size_t(g.lines[j].v2)]);
			// Liang-Barsky clip against u in [-0.25, len + 0.25], v in [0.5, 32]
			double t0 = 0, t1 = 1;
			const double du = p1.x - p0.x, dv = p1.y - p0.y;
			bool hit = true;
			for (const auto& [p, q] : {std::pair{-du, p0.x + 0.25}, std::pair{du, k.len + 0.25 - p0.x}, std::pair{-dv, p0.y - 0.5}, std::pair{dv, 32 - p0.y}})
			{
				if (p == 0)
				{
					if (q < 0) hit = false;
					continue;
				}
				const double t = q / p;
				if (p < 0) t0 = std::max(t0, t);
				else t1 = std::min(t1, t);
			}
			hit = hit && t0 <= t1;
			if (hit)
			{
				c.Add("CrowdedConnector", false, where + ": line " + std::to_string(j) + " lies within 32 units outside the connector (if the joint meets it, the assembler tries another way)");
				clear = false;
				break;
			}
		}
		(void)clear;
		if (k.len >= 32 && k.ceil - k.floor >= g.passHeight) p.conns.push_back(k);
	}

	// control sectors: the front of a control special (3D floor, transfer of
	// heights or light, plane copy) and joined to no other sector
	{
		std::set<int> controls;
		for (const auto& l : g.lines)
			if (l.front >= 0 && (l.special == 160 || l.special == 209 || l.special == 210 || l.special == 211 || l.special == 50 || l.special == 118))
				controls.insert(l.front);
		for (const auto& l : g.lines)
			if (l.front >= 0 && l.back >= 0 && l.front != l.back) controls.erase(l.front), controls.erase(l.back);
		// a sector the player can stand in is part of the room, whatever its lines carry
		for (const auto& k : p.conns)
		{
			const auto reach = ExploreFrom(g, k.sector, {}, true);
			for (auto it = controls.begin(); it != controls.end();) it = reach.reached[size_t(*it)] ? controls.erase(it) : std::next(it);
		}
		// a control sector sharing a vertex with the room is not apart from it
		std::set<int> roomVerts;
		for (const auto& l : g.lines)
			if (!controls.count(l.front)) roomVerts.insert(l.v1), roomVerts.insert(l.v2);
		for (const auto& l : g.lines)
			if (controls.count(l.front) && (roomVerts.count(l.v1) || roomVerts.count(l.v2))) controls.erase(l.front);
		std::set<int> verts;
		for (const auto& l : g.lines)
			if (controls.count(l.front)) verts.insert(l.v1), verts.insert(l.v2);
		p.controlSectors.assign(controls.begin(), controls.end());
		p.controlVertices.assign(verts.begin(), verts.end());
	}
	for (const auto& l : g.lines)
	{
		if (l.front >= 0 && std::binary_search(p.controlSectors.begin(), p.controlSectors.end(), l.front) && l.back < 0) continue;
		p.segments.push_back({g.verts[size_t(l.v1)], g.verts[size_t(l.v2)]});
		if (l.back < 0) p.outline.push_back(p.segments.back());
	}

	// kinds
	if (p.IsRoom() && p.conns.empty()) c.Add("NoConnector", true, "a " + p.kind + " needs at least one connector");
	if (p.IsLink() && p.conns.size() < 2) c.Add("NoConnector", true, "a " + p.kind + " needs at least two connectors");
	if (p.IsDecor() && !p.conns.empty()) c.Add("BadConnector", true, "decor has no connectors");
	if (p.IsDecor() && !p.geometry && p.doc.things.empty()) c.Add("BadKind", true, "decor without geometry or things");
	if (p.role == "exit" && !p.hasExit) c.Add("BadKind", true, "user_role \"exit\" without an exit special (Exit_Normal...)");
	if (p.IsSkybox())
	{
		// the scene the sky shows: a SkyViewpoint (its camera), no way in
		int cameras = 0;
		for (const auto& t : p.doc.things) cameras += t.Int("type") == SkyViewpointThing;
		if (!p.conns.empty()) c.Add("BadConnector", true, "a skybox has no connectors (it is placed apart from the map)");
		if (!p.geometry) c.Add("BadKind", true, "a skybox without sectors");
		if (!cameras) c.Add("NoSkyViewpoint", true, "a skybox needs a SkyViewpoint (thing 9080): the point from which the sky sees the scene");
		if (cameras > 1) c.Add("NoSkyViewpoint", false, std::to_string(cameras) + " SkyViewpoints (9080): the first one is used");
		if (p.hasExit) c.Add("BadKind", true, "a skybox with an exit special");
	}
	if (p.IsDecor() && p.size <= 0)
	{
		double r = 16;
		for (const auto& v : p.doc.vertices) r = std::max(r, std::hypot(v.Num("x") - p.anchor.x, v.Num("y") - p.anchor.y));
		for (const auto& t : p.doc.things) r = std::max(r, std::hypot(t.Num("x") - p.anchor.x, t.Num("y") - p.anchor.y) + 16);
		p.size = r;
	}

	for (int s : g.OpenSectors()) c.Add("OpenSector", false, "sector " + std::to_string(s) + " has an open contour");
	for (const auto& [a, b] : g.Crossings(4))
		c.Add("BadGeometry", true, "lines " + std::to_string(a) + " and " + std::to_string(b) + " cross");

	// Connector groups (2026-12-04; before, every connector had to reach every other one): connectors that reach one
	// another both ways are one group. The player gets in by a connector and can use the connectors of its group; the
	// assembler joins the other groups to a connector of the piece by a portal (a warning, ConnectorGroups; since
	// recipe 10 of the assembler always within the piece). Every spot and the exit must be reachable from some
	// connector.
	if ((p.IsRoom() || p.IsLink()) && !p.conns.empty())
	{
		const size_t n = p.conns.size();
		std::vector<ProgressResult> from;
		for (const auto& k : p.conns) from.push_back(ExploreFrom(g, k.sector, {}));
		auto reaches = [&](size_t a, size_t b) { return from[a].startSector >= 0 && from[a].reached[size_t(p.conns[b].sector)]; };
		std::vector<int> group(n, -1);
		int groups = 0;
		for (size_t i = 0; i < n; ++i)
		{
			if (group[i] >= 0) continue;
			group[i] = groups;
			for (size_t j = i + 1; j < n; ++j)
				if (group[j] < 0 && reaches(i, j) && reaches(j, i)) group[j] = groups;
			++groups;
		}
		p.groups = groups;
		for (size_t k = 0; k < n; ++k)
		{
			p.conns[k].group = group[k];
			p.conns[k].exit = from[k].exit;
		}
		if (groups > 1)
		{
			std::string list;
			for (int x = 0; x < groups; ++x)
			{
				list += x ? " | " : "";
				bool first = true;
				for (size_t k = 0; k < n; ++k)
					if (group[k] == x) list += (first ? "" : ", ") + std::to_string(p.conns[k].line), first = false;
			}
			c.Add("ConnectorGroups", false, std::to_string(groups) + " groups of connectors that do not reach one another (lines " + list +
				"): the player gets in by one group; the assembler joins the others to the piece by portals");
		}
		// reached from some connector
		std::vector<char> any(g.sectors.size(), 0);
		bool exit = false;
		for (const auto& r : from)
		{
			if (r.startSector < 0) continue;
			for (size_t s = 0; s < any.size(); ++s) any[s] |= r.reached[s];
			exit = exit || r.exit;
		}
		for (size_t k = 0; k < n; ++k)
			if (from[k].startSector < 0) c.Add("Unreachable", true, "no sector in front of connector line " + std::to_string(p.conns[k].line));
		for (size_t k = 0; k < p.spots.size(); ++k)
		{
			const int s = g.SectorAt(p.spots[k].p.x, p.spots[k].p.y);
			if (s < 0 || !any[size_t(s)]) c.Add("Unreachable", true, p.spots[k].kind + " spot " + std::to_string(k) + " is not reachable");
		}
		if (p.hasExit && !exit) c.Add("Unreachable", true, "the exit is not reachable");
		// a room most of which the player never enters is a poor room
		double total = 0, reached = 0;
		for (size_t s = 0; s < g.sectors.size(); ++s)
		{
			total += g.sectors[s].area;
			if (any[s]) reached += g.sectors[s].area;
		}
		// where the player may start: the biggest reachable sector with room, from which every connector of a group
		// is reachable (no drop it cannot leave) and which that group reaches; the group with most connectors
		{
			std::vector<int> list;
			for (size_t s = 0; s < g.sectors.size(); ++s)
				if (any[s] && !g.sectors[s].hazard && g.sectors[s].ceil - g.sectors[s].floor >= 56) list.push_back(int(s));
			std::stable_sort(list.begin(), list.end(), [&](int a, int b) { return g.sectors[size_t(a)].area > g.sectors[size_t(b)].area; });
			int tried = 0;
			for (int s : list)
			{
				Vec2 q;
				if (!g.InteriorPoint(s, 24, q)) continue;
				if (++tried > 12) break;
				const auto back = ExploreFrom(g, s, {});
				int best = -1, bestSize = 0;
				for (int x = 0; x < groups; ++x)
				{
					bool all = true, in = false;
					int size = 0;
					for (size_t k = 0; k < n; ++k)
						if (group[k] == x)
						{
							++size;
							all = all && back.reached[size_t(p.conns[k].sector)];
							in = in || (from[k].startSector >= 0 && from[k].reached[size_t(s)]);
						}
					if (all && in && size > bestSize) best = x, bestSize = size;
				}
				if (best < 0) continue;
				p.startPoint = q;
				p.startable = true;
				p.startGroup = best;
				break;
			}
			// the start spot the author placed (the assembler puts the player there): its group
			for (const auto& sp : p.spots)
			{
				if (sp.kind != "start") continue;
				const int s = g.SectorAt(sp.p.x, sp.p.y);
				if (s < 0) break;
				const auto back = ExploreFrom(g, s, {});
				for (size_t k = 0; k < n; ++k)
					if (back.reached[size_t(p.conns[k].sector)] && from[k].startSector >= 0 && from[k].reached[size_t(s)])
					{
						p.startGroup = group[k];
						break;
					}
				break;
			}
		}
		// groups that can never be joined (2026-12-05, asked by the user): since recipe 10 the assembler places a piece
		// with several groups only where every other group gets joined by a portal to a free connector of the piece.
		// The same rules as Builder::TryPortal: a portal connector is open, of one line and 32 wide; the pair has 72 of
		// headroom (the common one on one floor, each its own on two floors) and 48 of width when the widths differ.
		// Tried from every way in (each connector 32 wide as the joint, and the start group with none taken and one
		// left free to grow); groups joined one by one, each freeing its other connectors. No way in joins them all:
		// the piece is never placed (UnjoinableGroups, a warning).
		// The room behind (2026-12-06, asked by the user): the small sector behind each portal connector (48 deep,
		// Builder::PortalSpace) must be clear of the lines of the piece itself and of the sectors behind the portals
		// made before, and the two of a portal apart. What other pieces leave free depends on the place and is not
		// checked here (the mass test counts it per piece). When only the room behind is missing, the message says so.
		if (groups > 1)
		{
			auto portal = [&](const Connector& k) { return !k.door && k.lines.size() <= 1 && k.len >= 32; };
			auto pair = [&](const Connector& k, const Connector& e) {
				if (!portal(k) || !portal(e)) return false;
				const bool sameFloor = std::fabs(k.floor - e.floor) <= 0.01, sameWidth = std::fabs(k.len - e.len) <= 2;
				if (sameFloor ? std::min(k.ceil, e.ceil) - k.floor < 72 : std::min(k.ceil - k.floor, e.ceil - e.floor) < 72) return false;
				return sameWidth || std::min(k.len, e.len) >= 48;
			};
			// the middle line of the sector behind a portal connector, w wide (as Builder::PortalSpace)
			constexpr double depth = 48; // Builder's PortalDepth
			auto behind = [](const Connector& k, double w, Vec2& c0, Vec2& c1) {
				const double dx = (k.b.x - k.a.x) / k.len, dy = (k.b.y - k.a.y) / k.len;
				const double mx = (k.a.x + k.b.x) / 2 + k.n.x * depth / 2, my = (k.a.y + k.b.y) / 2 + k.n.y * depth / 2;
				c0 = {mx - dx * w / 2, my - dy * w / 2};
				c1 = {mx + dx * w / 2, my + dy * w / 2};
			};
			using Segs = std::vector<std::pair<Vec2, Vec2>>;
			auto clear = [&](Vec2 c0, Vec2 c1, const Segs& made) {
				for (const auto& [a, b] : p.segments)
					if (SegmentDistance(c0, c1, a, b) < depth / 2 - 0.5) return false;
				for (const auto& [a, b] : made)
					if (SegmentDistance(c0, c1, a, b) < depth / 2 - 0.5) return false;
				return true;
			};
			// room behind both connectors of a portal; when there is, the walls of both sectors are kept (as
			// Builder::AddPortalToGrid) for the portals that come after
			auto room = [&](const Connector& k, const Connector& e, Segs& made) {
				const double w = std::min(k.len, e.len);
				Vec2 k0, k1, e0, e1;
				behind(k, w, k0, k1);
				behind(e, w, e0, e1);
				if (!clear(k0, k1, made) || !clear(e0, e1, made) || SegmentDistance(k0, k1, e0, e1) < depth + 1) return false;
				for (const Connector* q : {&k, &e})
				{
					const double dx = (q->b.x - q->a.x) / q->len, dy = (q->b.y - q->a.y) / q->len;
					const double mx = (q->a.x + q->b.x) / 2, my = (q->a.y + q->b.y) / 2;
					const Vec2 u1{mx - dx * w / 2, my - dy * w / 2}, u2{mx + dx * w / 2, my + dy * w / 2};
					const Vec2 q1{u1.x + q->n.x * depth, u1.y + q->n.y * depth}, q2{u2.x + q->n.x * depth, u2.y + q->n.y * depth};
					made.push_back({u1, q1});
					made.push_back({q1, q2});
					made.push_back({q2, u2});
				}
				return true;
			};
			auto joins = [&](int entry, int taken, bool grow, bool space) {
				std::vector<char> open(n, 0), linked(size_t(groups), 0);
				Segs made;
				linked[size_t(entry)] = 1;
				for (size_t k = 0; k < n; ++k) open[k] = group[k] == entry && int(k) != taken;
				for (bool more = true; more;)
				{
					more = false;
					for (int x = 0; x < groups; ++x)
					{
						if (linked[size_t(x)]) continue;
						for (size_t k = 0; k < n && !linked[size_t(x)]; ++k)
						{
							if (group[k] != x) continue;
							for (size_t e = 0; e < n; ++e)
								if (open[e] && pair(p.conns[k], p.conns[e]) && (!space || room(p.conns[k], p.conns[e], made)))
								{
									linked[size_t(x)] = 1;
									open[e] = 0;
									for (size_t k2 = 0; k2 < n; ++k2)
										if (group[k2] == x && k2 != k) open[k2] = 1;
									more = true;
									break;
								}
						}
					}
				}
				// as the start room, a connector left free for the map to grow
				return std::all_of(linked.begin(), linked.end(), [](char v) { return v != 0; }) && (!grow || std::count(open.begin(), open.end(), 1) > 0);
			};
			auto anyWay = [&](bool space) {
				if (p.startable && joins(p.startGroup, -1, true, space)) return true;
				for (size_t k = 0; k < n; ++k)
					if (p.conns[k].len >= 32 && (!p.hasExit || p.conns[k].exit) && joins(group[k], int(k), false, space)) return true;
				return false;
			};
			if (!anyWay(false))
				c.Add("UnjoinableGroups", false,
					"the groups of connectors cannot be joined to one another by portals, whichever connector the player comes in by: the assembler never "
					"places this piece (each group needs an open connector of one line, and the group the player comes in by one free besides the joint; "
					"72 of headroom, 48 wide when the widths differ)");
			else if (!anyWay(true))
				c.Add("UnjoinableGroups", false,
					"the groups of connectors cannot be joined to one another by portals: whichever connector the player comes in by, the piece itself is "
					"in the way of the small sector (48 deep) behind a portal connector, or those of one portal touch: the assembler never places this piece");
		}
		if (total > 0 && reached < 0.5 * total)
			c.Add("UnreachableArea", false, "only " + std::to_string(int(100 * reached / total)) + " % of the floor area is reachable from the connectors");
	}

	// polyobjects (FASE 1.6, part 2): each one an anchor (9300), a start spot (9301-9303) and its lines
	// (Polyobj_StartLine or Polyobj_ExplicitLine), all with the same number
	{
		std::set<int> withLines;
		for (const auto& l : p.doc.lines)
			if (l.Int("special") == 1 || l.Int("special") == 5) withLines.insert(l.Int("arg0"));
		for (int n : polys)
		{
			const int anchors = polyAnchors.count(n) ? polyAnchors[n] : 0, spots = polySpots.count(n) ? polySpots[n] : 0;
			if (anchors != 1 || spots != 1 || !withLines.count(n))
				c.Add("BadPolyobject", true,
					"polyobject " + std::to_string(n) + ": " + std::to_string(anchors) + " anchors (9300) and " + std::to_string(spots) +
						" start spots (9301-9303); it needs one of each and its lines (Polyobj_StartLine or Polyobj_ExplicitLine)");
		}
		for (int n : withLines)
			if (!polys.count(n)) c.Add("BadPolyobject", true, "polyobject " + std::to_string(n) + ": lines without an anchor (9300) and a start spot (9301-9303)");
	}
	// the scripts of the piece (FASE 1.6, part 2)
	if (p.HasScripts())
	{
		for (const auto& s : p.acs.scripts)
		{
			const std::string what = s.name.empty() ? "script " + std::to_string(s.number) : "script \"" + s.name + "\"";
			if (s.type != AcsClosed)
				c.Add("ScriptNotStarted", false,
					what + " (" + AcsScriptTypeName(s.type) + ") is not started in the procedural map: only scripts that lines, things or other scripts run");
			if (s.name.empty() && s.number >= AcsScriptBase)
				c.Add("ScriptNumber", true, what + ": the numbers from " + std::to_string(AcsScriptBase) + " up are those the engine gives to the copies");
		}
		// the numbers of the piece stay below those of the assembled map, so that a script never takes one of the
		// map for one of its own
		auto high = [&](const std::set<int>& ids, const char* what, int limit) {
			for (int v : ids)
				if (v >= limit || v < 0)
				{
					c.Add("IdTooHigh", true,
						std::string(what) + " " + std::to_string(v) + ": a piece with scripts uses numbers from 1 to " + std::to_string(limit - 1));
					return;
				}
		};
		high(tags, "sector tag", AssembledIdBase);
		high(lineIds, "line id", AssembledIdBase);
		high(tids, "thing id", AssembledIdBase);
		high(polys, "polyobject", AssembledPolyBase);
	}
	else if (!polys.empty())
	{
		for (int v : polys)
			if (v >= AssembledPolyBase || v <= 0)
			{
				c.Add("IdTooHigh", true, "polyobject " + std::to_string(v) + ": a piece uses polyobjects from 1 to " + std::to_string(AssembledPolyBase - 1));
				break;
			}
	}

	p.valid = std::none_of(p.diags.begin(), p.diags.end(), [](const Diagnostic& d) { return d.error; });
	p.usable = p.valid && AssembledKinds.count(p.kind);
	return p;
}

std::vector<Prefab> LoadPrefabWad(const std::vector<uint8_t>& wad, const std::string& source, const PrefabEnv& env)
{
	std::vector<Prefab> out;
	const auto lumps = ReadWad(wad);
	for (size_t i = 0; i + 1 < lumps.size(); ++i)
	{
		if (lumps[i + 1].name != "TEXTMAP") continue;
		const auto& d = lumps[i + 1].data;
		// the lumps of the map up to ENDMAP: its BEHAVIOR (FASE 1.6, part 2)
		const std::vector<uint8_t>* behavior = nullptr;
		for (size_t k = i + 2; k < lumps.size() && lumps[k].name != "ENDMAP"; ++k)
			if (lumps[k].name == "BEHAVIOR") behavior = &lumps[k].data;
		out.push_back(MakePrefab(source, lumps[i].name, std::string(d.begin(), d.end()), env, behavior));
	}
	return out;
}

namespace
{
// The one-sided lines of a map by their vertices, to walk along walls.
struct WallIndex
{
	const UdmfDoc& doc;
	std::multimap<long, size_t> byV1, byV2;
	explicit WallIndex(const UdmfDoc& d) : doc(d)
	{
		for (size_t i = 0; i < d.lines.size(); ++i)
			if (d.lines[i].Int("sideback", -1) < 0)
			{
				byV1.insert({d.lines[i].Int("v1"), i});
				byV2.insert({d.lines[i].Int("v2"), i});
			}
	}
	double Len(size_t i) const
	{
		const auto& a = doc.vertices[size_t(doc.lines[i].Int("v1"))];
		const auto& b = doc.vertices[size_t(doc.lines[i].Int("v2"))];
		return std::hypot(b.Num("x") - a.Num("x"), b.Num("y") - a.Num("y"));
	}
	double Offset(size_t i) const
	{
		const long s = doc.lines[i].Int("sidefront", -1);
		return s >= 0 && size_t(s) < doc.sides.size() ? doc.sides[size_t(s)].Num("offsetx", 0) : 0.0;
	}
	// the wall before i (ending at its v1) or after it (starting at its v2)
	long Before(size_t i) const
	{
		auto r = byV2.equal_range(doc.lines[i].Int("v1"));
		for (auto it = r.first; it != r.second; ++it)
			if (it->second != i) return long(it->second);
		return -1;
	}
	long After(size_t i) const
	{
		auto r = byV1.equal_range(doc.lines[i].Int("v2"));
		for (auto it = r.first; it != r.second; ++it)
			if (it->second != i) return long(it->second);
		return -1;
	}
};

WallSource FindWallSource(const WallIndex& W, int line, const std::function<bool(int)>& skip)
{
	WallSource out;
	const auto& L = W.doc.lines;
	if (line < 0 || size_t(line) >= L.size()) return out;
	// backwards: the wall that ends where this line starts, past the skipped
	// lines (the whole run, however long; a closed run of skipped lines has none)
	double acc = 0;
	std::set<size_t> seen{size_t(line)};
	for (long cur = W.Before(size_t(line)); cur >= 0 && seen.insert(size_t(cur)).second; cur = W.Before(size_t(cur)))
	{
		if (skip && skip(int(cur)))
		{
			acc += W.Len(size_t(cur));
			continue;
		}
		out.line = int(cur);
		out.offsetx = W.Offset(size_t(cur)) + W.Len(size_t(cur)) + acc;
		return out;
	}
	// forwards: the wall that starts where this line ends
	acc = W.Len(size_t(line));
	seen = {size_t(line)};
	for (long cur = W.After(size_t(line)); cur >= 0 && seen.insert(size_t(cur)).second; cur = W.After(size_t(cur)))
	{
		if (skip && skip(int(cur)))
		{
			acc += W.Len(size_t(cur));
			continue;
		}
		out.line = int(cur);
		out.offsetx = W.Offset(size_t(cur)) - acc;
		return out;
	}
	return out;
}
}

WallSource FindWallSource(const UdmfDoc& doc, int line, const std::function<bool(int)>& skip)
{
	return FindWallSource(WallIndex(doc), line, skip);
}

void MatchWalls(UdmfDoc& doc, const std::vector<int>& lines)
{
	const std::set<int> seal(lines.begin(), lines.end());
	const WallIndex W(doc);
	auto oneSided = [&](int l) { return l >= 0 && size_t(l) < doc.lines.size() && doc.lines[size_t(l)].Int("sideback", -1) < 0; };
	// src: the line whose front side gives the texture (texture: the name, if
	// not its middle texture), the offsets, the light and the pegging
	auto copyWall = [&](int l, int src, double offsetx, const std::string& texture = {}) {
		const long ss = doc.lines[size_t(src)].Int("sidefront", -1), ds = doc.lines[size_t(l)].Int("sidefront", -1);
		if (ss < 0 || ds < 0) return;
		const Block from = doc.sides[size_t(ss)];
		Block& to = doc.sides[size_t(ds)];
		to.SetStr("texturemiddle", texture.empty() ? from.Str("texturemiddle", "-") : texture);
		to.SetInt("offsetx", std::llround(std::fmod(offsetx, 4096.0)));
		for (const char* k : {"offsety", "scalex_mid", "scaley_mid", "offsetx_mid", "offsety_mid", "light", "lightabsolute"})
		{
			to.Erase(k);
			if (const Field* f = from.Find(k)) to.fields.push_back(*f);
		}
		Block& line = doc.lines[size_t(l)];
		const Block& srcLine = doc.lines[size_t(src)];
		for (const char* k : {"dontpegtop", "dontpegbottom", "wrapmidtex"})
		{
			if (srcLine.Flag(k)) line.SetFlag(k, true);
			else line.Erase(k);
		}
	};
	std::vector<std::pair<int, WallSource>> plan;
	std::set<int> lost; // lines whose whole run is sealed (a closed outline)
	for (int l : lines)
		if (oneSided(l))
		{
			WallSource s = FindWallSource(W, l, [&](int i) { return seal.count(i) > 0; });
			if (s.line >= 0) plan.push_back({l, s});
			else lost.insert(l);
		}
	for (const auto& [l, src] : plan) copyWall(l, src.line, src.offsetx);
	if (lost.empty()) return;
	// A closed outline of sealed lines continues no wall. It takes the wall
	// texture most used (by length) in the sectors along it; failing that, the
	// step texture (lower or upper) of their two-sided lines; failing that, the
	// wall texture most used in the map. The offsets go on around the outline.
	struct Use
	{
		double len = 0;
		int line = -1; // the longest line with it
	};
	using Uses = std::map<std::string, Use>;
	std::map<long, Uses> walls, steps; // by sector
	Uses mapWalls;
	auto add = [&](Uses& u, const std::string& tex, size_t i) {
		if (tex.empty() || tex == "-") return;
		Use& e = u[tex];
		if (e.line < 0 || W.Len(i) > W.Len(size_t(e.line))) e.line = int(i);
		e.len += W.Len(i);
	};
	auto sectorOf = [&](long sd) { return sd >= 0 && size_t(sd) < doc.sides.size() ? doc.sides[size_t(sd)].Int("sector", -1) : -1; };
	for (size_t i = 0; i < doc.lines.size(); ++i)
	{
		if (seal.count(int(i))) continue;
		const long f = doc.lines[i].Int("sidefront", -1), b = doc.lines[i].Int("sideback", -1);
		if (f < 0 || size_t(f) >= doc.sides.size()) continue;
		if (b < 0)
		{
			const std::string tex = doc.sides[size_t(f)].Str("texturemiddle", "-");
			add(walls[sectorOf(f)], tex, i);
			add(mapWalls, tex, i);
			continue;
		}
		// a step: the texture on the side that faces each sector (only the
		// front side can be copied, so the line must have it)
		for (const char* k : {"texturebottom", "texturetop"})
			add(steps[sectorOf(f)], doc.sides[size_t(f)].Str(k, "-"), i);
	}
	auto best = [](const Uses& u, std::string& tex) {
		int line = -1;
		double most = 0;
		for (const auto& [t, e] : u)
			if (e.len > most) most = e.len, line = e.line, tex = t;
		return line;
	};
	while (!lost.empty())
	{
		std::vector<int> outline;
		for (long cur = *lost.begin(); cur >= 0 && lost.erase(int(cur)); cur = W.After(size_t(cur))) outline.push_back(int(cur));
		Uses w, s;
		std::set<long> sectors;
		for (int l : outline) sectors.insert(sectorOf(doc.lines[size_t(l)].Int("sidefront", -1)));
		for (long sec : sectors)
		{
			for (const auto& [t, e] : walls[sec])
			{
				Use& u = w[t];
				if (u.line < 0 || W.Len(size_t(e.line)) > W.Len(size_t(u.line))) u.line = e.line;
				u.len += e.len;
			}
			for (const auto& [t, e] : steps[sec])
			{
				Use& u = s[t];
				if (u.line < 0 || W.Len(size_t(e.line)) > W.Len(size_t(u.line))) u.line = e.line;
				u.len += e.len;
			}
		}
		std::string tex;
		int src = best(w, tex);
		if (src < 0) src = best(s, tex);
		if (src < 0) src = best(mapWalls, tex);
		if (src < 0) continue;
		double acc = 0;
		for (int l : outline)
		{
			copyWall(l, src, acc, tex);
			acc += W.Len(size_t(l));
		}
	}
}

InstanceInfo Instance(const Prefab& p, const Xform& xf, IdAllocator& ids, UdmfDoc& out, const std::function<bool(const Block&)>& filter)
{
	InstanceInfo info;
	info.vertex = out.vertices.size();
	info.line = out.lines.size();
	info.side = out.sides.size();
	info.sector = out.sectors.size();
	info.thing = out.things.size();
	info.lines = p.doc.lines.size();
	info.sectors = p.doc.sectors.size();
	std::map<int, int> tagMap, lineMap, tidMap, polyMap, scriptMap;
	std::map<std::string, std::string> nameMap;
	// a piece with scripts (FASE 1.6, part 2): a copy of its own, whose scripts get new numbers and names now, in
	// the order of the script directory
	std::shared_ptr<AcsCopy> acs;
	if (p.HasScripts())
	{
		acs = std::make_shared<AcsCopy>();
		acs->piece = p.map;
		acs->copy = ++ids.acsCopy;
		acs->behavior = p.behavior;
		for (const auto& s : p.acs.scripts)
			if (!s.name.empty()) nameMap[AcsUpper(s.name)] = AcsCopyName(s.name, acs->copy);
			else if (!scriptMap.count(s.number))
			{
				if (ids.script > AcsScriptLimit) throw std::runtime_error("more than " + std::to_string(AcsScriptLimit - AcsScriptBase + 1) + " ACS scripts in one map");
				scriptMap[s.number] = ids.script++;
			}
	}
	auto remap = [](std::map<int, int>& m, int& next, int v) {
		if (!v) return 0;
		auto it = m.find(v);
		if (it != m.end()) return it->second;
		m[v] = next;
		return next++;
	};
	auto remapIds = [&](Block& b, std::map<int, int>& m, int& next) {
		if (b.Has("id") && b.Int("id"))
			b.SetInt("id", remap(m, next, b.Int("id")));
		if (b.Has("moreids"))
		{
			std::istringstream in(b.Str("moreids"));
			std::string outIds;
			int v;
			while (in >> v) outIds += (outIds.empty() ? "" : " ") + std::to_string(remap(m, next, v));
			b.SetStr("moreids", outIds);
		}
	};
	auto remapArgs = [&](Block& b) {
		const int special = b.Int("special");
		if (!special) return;
		const auto& sp = FindSpecial(special);
		for (int a = 0; a < 5; ++a)
		{
			const std::string key = "arg" + std::to_string(a);
			const int v = b.Int(key);
			if (!v) continue;
			switch (sp.args[a])
			{
			case Ref::Tag: b.SetInt(key, remap(tagMap, ids.tag, v)); break;
			case Ref::Line: b.SetInt(key, remap(lineMap, ids.line, v)); break;
			case Ref::Tid: b.SetInt(key, remap(tidMap, ids.tid, v)); break;
			case Ref::Poly: b.SetInt(key, remap(polyMap, ids.poly, v)); break;
			case Ref::Script:
				if (a == 0 && !b.Has("arg0str") && scriptMap.count(v)) b.SetInt(key, scriptMap[v]);
				break;
			default: break;
			}
		}
		// a named script of the piece: its name in this copy
		if (sp.args[0] == Ref::Script && b.Has("arg0str"))
		{
			auto it = nameMap.find(AcsUpper(b.Str("arg0str")));
			if (it != nameMap.end()) b.SetStr("arg0str", it->second);
		}
		// Polyobj_MoveTo: a point of the map, moved with the piece
		if (sp.pointArg >= 0)
		{
			const std::string kx = "arg" + std::to_string(sp.pointArg), ky = "arg" + std::to_string(sp.pointArg + 1);
			const Vec2 q = xf.Apply({b.Num(kx), b.Num(ky)});
			b.SetInt(kx, std::llround(q.x));
			b.SetInt(ky, std::llround(q.y));
		}
		if (sp.heightArg >= 0 && xf.dz != 0)
		{
			const std::string hk = "arg" + std::to_string(sp.heightArg);
			double h = b.Num(hk) * sp.heightScale;
			if (sp.heightNeg >= 0 && b.Int("arg" + std::to_string(sp.heightNeg))) h = -h;
			h += xf.dz;
			const long long scaled = std::llround(std::fabs(h) / sp.heightScale);
			if (sp.heightNeg >= 0)
			{
				b.SetInt(hk, scaled);
				b.SetInt("arg" + std::to_string(sp.heightNeg), h < 0 ? 1 : 0);
			}
			else
				b.SetInt(hk, std::llround(h / sp.heightScale));
		}
	};
	const double theta = 90.0 * (xf.rot & 3);

	for (Block v : p.doc.vertices)
	{
		const Vec2 q = xf.Apply({v.Num("x"), v.Num("y")});
		v.SetNum("x", q.x);
		v.SetNum("y", q.y);
		if (xf.dz != 0)
		{
			if (v.Has("zfloor")) v.SetNum("zfloor", v.Num("zfloor") + xf.dz);
			if (v.Has("zceiling")) v.SetNum("zceiling", v.Num("zceiling") + xf.dz);
		}
		out.vertices.push_back(std::move(v));
	}
	for (Block s : p.doc.sectors)
	{
		s.SetNum("heightfloor", s.Num("heightfloor") + xf.dz);
		s.SetNum("heightceiling", s.Num("heightceiling") + xf.dz);
		for (const char* plane : {"floor", "ceiling"})
		{
			const std::string P = plane;
			// flats stay aligned with the geometry (hw_flats.cpp: the texture
			// coordinate is R(-angle) * (x, -y) + panning)
			const double A = s.Num("rotation" + P, 0);
			const double A2 = std::fmod(A - theta + 720.0, 360.0);
			const double phi = -A2 * Pi / 180.0;
			const double fx = xf.dx, fy = -xf.dy;
			const double ox = s.Num("xpanning" + P, 0) - (fx * std::cos(phi) - fy * std::sin(phi));
			const double oy = s.Num("ypanning" + P, 0) - (fx * std::sin(phi) + fy * std::cos(phi));
			if (theta != 0 || s.Has("rotation" + P)) s.SetNum("rotation" + P, A2);
			if (xf.dx != 0 || xf.dy != 0 || s.Has("xpanning" + P)) s.SetNum("xpanning" + P, ox);
			if (xf.dx != 0 || xf.dy != 0 || s.Has("ypanning" + P)) s.SetNum("ypanning" + P, oy);
			if (s.Has(P + "plane_a") && s.Has(P + "plane_b") && s.Has(P + "plane_c") && s.Has(P + "plane_d"))
			{
				const Vec2 n = xf.Turn({s.Num(P + "plane_a"), s.Num(P + "plane_b")});
				const double c = s.Num(P + "plane_c");
				const double d = s.Num(P + "plane_d") - (n.x * xf.dx + n.y * xf.dy) - c * xf.dz;
				s.SetNum(P + "plane_a", n.x);
				s.SetNum(P + "plane_b", n.y);
				s.SetNum(P + "plane_d", d);
			}
		}
		remapIds(s, tagMap, ids.tag);
		// the tagged sectors a script of this copy may move (the progression check, MapGeom)
		if (acs && s.Has("id") && s.Int("id")) s.SetInt("user_uzbacs", acs->copy);
		out.sectors.push_back(std::move(s));
	}
	for (Block s : p.doc.sides)
	{
		s.SetInt("sector", s.Int("sector") + long(info.sector));
		out.sides.push_back(std::move(s));
	}
	for (Block l : p.doc.lines)
	{
		l.SetInt("v1", l.Int("v1") + long(info.vertex));
		l.SetInt("v2", l.Int("v2") + long(info.vertex));
		l.SetInt("sidefront", l.Int("sidefront") + long(info.side));
		if (l.Has("sideback")) l.SetInt("sideback", l.Int("sideback") + long(info.side));
		remapIds(l, lineMap, ids.line);
		remapArgs(l);
		if (acs && FindSpecial(l.Int("special")).effect == Effect::Script) l.SetInt("user_uzbacs", acs->copy);
		l.Erase("user_conn");
		out.lines.push_back(std::move(l));
	}
	for (Block t : p.doc.things)
	{
		if (filter && !filter(t)) continue;
		const Vec2 q = xf.Apply({t.Num("x"), t.Num("y")});
		t.SetNum("x", q.x);
		t.SetNum("y", q.y);
		const int type = t.Int("type");
		// the angle of the polyobject things is the number of the polyobject (FASE 1.6, part 2)
		if (type >= 9300 && type <= 9303) t.SetInt("angle", remap(polyMap, ids.poly, t.Int("angle")));
		else if (theta != 0) t.SetInt("angle", (t.Int("angle") + int(theta)) % 360);
		if (t.Int("id")) t.SetInt("id", remap(tidMap, ids.tid, t.Int("id")));
		// SkyPicker: the SkyViewpoint of its sector, by thing id
		if (type == 9081 && t.Int("arg0")) t.SetInt("arg0", remap(tidMap, ids.tid, t.Int("arg0")));
		// vertex height things (1504 floor, 1505 ceiling) give an absolute height to the vertex they stand on
		// (p_slopes.cpp: zFloor = the thing's z): they move with the prefab. The other slope things (9500-9503,
		// 1500, 1501) measure from the sector plane and need nothing.
		if (xf.dz != 0 && (t.Int("type") == 1504 || t.Int("type") == 1505)) t.SetNum("height", t.Num("height", 0) + xf.dz);
		remapArgs(t);
		out.things.push_back(std::move(t));
	}
	if (acs)
	{
		acs->tags = tagMap;
		acs->lines = lineMap;
		acs->tids = tidMap;
		acs->polys = polyMap;
		acs->scripts = scriptMap;
		acs->names = nameMap;
		info.acs = acs;
	}
	return info;
}
}
