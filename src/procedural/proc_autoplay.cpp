// SPDX-License-Identifier: GPL-3.0-or-later
// UZBloom automated playtest (FASE 1.4.5). See proc_autoplay.h.
//
// The plan comes from the same model that accepts the map
// (DirectorNav::Progress over the generated lumps): for every stage of the
// progression, take the keys that become reachable and use the lines that
// open what the next stage needs, then use or cross the exit. The execution
// only writes the ticcmd a player would send: run, turn, strafe, use, fire.
// Doors open by using them, lifts by their lines, monsters are fought with
// whatever the player holds. Being stuck is answered as a player would
// (use, step aside, take another way); dying restarts the map as the game
// does. Nothing is teleported, no cheat is used and no rule is changed.
#include "proc_autoplay.h"

#include "proc_startup.h"
#include "obsidian/v20_director_nav.h"

#include "actor.h"
#include "c_cvars.h"
#include "c_dispatch.h"
#include "d_player.h"
#include "d_protocol.h"
#include "d_event.h"
#include "doomstat.h"
#include "g_game.h"
#include "g_levellocals.h"
#include "p_local.h"
#include "printf.h"

#include <algorithm>
#include <cmath>
#include <queue>
#include <unordered_map>
#include <cstdio>
#include <tuple>
#include <cstring>
#include <memory>
#include <string>
#include <vector>

CVAR(Bool, uzb_autoplay, false, 0)
CVAR(Int, uzb_autoplay_limit, 63000, 0) // game tics (30 minutes)
CVAR(Bool, uzb_autoplay_quit, false, 0)  // quit after the first map
CVAR(Bool, uzb_autoplay_dump, false, 0)  // writes the played map as <map>-autoplay.wad

extern int forwardmove[2], sidemove[2];

namespace BloomProc
{
using namespace Obsidian::V20::DirectorNav;
namespace Doom = Obsidian::V20::Csg::Doom;

namespace
{
bool ReadMap(const WadBytes& wad, Doom::MapOutput& out)
{
	if (wad.size() < 12) return false;
	auto u32 = [&](size_t at) { uint32_t v; std::memcpy(&v, wad.data() + at, 4); return v; };
	const uint32_t count = u32(4), dir = u32(8);
	bool any = false;
	for (uint32_t i = 0; i < count; ++i)
	{
		const size_t e = dir + size_t(i) * 16;
		if (e + 16 > wad.size()) return false;
		const uint32_t pos = u32(e), size = u32(e + 4);
		char name[9] = {};
		std::memcpy(name, wad.data() + e + 8, 8);
		if (pos + size_t(size) > wad.size()) return false;
		auto fill = [&](auto& vec) {
			using T = typename std::decay_t<decltype(vec)>::value_type;
			vec.resize(size / sizeof(T));
			if (!vec.empty()) std::memcpy(vec.data(), wad.data() + pos, vec.size() * sizeof(T));
			any = true;
		};
		if (!std::strcmp(name, "VERTEXES") && out.vertexes.empty()) fill(out.vertexes);
		else if (!std::strcmp(name, "LINEDEFS") && out.linedefs.empty()) fill(out.linedefs);
		else if (!std::strcmp(name, "SIDEDEFS") && out.sidedefs.empty()) fill(out.sidedefs);
		else if (!std::strcmp(name, "SECTORS") && out.sectors.empty()) fill(out.sectors);
		else if (!std::strcmp(name, "THINGS") && out.things.empty()) fill(out.things);
	}
	return any && !out.linedefs.empty();
}

struct PlayObjective
{
	enum Kind { Key, Line, Exit } kind;
	double x = 0, y = 0;	// target point (thing, or a point in front of the line)
	int line = -1;			// Line, Exit
	int key = -1;			// Key
	int stage = 0;
	bool gun = false;
	int tries = 0;
	std::string what;
};

struct PlaySession
{
	std::string map;
	Doom::MapOutput lumps;
	std::unique_ptr<Nav> nav;
	std::vector<Stage> stages;
	std::vector<PlayObjective> objectives;
	size_t current = 0;
	std::vector<std::pair<double, double>> path;
	// walking grid (16 units): region of each cell, cells too close to a wall
	int gw = 0, gh = 0;
	double gx0 = 0, gy0 = 0;
	std::vector<int> cellRegion;
	std::vector<char> cellBlocked;
	std::unordered_map<long, std::vector<long>> jumps; // teleport lines
	size_t waypoint = 0;
	int stageForPath = -1;
	// progress and the answers to being stuck
	double lastX = 0, lastY = 0;
	int lastCheck = 0, stuck = 0, objectiveStart = 0, interact = 0;
	int useHeld = 0, side = 1;
	int deaths = 0, skipped = 0;
	double bestDist = 1e18;
	int bestTime = 0;
	bool started = false, finished = false;
	std::string failure;
};
PlaySession S;

double Yaw(AActor* mo) { return mo->Angles.Yaw.Degrees(); }

// the point in front of a line on the side of a region reached in a stage
bool FrontPoint(const Nav& nav, int li, const std::vector<char>& nreach, double& x, double& y)
{
	const auto& l = nav.m.linedefs[li];
	const auto& a = nav.m.vertexes[l.start];
	const auto& b = nav.m.vertexes[l.end];
	const double len = std::hypot(double(b.x - a.x), double(b.y - a.y)) + 1e-9;
	const double nx = (b.y - a.y) / len, ny = -(b.x - a.x) / len;
	const double mx = (a.x + b.x) / 2.0, my = (a.y + b.y) / 2.0;
	for (double d : { 36.0, 24.0, 48.0, 64.0 })
		for (double sg : { 1.0, -1.0 })
		{
			const double px = mx + nx * d * sg, py = my + ny * d * sg;
			const int r = nav.RegionAt(px, py);
			if (r >= 0 && nreach[r]) { x = px; y = py; return true; }
		}
	x = mx + nx * 36;
	y = my + ny * 36;
	return false;
}

void Plan(PlaySession& s)
{
	Nav& nav = *s.nav;
	int startRegion = -1;
	for (const auto& t : s.lumps.things)
		if (t.type == 1) startRegion = nav.RegionAt(t.x, t.y);
	s.stages = nav.Progress({ startRegion });
	s.objectives.clear();
	for (size_t k = 0; k + 1 < s.stages.size(); ++k)
	{
		const Stage& st = s.stages[k];
		const Stage& nx = s.stages[k + 1];
		for (const auto& t : s.lumps.things)
		{
			const int key = KeyOfThing(t.type);
			if (key == KeyNone || st.keys.have[key] || !nx.keys.have[key]) continue;
			if (!nav.Touchable(t.x, t.y, st.nreach)) continue;
			PlayObjective o{ PlayObjective::Key, double(t.x), double(t.y) };
			o.key = key;
			o.stage = int(k);
			o.what = "key " + std::to_string(key);
			s.objectives.push_back(o);
		}
		for (int tag : nx.tags)
		{
			if (st.tags.count(tag)) continue;
			auto it = nav.activators.find(tag);
			if (it == nav.activators.end()) continue;
			for (const auto& a : it->second)
			{
				if (!nx.keys.Meets(a.key)) continue;
				if (!(a.gun ? nav.Shootable(a.line, st.nreach) : nav.Usable(a.line, st.nreach))) continue;
				PlayObjective o{ PlayObjective::Line };
				o.line = a.line;
				o.gun = a.gun;
				o.stage = int(k);
				FrontPoint(nav, a.line, st.nreach, o.x, o.y);
				o.what = "line " + std::to_string(a.line) + " (tag " + std::to_string(tag) + ")";
				s.objectives.push_back(o);
				break;
			}
		}
	}
	// the exit: a normal exit before a secret one
	const Stage& last = s.stages.back();
	for (int pass = 0; pass < 2; ++pass)
		for (size_t li = 0; li < s.lumps.linedefs.size(); ++li)
		{
			const int t = s.lumps.linedefs[li].type;
			const bool normal = t == 11 || t == 52 || t == 197;
			if (!IsIn(t, Exits) || (pass == 0) != normal || !nav.Usable(int(li), last.nreach)) continue;
			PlayObjective o{ PlayObjective::Exit };
			o.line = int(li);
			o.gun = t == 197 || t == 198;
			o.stage = int(s.stages.size()) - 1;
			FrontPoint(nav, int(li), last.nreach, o.x, o.y);
			o.what = "exit line " + std::to_string(li);
			s.objectives.push_back(o);
			pass = 2;
			break;
		}
	Printf("UZBloom autoplay %s: %zu stages, %zu objectives\n", s.map.c_str(), s.stages.size(), s.objectives.size());
}

constexpr double CellSize = 16;

void BuildGrid(PlaySession& s)
{
	Nav& nav = *s.nav;
	s.gx0 = nav.minX;
	s.gy0 = nav.minY;
	s.gw = int((nav.maxX - nav.minX) / CellSize) + 2;
	s.gh = int((nav.maxY - nav.minY) / CellSize) + 2;
	s.cellRegion.assign(size_t(s.gw) * s.gh, -1);
	s.cellBlocked.assign(size_t(s.gw) * s.gh, 0);
	for (int y = 0; y < s.gh; ++y)
		for (int x = 0; x < s.gw; ++x)
		{
			const double px = s.gx0 + (x + 0.5) * CellSize, py = s.gy0 + (y + 0.5) * CellSize;
			const int sct = nav.SectorAt(px, py);
			if (sct >= 0) s.cellRegion[size_t(y) * s.gw + x] = nav.RegionNear(px, py, sct);
		}
	// teleport lines: the cells along them lead to the destination's cell
	for (auto [li, dest] : nav.teleportLines)
	{
		long to = -1;
		for (const auto& t : nav.m.things)
			if (t.type == 14 && nav.SectorAt(t.x, t.y) == dest)
			{
				const int cx = std::clamp(int((t.x - s.gx0) / CellSize), 0, s.gw - 1), cy = std::clamp(int((t.y - s.gy0) / CellSize), 0, s.gh - 1);
				to = long(cy) * s.gw + cx;
				break;
			}
		if (to < 0) continue;
		const auto& l = nav.m.linedefs[li];
		const auto& a = nav.m.vertexes[l.start];
		const auto& e = nav.m.vertexes[l.end];
		const int x1 = int((std::min(a.x, e.x) - 16 - s.gx0) / CellSize), x2 = int((std::max(a.x, e.x) + 16 - s.gx0) / CellSize);
		const int y1 = int((std::min(a.y, e.y) - 16 - s.gy0) / CellSize), y2 = int((std::max(a.y, e.y) + 16 - s.gy0) / CellSize);
		for (int y = std::max(0, y1); y <= std::min(s.gh - 1, y2); ++y)
			for (int x = std::max(0, x1); x <= std::min(s.gw - 1, x2); ++x)
			{
				const double px = s.gx0 + (x + 0.5) * CellSize, py = s.gy0 + (y + 0.5) * CellSize;
				if (Nav::PointSeg(px, py, a, e) < 16) s.jumps[long(y) * s.gw + x].push_back(to);
			}
	}
	// the player's radius: cells within 14 units of a wall or a blocking line
	for (const auto& l : nav.m.linedefs)
	{
		const int f = nav.FrontSector(l), bk = nav.BackSector(l);
		if (!(bk < 0 || f < 0 || (l.flags & 1))) continue;
		const auto& a = nav.m.vertexes[l.start];
		const auto& e = nav.m.vertexes[l.end];
		const int x1 = int((std::min(a.x, e.x) - 14 - s.gx0) / CellSize), x2 = int((std::max(a.x, e.x) + 14 - s.gx0) / CellSize);
		const int y1 = int((std::min(a.y, e.y) - 14 - s.gy0) / CellSize), y2 = int((std::max(a.y, e.y) + 14 - s.gy0) / CellSize);
		for (int y = std::max(0, y1); y <= std::min(s.gh - 1, y2); ++y)
			for (int x = std::max(0, x1); x <= std::min(s.gw - 1, x2); ++x)
			{
				const double px = s.gx0 + (x + 0.5) * CellSize, py = s.gy0 + (y + 0.5) * CellSize;
				if (Nav::PointSeg(px, py, a, e) < 14) s.cellBlocked[size_t(y) * s.gw + x] = 1;
			}
	}
}

// moving from region a to region b: the same region, a link the model
// allows, or a link through one region between (doors, thin sectors)
bool Step(PlaySession& s, int a, int b)
{
	if (a == b) return true;
	if (a < 0 || b < 0) return false;
	Nav& nav = *s.nav;
	if (nav.regionCrack[b]) return false;
	for (auto [o, line] : nav.nodeLinks[a])
	{
		if (o == b && nav.Pass(nav.nodeSector[a], nav.nodeSector[b], line)) return true;
		if (o != b && nav.Pass(nav.nodeSector[a], nav.nodeSector[o], line))
			for (auto [o2, line2] : nav.nodeLinks[o])
				if (o2 == b && nav.Pass(nav.nodeSector[o], nav.nodeSector[b], line2)) return true;
	}
	for (int t : nav.nodeTeleports[a])
		if (t == b) return true;
	return false;
}

// A* over the walking grid from the player to the target, then the path
// shortened to the points where it turns
void PathTo(PlaySession& s, AActor* mo, double tx, double ty, int stage, bool open = false);
void PathTo(PlaySession& s, AActor* mo, double tx, double ty, int stage, bool open)
{
	Nav& nav = *s.nav;
	// the state of the objective's stage (keys taken and switches used
	// before it); when it gives no way, the most open state of the map
	if (open) nav.SetAllOpen();
	else
	{
		const Stage& st = s.stages[std::min<size_t>(stage, s.stages.size() - 1)];
		nav.SetState(st.keys, st.tags);
	}
	s.path.clear();
	s.waypoint = 0;
	if (s.cellRegion.empty()) BuildGrid(s);
	auto cellOf = [&](double x, double y) { return std::pair{ std::clamp(int((x - s.gx0) / CellSize), 0, s.gw - 1), std::clamp(int((y - s.gy0) / CellSize), 0, s.gh - 1) }; };
	auto idx = [&](int x, int y) { return size_t(y) * s.gw + x; };
	auto walk = [&](size_t i) { return s.cellRegion[i] >= 0 && !s.cellBlocked[i]; };
	auto nearest = [&](double x, double y) -> long {
		auto [cx, cy] = cellOf(x, y);
		for (int r = 0; r < 6; ++r)
			for (int dy = -r; dy <= r; ++dy)
				for (int dx = -r; dx <= r; ++dx)
				{
					const int nx = cx + dx, ny = cy + dy;
					if (nx < 0 || ny < 0 || nx >= s.gw || ny >= s.gh) continue;
					if (walk(idx(nx, ny))) return long(idx(nx, ny));
				}
		return -1;
	};
	const long from = nearest(mo->X(), mo->Y()), to = nearest(tx, ty);
	if (from < 0 || to < 0)
	{
		s.path.push_back({ tx, ty });
		return;
	}
	const size_t n = s.cellRegion.size();
	std::vector<float> g(n, 1e30f);
	std::vector<int> prev(n, -1);
	using QE = std::pair<float, long>;
	std::priority_queue<QE, std::vector<QE>, std::greater<QE>> q;
	const int tox = int(to % s.gw), toy = int(to / s.gw);
	g[from] = 0;
	q.push({ 0, from });
	int expanded = 0;
	while (!q.empty() && expanded < 400000)
	{
		auto [f, c] = q.top();
		q.pop();
		if (c == to) break;
		++expanded;
		const int cx = int(c % s.gw), cy = int(c / s.gw);
		for (int dy = -1; dy <= 1; ++dy)
			for (int dx = -1; dx <= 1; ++dx)
			{
				if (!dx && !dy) continue;
				const int nx = cx + dx, ny = cy + dy;
				if (nx < 0 || ny < 0 || nx >= s.gw || ny >= s.gh) continue;
				const size_t ni = idx(nx, ny);
				if (!walk(ni)) continue;
				if (dx && dy && (!walk(idx(cx + dx, cy)) || !walk(idx(cx, cy + dy)))) continue;
				if (!Step(s, s.cellRegion[c], s.cellRegion[ni])) continue;
				const float ng = g[c] + ((dx && dy) ? 1.4142f : 1.f);
				if (ng >= g[ni]) continue;
				g[ni] = ng;
				prev[ni] = int(c);
				const float h = float(std::hypot(double(nx - tox), double(ny - toy)));
				q.push({ ng + h, long(ni) });
			}
		if (auto it = s.jumps.find(c); it != s.jumps.end())
			for (long ni : it->second)
			{
				const float ng = g[c] + 1;
				if (ng >= g[ni]) continue;
				g[ni] = ng;
				prev[ni] = int(c);
				q.push({ ng + float(std::hypot(double(ni % s.gw - tox), double(ni / s.gw - toy))), ni });
			}
	}
	if (prev[to] < 0 && !open)
	{
		PathTo(s, mo, tx, ty, stage, true);
		return;
	}
	if (prev[to] < 0)
	{
		// no way on the grid: the portals of the region graph (the stuck
		// answers follow where they cut a corner)
		const int ra = nav.RegionAt(mo->X(), mo->Y()), rb = nav.RegionAt(tx, ty);
		std::vector<int> pr(nav.nodeSector.size(), -2), via(nav.nodeSector.size(), -1);
		std::vector<int> qq{ ra };
		if (ra >= 0) pr[ra] = -1;
		for (size_t i = 0; i < qq.size() && rb >= 0 && pr[rb] == -2; ++i)
			for (auto [o, line] : nav.nodeLinks[qq[i]])
				if (pr[o] == -2 && !nav.regionCrack[o] && nav.Pass(nav.nodeSector[qq[i]], nav.nodeSector[o], line)) pr[o] = qq[i], via[o] = line, qq.push_back(o);
		std::vector<std::pair<double, double>> rev{ { tx, ty } };
		if (rb >= 0 && ra >= 0 && pr[rb] != -2)
			for (int r = rb; pr[r] >= 0; r = pr[r])
			{
				const auto& l = nav.m.linedefs[via[r]];
				const auto& a = nav.m.vertexes[l.start];
				const auto& e = nav.m.vertexes[l.end];
				rev.push_back({ (a.x + e.x) / 2.0, (a.y + e.y) / 2.0 });
			}
		s.path.assign(rev.rbegin(), rev.rend());
		return;
	}
	std::vector<long> cells;
	for (long c = to; c != from && c >= 0; c = prev[c]) cells.push_back(c);
	std::reverse(cells.begin(), cells.end());
	// keep the cells where the direction changes or the region changes
	for (size_t i = 0; i < cells.size(); ++i)
	{
		const bool last = i + 1 == cells.size();
		bool keep = last;
		if (!last && i > 0)
		{
			const long a = cells[i - 1], c = cells[i], d = cells[i + 1];
			const int d1x = int(c % s.gw) - int(a % s.gw), d1y = int(c / s.gw) - int(a / s.gw);
			const int d2x = int(d % s.gw) - int(c % s.gw), d2y = int(d / s.gw) - int(c / s.gw);
			keep = d1x != d2x || d1y != d2y || s.cellRegion[c] != s.cellRegion[d];
		}
		if (keep) s.path.push_back({ s.gx0 + (cells[i] % s.gw + 0.5) * CellSize, s.gy0 + (cells[i] / s.gw + 0.5) * CellSize });
	}
	s.path.push_back({ tx, ty });
}

AActor* VisibleMonster(AActor* mo)
{
	AActor* best = nullptr;
	double bestD = 1500;
	auto it = mo->Level->GetThinkerIterator<AActor>();
	AActor* ac;
	while ((ac = it.Next()))
	{
		if (!(ac->flags3 & MF3_ISMONSTER) || ac->health <= 0 || (ac->flags & MF_CORPSE)) continue;
		const double d = std::hypot(ac->X() - mo->X(), ac->Y() - mo->Y());
		if (d >= bestD) continue;
		if (!P_CheckSight(mo, ac, SF_IGNOREVISIBILITY)) continue;
		best = ac;
		bestD = d;
	}
	return best;
}

double Delta(double from, double to)
{
	double d = std::fmod(to - from + 540.0, 360.0) - 180.0;
	return d;
}

void Turn(usercmd_t* cmd, double delta, double maxStep)
{
	const double step = std::clamp(delta, -maxStep, maxStep);
	cmd->yaw = short(std::lround(step * 65536.0 / 360.0));
}

bool HasKey(AActor* mo, int key)
{
	static const char* const names[3][2] = { { "RedCard", "RedSkull" }, { "BlueCard", "BlueSkull" }, { "YellowCard", "YellowSkull" } };
	for (const char* n : names[key])
		if (mo->FindInventory(FName(n))) return true;
	return false;
}

void Report(PlaySession& s, AActor* mo, bool completed)
{
	if (s.finished) return;
	s.finished = true;
	int kills = mo ? mo->Level->killed_monsters : 0, total = mo ? mo->Level->total_monsters : 0;
	const int tics = mo ? mo->Level->maptime : 0;
	Printf("UZBloom autoplay %s: %s in %d tics (%d:%02d game time), deaths %d, kills %d/%d, objectives %zu/%zu, skipped %d%s%s\n", s.map.c_str(),
		completed ? "COMPLETED" : "FAILED", tics, tics / 35 / 60, tics / 35 % 60, s.deaths, kills, total, std::min(s.current, s.objectives.size()), s.objectives.size(),
		s.skipped, s.failure.empty() ? "" : ", ", s.failure.c_str());
	if (uzb_autoplay_quit) AddCommandString("quit");
}
} // namespace

bool AutoplayTiccmd(usercmd_t* cmd)
{
	if (!uzb_autoplay || !primaryLevel) return false;
	if (gamestate == GS_INTERMISSION || gamestate == GS_FINALE)
	{
		// the map was left through its exit
		if (!S.map.empty() && !S.finished) Report(S, players[consoleplayer].mo, true);
		*cmd = usercmd_t{};
		if ((primaryLevel->time / 10) % 2) cmd->buttons |= BT_USE;
		return true;
	}
	if (gamestate != GS_LEVEL) return false;
	player_t* player = &players[consoleplayer];
	AActor* mo = player->mo;
	if (!mo) return false;
	const std::string map = primaryLevel->MapName.GetChars();
	if (S.map != map)
	{
		// a new map: the previous one was left through its exit
		if (!S.map.empty() && !S.finished) Report(S, nullptr, true);
		S = PlaySession{};
		S.map = map;
		const WadHandle wad = FindCampaignMap(map.c_str());
		if (!wad || !ReadMap(*wad, S.lumps))
		{
			S.failure = "no generated map";
			S.finished = true;
			return false;
		}
		if (uzb_autoplay_dump)
			if (FILE* f = std::fopen((map + "-autoplay.wad").c_str(), "wb"))
			{
				std::fwrite(wad->data(), 1, wad->size(), f);
				std::fclose(f);
			}
		S.nav = std::make_unique<Nav>(S.lumps);
		Plan(S);
		S.objectiveStart = primaryLevel->maptime;
	}
	if (S.finished) return false;
	const int now = primaryLevel->maptime;

	*cmd = usercmd_t{};
	if (player->playerstate == PST_DEAD)
	{
		// the game restarts the map when the player uses after dying
		if (!S.started) ++S.deaths;
		S.started = true;
		if ((now / 10) % 2) cmd->buttons |= BT_USE;
		return true;
	}
	if (S.started)
	{
		// restarted: plan again from the start
		S.started = false;
		S.current = 0;
		S.path.clear();
		S.objectiveStart = S.lastCheck = S.bestTime = now;
		S.bestDist = 1e18;
		S.interact = 0;
	}
	if (now > uzb_autoplay_limit)
	{
		S.failure = "time limit";
		Report(S, mo, false);
		return true;
	}
	if (S.current >= S.objectives.size())
	{
		S.failure = "objectives done but the map did not end";
		Report(S, mo, false);
		return true;
	}
	PlayObjective& o = S.objectives[S.current];
	if (now % 350 == 0)
		Printf("autoplay t=%d obj %zu/%zu %s at (%.0f,%.0f) pos (%.0f,%.0f) wp %zu/%zu stuck %d health %d\n", now, S.current, S.objectives.size(), o.what.c_str(), o.x, o.y, mo->X(), mo->Y(),
			S.waypoint, S.path.size(), S.stuck, player->health);

	// keys: the objective is done when the player holds the key
	if (o.kind == PlayObjective::Key && HasKey(mo, o.key))
	{
		++S.current;
		S.path.clear();
		S.objectiveStart = now;
		return true;
	}
	if (now - S.objectiveStart > 35 * 120)
	{
		// two minutes without reaching it: the next objective; this one is
		// tried again at the end (twice at most)
		++S.skipped;
		if (o.tries < 2)
		{
			PlayObjective again = o;
			++again.tries;
			S.objectives.push_back(again);
		}
		++S.current;
		S.path.clear();
		S.objectiveStart = now;
		S.bestDist = 1e18;
		return true;
	}
	// no nearer to the objective for 10 seconds: plan again
	{
		const double d = std::hypot(o.x - mo->X(), o.y - mo->Y());
		if (d < S.bestDist - 32) S.bestDist = d, S.bestTime = now;
		else if (now - S.bestTime > 350 && S.interact == 0)
		{
			S.path.clear();
			S.bestTime = now;
			S.bestDist = d;
			S.side = -S.side;
		}
	}
	if (S.path.empty()) PathTo(S, mo, o.x, o.y, o.stage);

	// the way to go (waypoints) and where to look (an enemy, else the way)
	const double yaw = Yaw(mo);
	double moveAng = yaw, moveSpeed = 0;
	bool interacting = false;
	if (S.waypoint < S.path.size())
	{
		auto [wx, wy] = S.path[S.waypoint];
		double dist = std::hypot(wx - mo->X(), wy - mo->Y());
		if (dist < 20 && S.waypoint + 1 < S.path.size())
		{
			++S.waypoint;
			std::tie(wx, wy) = S.path[S.waypoint];
			dist = std::hypot(wx - mo->X(), wy - mo->Y());
		}
		const bool last = S.waypoint + 1 >= S.path.size();
		moveAng = std::atan2(wy - mo->Y(), wx - mo->X()) * 57.29577951308232;
		moveSpeed = last && dist < 10 ? 0 : dist < 64 ? 0.5 : 1;
		// within the use range of the objective's line (a switch at the back
		// of an alcove is used from outside it)
		bool inReach = false;
		if (o.kind == PlayObjective::Line || o.kind == PlayObjective::Exit)
		{
			const auto& l = S.lumps.linedefs[o.line];
			inReach = Nav::PointSeg(mo->X(), mo->Y(), S.lumps.vertexes[l.start], S.lumps.vertexes[l.end]) < 60;
		}
		if (((last && dist < 24) || inReach || S.interact > 0) && (o.kind == PlayObjective::Line || o.kind == PlayObjective::Exit))
		{
			// at the objective's line: face it, press use (edge triggered),
			// shoot gun lines, then walk over it for walk triggers
			interacting = true;
			const auto& l = S.lumps.linedefs[o.line];
			const auto& va = S.lumps.vertexes[l.start];
			const auto& vb = S.lumps.vertexes[l.end];
			const double la = std::atan2((va.y + vb.y) / 2.0 - mo->Y(), (va.x + vb.x) / 2.0 - mo->X()) * 57.29577951308232;
			const double dl = Delta(yaw, la);
			Turn(cmd, dl, 20);
			if (std::fabs(dl) < 8)
			{
				++S.interact;
				if (S.interact % 12 < 4) cmd->buttons |= BT_USE;
				if (o.gun && S.interact % 12 >= 6 && S.interact % 12 < 8) cmd->buttons |= BT_ATTACK;
				if (S.interact > 30 && S.interact < 60) cmd->forwardmove = short((forwardmove[0] << 8));
				if (S.interact >= 70)
				{
					S.interact = 0;
					++S.current;
					S.path.clear();
					S.objectiveStart = now;
				}
			}
		}
	}
	else S.path.clear();

	if (!interacting)
	{
		double faceAng = moveAng;
		if (AActor* enemy = VisibleMonster(mo))
		{
			faceAng = std::atan2(enemy->Y() - mo->Y(), enemy->X() - mo->X()) * 57.29577951308232;
			if (std::fabs(Delta(yaw, faceAng)) < 6) cmd->buttons |= BT_ATTACK;
			// keep moving while fighting, weaving a little near the enemy
			if (std::hypot(enemy->X() - mo->X(), enemy->Y() - mo->Y()) < 400 && moveSpeed == 0) moveAng = faceAng + 90 * S.side, moveSpeed = 0.6;
			if ((now / 35) % 3 == 0 && now % 35 == 0) S.side = -S.side;
		}
		Turn(cmd, Delta(yaw, faceAng), 15);
		// the movement in the frame of the current facing
		const double rel = (moveAng - yaw) / 57.29577951308232;
		const double fwd = std::cos(rel) * moveSpeed, right = -std::sin(rel) * moveSpeed;
		cmd->forwardmove = short(std::lround(fwd * (forwardmove[1] << 8)));
		cmd->sidemove = short(std::lround(right * (sidemove[1] << 8)));
	}

	// stuck: use what is in front, step aside, then plan again
	if (now - S.lastCheck >= 35)
	{
		const double moved = std::hypot(mo->X() - S.lastX, mo->Y() - S.lastY);
		S.lastX = mo->X();
		S.lastY = mo->Y();
		S.lastCheck = now;
		if (moved < 16 && S.interact == 0) ++S.stuck;
		else S.stuck = 0;
		if (S.stuck >= 4)
		{
			S.stuck = 0;
			S.path.clear();
		}
	}
	if (S.stuck > 0 && S.interact == 0)
	{
		if ((now % 8) < 3) cmd->buttons |= BT_USE;
		if (S.stuck >= 2) cmd->sidemove = short((sidemove[1] << 8) * S.side);
		if (S.stuck >= 3 && now % 70 == 0) S.side = -S.side;
	}
	return true;
}
}
