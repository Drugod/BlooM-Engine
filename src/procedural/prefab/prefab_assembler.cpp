// SPDX-License-Identifier: GPL-3.0-or-later
#include "prefab_assembler.h"
#include "prefab_specials.h"

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <deque>
#include <numeric>
#include <set>
#include <sstream>
#include <stdexcept>

namespace BloomProc::Prefab
{
namespace
{
constexpr double Gap = 16;	   // depth of a joint
constexpr double Clear = 8;	   // minimum distance between the lines of two pieces
constexpr double GridCell = 128;

std::string Lower(std::string s)
{
	for (auto& c : s)
		if (c >= 'A' && c <= 'Z') c = char(c - 'A' + 'a');
	return s;
}
std::string Upper(std::string s)
{
	for (auto& c : s)
		if (c >= 'a' && c <= 'z') c = char(c - 'a' + 'A');
	return s;
}

struct Rng
{
	uint64_t s;
	uint64_t Next()
	{
		uint64_t z = (s += 0x9E3779B97F4A7C15ull);
		z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ull;
		z = (z ^ (z >> 27)) * 0x94D049BB133111EBull;
		return z ^ (z >> 31);
	}
	double Uniform() { return double(Next() >> 11) * (1.0 / 9007199254740992.0); }
	int Below(int n) { return n <= 1 ? 0 : int(Next() % uint64_t(n)); }
	bool Chance(double p) { return Uniform() < p; }
	template <class T> void Shuffle(std::vector<T>& v)
	{
		for (size_t i = v.size(); i > 1; --i) std::swap(v[i - 1], v[size_t(Below(int(i)))]);
	}
};

uint64_t Mix(uint64_t a, uint64_t b)
{
	Rng r{a ^ (b * 0x9E3779B97F4A7C15ull)};
	r.Next();
	return r.Next();
}

double Dot(Vec2 a, Vec2 b) { return a.x * b.x + a.y * b.y; }
Vec2 Add(Vec2 a, Vec2 b) { return {a.x + b.x, a.y + b.y}; }
Vec2 Sub(Vec2 a, Vec2 b) { return {a.x - b.x, a.y - b.y}; }
Vec2 Mul(Vec2 a, double k) { return {a.x * k, a.y * k}; }
double Dist(Vec2 a, Vec2 b) { return std::hypot(a.x - b.x, a.y - b.y); }

bool InsideOutline(const std::vector<std::pair<Vec2, Vec2>>& outline, Vec2 q)
{
	bool inside = false;
	for (const auto& [a, b] : outline)
		if ((a.y > q.y) != (b.y > q.y))
		{
			const double xi = a.x + (q.y - a.y) * (b.x - a.x) / (b.y - a.y);
			if (xi > q.x) inside = !inside;
		}
	return inside;
}

// value noise in [0,1]
double Noise(uint64_t seed, double x, double y, double cell)
{
	const double fx = x / cell, fy = y / cell;
	const long long ix = (long long)std::floor(fx), iy = (long long)std::floor(fy);
	auto h = [&](long long a, long long b) { return double(Mix(seed, uint64_t(a) * 73856093ull ^ uint64_t(b) * 19349663ull) >> 11) * (1.0 / 9007199254740992.0); };
	auto smooth = [](double t) { return t * t * (3 - 2 * t); };
	const double tx = smooth(fx - double(ix)), ty = smooth(fy - double(iy));
	const double a = h(ix, iy) + (h(ix + 1, iy) - h(ix, iy)) * tx;
	const double b = h(ix, iy + 1) + (h(ix + 1, iy + 1) - h(ix, iy + 1)) * tx;
	return a + (b - a) * ty;
}

struct Placed
{
	const Prefab* p = nullptr;
	Xform xf;
	std::string zone;
	int parent = -1, depth = 0, joint = -1;
	std::vector<Connector> conns; // world
	// 0 open, 1 joined, 2 closed (nothing fits), 3 a portal, 4 cut off: a group of connectors the player does not
	// reach (not the group the room is entered by) until a portal joins it
	std::vector<char> used;
	int entry = 0; // the connector group the player gets in by
	std::vector<std::pair<Vec2, Vec2>> segs, outline;
	double minX = 0, minY = 0, maxX = 0, maxY = 0;
	InstanceInfo inst;
	bool exitRoom = false;
};

struct Joint
{
	int a = -1, ca = -1, b = -1, cb = -1;
	bool door = false;
	int lock = 0;
	std::string track;
};

// A portal (2026-12-04): connector ca of room a, of a group the player does not get in by, and connector cb of room
// b, which the player reaches; two interactive line portals (Line_SetPortal) that lead to each other, each with a
// small sector behind it (UZDoom makes a portal without one visual only).
// Since 2026-12-05 (recipe 9) the floors may differ: then both ends are teleport portals aligned to the floors
// (Line_SetPortal type 1, plane anchor 1): UZDoom does not allow a height offset on an interactive portal and turns
// it into a teleport one itself (maploader/specials.cpp); P_TranslatePortalZ puts the player on the other floor.
struct PortalLink
{
	int a = -1, ca = -1, b = -1, cb = -1;
	bool aligned = false;
};
// Depth of the sector behind a portal: the player (radius 16) moves at most radius - 1 per step on each axis
// (P_XYMovement), so the box reaches 31 units past an axis-aligned line and 44 past a diagonal one when it crosses.
constexpr double PortalDepth = 48;

struct SegGrid
{
	std::map<std::pair<int, int>, std::vector<std::pair<Vec2, Vec2>>> cells;
	void Add(Vec2 a, Vec2 b)
	{
		for (int x = int(std::floor((std::min(a.x, b.x) - Clear) / GridCell)); x <= int(std::floor((std::max(a.x, b.x) + Clear) / GridCell)); ++x)
			for (int y = int(std::floor((std::min(a.y, b.y) - Clear) / GridCell)); y <= int(std::floor((std::max(a.y, b.y) + Clear) / GridCell)); ++y)
				cells[{x, y}].push_back({a, b});
	}
	bool Near(Vec2 a, Vec2 b, double d) const
	{
		for (int x = int(std::floor(std::min(a.x, b.x) / GridCell)); x <= int(std::floor(std::max(a.x, b.x) / GridCell)); ++x)
			for (int y = int(std::floor(std::min(a.y, b.y) / GridCell)); y <= int(std::floor(std::max(a.y, b.y) / GridCell)); ++y)
			{
				auto it = cells.find({x, y});
				if (it == cells.end()) continue;
				for (const auto& [c, e] : it->second)
					if (SegmentDistance(a, b, c, e) < d) return true;
			}
		return false;
	}
};

std::vector<int> ParseInts(const std::string& s, char sep)
{
	std::vector<int> out;
	std::string cur;
	for (char c : s + sep)
	{
		if (c == sep)
		{
			if (!cur.empty()) out.push_back(atoi(cur.c_str()));
			cur.clear();
		}
		else if (c != ' ')
			cur += c;
	}
	return out;
}

std::vector<std::string> SplitWords(const std::string& s, char sep = ',')
{
	std::vector<std::string> out;
	std::string cur;
	for (char c : s + sep)
	{
		if (c == sep)
		{
			while (!cur.empty() && cur.back() == ' ') cur.pop_back();
			if (!cur.empty()) out.push_back(cur);
			cur.clear();
		}
		else if (!(c == ' ' && cur.empty()))
			cur += c;
	}
	return out;
}

double Number(const std::string& key, const std::string& v)
{
	char* end = nullptr;
	const double d = strtod(v.c_str(), &end);
	if (v.empty() || !end || *end) throw std::runtime_error("generator option '" + key + "' needs a number, not \"" + v + "\"");
	return d;
}

double Unit(const std::string& key, const std::string& v)
{
	const double d = Number(key, v);
	if (d < 0 || d > 1) throw std::runtime_error("generator option '" + key + "' must be between 0 and 1");
	return d;
}

std::vector<WeightedType> Pool(const std::string& key, const std::string& v)
{
	std::vector<WeightedType> out;
	for (const auto& item : SplitWords(v))
	{
		const auto parts = SplitWords(item, ':');
		if (parts.empty() || parts.size() > 3) throw std::runtime_error("generator option '" + key + "': \"" + item + "\" (type:weight[:minlevel])");
		WeightedType w;
		w.type = int(Number(key, parts[0]));
		if (parts.size() > 1) w.weight = Number(key, parts[1]);
		if (parts.size() > 2) w.minLevel = int(Number(key, parts[2]));
		if (w.type <= 0 || w.weight <= 0) throw std::runtime_error("generator option '" + key + "': \"" + item + "\"");
		out.push_back(w);
	}
	return out;
}

class Builder
{
public:
	Builder(const Catalog& c, const AssembleOptions& o, int attempt, bool last)
		: cat(c), opt(o), rng{Mix(Mix(o.seed, uint64_t(o.level) * 1000003ull + AssemblerRecipe), uint64_t(attempt))}, lastAttempt(last)
	{
		noiseSeed = rng.Next();
		for (const auto& k : opt.keys) keyLocks.push_back({k.type, {k.lock}});
	}

	bool Run(std::string& failure);
	// the least headroom of a joint, a hallway or an exit closet: under it nobody gets through (LowConnector)
	double PassHeight() const { return opt.crouch ? 28 : 56; }
	UdmfDoc out;
	AssembleStats stats;
	std::map<std::string, PieceTries> pieceTries; // how each prefab fared (AssembleResult::tries)
	std::vector<std::shared_ptr<const AcsCopy>> acsCopies; // the copies of pieces with scripts (FASE 1.6, part 2)
	std::string details;

private:
	const Catalog& cat;
	const AssembleOptions& opt;
	Rng rng;
	uint64_t noiseSeed = 0;
	bool lastAttempt = false;
	std::vector<KeyLocks> keyLocks;
	std::vector<Placed> rooms;
	std::vector<Joint> joints;
	SegGrid grid;
	std::deque<Prefab> closets; // exit closets made for connectors (stable addresses)
	std::vector<int> lineRoom; // owner room of each output line, -1 for joints and decor
	std::vector<std::string> zoneOf;
	std::vector<char> frontier;
	Vec2 start;
	int startAngle = 90;
	IdAllocator ids;
	// a prefab into the map (Instance), keeping its copy when it has scripts
	InstanceInfo Copy(const Prefab& p, const Xform& xf, const std::function<bool(const Block&)>& filter = {})
	{
		InstanceInfo info = Instance(p, xf, ids, out, filter);
		if (info.acs) acsCopies.push_back(info.acs);
		return info;
	}

	bool LevelOk(const Prefab& p) const { return opt.level >= p.minLevel && opt.level <= p.maxLevel; }
	// repeat: a prefab already placed opt.maxRepeat times is not used again in this map (the pieces the assembler
	// makes itself, generated hallways and exit closets, do not count)
	bool Available(const Prefab* p) const
	{
		if (opt.maxRepeat <= 0 || p->source == "uzbloom") return true;
		int uses = 0;
		for (const auto& r : rooms) uses += r.p == p;
		return uses < opt.maxRepeat;
	}
	std::vector<const Prefab*> Unused(const std::vector<const Prefab*>& list) const
	{
		if (opt.maxRepeat <= 0) return list;
		std::vector<const Prefab*> out;
		for (auto* p : list)
			if (Available(p)) out.push_back(p);
		return out;
	}
	const Prefab* Pick(const std::vector<const Prefab*>& list)
	{
		double total = 0;
		for (auto* p : list) total += p->weight;
		double r = rng.Uniform() * total;
		for (auto* p : list)
			if ((r -= p->weight) <= 0) return p;
		return list.empty() ? nullptr : list.back();
	}
	std::string PickZone()
	{
		if (opt.zones.empty()) return {};
		double total = 0;
		for (const auto& z : opt.zones) total += z.second;
		double r = rng.Uniform() * total;
		for (const auto& z : opt.zones)
			if ((r -= z.second) <= 0) return z.first;
		return opt.zones.back().first;
	}
	double Intensity(Vec2 q, int room) const
	{
		const double base = Noise(noiseSeed, q.x, q.y, opt.invasionCell) * 0.7 + Noise(noiseSeed ^ 0x5bd1e995, q.x, q.y, opt.invasionCell / 2) * 0.3;
		double i = base + (opt.invasion - 0.5);
		if (room >= 0 && frontier[size_t(room)]) i += 0.2;
		return std::clamp(i, 0.0, 1.0);
	}

	bool TryCloset(int room, int conn, const std::string& zone);
	bool TryCorridor(int room, int conn, const std::string& zone);
	bool Collides(const Prefab& p, const Xform& xf) const;
	int Place(const Prefab* p, const Xform& xf, const std::string& zone, int parent, int connA, int connB);
	void Unplace(); // removes the last room (always a leaf) and its joint
	void AddJointToGrid(int parent, int connA, const Connector& cb);
	// portals (connector groups)
	std::vector<PortalLink> portals;
	static bool PortalConnector(const Connector& k);
	bool PortalSpace(const Connector& k, double w, const Connector* other) const;
	void AddPortalToGrid(const Connector& k, double w);
	bool TryPortal(int room, int group);
	bool LinkGroups(int room); // every cut-off group of a room; false when one is left cut off
	void BuildPortal(const PortalLink& link);
	std::vector<int> OpenConnector(const Placed& R, const Connector& k, Vec2 p1, Vec2 p2, int& v1, int& v2);
	bool TryAttach(int room, int conn, const std::vector<const Prefab*>& candidates, const std::string& zone, int tries);
	void BuildGeometry();
	int SplitLine(int line, Vec2 p1, Vec2 p2, int& v1, int& v2);
	void BuildJoint(const Joint& j);
	int NewVertex(Vec2 p);
	int NewSide(int sector, const std::string& mid, const std::string& top = "-", const std::string& bottom = "-");
	void PlaceThings(const MapGeom& g, ProgressResult open);
	void PlaceDecor(const MapGeom& g, const ProgressResult& open);
	void PlaceOverlays(const MapGeom& g, const ProgressResult& open);
	void PlaceSkybox();
	void PlaceEvents(const MapGeom& g, const ProgressResult& open);
	Block Thing(int type, Vec2 p, int angle, bool allSkills = true);
	bool Verify(std::string& failure);
	std::vector<Vec2> taken; // things placed, to keep them apart
	std::vector<std::pair<Vec2, double>> decorTaken;
	std::vector<std::vector<int>> roomSectors;
	std::vector<int> keyRooms, lockJoints;
	long why[5] = {0, 0, 0, 0, 0}; // attachment refusals: direction, length, headroom, overlap, joint gap
	long portalWhy[4] = {0, 0, 0, 0}; // portal refusals: not a portal connector (door, several lines, narrow), width, floor or headroom, no room behind
	long groupWhy = 0; // placements taken back because a group of connectors could not be joined to its own piece
	// a piece placed: kept when its groups of connectors are all joined, otherwise taken back (counted)
	bool KeepIfJoined(const Prefab* p)
	{
		PieceTries& t = pieceTries[p->map];
		const long space = portalWhy[3];
		if (LinkGroups(int(rooms.size()) - 1))
		{
			++t.placed;
			return true;
		}
		Unplace();
		++groupWhy;
		++t.groupsBack;
		if (portalWhy[3] > space) ++t.noRoomBehind;
		return false;
	}
	std::vector<int> sealLines; // walls left by connectors (the rest beside a joint), textured as their neighbours
	std::vector<std::vector<int>> jointLines; // the opened lines (door lines) of each joint, room A's first
};

// A hallway built for one free connector when no prefab fits there: straight,
// in the exact direction of the connector, with the materials of the room it
// leaves, a connector at its far end and, when it is long, one on each side.
bool Builder::TryCorridor(int room, int conn, const std::string& zone)
{
	const Connector ca = rooms[size_t(room)].conns[size_t(conn)];
	const double w = std::min(ca.len, 192.0);
	if (w < 64 || ca.ceil - ca.floor < PassHeight()) return false;
	const Block& src = rooms[size_t(room)].p->doc.sectors[size_t(ca.sector)];
	const Vec2 dir = Mul(Sub(ca.b, ca.a), 1.0 / ca.len), mid = Mul(Add(ca.a, ca.b), 0.5);
	const double lengths[] = {128, 192, 256, 320, 384};
	std::vector<int> order = {0, 1, 2, 3, 4};
	rng.Shuffle(order);
	for (int li : order)
	{
		const double L = lengths[li];
		const bool sides = L >= 192;
		const double s = std::min(128.0, L - 32);
		auto P = [&](double x, double y) { return Add(Add(mid, Mul(dir, x)), Mul(ca.n, y)); };
		std::vector<Vec2> v = {P(-w / 2, Gap), P(-w / 2, Gap + L - s), P(-w / 2, Gap + L), P(w / 2, Gap + L), P(w / 2, Gap + L - s), P(w / 2, Gap)};
		std::ostringstream t;
		t.precision(12);
		const Vec2 c = P(0, Gap + L / 2);
		t << "namespace = \"zdoom\";\nthing { x = " << c.x << "; y = " << c.y << "; type = " << InfoThing << "; user_kind = \"hallway\"; }\n";
		for (const auto& x : v) t << "vertex { x = " << x.x << "; y = " << x.y << "; }\n";
		const char* conn1 = sides ? " user_conn = \"open\";" : "";
		t << "linedef { v1 = 0; v2 = 1; sidefront = 0; blocking = true; }\n"
		  << "linedef { v1 = 1; v2 = 2; sidefront = 1; blocking = true;" << conn1 << " }\n"
		  << "linedef { v1 = 2; v2 = 3; sidefront = 2; blocking = true; user_conn = \"open\"; }\n"
		  << "linedef { v1 = 3; v2 = 4; sidefront = 3; blocking = true;" << conn1 << " }\n"
		  << "linedef { v1 = 4; v2 = 5; sidefront = 4; blocking = true; }\n"
		  << "linedef { v1 = 5; v2 = 0; sidefront = 5; blocking = true; user_conn = \"open\"; }\n";
		for (int i = 0; i < 6; ++i) t << "sidedef { sector = 0; texturemiddle = \"" << (ca.wall.empty() ? "-" : ca.wall) << "\"; }\n";
		t << "sector { heightfloor = 0; heightceiling = " << (ca.ceil - ca.floor < 72 ? 128.0 : std::min(ca.ceil - ca.floor, 160.0)) << "; texturefloor = \"" << src.Str("texturefloor", "-")
		  << "\"; textureceiling = \"" << src.Str("textureceiling", "-") << "\"; lightlevel = " << src.Int("lightlevel", 160) << "; }\n";
		closets.push_back(MakePrefab("uzbloom", "HALLWAY", t.str(), PrefabEnv{opt.classify}));
		const Prefab& H = closets.back();
		int back = -1;
		for (size_t k = 0; k < H.conns.size(); ++k)
			if (H.conns[k].line == 5) back = int(k);
		if (!H.usable || back < 0) continue;
		Xform xf;
		xf.dz = ca.floor;
		if (Collides(H, xf)) continue;
		const Vec2 c0 = Add(Sub(mid, Mul(dir, w / 2)), Mul(ca.n, Gap / 2)), c1 = Add(Add(mid, Mul(dir, w / 2)), Mul(ca.n, Gap / 2));
		if (grid.Near(c0, c1, Gap / 2 - 0.5)) continue;
		Place(&H, xf, zone, room, conn, back);
		++stats.corridors;
		return true;
	}
	return false;
}

// The exit closet, built for one free connector: a small room facing it
// exactly, at any angle, with the exit switch on its far wall.
bool Builder::TryCloset(int room, int conn, const std::string& zone)
{
	if (opt.exitWall.empty() || opt.exitSwitch.empty()) return false;
	const Connector ca = rooms[size_t(room)].conns[size_t(conn)];
	const double w = std::min(ca.len, 128.0), depth = 160;
	if (w < 64) return false;
	const Vec2 dir = Mul(Sub(ca.b, ca.a), 1.0 / ca.len), mid = Mul(Add(ca.a, ca.b), 0.5);
	const Vec2 base = Add(mid, Mul(ca.n, Gap));
	const Vec2 q = Sub(base, Mul(dir, w / 2)), p = Add(base, Mul(dir, w / 2));
	const Vec2 v[4] = {q, Add(q, Mul(ca.n, depth)), Add(p, Mul(ca.n, depth)), p};
	std::ostringstream t;
	t.precision(12);
	const Vec2 c = Add(base, Mul(ca.n, depth / 2));
	t << "namespace = \"zdoom\";\nthing { x = " << c.x << "; y = " << c.y << "; type = " << InfoThing << "; user_kind = \"room\"; user_role = \"exit\"; }\n";
	for (const auto& x : v) t << "vertex { x = " << x.x << "; y = " << x.y << "; }\n";
	t << "linedef { v1 = 0; v2 = 1; sidefront = 0; blocking = true; }\n"
	  << "linedef { v1 = 1; v2 = 2; sidefront = 1; blocking = true; special = 243; playeruse = true; }\n"
	  << "linedef { v1 = 2; v2 = 3; sidefront = 2; blocking = true; }\n"
	  << "linedef { v1 = 3; v2 = 0; sidefront = 3; blocking = true; user_conn = \"open\"; }\n";
	for (int i = 0; i < 4; ++i) t << "sidedef { sector = 0; texturemiddle = \"" << (i == 1 ? opt.exitSwitch : opt.exitWall) << "\"; }\n";
	t << "sector { heightfloor = 0; heightceiling = 128; texturefloor = \"" << (opt.exitFloor.empty() ? "-" : opt.exitFloor)
	  << "\"; textureceiling = \"" << (opt.exitCeiling.empty() ? "-" : opt.exitCeiling) << "\"; lightlevel = 192; }\n";
	closets.push_back(MakePrefab("uzbloom", "EXITROOM", t.str(), PrefabEnv{opt.classify}));
	const Prefab& P = closets.back();
	if (!P.usable || P.conns.size() != 1) return false;
	Xform xf;
	xf.dz = ca.floor;
	if (std::min(ca.ceil, 128 + xf.dz) - ca.floor < PassHeight() || Collides(P, xf)) return false;
	const Vec2 c0 = Add(Sub(mid, Mul(dir, w / 2)), Mul(ca.n, Gap / 2)), c1 = Add(Add(mid, Mul(dir, w / 2)), Mul(ca.n, Gap / 2));
	if (grid.Near(c0, c1, Gap / 2 - 0.5)) return false;
	Place(&P, xf, zone, room, conn, 0);
	return true;
}

bool Builder::Collides(const Prefab& p, const Xform& xf) const
{
	double minX = 1e18, minY = 1e18, maxX = -1e18, maxY = -1e18;
	for (const auto& [a0, b0] : p.segments)
	{
		const Vec2 a = xf.Apply(a0), b = xf.Apply(b0);
		if (grid.Near(a, b, Clear)) return true;
		minX = std::min({minX, a.x, b.x});
		maxX = std::max({maxX, a.x, b.x});
		minY = std::min({minY, a.y, b.y});
		maxY = std::max({maxY, a.y, b.y});
	}
	if (p.outline.empty()) return false;
	const Vec2 q = xf.Apply(p.outline.front().first);
	std::vector<std::pair<Vec2, Vec2>> mine;
	for (const auto& r : rooms)
	{
		if (q.x >= r.minX && q.x <= r.maxX && q.y >= r.minY && q.y <= r.maxY && InsideOutline(r.outline, q)) return true;
		if (r.maxX < minX || r.minX > maxX || r.maxY < minY || r.minY > maxY || r.outline.empty()) continue;
		if (mine.empty())
			for (const auto& [a, b] : p.outline) mine.push_back({xf.Apply(a), xf.Apply(b)});
		if (InsideOutline(mine, r.outline.front().first)) return true;
	}
	return false;
}

int Builder::Place(const Prefab* p, const Xform& xf, const std::string& zone, int parent, int connA, int connB)
{
	Placed r;
	r.p = p;
	r.xf = xf;
	r.zone = p->zone != "neutral" || zone.empty() ? p->zone : zone;
	if (r.zone == "neutral" && !zone.empty()) r.zone = zone;
	r.parent = parent;
	r.depth = parent >= 0 ? rooms[size_t(parent)].depth + 1 : 0;
	r.minX = r.minY = 1e18;
	r.maxX = r.maxY = -1e18;
	for (const auto& [a, b] : p->segments)
	{
		r.segs.push_back({xf.Apply(a), xf.Apply(b)});
		grid.Add(r.segs.back().first, r.segs.back().second);
		for (Vec2 q : {r.segs.back().first, r.segs.back().second})
		{
			r.minX = std::min(r.minX, q.x);
			r.maxX = std::max(r.maxX, q.x);
			r.minY = std::min(r.minY, q.y);
			r.maxY = std::max(r.maxY, q.y);
		}
	}
	for (const auto& [a, b] : p->outline) r.outline.push_back({xf.Apply(a), xf.Apply(b)});
	for (Connector k : p->conns)
	{
		k.a = xf.Apply(k.a);
		k.b = xf.Apply(k.b);
		k.n = xf.Turn(k.n);
		k.floor += xf.dz;
		k.ceil += xf.dz;
		r.conns.push_back(k);
	}
	r.used.assign(r.conns.size(), 0);
	// the player gets in by the group of the connector it is joined by (the start room: the group of the start); the
	// other groups are cut off until a portal joins them
	r.entry = parent >= 0 ? p->conns[size_t(connB)].group : p->startGroup;
	for (size_t c = 0; c < r.conns.size(); ++c)
		if (r.conns[c].group != r.entry) r.used[c] = 4;
	const int index = int(rooms.size());
	if (parent >= 0)
	{
		AddJointToGrid(parent, connA, r.conns[size_t(connB)]);
		rooms[size_t(parent)].used[size_t(connA)] = 1;
		r.used[size_t(connB)] = 1;
		Joint j;
		j.a = parent;
		j.ca = connA;
		j.b = index;
		j.cb = connB;
		r.joint = int(joints.size());
		joints.push_back(j);
	}
	rooms.push_back(std::move(r));
	return index;
}

// the joint is taken too
void Builder::AddJointToGrid(int parent, int connA, const Connector& cb)
{
	const Connector& ca = rooms[size_t(parent)].conns[size_t(connA)];
	const double w = std::min(ca.len, cb.len);
	const Vec2 dir = Mul(Sub(ca.b, ca.a), 1.0 / ca.len), mid = Mul(Add(ca.a, ca.b), 0.5);
	const Vec2 a1 = Sub(mid, Mul(dir, w / 2)), a2 = Add(mid, Mul(dir, w / 2));
	const Vec2 b1 = Add(a2, Mul(ca.n, Gap)), b2 = Add(a1, Mul(ca.n, Gap));
	grid.Add(a2, b1);
	grid.Add(a1, b2);
	grid.Add(Mul(Add(a1, b2), 0.5), Mul(Add(a2, b1), 0.5));
}

void Builder::Unplace()
{
	const int index = int(rooms.size()) - 1;
	const Placed& last = rooms.back();
	if (last.parent >= 0)
	{
		const Joint& j = joints[size_t(last.joint)];
		rooms[size_t(j.a)].used[size_t(j.ca)] = 0;
		joints.pop_back();
	}
	// its portals: the other end is free again; a group it joined to the map is cut off again (nothing grew from it
	// after the portal: those rooms would come after this one)
	std::vector<PortalLink> keep;
	for (const auto& L : portals)
	{
		if (L.a != index && L.b != index)
		{
			keep.push_back(L);
			continue;
		}
		if (L.a == index) rooms[size_t(L.b)].used[size_t(L.cb)] = 0;
		else
		{
			Placed& A = rooms[size_t(L.a)];
			const int g = A.conns[size_t(L.ca)].group;
			for (size_t c = 0; c < A.conns.size(); ++c)
				if (A.conns[c].group == g && A.used[c] != 1) A.used[c] = 4;
		}
		--stats.portals;
		if (L.aligned) --stats.heightPortals;
		if (L.a == L.b) --stats.ownPortals;
	}
	portals.swap(keep);
	rooms.pop_back();
	grid.cells.clear();
	for (const auto& r : rooms)
		for (const auto& [a, b] : r.segs) grid.Add(a, b);
	for (const auto& j : joints) AddJointToGrid(j.a, j.ca, rooms[size_t(j.b)].conns[size_t(j.cb)]);
	for (const auto& L : portals)
	{
		const Connector& ka = rooms[size_t(L.a)].conns[size_t(L.ca)];
		const Connector& kb = rooms[size_t(L.b)].conns[size_t(L.cb)];
		AddPortalToGrid(ka, std::min(ka.len, kb.len));
		AddPortalToGrid(kb, std::min(ka.len, kb.len));
	}
}

// A connector that can be a portal: open (a door would need its own sector), one line (the portal is one line on
// each side) and wide enough for the player.
bool Builder::PortalConnector(const Connector& k)
{
	return !k.door && k.lines.size() <= 1 && k.len >= 32;
}

// The sector behind a portal, w wide at the middle of the connector and PortalDepth deep, meets no line (nor the
// one behind the other end, when given)
bool Builder::PortalSpace(const Connector& k, double w, const Connector* other) const
{
	const Vec2 dir = Mul(Sub(k.b, k.a), 1.0 / k.len), mid = Mul(Add(k.a, k.b), 0.5);
	const Vec2 c0 = Add(Sub(mid, Mul(dir, w / 2)), Mul(k.n, PortalDepth / 2)), c1 = Add(Add(mid, Mul(dir, w / 2)), Mul(k.n, PortalDepth / 2));
	if (grid.Near(c0, c1, PortalDepth / 2 - 0.5)) return false;
	if (other)
	{
		const Vec2 d2 = Mul(Sub(other->b, other->a), 1.0 / other->len), m2 = Mul(Add(other->a, other->b), 0.5);
		const Vec2 e0 = Add(Sub(m2, Mul(d2, w / 2)), Mul(other->n, PortalDepth / 2)), e1 = Add(Add(m2, Mul(d2, w / 2)), Mul(other->n, PortalDepth / 2));
		// two rectangles PortalDepth deep: apart when their middle lines are farther than PortalDepth (with the ends)
		if (SegmentDistance(c0, c1, e0, e1) < PortalDepth + 1) return false;
	}
	return true;
}

void Builder::AddPortalToGrid(const Connector& k, double w)
{
	const Vec2 dir = Mul(Sub(k.b, k.a), 1.0 / k.len), mid = Mul(Add(k.a, k.b), 0.5);
	const Vec2 u1 = Sub(mid, Mul(dir, w / 2)), u2 = Add(mid, Mul(dir, w / 2));
	const Vec2 q1 = Add(u1, Mul(k.n, PortalDepth)), q2 = Add(u2, Mul(k.n, PortalDepth));
	grid.Add(u1, q1);
	grid.Add(q1, q2);
	grid.Add(q2, u2);
}

// Joins a cut-off group of connectors of a room by a portal to a free connector of the same piece the player
// reaches: both portal connectors (PortalConnector), with 72 units of headroom at each end, 48 wide at least when
// their widths differ (the portal takes the narrower), and room behind both. The other connectors of the group are
// free from then on. Floors at different heights: a teleport portal aligned to the floors.
// Recipe 9 (2026-12-05, asked by the user: a group in a pit the player drops into, closed for want of a pair, left
// the player trapped there) tried the same piece first and then other rooms. Recipe 10 (2026-12-05, asked by the
// user: «the 1 and the 2 always joined», safer): the same piece only; a piece whose groups cannot all be joined is
// not placed there (Builder::TryAttach takes it back).
bool Builder::TryPortal(int room, int group)
{
	struct Cand
	{
		int c, q, d;
	};
	std::vector<Cand> list;
	const Placed& R = rooms[size_t(room)];
	for (size_t c = 0; c < R.conns.size(); ++c)
	{
		const Connector& k = R.conns[c];
		if (k.group != group || R.used[c] != 4) continue;
		if (!PortalConnector(k))
		{
			++portalWhy[0];
			continue;
		}
		const size_t q = size_t(room);
		for (size_t d = 0; d < rooms[q].conns.size(); ++d)
		{
			const Connector& e = rooms[q].conns[d];
			if (rooms[q].used[d] != 0) continue;
			if (!PortalConnector(e)) { ++portalWhy[0]; continue; }
			const bool sameFloor = std::fabs(k.floor - e.floor) <= 0.01, sameWidth = std::fabs(k.len - e.len) <= 2;
			// headroom: at each end its own (floors aligned) or the common one (same floor)
			if (sameFloor ? std::min(k.ceil, e.ceil) - k.floor < 72 : std::min(k.ceil - k.floor, e.ceil - e.floor) < 72) { ++portalWhy[2]; continue; }
			// a narrower portal: room for the player (32 wide) with some play
			if (!sameWidth && std::min(k.len, e.len) < 48) { ++portalWhy[1]; continue; }
			list.push_back({int(c), int(q), int(d)});
		}
	}
	if (list.empty()) return false;
	rng.Shuffle(list);
	for (const auto& x : list)
	{
		const Connector& k = rooms[size_t(room)].conns[size_t(x.c)];
		const Connector& e = rooms[size_t(x.q)].conns[size_t(x.d)];
		const double w = std::min(k.len, e.len);
		if (!PortalSpace(k, w, &e) || !PortalSpace(e, w, nullptr))
		{
			++portalWhy[3];
			continue;
		}
		Placed& A = rooms[size_t(room)];
		for (size_t c = 0; c < A.conns.size(); ++c)
			if (A.conns[c].group == group && A.used[c] == 4) A.used[c] = 0;
		A.used[size_t(x.c)] = 3;
		rooms[size_t(x.q)].used[size_t(x.d)] = 3;
		const bool aligned = std::fabs(k.floor - e.floor) > 0.01;
		portals.push_back({room, x.c, x.q, x.d, aligned});
		AddPortalToGrid(k, w);
		AddPortalToGrid(e, w);
		++stats.portals;
		if (aligned) ++stats.heightPortals;
		if (x.q == room) ++stats.ownPortals;
		return true;
	}
	return false;
}

// The groups are joined one by one: a group joined frees its other connectors, the pair of the next one. Tried
// again while one more gets joined (a group may only find its pair once a later one is joined).
bool Builder::LinkGroups(int room)
{
	for (bool more = true; more;)
	{
		std::set<int> cut;
		for (size_t c = 0; c < rooms[size_t(room)].conns.size(); ++c)
			if (rooms[size_t(room)].used[c] == 4) cut.insert(rooms[size_t(room)].conns[c].group);
		if (cut.empty()) return true;
		more = false;
		for (int g : cut) more = TryPortal(room, g) || more;
	}
	return false;
}

bool Builder::TryAttach(int room, int conn, const std::vector<const Prefab*>& all, const std::string& zone, int tries)
{
	const std::vector<const Prefab*> candidates = Unused(all);
	if (candidates.empty()) return false;
	const Connector ca = rooms[size_t(room)].conns[size_t(conn)];
	const Vec2 midA = Mul(Add(ca.a, ca.b), 0.5);
	const Vec2 target = Add(midA, Mul(ca.n, Gap));
	for (int t = 0; t < tries; ++t)
	{
		const Prefab* p = Pick(candidates);
		++pieceTries[p->map].picked;
		std::vector<int> rots = {0, 1, 2, 3};
		if (p->noRotate) rots = {0};
		rng.Shuffle(rots);
		std::vector<int> order(p->conns.size());
		std::iota(order.begin(), order.end(), 0);
		rng.Shuffle(order);
		for (int r : rots)
			for (int ci : order)
			{
				const Connector& cb = p->conns[size_t(ci)];
				// an exit room is entered by a connector the exit is reached from (its group)
				if (p->hasExit && !cb.exit) continue;
				Xform xf;
				xf.rot = r;
				const Vec2 nb = xf.Turn(cb.n);
				if (Dot(nb, ca.n) > -0.999999) { ++why[0]; continue; } // exactly opposite
				// what the author marked is kept: open joins open and door joins door (the pieces the
				// assembler makes itself, generated hallways and exit closets, take what the other side has)
				if (ca.door != cb.door && rooms[size_t(room)].p->source != "uzbloom" && p->source != "uzbloom") { ++why[1]; continue; }
				// exact widths (PROCINFO exactwidths): a connector of one of them joins only one as wide
				// (within 2 units: a cut can leave 126 or 127 for a 128)
				if (!opt.exactWidths.empty() && rooms[size_t(room)].p->source != "uzbloom" && p->source != "uzbloom")
				{
					auto standard = [&](double len) {
						for (double w : opt.exactWidths)
							if (std::fabs(len - w) <= 2) return w;
						return -1.0;
					};
					const double wa = standard(ca.len), wb = standard(cb.len);
					if ((wa > 0 || wb > 0) && wa != wb) { ++why[1]; continue; }
				}
				if (std::min(ca.len, cb.len) < 32) { ++why[1]; continue; } // the player is 32 wide
				const Vec2 midB = xf.Turn(Mul(Add(cb.a, cb.b), 0.5));
				xf.dx = target.x - midB.x;
				xf.dy = target.y - midB.y;
				xf.dz = ca.floor - cb.floor;
				if (std::min(ca.ceil, cb.ceil + xf.dz) - ca.floor < PassHeight()) { ++why[2]; continue; }
				if (Collides(*p, xf)) { ++why[3]; continue; }
				{
					// nothing else in the gap of the joint
					const double w = std::min(ca.len, cb.len);
					const Vec2 dir = Mul(Sub(ca.b, ca.a), 1.0 / ca.len);
					const Vec2 c0 = Add(Sub(midA, Mul(dir, w / 2)), Mul(ca.n, Gap / 2)), c1 = Add(Add(midA, Mul(dir, w / 2)), Mul(ca.n, Gap / 2));
					if (grid.Near(c0, c1, Gap / 2 - 0.5)) { ++why[4]; continue; }
				}
				const char before = rooms[size_t(room)].used[size_t(conn)];
				Place(p, xf, zone, room, conn, ci);
				// every other group of connectors joined to its own piece, or the piece does not go there
				if (!KeepIfJoined(p))
				{
					rooms[size_t(room)].used[size_t(conn)] = before;
					continue;
				}
				return true;
			}
	}
	return false;
}

int Builder::NewVertex(Vec2 p)
{
	Block v;
	v.SetNum("x", p.x);
	v.SetNum("y", p.y);
	out.vertices.push_back(std::move(v));
	return int(out.vertices.size() - 1);
}

int Builder::NewSide(int sector, const std::string& mid, const std::string& top, const std::string& bottom)
{
	Block s;
	s.SetInt("sector", sector);
	s.SetStr("texturetop", top);
	s.SetStr("texturebottom", bottom);
	s.SetStr("texturemiddle", mid);
	out.sides.push_back(std::move(s));
	return int(out.sides.size() - 1);
}

// Splits a line so that p1-p2 (in its direction) is a line of its own; the
// line keeps that middle part and the rest become copies.
int Builder::SplitLine(int line, Vec2 p1, Vec2 p2, int& v1, int& v2)
{
	Block& L = out.lines[size_t(line)];
	const int a = L.Int("v1"), b = L.Int("v2");
	const Vec2 A{out.vertices[size_t(a)].Num("x"), out.vertices[size_t(a)].Num("y")};
	const Vec2 B{out.vertices[size_t(b)].Num("x"), out.vertices[size_t(b)].Num("y")};
	v1 = Dist(A, p1) < 0.01 ? a : NewVertex(p1);
	v2 = Dist(B, p2) < 0.01 ? b : NewVertex(p2);
	auto copy = [&](int from, int to, double along) {
		Block c = out.lines[size_t(line)];
		c.SetInt("v1", from);
		c.SetInt("v2", to);
		Block s = out.sides[size_t(c.Int("sidefront"))];
		// sidedef offsetx is an integer in UDMF
		const double ox = s.Num("offsetx", 0) + along;
		s.SetInt("offsetx", std::llround(std::fmod(ox, 4096.0)));
		out.sides.push_back(std::move(s));
		c.SetInt("sidefront", long(out.sides.size() - 1));
		c.Erase("id");
		c.Erase("moreids");
		out.lines.push_back(std::move(c));
		lineRoom.push_back(lineRoom[size_t(line)]);
	};
	if (v1 != a) copy(a, v1, 0);
	if (v2 != b) copy(v2, b, Dist(A, p2));
	Block& M = out.lines[size_t(line)];
	M.SetInt("v1", v1);
	M.SetInt("v2", v2);
	if (v1 != a)
	{
		Block& s = out.sides[size_t(M.Int("sidefront"))];
		s.SetInt("offsetx", std::llround(std::fmod(s.Num("offsetx", 0) + Dist(A, p1), 4096.0)));
	}
	return line;
}

// The opening p1-p2 on a connector of one or several pieces in a row: each piece it covers is cut to it; first and
// last give the corners of the opening (v1, v2). The rest of each piece stays a wall.
std::vector<int> Builder::OpenConnector(const Placed& R, const Connector& k, Vec2 p1, Vec2 p2, int& v1, int& v2)
{
	std::vector<int> opened;
	const Vec2 d = Mul(Sub(k.b, k.a), 1.0 / k.len);
	const double s0 = Dot(Sub(p1, k.a), d), s1 = Dot(Sub(p2, k.a), d);
	v1 = v2 = -1;
	for (int piece : k.lines.empty() ? std::vector<int>{k.line} : k.lines)
	{
		const int line = int(R.inst.line) + piece;
		const Block& L = out.lines[size_t(line)];
		const Vec2 A0{out.vertices[size_t(L.Int("v1"))].Num("x"), out.vertices[size_t(L.Int("v1"))].Num("y")};
		const Vec2 B0{out.vertices[size_t(L.Int("v2"))].Num("x"), out.vertices[size_t(L.Int("v2"))].Num("y")};
		const double t0 = std::max(s0, Dot(Sub(A0, k.a), d)), t1 = std::min(s1, Dot(Sub(B0, k.a), d));
		if (t1 - t0 < 0.5) continue;
		int u1, u2;
		const size_t before = out.lines.size();
		SplitLine(line, Add(k.a, Mul(d, t0)), Add(k.a, Mul(d, t1)), u1, u2);
		for (size_t x = before; x < out.lines.size(); ++x) sealLines.push_back(int(x));
		if (v1 < 0) v1 = u1;
		v2 = u2;
		opened.push_back(line);
	}
	return opened;
}

// A portal: at each end the middle of the connector, as wide as the narrower one, becomes a two-sided line with a
// sector PortalDepth deep behind it (the heights of the place the player stands at the connector) and an interactive
// line portal (Line_SetPortal: arg0 the line id of the other end, arg1 its own, type 2, no height alignment) to the
// other end. Each end leads to the other, so both ways are seamless (portal.cpp: a 2-way interactive portal).
// With floors at different heights (link.aligned): type 1 (teleport) and arg3 1 (aligned to the floors).
void Builder::BuildPortal(const PortalLink& link)
{
	const Connector& ka = rooms[size_t(link.a)].conns[size_t(link.ca)];
	const Connector& kb = rooms[size_t(link.b)].conns[size_t(link.cb)];
	const double w = std::min(ka.len, kb.len);
	const int id[2] = {ids.line++, ids.line++};
	for (int end = 0; end < 2; ++end)
	{
		const Placed& R = rooms[size_t(end ? link.b : link.a)];
		const Connector& k = end ? kb : ka;
		const Vec2 dir = Mul(Sub(k.b, k.a), 1.0 / k.len), mid = Mul(Add(k.a, k.b), 0.5);
		int v1, v2;
		const std::vector<int> opened = OpenConnector(R, k, Sub(mid, Mul(dir, w / 2)), Add(mid, Mul(dir, w / 2)), v1, v2);
		if (opened.size() != 1) continue; // one line by PortalConnector; the check of the map finds a portal left out
		const int line = opened[0];
		const Block& S = out.sectors[R.inst.sector + size_t(k.sector)];
		Block H;
		H.SetNum("heightfloor", k.floor);
		H.SetNum("heightceiling", k.ceil);
		H.SetStr("texturefloor", S.Str("texturefloor", "-"));
		H.SetStr("textureceiling", S.Str("textureceiling", "-"));
		H.SetInt("lightlevel", S.Int("lightlevel", 160));
		out.sectors.push_back(std::move(H));
		const int hs = int(out.sectors.size() - 1);
		const std::string wall = k.wall.empty() ? "-" : k.wall;
		const Vec2 u1{out.vertices[size_t(v1)].Num("x"), out.vertices[size_t(v1)].Num("y")};
		const Vec2 u2{out.vertices[size_t(v2)].Num("x"), out.vertices[size_t(v2)].Num("y")};
		const int q1 = NewVertex(Add(u1, Mul(k.n, PortalDepth))), q2 = NewVertex(Add(u2, Mul(k.n, PortalDepth)));
		// the sector behind, on the right of its walls: v1 -> q1 -> q2 -> v2 and the portal line back to v1
		for (auto [from, to] : {std::pair{v1, q1}, std::pair{q1, q2}, std::pair{q2, v2}})
		{
			Block L;
			L.SetInt("v1", from);
			L.SetInt("v2", to);
			L.SetInt("sidefront", NewSide(hs, wall));
			L.SetFlag("blocking", true);
			out.lines.push_back(std::move(L));
			lineRoom.push_back(-1);
		}
		Block& F = out.sides[size_t(out.lines[size_t(line)].Int("sidefront"))];
		F.SetStr("texturemiddle", "-");
		F.SetStr("texturetop", wall);
		F.SetStr("texturebottom", wall);
		out.lines[size_t(line)].SetInt("sideback", NewSide(hs, "-", wall, wall));
		Block& L = out.lines[size_t(line)];
		for (const char* key : {"special", "arg0", "arg1", "arg2", "arg3", "arg4", "arg0str", "blocking", "blockeverything", "blockplayers"}) L.Erase(key);
		L.SetFlag("twosided", true);
		L.SetInt("special", 156);
		L.SetInt("arg0", id[1 - end]);
		L.SetInt("arg1", id[end]);
		L.SetInt("arg2", link.aligned ? 1 : 2);
		if (link.aligned) L.SetInt("arg3", 1);
		// its own line id (a line id the piece gave it stays, the new one goes in moreids)
		if (!L.Int("id", 0)) L.SetInt("id", id[end]);
		else L.SetStr("moreids", (L.Str("moreids").empty() ? "" : L.Str("moreids") + " ") + std::to_string(id[end]));
		lineRoom[size_t(line)] = -1;
	}
}

void Builder::BuildJoint(const Joint& j)
{
	const Placed& A = rooms[size_t(j.a)];
	const Placed& B = rooms[size_t(j.b)];
	const Connector& ca = A.conns[size_t(j.ca)];
	const Connector& cb = B.conns[size_t(j.cb)];
	const double w = std::min(ca.len, cb.len);
	const Vec2 dir = Mul(Sub(ca.b, ca.a), 1.0 / ca.len);
	const Vec2 mid = Mul(Add(ca.a, ca.b), 0.5);
	const Vec2 a1 = Sub(mid, Mul(dir, w / 2)), a2 = Add(mid, Mul(dir, w / 2));
	const Vec2 b1 = Add(a2, Mul(ca.n, Gap)), b2 = Add(a1, Mul(ca.n, Gap));
	auto cut = [&](const Placed& R, const Connector& k, Vec2 p1, Vec2 p2, int& v1, int& v2) { return OpenConnector(R, k, p1, p2, v1, v2); };
	int va1, va2, vb1, vb2;
	const std::vector<int> openA = cut(A, ca, a1, a2, va1, va2);
	const std::vector<int> openB = cut(B, cb, b1, b2, vb1, vb2);

	// the joint sector
	const Block& SA = out.sectors[size_t(A.inst.sector) + size_t(ca.sector)];
	const Block& SB = out.sectors[size_t(B.inst.sector) + size_t(cb.sector)];
	const double floor = ca.floor;
	const double ceil = std::min({ca.ceil, cb.ceil, floor + 128});
	Block J;
	J.SetNum("heightfloor", floor);
	J.SetNum("heightceiling", j.door ? floor : ceil);
	J.SetStr("texturefloor", SA.Str("texturefloor", "-"));
	J.SetStr("textureceiling", SA.Str("textureceiling", "-"));
	J.SetInt("lightlevel", (SA.Int("lightlevel", 160) + SB.Int("lightlevel", 160)) / 2);
	out.sectors.push_back(std::move(J));
	const int js = int(out.sectors.size() - 1);

	const std::string wall = ca.wall != "-" ? ca.wall : cb.wall;
	auto open = [&](int line, const std::string& roomWall) {
		Block& L = out.lines[size_t(line)];
		Block& F = out.sides[size_t(L.Int("sidefront"))];
		const std::string face = j.door && !opt.door.empty() ? opt.door : roomWall;
		F.SetStr("texturemiddle", "-");
		F.SetStr("texturetop", face);
		F.SetStr("texturebottom", roomWall);
		if (j.door)
		{
			F.SetNum("offsetx", 0);
			F.SetNum("offsety", 0);
		}
		L.SetInt("sideback", NewSide(js, "-", roomWall, roomWall));
		Block& L2 = out.lines[size_t(line)];
		// a connector the author marked on a wall with a special: the opened piece is a passage, not a switch
		for (const char* k : {"special", "arg0", "arg1", "arg2", "arg3", "arg4", "arg0str"}) L2.Erase(k);
		L2.SetFlag("twosided", true);
		L2.Erase("blocking");
		L2.Erase("blockeverything");
		L2.Erase("blockplayers");
		if (j.door)
		{
			L2.SetInt("special", j.lock ? 13 : 12);
			L2.SetInt("arg0", 0);
			L2.SetInt("arg1", 16);
			L2.SetInt("arg2", 150);
			L2.SetInt("arg3", j.lock);
			L2.SetFlag("playeruse", true);
			L2.SetFlag("repeatspecial", true);
			if (!j.lock) L2.SetFlag("monsteruse", true);
		}
		lineRoom[size_t(line)] = -1;
	};
	for (int line : openA) open(line, ca.wall != "-" ? ca.wall : wall);
	for (int line : openB) open(line, cb.wall != "-" ? cb.wall : wall);
	std::vector<int> both = openA;
	both.insert(both.end(), openB.begin(), openB.end());
	jointLines.push_back(std::move(both));
	const std::string side = j.door ? (!j.track.empty() ? j.track : !opt.doorTrack.empty() ? opt.doorTrack : wall) : wall;
	for (auto [from, to] : {std::pair{vb1, va2}, std::pair{va1, vb2}})
	{
		Block L;
		L.SetInt("v1", from);
		L.SetInt("v2", to);
		L.SetInt("sidefront", NewSide(js, side));
		L.SetFlag("blocking", true);
		if (j.door) L.SetFlag("dontpegbottom", true);
		out.lines.push_back(std::move(L));
		lineRoom.push_back(-1);
	}
	++stats.joints;
	if (j.door) ++stats.doors;
	if (j.lock) ++stats.locks;
}

void Builder::BuildGeometry()
{
	// control sectors go in a row below the map, where they meet nothing
	double minX = 1e18, minY = 1e18;
	for (const auto& r : rooms)
	{
		minX = std::min(minX, r.minX);
		minY = std::min(minY, r.minY);
	}
	double cursor = minX;
	for (size_t r = 0; r < rooms.size(); ++r)
	{
		auto& R = rooms[r];
		const bool keep = R.p->keepThings;
		const auto& cls = opt.classify;
		R.inst = Copy(*R.p, R.xf, [&](const Block& t) {
			const int c = cls ? cls(t.Int("type")) : Decoration;
			if (c & (PlayerStart | Key)) return false;
			if (c & (Monster | Pickup)) return keep;
			return true;
		});
		lineRoom.resize(out.lines.size(), int(r));
		if (!R.p->controlVertices.empty())
		{
			double bx0 = 1e18, by0 = 1e18, bx1 = -1e18, by1 = -1e18;
			for (int v : R.p->controlVertices)
			{
				const Block& V = out.vertices[R.inst.vertex + size_t(v)];
				bx0 = std::min(bx0, V.Num("x"));
				bx1 = std::max(bx1, V.Num("x"));
				by0 = std::min(by0, V.Num("y"));
				by1 = std::max(by1, V.Num("y"));
			}
			// the whole block below the map: its top 1024 units under the lowest line
			const double dx = cursor - bx0, dy = (minY - 1024) - by1;
			for (int v : R.p->controlVertices)
			{
				Block& V = out.vertices[R.inst.vertex + size_t(v)];
				V.SetNum("x", V.Num("x") + dx);
				V.SetNum("y", V.Num("y") + dy);
			}
			cursor += (bx1 - bx0) + 128;
			++stats.controlBlocks;
			if (getenv("UZB_PREFAB_DEBUG"))
				fprintf(stderr, "room %zu: %zu control vertices moved by %.1f %.1f (map min %.1f %.1f, block %.1f %.1f)\n", r,
					R.p->controlVertices.size(), dx, dy, minX, minY, bx0, by0);
		}
		roomSectors.emplace_back();
		for (size_t s = 0; s < R.inst.sectors; ++s) roomSectors.back().push_back(int(R.inst.sector + s));
	}
	if (getenv("UZB_PREFAB_DEBUG"))
	{
		for (size_t r = 0; r < rooms.size(); ++r)
			fprintf(stderr, "room %zu %s rot %d at %.2f %.2f %.2f: lines %zu-%zu sectors %zu-%zu\n", r, rooms[r].p->id.c_str(), rooms[r].xf.rot,
				rooms[r].xf.dx, rooms[r].xf.dy, rooms[r].xf.dz, rooms[r].inst.line, rooms[r].inst.line + rooms[r].inst.lines - 1, rooms[r].inst.sector,
				rooms[r].inst.sector + rooms[r].inst.sectors - 1);
		for (size_t k = 0; k < joints.size(); ++k)
		{
			const auto& j = joints[k];
			const auto& a = rooms[size_t(j.a)].conns[size_t(j.ca)];
			const auto& b = rooms[size_t(j.b)].conns[size_t(j.cb)];
			fprintf(stderr, "joint %zu: room %d line %d (%.2f,%.2f)-(%.2f,%.2f) len %.2f -> room %d line %d (%.2f,%.2f)-(%.2f,%.2f) len %.2f\n", k, j.a,
				a.line, a.a.x, a.a.y, a.b.x, a.b.y, a.len, j.b, b.line, b.a.x, b.a.y, b.b.x, b.b.y, b.len);
		}
	}
	for (const auto& j : joints) BuildJoint(j);
	for (const auto& link : portals) BuildPortal(link);
	// the walls connectors leave (unused, or the rest beside a joint) take the texture of the wall next to them:
	// a cut edge of Prefab Forge carries a stand-in texture. Since 2026-12-05 an unused connector with a middle
	// texture of its own keeps it (the author chooses what is seen where the map does not go on); only one without
	// it (or a cut edge) takes the texture of its neighbour
	for (const auto& R : rooms)
	{
		if (R.p->source == "uzbloom") continue;
		for (const auto& k : R.conns)
			for (int piece : k.lines.empty() ? std::vector<int>{k.line} : k.lines)
			{
				const size_t l = R.inst.line + size_t(piece);
				if (l >= out.lines.size() || out.lines[l].Int("sideback", -1) >= 0) continue;
				const long f = out.lines[l].Int("sidefront", -1);
				const std::string mid = f >= 0 && size_t(f) < out.sides.size() ? out.sides[size_t(f)].Str("texturemiddle", "-") : "-";
				if (!(mid.empty() || mid == "-") && !out.lines[l].Flag("user_cut")) continue;
				sealLines.push_back(int(l));
			}
	}
	// and so do the cut edges Prefab Forge marks (user_cut: a wall where the source map was open)
	for (size_t l = 0; l < out.lines.size(); ++l)
		if (out.lines[l].Flag("user_cut") && out.lines[l].Int("sideback", -1) < 0) sealLines.push_back(int(l));
	// A one-sided wall with no texture of its own (a cut edge, a connector left over, or a wall the author left
	// bare) in a sector whose ceiling or floor is sky shows the sky, as it did where the source map went on: it
	// gets Line_Horizon (9), which draws the floor and the ceiling of the sector out to the horizon (all sky when
	// both are sky) instead of a wall. Only walls without a special of their own; the others keep a texture.
	{
		const std::set<int> sealed(sealLines.begin(), sealLines.end());
		auto isSky = [](const std::string& t) { return Upper(t) == "F_SKY1"; };
		std::vector<int> keep;
		for (size_t l = 0; l < out.lines.size(); ++l)
		{
			Block& L = out.lines[l];
			const long f = L.Int("sidefront", -1);
			if (L.Int("sideback", -1) >= 0 || f < 0 || size_t(f) >= out.sides.size() || L.Int("special", 0) != 0) continue;
			const std::string mid = out.sides[size_t(f)].Str("texturemiddle", "-");
			if (!sealed.count(int(l)) && !(mid.empty() || mid == "-")) continue;
			const long s = out.sides[size_t(f)].Int("sector", -1);
			if (s < 0 || size_t(s) >= out.sectors.size()) continue;
			const Block& S = out.sectors[size_t(s)];
			if (!isSky(S.Str("textureceiling")) && !isSky(S.Str("texturefloor"))) continue;
			L.SetInt("special", 9);
			out.sides[size_t(f)].Erase("texturemiddle");
			++stats.horizons;
		}
		for (int l : sealLines)
			if (out.lines[size_t(l)].Int("special", 0) != 9) keep.push_back(l);
		sealLines.swap(keep);
	}
	MatchWalls(out, sealLines);
	for (auto& l : out.lines) l.Erase("user_cut");
}

Block Builder::Thing(int type, Vec2 p, int angle, bool allSkills)
{
	Block t;
	t.SetNum("x", p.x);
	t.SetNum("y", p.y);
	t.SetInt("angle", ((angle % 360) + 360) % 360);
	t.SetInt("type", type);
	for (int s = 1; s <= 5; ++s) t.SetFlag("skill" + std::to_string(s), allSkills || s >= 3);
	t.SetFlag("single", true);
	t.SetFlag("coop", true);
	taken.push_back(p);
	return t;
}

void Builder::PlaceThings(const MapGeom& g, ProgressResult open)
{
	auto usable = [&](int s) {
		if (s < 0 || !open.reached[size_t(s)]) return false;
		if (g.sectors[size_t(s)].hazard) return false;
		return g.sectors[size_t(s)].ceil - g.sectors[size_t(s)].floor >= 64;
	};
	auto free = [&](Vec2 q, double d) {
		for (Vec2 t : taken)
			if (Dist(t, q) < d) return false;
		return true;
	};
	auto randomPoint = [&](int room, double clear, Vec2& outP, double spacing = 48) {
		std::vector<int> list;
		double total = 0;
		for (int s : roomSectors[size_t(room)])
			if (usable(s))
			{
				list.push_back(s);
				total += g.sectors[size_t(s)].area;
			}
		if (list.empty() || total <= 0) return false;
		for (int tries = 0; tries < 48; ++tries)
		{
			double r = rng.Uniform() * total;
			int s = list.back();
			for (int c : list)
				if ((r -= g.sectors[size_t(c)].area) <= 0)
				{
					s = c;
					break;
				}
			const auto& S = g.sectors[size_t(s)];
			const Vec2 q{S.minX + rng.Uniform() * (S.maxX - S.minX), S.minY + rng.Uniform() * (S.maxY - S.minY)};
			if (g.SectorAt(q.x, q.y) != s || g.Clearance(q.x, q.y) < clear || !free(q, spacing)) continue;
			outP = q;
			return true;
		}
		return false;
	};
	auto spots = [&](int room, const char* kind) {
		std::vector<std::pair<Vec2, Spot>> v;
		for (const auto& s : rooms[size_t(room)].p->spots)
			if (s.kind == kind) v.push_back({rooms[size_t(room)].xf.Apply(s.p), s});
		return v;
	};
	auto pickType = [&](const std::vector<WeightedType>& pool) {
		double total = 0;
		for (const auto& w : pool)
			if (w.minLevel <= opt.level) total += w.weight;
		double r = rng.Uniform() * total;
		for (const auto& w : pool)
			if (w.minLevel <= opt.level && (r -= w.weight) <= 0) return w.type;
		return 0;
	};

	// keys: each one where the player gets with the keys before it
	const auto openReached = open.reached;
	for (size_t k = 0; k < keyRooms.size(); ++k)
	{
		std::set<int> held;
		for (size_t m = 0; m < k; ++m) held.insert(opt.keys[m].type);
		open.reached = Explore(g, start, keyLocks, false, held).reached;
		const int room = keyRooms[k];
		Vec2 q;
		auto list = spots(room, "key");
		bool ok = false;
		for (const auto& [p, s] : list)
			if (usable(g.SectorAt(p.x, p.y)) && free(p, 32) && g.Clearance(p.x, p.y) >= 16)
			{
				q = p;
				ok = true;
				break;
			}
		if (!ok) ok = randomPoint(room, 20, q);
		if (!ok)
		{
			// any reachable sector of the region before the lock, with less room
			for (int r2 = room; r2 >= 0 && !ok; r2 = rooms[size_t(r2)].parent) ok = randomPoint(r2, 20, q) || randomPoint(r2, 16, q, 20);
		}
		if (ok)
		{
			out.things.push_back(Thing(opt.keys[k].type, q, 0));
			++stats.keys;
		}
		else
		{
			// no place for the key: the door is not locked, the map stays completable
			for (int line : jointLines[size_t(lockJoints[k])])
			{
				Block& L = out.lines[size_t(line)];
				L.SetInt("special", 12);
				L.SetInt("arg3", 0);
				L.SetFlag("monsteruse", true);
			}
			--stats.locks;
			++stats.unlocked;
		}
	}
	open.reached = openReached;
	// monsters and items
	const double levelFactor = 0.7 + 0.1 * opt.level;
	for (size_t r = 1; r < rooms.size(); ++r)
	{
		if (rooms[r].p->keepThings) continue;
		double area = 0;
		for (int s : roomSectors[r])
			if (usable(s)) area += g.sectors[size_t(s)].area;
		const double big = area / 65536.0;
		int monsters = opt.monsters.empty() ? 0 : std::clamp(int(std::lround(big * 1.2 * opt.monsterDensity * levelFactor)), 0, 14);
		int items = opt.items.empty() ? 0 : std::clamp(int(std::lround(big * 0.6 * opt.itemDensity + 0.4)), 0, 8);
		for (const auto& [p, s] : spots(int(r), "monster"))
			for (int c = 0; c < s.count && monsters > 0; ++c)
			{
				const Vec2 q{p.x + (c % 3) * 40.0 - 40 * (c > 0), p.y + (c / 3) * 40.0};
				if (!usable(g.SectorAt(q.x, q.y)) || !free(q, 32) || g.Clearance(q.x, q.y) < 16) continue;
				const int type = pickType(opt.monsters);
				if (!type) break;
				out.things.push_back(Thing(type, q, s.angle, !rng.Chance(0.35)));
				--monsters;
				++stats.monsters;
			}
		for (; monsters > 0; --monsters)
		{
			Vec2 q;
			if (!randomPoint(int(r), 24, q) || Dist(q, start) < 256) continue;
			const int type = pickType(opt.monsters);
			if (!type) break;
			out.things.push_back(Thing(type, q, rng.Below(8) * 45, !rng.Chance(0.35)));
			++stats.monsters;
		}
		for (const auto& [p, s] : spots(int(r), "item"))
			if (items > 0 && usable(g.SectorAt(p.x, p.y)) && free(p, 24) && g.Clearance(p.x, p.y) >= 16)
			{
				if (const int type = pickType(opt.items))
				{
					out.things.push_back(Thing(type, p, s.angle));
					--items;
					++stats.items;
				}
			}
		for (; items > 0; --items)
		{
			Vec2 q;
			if (!randomPoint(int(r), 16, q)) continue;
			if (const int type = pickType(opt.items))
			{
				out.things.push_back(Thing(type, q, 0));
				++stats.items;
			}
		}
	}
}

void Builder::PlaceDecor(const MapGeom& g, const ProgressResult& open)
{
	std::vector<const Prefab*> decor;
	for (const auto& p : cat.prefabs)
		if (p.usable && p.IsDecor() && LevelOk(p)) decor.push_back(&p);
	if (decor.empty() || opt.decorDensity <= 0) return;
	auto clearOfDecor = [&](Vec2 q, double r) {
		for (const auto& [c, cr] : decorTaken)
			if (Dist(c, q) < r + cr + 8) return false;
		for (Vec2 t : taken)
			if (Dist(t, q) < r + 24) return false;
		return Dist(q, start) > r + 64;
	};
	std::vector<Vec2> openings;
	for (const auto& j : joints)
	{
		const auto& k = rooms[size_t(j.a)].conns[size_t(j.ca)];
		openings.push_back(Mul(Add(k.a, k.b), 0.5));
	}
	for (const auto& L : portals)
		for (const Connector* k : {&rooms[size_t(L.a)].conns[size_t(L.ca)], &rooms[size_t(L.b)].conns[size_t(L.cb)]}) openings.push_back(Mul(Add(k->a, k->b), 0.5));
	for (size_t r = 0; r < rooms.size(); ++r)
	{
		const Placed& R = rooms[r];
		struct WSlot
		{
			Vec2 p;
			int angle;
			std::string place;
			double size;
		};
		std::vector<WSlot> slots;
		for (const auto& s : R.p->slots)
			slots.push_back({R.xf.Apply(s.p), s.angle + 90 * R.xf.rot, s.place, s.size});
		if (slots.empty() && opt.autoSlots && !R.exitRoom)
		{
			double area = 0;
			std::vector<int> list;
			for (int s : roomSectors[r])
				if (open.reached[size_t(s)] && !g.sectors[size_t(s)].hazard && g.sectors[size_t(s)].ceil - g.sectors[size_t(s)].floor >= 96)
				{
					area += g.sectors[size_t(s)].area;
					list.push_back(s);
				}
			const int want = list.empty() ? 0 : std::min(4, int(area / 131072));
			for (int n = 0, tries = 0; n < want && tries < 40; ++tries)
			{
				const int s = list[size_t(rng.Below(int(list.size())))];
				const auto& S = g.sectors[size_t(s)];
				const Vec2 q{S.minX + rng.Uniform() * (S.maxX - S.minX), S.minY + rng.Uniform() * (S.maxY - S.minY)};
				if (g.SectorAt(q.x, q.y) != s) continue;
				const double c = g.Clearance(q.x, q.y);
				if (c < 72) continue;
				bool nearOpening = false;
				for (Vec2 o : openings) nearOpening = nearOpening || Dist(o, q) < 160;
				if (nearOpening) continue;
				slots.push_back({q, rng.Below(4) * 90, "floor", c - 24});
				++n;
			}
		}
		for (const auto& s : slots)
		{
			if (!rng.Chance(opt.decorDensity)) continue;
			const double I = Intensity(s.p, int(r));
			std::vector<const Prefab*> list;
			std::vector<double> weights;
			for (auto* d : decor)
			{
				const bool targets = std::find(d->targets.begin(), d->targets.end(), "any") != d->targets.end() ||
					std::find(d->targets.begin(), d->targets.end(), R.zone) != d->targets.end();
				if (!targets || d->size > s.size) continue;
				if (s.place != "floor" && d->geometry) continue;
				const bool invading = d->zone != "neutral" && d->zone != R.zone;
				list.push_back(d);
				weights.push_back(d->weight * (invading ? 0.25 + 1.5 * I : 1.25 - I));
			}
			if (list.empty()) continue;
			double total = std::accumulate(weights.begin(), weights.end(), 0.0), pick = rng.Uniform() * total;
			size_t i = 0;
			while (i + 1 < list.size() && (pick -= weights[i]) > 0) ++i;
			const Prefab* d = list[i];
			if (!clearOfDecor(s.p, d->size)) continue;
			Xform xf;
			xf.rot = d->noRotate ? 0 : s.place == "floor" ? rng.Below(4) : ((s.angle % 360 + 360) % 360 + 45) / 90 % 4;
			const Vec2 a = xf.Turn(d->anchor);
			xf.dx = s.p.x - a.x;
			xf.dy = s.p.y - a.y;
			const int host = g.SectorAt(s.p.x, s.p.y);
			if (host < 0) continue;
			if (d->geometry)
			{
				// an island inside the host sector, clear of every line
				xf.dz = g.sectors[size_t(host)].floor;
				bool ok = true;
				std::vector<int> near;
				for (const auto& [a0, b0] : d->segments)
				{
					const Vec2 p0 = xf.Apply(a0), p1 = xf.Apply(b0);
					if (g.SectorAt(p0.x, p0.y) != host) ok = false;
					g.LinesNear(std::min(p0.x, p1.x) - 16, std::min(p0.y, p1.y) - 16, std::max(p0.x, p1.x) + 16, std::max(p0.y, p1.y) + 16, near);
					for (int li : near)
					{
						const auto& L = g.lines[size_t(li)];
						if (SegmentDistance(p0, p1, g.verts[size_t(L.v1)], g.verts[size_t(L.v2)]) < 16) ok = false;
					}
					if (!ok) break;
				}
				if (!ok) continue;
				const InstanceInfo inst = Copy(*d, xf);
				lineRoom.resize(out.lines.size(), -1);
				const Block& H = out.sectors[size_t(host)];
				for (size_t s2 = inst.sector; s2 < inst.sector + inst.sectors; ++s2)
				{
					out.sectors[s2].SetNum("heightceiling", H.Num("heightceiling"));
					out.sectors[s2].SetStr("textureceiling", H.Str("textureceiling", "-"));
				}
				for (size_t l = inst.line; l < inst.line + inst.lines; ++l)
				{
					if (out.lines[l].Has("sideback")) continue;
					Block& F = out.sides[size_t(out.lines[l].Int("sidefront"))];
					const std::string tex = F.Str("texturemiddle", "-");
					F.SetStr("texturemiddle", "-");
					const int back = NewSide(host, "-", tex, tex);
					out.lines[l].SetInt("sideback", back);
					out.lines[l].SetFlag("twosided", true);
					out.lines[l].Erase("blocking");
				}
				++stats.decorIslands;
			}
			else
			{
				Copy(*d, xf);
				lineRoom.resize(out.lines.size(), -1);
				++stats.decorActors;
			}
			decorTaken.push_back({s.p, d->size});
		}
	}
}

void Builder::PlaceOverlays(const MapGeom& g, const ProgressResult& open)
{
	if (opt.overlays.empty() || opt.overlayDensity <= 0) return;
	SegGrid made;
	const size_t lineCount = out.lines.size();
	std::vector<int> near;
	for (size_t li = 0; li < lineCount && stats.overlays < opt.overlayMax; ++li)
	{
		const int room = li < lineRoom.size() ? lineRoom[li] : -1;
		if (room < 0) continue;
		const Block& L = out.lines[li];
		if (L.Has("sideback") || L.Int("special")) continue;
		auto it = opt.overlays.find(rooms[size_t(room)].zone);
		if (it == opt.overlays.end() || it->second.empty()) continue;
		const Block& F = out.sides[size_t(L.Int("sidefront"))];
		const int sector = F.Int("sector");
		if (sector < 0 || size_t(sector) >= g.sectors.size() || !open.reached[size_t(sector)]) continue;
		if (g.sectors[size_t(sector)].ceil - g.sectors[size_t(sector)].floor < 64 || F.Str("texturemiddle", "-") == "-") continue;
		const Vec2 a = g.verts[size_t(L.Int("v1"))], b = g.verts[size_t(L.Int("v2"))];
		const double len = Dist(a, b);
		if (len < 48) continue;
		const Vec2 mid = Mul(Add(a, b), 0.5);
		if (!rng.Chance(std::clamp(opt.overlayDensity * (0.3 + 1.4 * Intensity(mid, room)), 0.0, 1.0))) continue;
		const Vec2 d = Mul(Sub(b, a), 1.0 / len), inward{d.y, -d.x};
		const Vec2 p1 = Add(Add(a, Mul(d, 2)), inward), p2 = Add(Sub(b, Mul(d, 2)), inward);
		bool ok = !made.Near(p1, p2, 0.5);
		g.LinesNear(std::min(p1.x, p2.x) - 4, std::min(p1.y, p2.y) - 4, std::max(p1.x, p2.x) + 4, std::max(p1.y, p2.y) + 4, near);
		for (int k : near)
		{
			if (!ok) break;
			const auto& K = g.lines[size_t(k)];
			if (size_t(k) == li) continue;
			if (SegmentDistance(p1, p2, g.verts[size_t(K.v1)], g.verts[size_t(K.v2)]) < 0.5) ok = false;
		}
		if (!ok) continue;
		const std::string& tex = it->second[size_t(rng.Below(int(it->second.size())))];
		Block O;
		O.SetInt("v1", NewVertex(p1));
		O.SetInt("v2", NewVertex(p2));
		const int front = NewSide(sector, tex);
		out.sides[size_t(front)].SetNum("offsetx", 16.0 * rng.Below(16));
		O.SetInt("sidefront", front);
		O.SetInt("sideback", NewSide(sector, "-"));
		O.SetFlag("twosided", true);
		out.lines.push_back(std::move(O));
		made.Add(p1, p2);
		++stats.overlays;
	}
}

// Random events (FASE 1.6): in some rooms (not the start, not the pieces the
// assembler makes) a one-shot trigger (UZBEventTrigger, 32743, a SecActEnter
// that clears its special once it ran) in the sector the player enters the
// room through, running a named ACS script with (spot tid, room tag, level);
// map spots (9001) with that tid spread over the room, and that tag on every
// sector of the room. Without events nothing is drawn: maps stay the same.
void Builder::PlaceEvents(const MapGeom& g, const ProgressResult& open)
{
	std::vector<const EventDef*> pool;
	for (const auto& e : opt.events)
		if (e.weight > 0 && opt.level >= e.minLevel) pool.push_back(&e);
	if (pool.empty()) return;
	for (size_t r = 1; r < rooms.size(); ++r)
	{
		const Placed& R = rooms[r];
		if (R.p->source == "uzbloom" || R.joint < 0 || !rng.Chance(opt.eventChance)) continue;
		double total = 0;
		for (auto* e : pool) total += e->weight;
		double pick = rng.Uniform() * total;
		const EventDef* ev = pool.back();
		for (auto* e : pool)
			if ((pick -= e->weight) <= 0)
			{
				ev = e;
				break;
			}
		// the trigger: just inside the connector the player comes in by
		const Joint& J = joints[size_t(R.joint)];
		const int ci = J.b == int(r) ? J.cb : J.ca;
		if (ci < 0) continue;
		const Connector& k = R.conns[size_t(ci)];
		const int entry = int(R.inst.sector) + k.sector;
		Vec2 at = Sub(Mul(Add(k.a, k.b), 0.5), Mul(k.n, 24));
		if (g.SectorAt(at.x, at.y) != entry && !g.InteriorPoint(entry, 8, at)) continue;
		// the spots: free places in the reachable sectors of the room
		std::vector<int> list;
		double area = 0;
		for (int s : roomSectors[r])
			if (s >= 0 && open.reached[size_t(s)] && !g.sectors[size_t(s)].hazard && g.sectors[size_t(s)].ceil - g.sectors[size_t(s)].floor >= 64)
			{
				list.push_back(s);
				area += g.sectors[size_t(s)].area;
			}
		std::vector<Vec2> spots;
		// away from the entry and from other things; in a small room, closer
		for (int tries = 0; tries < 128 && int(spots.size()) < opt.eventSpots && area > 0; ++tries)
		{
			const bool small = tries >= 64;
			double a = rng.Uniform() * area;
			int s = list.back();
			for (int c : list)
				if ((a -= g.sectors[size_t(c)].area) <= 0)
				{
					s = c;
					break;
				}
			const auto& S = g.sectors[size_t(s)];
			const Vec2 q{S.minX + rng.Uniform() * (S.maxX - S.minX), S.minY + rng.Uniform() * (S.maxY - S.minY)};
			if (g.SectorAt(q.x, q.y) != s || g.Clearance(q.x, q.y) < (small ? 24 : 32) || Dist(q, at) < (small ? 64 : 128)) continue;
			bool free = true;
			for (Vec2 t : taken) free = free && Dist(t, q) >= (small ? 40 : 64);
			if (!free) continue;
			spots.push_back(q);
			taken.push_back(q);
		}
		if (spots.empty()) continue; // no room for the event here
		const int tid = ids.tid++;
		const int tag = ids.tag++;
		for (int s : roomSectors[r])
		{
			Block& S = out.sectors[size_t(s)];
			if (!S.Int("id")) S.SetInt("id", tag);
			else S.SetStr("moreids", (S.Str("moreids").empty() ? "" : S.Str("moreids") + " ") + std::to_string(tag));
		}
		for (Vec2 q : spots)
		{
			Block m = Thing(9001, q, 0);
			m.SetInt("id", tid);
			out.things.push_back(std::move(m));
		}
		Block t = Thing(32743, at, 0);
		t.SetInt("special", 80); // ACS_Execute, by name
		t.SetStr("arg0str", ev->script);
		t.SetInt("arg2", tid);
		t.SetInt("arg3", tag);
		t.SetInt("arg4", opt.level);
		out.things.push_back(std::move(t));
		stats.events.push_back(ev->script);
	}
}

// A skybox prefab, drawn by weight among those of this level, goes to the
// east of the map (or to the west when the east has no room), 1024 units
// away from every line: nothing joins it and the player never gets there.
// Its first SkyViewpoint keeps tid 0, which makes it the skybox of the whole
// level; the other things that are not decoration are left out.
void Builder::PlaceSkybox()
{
	std::vector<const Prefab*> list;
	for (const auto& p : cat.prefabs)
		if (p.usable && p.IsSkybox() && LevelOk(p)) list.push_back(&p);
	if (list.empty() || !(rng.Uniform() < opt.skybox)) return;
	const Prefab* p = Pick(list);
	double minX = 1e18, minY = 1e18, maxX = -1e18;
	for (const auto& v : out.vertices)
	{
		minX = std::min(minX, v.Num("x"));
		maxX = std::max(maxX, v.Num("x"));
		minY = std::min(minY, v.Num("y"));
	}
	if (out.vertices.empty()) return;
	const double width = p->maxX - p->minX;
	Xform xf;
	xf.dx = maxX + 1024 - p->minX;
	if (xf.dx + p->maxX > 32000) xf.dx = minX - 1024 - width - p->minX;
	if (xf.dx + p->minX < -32000) return; // no room on either side
	xf.dy = minY - p->minY;
	bool camera = false;
	const size_t first = out.things.size();
	Copy(*p, xf, [&](const Block& t) {
		if (t.Int("type") == SkyViewpointThing)
		{
			if (camera) return false;
			camera = true;
			return true;
		}
		const int c = opt.classify ? opt.classify(t.Int("type")) : Decoration;
		return c == Decoration;
	});
	for (size_t k = first; k < out.things.size(); ++k)
		if (out.things[k].Int("type") == SkyViewpointThing) out.things[k].Erase("id");
	stats.skybox = p->map;
}

bool Builder::Verify(std::string& failure)
{
	for (const auto& l : out.lines)
	{
		const auto bad = [&](const char* key, size_t limit) { return l.Has(key) && (l.Int(key) < 0 || size_t(l.Int(key)) >= limit); };
		if (bad("v1", out.vertices.size()) || bad("v2", out.vertices.size()) || bad("sidefront", out.sides.size()) || bad("sideback", out.sides.size()))
		{
			failure = "geometry: a line refers to a missing vertex or side";
			return false;
		}
	}
	for (const auto& s : out.sides)
		if (s.Int("sector") < 0 || size_t(s.Int("sector")) >= out.sectors.size())
		{
			failure = "geometry: a side refers to a missing sector";
			return false;
		}
	const MapGeom g(out, opt.crouch ? 28 : 56, opt.jump);
	const auto crossings = g.Crossings(4);
	if (!crossings.empty())
	{
		failure = "geometry: lines " + std::to_string(crossings[0].first) + " and " + std::to_string(crossings[0].second) + " cross";
		return false;
	}
	const auto r = Explore(g, start, keyLocks);
	if (r.startSector < 0)
	{
		failure = "progression: the player start is outside the map";
		return false;
	}
	if (getenv("UZB_PREFAB_DEBUG"))
	{
		fprintf(stderr, "verify: start (%.1f %.1f) in sector %d; reached:", start.x, start.y, r.startSector);
		for (size_t s = 0; s < r.reached.size(); ++s)
			if (r.reached[s]) fprintf(stderr, " %zu", s);
		fprintf(stderr, "\n");
		for (size_t i = 0; i < roomSectors.size(); ++i)
		{
			int n = 0;
			for (int s : roomSectors[i]) n += r.reached[size_t(s)];
			fprintf(stderr, "verify: room %zu reached %d of %zu sectors\n", i, n, roomSectors[i].size());
		}
		for (size_t k = 0; k < jointLines.size(); ++k)
		{
			const auto& A = out.lines[size_t(jointLines[k][0])];
			const int js = out.sides[size_t(A.Int("sideback"))].Int("sector");
			fprintf(stderr, "verify: joint %zu sector %d reached %d special %d lock %d\n", k, js, r.reached[size_t(js)], A.Int("special"), A.Int("arg3"));
		}
	}
	if (!r.exit)
	{
		failure = "progression: the exit is not reachable (keys " + std::to_string(r.keys.size()) + "/" + std::to_string(stats.keys) + ")";
		return false;
	}
	if (int(r.keys.size()) < stats.keys)
	{
		failure = "progression: a key is not reachable";
		return false;
	}
	// no trap (recipe 9, asked by the user): a closed group of connectors the player gets into (a pit to drop into)
	// must lead to the exit; the attempt fails otherwise and another map is made
	for (const auto& R : rooms)
		for (size_t c = 0; c < R.conns.size(); ++c)
		{
			if (R.used[c] != 4) continue;
			const int s = int(R.inst.sector) + R.conns[c].sector;
			if (getenv("UZB_PREFAB_DEBUG"))
				fprintf(stderr, "verify: closed group %d of %s (entry %d), sector %d (floor %.0f) reached %d\n", R.conns[c].group, R.p->id.c_str(), R.entry, s,
					R.conns[c].floor, s >= 0 && size_t(s) < r.reached.size() ? int(r.reached[size_t(s)]) : -1);
			if (s < 0 || size_t(s) >= r.reached.size() || !r.reached[size_t(s)]) continue;
			if (!ExploreFrom(g, s, keyLocks, true).exit)
			{
				failure = "progression: the player drops into a closed part of " + R.p->id + " and does not get out";
				return false;
			}
		}
	int reached = 0;
	for (size_t i = 0; i < roomSectors.size(); ++i)
		for (int s : roomSectors[i])
			if (r.reached[size_t(s)])
			{
				++reached;
				break;
			}
	std::ostringstream d;
	d << "verified: geometry valid (no crossing lines); progression proven (start to exit with " << r.keys.size() << " keys, " << reached << "/"
	  << rooms.size() << " rooms reached, " << r.steps << " steps)";
	details = d.str();
	return true;
}

bool Builder::Run(std::string& failure)
{
	std::vector<const Prefab*> roomsList, links, exits, starts;
	for (const auto& p : cat.prefabs)
	{
		if (!p.usable || !LevelOk(p)) continue;
		if (p.IsRoom())
		{
			if (p.hasExit) exits.push_back(&p);
			else
			{
				if (p.role != "exit") roomsList.push_back(&p);
				if (p.role == "start" && p.startable) starts.push_back(&p);
			}
		}
		else if (p.IsLink() && !p.hasExit)
			links.push_back(&p);
	}
	if (roomsList.empty())
	{
		failure = "the catalog has no usable room";
		return false;
	}
	// the start room
	std::string zone = PickZone();
	{
		std::vector<const Prefab*> list = starts;
		if (list.empty())
			for (auto* p : roomsList)
				if (p->role != "exit" && p->startable && (zone.empty() || p->zone == zone || p->zone == "neutral")) list.push_back(p);
		if (list.empty())
			for (auto* p : roomsList)
				if (p->startable) list.push_back(p);
		if (list.empty())
		{
			failure = "no room of the catalog has a place for the player start";
			return false;
		}
		// a start with room to grow: two connectors on the axes when there are such rooms
		std::vector<const Prefab*> open2;
		for (auto* p : list)
			if (p->AxisConnectors() >= 2) open2.push_back(p);
		// its groups of connectors joined to its own piece (recipe 10); another room or turn when they are not, and
		// in the end only rooms with one group
		for (int t = 0;; ++t)
		{
			if (t == 32)
			{
				for (auto* v : {&open2, &list})
					v->erase(std::remove_if(v->begin(), v->end(), [](const Prefab* q) { return q->groups > 1; }), v->end());
				if (list.empty())
				{
					failure = "no room for the start whose groups of connectors can be joined";
					return false;
				}
			}
			const Prefab* p = Pick(open2.empty() ? list : open2);
			++pieceTries[p->map].picked;
			Xform xf;
			xf.rot = p->noRotate ? 0 : rng.Below(4);
			Place(p, xf, zone.empty() ? p->zone : zone, -1, -1, -1);
			if (KeepIfJoined(p)) break;
		}
	}
	int target = opt.roomsMin > 0 ? opt.roomsMin + rng.Below(std::max(1, opt.roomsMax - opt.roomsMin + 1)) : 4 + opt.level + rng.Below(4);
	// without repeating, the map has at most as many rooms as there are different rooms (and the exit room)
	if (opt.maxRepeat > 0) target = std::min(target, int(roomsList.size()) * opt.maxRepeat + (exits.empty() ? 0 : 1));
	int roomCount = 1, stall = 0;
	while (roomCount < target && stall < 60)
	{
		std::vector<std::pair<int, int>> open;
		for (size_t r = 0; r < rooms.size(); ++r)
			for (size_t c = 0; c < rooms[r].conns.size(); ++c)
				if (!rooms[r].used[c]) open.push_back({int(r), int(c)});
		if (open.empty()) break;
		std::pair<int, int> pick = open[size_t(rng.Below(int(open.size())))];
		if (rng.Chance(0.6))
		{
			// grow from the newest rooms: a main path with branches
			std::vector<std::pair<int, int>> recent;
			for (const auto& o : open)
				if (o.first >= int(rooms.size()) - 3) recent.push_back(o);
			if (!recent.empty()) pick = recent[size_t(rng.Below(int(recent.size())))];
		}
		const Placed& A = rooms[size_t(pick.first)];
		std::string z = A.zone;
		if (!opt.zones.empty() && A.p->IsRoom() && !rng.Chance(opt.zoneCluster)) z = PickZone();
		const bool wantLink = A.p->IsRoom() && !links.empty() && rng.Chance(opt.hallways);
		// with few free connectors left, a dead end would stop the level: only
		// pieces that open the way further
		const bool needBranch = open.size() <= 2;
		auto filter = [&](const std::vector<const Prefab*>& src, bool anyZone) {
			std::vector<const Prefab*> v, branching;
			for (auto* p : src)
				if (anyZone || z.empty() || p->zone == z || p->zone == "neutral")
				{
					v.push_back(p);
					if (p->AxisConnectors() >= 2) branching.push_back(p);
				}
			return needBranch && !branching.empty() ? branching : v;
		};
		bool ok = false;
		for (int pass = 0; pass < 4 && !ok; ++pass)
		{
			const bool links_ = (pass % 2 == 0) == wantLink;
			const auto& src = links_ ? links : roomsList;
			ok = TryAttach(pick.first, pick.second, filter(src, pass >= 2), z, 8);
		}
		// no prefab fits: a hallway made for this connector (at most two in a row)
		if (!ok && opt.corridors)
		{
			int chain = 0; // generated hallways in a row up to here
			for (int x = pick.first; x >= 0 && rooms[size_t(x)].p->source == "uzbloom"; x = rooms[size_t(x)].parent) ++chain;
			if (chain < 2) ok = TryCorridor(pick.first, pick.second, z);
		}
		if (ok)
		{
			if (rooms.back().p->IsRoom()) ++roomCount;
			stall = 0;
		}
		else
		{
			rooms[size_t(pick.first)].used[size_t(pick.second)] = 2;
			++stall;
		}
	}
	if (getenv("UZB_PREFAB_DEBUG"))
		fprintf(stderr, "growth: %d rooms of %d; refusals direction %ld length %ld headroom %ld overlap %ld gap %ld groups %ld\n", roomCount, target, why[0], why[1],
			why[2], why[3], why[4], groupWhy);
	// the exit, as far as possible from the start; when every free connector
	// is blocked, the last rooms are taken away until the exit fits
	{
		bool placed = false;
		for (int backtrack = 0; !placed; ++backtrack)
		{
			// free connectors, and those where nothing fitted (the exit closet may); not the joined, the portals and
			// the cut-off groups
			std::vector<std::pair<int, int>> open;
			for (size_t r = 0; r < rooms.size(); ++r)
				for (size_t c = 0; c < rooms[r].conns.size(); ++c)
					if (rooms[r].used[c] == 0 || rooms[r].used[c] == 2) open.push_back({int(r), int(c)});
			std::stable_sort(open.begin(), open.end(), [&](const auto& a, const auto& b) { return rooms[size_t(a.first)].depth > rooms[size_t(b.first)].depth; });
			for (size_t i = 0; i < open.size() && !placed; ++i)
			{
				const std::string& z = rooms[size_t(open[i].first)].zone;
				if (!exits.empty()) placed = TryAttach(open[i].first, open[i].second, exits, z, 6);
				if (!placed)
				{
					placed = TryCloset(open[i].first, open[i].second, z);
					if (placed) stats.exitCloset = true;
				}
			}
			if (placed) break;
			if (rooms.size() <= 1 || backtrack >= 8)
			{
				failure = "no room for the exit";
				return false;
			}
			Unplace();
			++stats.backtracks;
		}
		rooms.back().exitRoom = true;
	}
	// since recipe 10 every placed piece has its groups joined; a group left cut off would be closed (its connectors
	// walls, that part of the piece not reached) and counted, and the check of the map rejects it if it is a trap
	for (const auto& R : rooms)
	{
		std::set<int> cut;
		for (size_t c = 0; c < R.conns.size(); ++c)
			if (R.used[c] == 4) cut.insert(R.conns[c].group);
		stats.closedGroups += int(cut.size());
	}
	if (getenv("UZB_PREFAB_DEBUG"))
		fprintf(stderr, "portals: %d, groups closed %d; refusals connector %ld too narrow %ld headroom %ld room behind %ld\n", stats.portals, stats.closedGroups,
			portalWhy[0], portalWhy[1], portalWhy[2], portalWhy[3]);

	// a map with too few rooms is a poor map: another attempt
	{
		int count = 0;
		for (const auto& r : rooms) count += r.p->IsRoom();
		const int least = std::max(3, target / 2);
		if (count < least && !lastAttempt) // the last attempt takes a small map rather than none
		{
			failure = "too few rooms (" + std::to_string(count) + " of " + std::to_string(target) + ")";
			return false;
		}
	}

	// zones and their frontiers
	frontier.assign(rooms.size(), 0);
	for (const auto& j : joints)
		if (rooms[size_t(j.a)].zone != rooms[size_t(j.b)].zone) frontier[size_t(j.a)] = frontier[size_t(j.b)] = 1;
	for (const auto& r : rooms)
	{
		if (r.p->IsRoom()) ++stats.rooms;
		else ++stats.links;
		++stats.zones[r.zone];
	}

	// doors, locks and keys
	// a joint is a door when the author marked it so (user_conn "door"); an open connector never gets one
	for (auto& j : joints) j.door = rooms[size_t(j.a)].conns[size_t(j.ca)].door || rooms[size_t(j.b)].conns[size_t(j.cb)].door;
	std::vector<int> path; // joints from the start to the exit
	for (int r = int(rooms.size()) - 1; rooms[size_t(r)].parent >= 0; r = rooms[size_t(r)].parent) path.push_back(rooms[size_t(r)].joint);
	std::reverse(path.begin(), path.end());
	// locks only on the doors the author marked on that path (not the first joint: the key needs a room before
	// the lock), spread along it; without doors on the path the map has no key
	std::vector<int> doorAt;
	for (int i = 1; i < int(path.size()); ++i)
		if (joints[size_t(path[size_t(i)])].door) doorAt.push_back(i);
	const int nKeys = std::min({opt.maxKeys, int(opt.keys.size()), int(doorAt.size()), 1 + (opt.level - 1) / 2});
	std::vector<int> lockAt;
	for (int k = 0; k < nKeys; ++k)
	{
		int at = int(doorAt.size()) * (k + 1) / (nKeys + 1);
		if (!lockAt.empty())
			while (at < int(doorAt.size()) && doorAt[size_t(at)] <= lockAt.back()) ++at;
		if (at >= int(doorAt.size())) break;
		lockAt.push_back(doorAt[size_t(at)]);
	}
	for (size_t k = 0; k < lockAt.size(); ++k)
	{
		Joint& j = joints[size_t(path[size_t(lockAt[k])])];
		lockJoints.push_back(path[size_t(lockAt[k])]);
		j.door = true;
		j.lock = opt.keys[k].lock;
		j.track = opt.keys[k].track;
		// the key: in the region reached with the keys before it
		std::set<int> blocked;
		for (size_t m = k; m < lockAt.size(); ++m) blocked.insert(path[size_t(lockAt[m])]);
		std::vector<int> region, previous;
		for (size_t r = 0; r < rooms.size(); ++r)
		{
			bool ok = true, before = true;
			for (int x = int(r); rooms[size_t(x)].parent >= 0; x = rooms[size_t(x)].parent)
			{
				if (blocked.count(rooms[size_t(x)].joint)) ok = false;
				if (k > 0 && rooms[size_t(x)].joint == path[size_t(lockAt[k - 1])]) before = false;
			}
			if (!ok) continue;
			region.push_back(int(r));
			if (k > 0 && before) previous.push_back(int(r));
		}
		std::vector<int> fresh;
		for (int r : region)
			if (std::find(previous.begin(), previous.end(), r) == previous.end() && rooms[size_t(r)].p->IsRoom()) fresh.push_back(r);
		if (fresh.empty()) fresh = region;
		std::stable_sort(fresh.begin(), fresh.end(), [&](int a, int b) { return rooms[size_t(a)].depth > rooms[size_t(b)].depth; });
		const int choice = fresh[size_t(rng.Below(std::min(3, int(fresh.size()))))];
		keyRooms.push_back(choice);
	}

	// geometry
	BuildGeometry();
	stats.lines = int(out.lines.size());
	stats.sectors = int(out.sectors.size());

	// the player start
	{
		const Placed& S = rooms[0];
		bool found = false;
		for (const auto& s : S.p->spots)
			if (s.kind == "start")
			{
				start = S.xf.Apply(s.p);
				startAngle = s.angle + 90 * S.xf.rot;
				found = true;
				break;
			}
		const MapGeom g0(out, opt.crouch ? 28 : 56, opt.jump);
		if (!found)
		{
			// in the sector in front of a used connector of the start room
			// (a joint; else a connector of the group the player starts in)
			size_t ci = S.used.size();
			for (size_t c = 0; c < S.used.size(); ++c)
				if (S.used[c] == 1)
				{
					ci = c;
					break;
				}
			for (size_t c = 0; c < S.used.size() && ci == S.used.size(); ++c)
				if (S.conns[c].group == S.entry) ci = c;
			if (ci == S.used.size()) ci = 0;
			const Connector& k = S.conns[ci];
			const int s = int(S.inst.sector) + k.sector;
			// the biggest sector of the room that leads to it and back, without
			// keys, with room for the player
			const auto from = ExploreFrom(g0, s, {});
			std::vector<int> list;
			for (int x : roomSectors[0])
				if (from.reached[size_t(x)]) list.push_back(x);
			std::stable_sort(list.begin(), list.end(), [&](int a, int b) { return g0.sectors[size_t(a)].area > g0.sectors[size_t(b)].area; });
			Vec2 q;
			bool placed = false;
			int tried = 0;
			for (int x : list)
			{
				if (g0.sectors[size_t(x)].ceil - g0.sectors[size_t(x)].floor < 56 || g0.sectors[size_t(x)].hazard) continue;
				if (!(g0.InteriorPoint(x, 24, q) || g0.InteriorPoint(x, 17, q))) continue;
				if (x != s && (++tried > 8 || !ExploreFrom(g0, x, {}).reached[size_t(s)])) continue;
				start = q;
				placed = true;
				break;
			}
			if (!placed) start = S.xf.Apply(S.p->startPoint);
			// away from the things the room brings (bushes, furniture...): the
			// nearest free point of the same sector
			auto crowded = [&](Vec2 p) {
				for (const auto& t : out.things)
					if (Dist({t.Num("x"), t.Num("y")}, p) < 48) return true;
				return false;
			};
			if (crowded(start))
			{
				const int ss = g0.SectorAt(start.x, start.y);
				Vec2 best = start;
				double bestD = 1e18;
				if (ss >= 0)
				{
					const auto& SS = g0.sectors[size_t(ss)];
					for (double y = SS.minY + 8; y < SS.maxY; y += 16)
						for (double x = SS.minX + 8; x < SS.maxX; x += 16)
						{
							const double d = Dist({x, y}, start);
							if (d >= bestD || g0.SectorAt(x, y) != ss || g0.Clearance(x, y) < 20 || crowded({x, y})) continue;
							best = {x, y};
							bestD = d;
						}
				}
				start = best;
			}
			// facing the most open direction (ties toward the way out), not a
			// wall a step away
			{
				const Vec2 out = Sub(Mul(Add(k.a, k.b), 0.5), start);
				const double toExit = std::atan2(out.y, out.x);
				double bestScore = -1;
				for (int a = 0; a < 16; ++a)
				{
					const double ang = a * 3.14159265358979 / 8;
					const Vec2 d{std::cos(ang), std::sin(ang)};
					double free = 0;
					const int from = g0.SectorAt(start.x, start.y);
					for (double t = 16; t <= 1024; t += 16)
					{
						const Vec2 p = Add(start, Mul(d, t));
						if (g0.SectorAt(p.x, p.y) < 0 || g0.Clearance(p.x, p.y) < 4) break;
						free = t;
						(void)from;
					}
					const double score = free + 64 * std::cos(ang - toExit);
					if (score > bestScore)
					{
						bestScore = score;
						startAngle = a * 360 / 16;
					}
				}
			}
			if (getenv("UZB_PREFAB_DEBUG"))
				fprintf(stderr, "start: connector sector %d, %zu candidates, placed %d at (%.1f %.1f) in sector %d\n", s, list.size(), int(placed), start.x,
					start.y, g0.SectorAt(start.x, start.y));
		}
		taken.push_back(start);
		const auto open = Explore(g0, start, keyLocks, true);
		PlaceThings(g0, open);
		PlaceDecor(g0, open);
		PlaceOverlays(g0, open);
		PlaceEvents(g0, open);
	}
	// last, so the maps of a catalog without skyboxes do not change
	PlaceSkybox();
	for (const auto& r : rooms)
		if (r.p->source != "uzbloom") stats.pieces.push_back(r.p->map);
	Block p1 = Thing(1, start, startAngle);
	out.things.insert(out.things.begin(), std::move(p1));
	stats.lines = int(out.lines.size());
	stats.sectors = int(out.sectors.size());
	stats.things = int(out.things.size());
	return Verify(failure);
}
}

std::vector<Diagnostic> Catalog::Errors() const
{
	std::vector<Diagnostic> out;
	for (const auto& p : prefabs)
		for (const auto& d : p.diags)
			if (d.error) out.push_back(d);
	return out;
}

Catalog MakeCatalog(std::vector<Prefab> prefabs)
{
	Catalog c;
	c.prefabs = std::move(prefabs);
	uint64_t h = 0xcbf29ce484222325ull;
	for (const auto& p : c.prefabs)
	{
		h = Fnv1a(p.id.data(), p.id.size(), h);
		h = Fnv1a(&p.hash, sizeof(p.hash), h);
		if (p.usable) ++c.usable;
	}
	c.digest = h;
	return c;
}

AssembleOptions ParseAssembleOptions(const std::vector<std::pair<std::string, std::string>>& config, std::vector<std::string>* unknown)
{
	AssembleOptions o;
	for (const auto& [key0, v] : config)
	{
		const std::string key = Lower(key0);
		if (key == "rooms")
		{
			const auto parts = ParseInts(v, '-');
			if (parts.empty() || parts.size() > 2 || parts[0] < 1 || (parts.size() == 2 && parts[1] < parts[0]))
				throw std::runtime_error("generator option 'rooms' needs \"min-max\" or a number");
			o.roomsMin = parts[0];
			o.roomsMax = parts.size() == 2 ? parts[1] : parts[0];
		}
		else if (key == "zones")
		{
			o.zones.clear();
			for (const auto& item : SplitWords(v))
			{
				const auto parts = SplitWords(item, ':');
				if (parts.empty() || parts.size() > 2) throw std::runtime_error("generator option 'zones': \"" + item + "\" (zone[:weight])");
				o.zones.push_back({Lower(parts[0]), parts.size() > 1 ? Number(key, parts[1]) : 1.0});
			}
		}
		else if (key == "zonecluster") o.zoneCluster = Unit(key, v);
		else if (key == "hallways") o.hallways = Unit(key, v);
		else if (key == "doors") o.doors = Unit(key, v);
		else if (key == "corridors") o.corridors = Number(key, v) != 0;
		else if (key == "repeat")
		{
			o.maxRepeat = int(Number(key, v));
			if (o.maxRepeat < 0) throw std::runtime_error("generator option 'repeat' must be 0 (no limit) or more");
		}
		else if (key == "crouch") o.crouch = Number(key, v) != 0;
		else if (key == "jump")
		{
			o.jump = Number(key, v);
			if (o.jump < 0 || o.jump > 128) throw std::runtime_error("generator option 'jump' must be from 0 to 128");
		}
		else if (key == "maxkeys") o.maxKeys = int(Number(key, v));
		else if (key == "keys")
		{
			o.keys.clear();
			for (const auto& item : SplitWords(v))
			{
				const auto parts = SplitWords(item, ':');
				if (parts.size() < 2 || parts.size() > 3) throw std::runtime_error("generator option 'keys': \"" + item + "\" (type:lock[:texture])");
				o.keys.push_back({int(Number(key, parts[0])), int(Number(key, parts[1])), parts.size() > 2 ? Upper(parts[2]) : std::string()});
			}
		}
		else if (key == "door") o.door = Upper(v);
		else if (key == "doortrack") o.doorTrack = Upper(v);
		else if (key == "monsters") o.monsters = Pool(key, v);
		else if (key == "events")
		{
			o.events.clear();
			for (const auto& item : SplitWords(v))
			{
				const auto parts = SplitWords(item, ':');
				if (parts.empty() || parts[0].empty() || parts.size() > 3) throw std::runtime_error("generator option 'events': \"" + item + "\" (script:weight[:minlevel])");
				EventDef e;
				e.script = parts[0];
				if (parts.size() >= 2) e.weight = Number(key, parts[1]);
				if (parts.size() == 3) e.minLevel = int(Number(key, parts[2]));
				o.events.push_back(e);
			}
		}
		else if (key == "eventchance") o.eventChance = Unit(key, v);
		else if (key == "exactwidths")
		{
			o.exactWidths.clear();
			for (const auto& w : SplitWords(v)) o.exactWidths.push_back(Number(key, w));
		}
		else if (key == "eventspots")
		{
			o.eventSpots = int(Number(key, v));
			if (o.eventSpots < 1 || o.eventSpots > 16) throw std::runtime_error("generator option 'eventspots' must be from 1 to 16");
		}
		else if (key == "items") o.items = Pool(key, v);
		else if (key == "monsterdensity") o.monsterDensity = Number(key, v);
		else if (key == "itemdensity") o.itemDensity = Number(key, v);
		else if (key.rfind("overlay.", 0) == 0)
		{
			auto& list = o.overlays[Lower(key.substr(8))];
			list.clear();
			for (const auto& t : SplitWords(v)) list.push_back(Upper(t));
		}
		else if (key == "overlaydensity") o.overlayDensity = Unit(key, v);
		else if (key == "overlaymax") o.overlayMax = int(Number(key, v));
		else if (key == "decordensity") o.decorDensity = Unit(key, v);
		else if (key == "autoslots") o.autoSlots = Number(key, v) != 0;
		else if (key == "skybox") o.skybox = Unit(key, v);
		else if (key == "invasion") o.invasion = Unit(key, v);
		else if (key == "invasioncell")
		{
			o.invasionCell = Number(key, v);
			if (o.invasionCell < 64) throw std::runtime_error("generator option 'invasioncell' must be 64 or more");
		}
		else if (key == "exitwall") o.exitWall = Upper(v);
		else if (key == "exitswitch") o.exitSwitch = Upper(v);
		else if (key == "exitfloor") o.exitFloor = Upper(v);
		else if (key == "exitceiling") o.exitCeiling = Upper(v);
		else if (unknown) unknown->push_back(key);
		else throw std::runtime_error("unknown generator option '" + key + "'");
	}
	return o;
}

AssembleResult Assemble(const Catalog& catalog, const AssembleOptions& options)
{
	const auto t0 = std::chrono::steady_clock::now();
	AssembleResult result;
	for (int attempt = 0; attempt < std::max(1, options.attempts); ++attempt)
	{
		Builder b(catalog, options, attempt, attempt + 1 == std::max(1, options.attempts));
		std::string failure;
		bool ok = false;
		try
		{
			ok = b.Run(failure);
		}
		catch (const std::exception& e)
		{
			failure = e.what();
		}
		for (const auto& [name, t] : b.pieceTries)
		{
			PieceTries& all = result.tries[name];
			all.picked += t.picked;
			all.placed += t.placed;
			all.groupsBack += t.groupsBack;
			all.noRoomBehind += t.noRoomBehind;
		}
		if (ok || attempt + 1 == std::max(1, options.attempts))
		{
			result.doc = std::move(b.out);
			result.stats = b.stats;
			result.acs = b.acsCopies;
			result.ok = ok;
			result.attempt = attempt;
			if (!ok) result.failures.push_back("attempt " + std::to_string(attempt) + ": " + failure);
			std::ostringstream r;
			const auto& s = result.stats;
			r << "UZBloom prefabs: " << s.rooms << " rooms, " << s.links << " hallways/junctions, " << s.joints << " joints (" << s.doors << " doors, "
			  << s.locks << " locked), " << s.keys << " keys, " << s.monsters << " monsters, " << s.items << " items, decor " << s.decorActors << " groups + "
			  << s.decorIslands << " islands, " << s.overlays << " overlays; " << s.lines << " lines, " << s.sectors << " sectors";
			if (s.exitCloset) r << "; exit closet";
			if (s.backtracks) r << "; " << s.backtracks << " rooms taken away for the exit";
			if (s.corridors) r << "; " << s.corridors << " generated hallways";
			if (s.unlocked) r << "; " << s.unlocked << " locks dropped (no place for the key)";
			if (!s.skybox.empty()) r << "; skybox " << s.skybox;
			if (s.horizons) r << "; " << s.horizons << " sky walls";
			if (s.portals) r << "; " << s.portals << " portals (" << s.ownPortals << " in the same piece, " << s.heightPortals << " between heights)";
			if (s.closedGroups) r << "; " << s.closedGroups << " connector groups closed";
			if (!result.acs.empty()) r << "; " << result.acs.size() << " copies of pieces with ACS scripts";
			if (!s.events.empty())
			{
				r << "; events";
				for (const auto& name : s.events) r << ' ' << name;
			}
			if (!s.pieces.empty())
			{
				r << "; pieces";
				for (const auto& name : s.pieces) r << ' ' << name;
			}
			r << "; zones";
			for (const auto& [z, n] : s.zones) r << ' ' << (z.empty() ? "-" : z) << ' ' << n;
			r << "; attempt " << attempt;
			r << (ok ? "\n  " + b.details : "\n  NOT VERIFIED: " + failure);
			for (const auto& f : result.failures) r << "\n  rejected " << f;
			result.report = r.str();
			break;
		}
		result.failures.push_back("attempt " + std::to_string(attempt) + ": " + failure);
	}
	result.ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
	return result;
}

std::vector<uint8_t> AssembledWad(const UdmfDoc& doc, const std::string& mapName)
{
	const std::string text = WriteUdmf(doc);
	std::vector<WadLump> lumps;
	lumps.push_back({mapName, {}});
	lumps.push_back({"TEXTMAP", std::vector<uint8_t>(text.begin(), text.end())});
	lumps.push_back({"ENDMAP", {}});
	return WriteWad(lumps);
}
}
