// SPDX-License-Identifier: GPL-3.0-or-later
// UZBloom Advanced Level Design Director (FASE 1.4). See v20_director.h.
//
// v20 grows a tree of rooms: every room is reached by exactly one route and
// the "cycles" style of defs.lua is never used. The director closes routes
// into loops after the quests are made, so the quest division (which assumes
// a tree) is unchanged, and keeps the lock progression valid:
//
//   - rooms behind the same locks: a free loop
//   - rooms one quest lock apart: the loop shares that lock (a second locked
//     door, often seen before its key is found)
//   - otherwise only a one-way drop from the side behind more locks is valid
//
// The heights are known only after Room_floor_ceil_heights, so the director
// plans more connections than it keeps and resolves them with the real
// floors: a step of at most 24 units is a two-way loop, a higher one a drop
// when the progression allows it; the rest become windows (the player sees
// the other room before reaching it) or are dropped.
#include "v20_director.h"
#include "v20_director_nav.h"

#include "v20_connect.h"
#include "v20_geom.h"
#include "v20_prefab.h"
#include "v20_quest.h"
#include "v20_util.h"
#include "v20_room.h"
#include "v20_seed.h"
#include "v20_util.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <deque>
#include <iterator>
#include <map>
#include <set>
#include <sstream>
#include <unordered_map>

namespace BloomProc::Obsidian::V20
{
using namespace Lua;

bool DirectorAccepts(const DirectorReport& rep, std::string& why)
{
	const DirectorEval& e = rep.eval;
	auto fail = [&](const std::string& w) { why += (why.empty() ? "" : ", ") + w; };
	if (!e.geometryValid) fail("geometry");
	if (!e.progression) fail("progression not proven");
	if (!e.objectives) fail("objectives not all reached");
	if (e.progression && (e.strandedFailures > 0 || e.strandedChecked < e.strandedRegions))
		fail(e.strandedFailures > 0 ? "stranding region" : "stranding not fully checked");
	if (rep.verifyFailures > 0) fail("director connection not verified");
	if (!rep.patternRealized) fail("pattern " + rep.pattern + " not built on the map");
	return why.empty();
}

bool DirectorSetOption(DirectorOptions& o, const std::string& key, double v)
{
	double* f = key == "circularity"		  ? &o.circularity
				: key == "shortcuts"		  ? &o.shortcuts
				: key == "vertical"			  ? &o.vertical
				: key == "anticipation"		  ? &o.anticipation
				: key == "reuse"			  ? &o.reuse
				: key == "landmarks"		  ? &o.landmarks
				: key == "spatial_contrast"	  ? &o.spatial_contrast
				: key == "light_contrast"	  ? &o.light_contrast
				: key == "secrets"			  ? &o.secrets
				: key == "transformations"	  ? &o.transformations
				: key == "pacing"			  ? &o.pacing
				: key == "romero"			  ? &o.romero
											  : nullptr;
	if (!f) return false;
	*f = std::clamp(v, 0.0, 1.0);
	return true;
}

uint64_t DirectorState::Next()
{
	uint64_t z = (rng += 0x9E3779B97F4A7C15ull);
	z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ull;
	z = (z ^ (z >> 27)) * 0x94D049BB133111EBull;
	return z ^ (z >> 31);
}

namespace
{
constexpr double MaxStep = 24;		 // Doom: highest step a player climbs
constexpr double DoorHeadroom = 112; // free height a door prefab needs
constexpr double WindowHeadroom = 128;
constexpr double MaxStepsRise = 96; // edge steps: at most 4 steps of 24 within 64 units
// door prefabs add their own lips: a doorway over more than 16 units was
// found one-way on the map (corpus of 1.4.5), so larger steps get stairs
constexpr double MaxDoorStep = 16;
// shallow drops look like a missing step: a drop needs a real height
constexpr double MinDrop = 40;

Table* TT(const Value& v) { return v.IsTable() ? v.AsTable() : nullptr; }

std::vector<Table*> Seq(const Value& list)
{
	std::vector<Table*> out;
	if (!list.IsTable()) return out;
	Table* t = T(list);
	for (size_t i = 1; i <= t->Length(); ++i)
	{
		const Value v = t->Get(double(i));
		if (v.IsTable()) out.push_back(T(v));
	}
	return out;
}

std::string Name(const Value& R) { return R["name"].IsString() ? R["name"].AsString() : std::string("?"); }

bool Eligible(const Value& R)
{
	if (!R.IsTable()) return false;
	return !R["is_hallway"] && !R["is_cave"] && !R["is_secret"] && !R["is_street"] && !R["is_park"] && !R["is_dead"];
}

double RoomSize(const Value& R)
{
	double n = 0;
	for (Table* A : Seq(R["areas"]))
		if (Get(A, "seeds").IsTable()) n += double(T(Get(A, "seeds"))->Length());
	return n;
}

void RemoveFrom(const Value& list, const Value& item)
{
	if (!list.IsTable()) return;
	Table* t = T(list);
	for (size_t i = 1; i <= t->Length(); ++i)
		if (t->Get(double(i)) == item)
		{
			t->Remove(i);
			return;
		}
}

struct Candidate
{
	Table* S = nullptr; // seed on the R1 side
	int dir = 0;
	Table* R1 = nullptr;
	Table* R2 = nullptr;
};

struct Pair
{
	Table* R1 = nullptr;
	Table* R2 = nullptr;
	std::vector<Candidate> edges;
	std::vector<Table*> path; // rooms of the original route, R1 .. R2
	int wideIndex = -1;		  // an edge whose right neighbour seed is also free (2 seeds wide)
	std::string relation;	  // same_locks, one_lock, shortcut, other_locks
	Table* lock = nullptr;	  // one_lock: the quest lock between them
	Table* late = nullptr;	  // shortcut: the room behind more locks
	Table* fallback = nullptr; // shortcut made from one quest lock: that lock
	double score = 0;
};

struct Planned
{
	Table* C = nullptr;
	Pair pair;
	Candidate edge;
	double score = 0;
	std::string result;
};

// per level, between the hooks
struct LevelPlan
{
	std::vector<Planned> planned;
	std::unordered_map<Table*, std::vector<Table*>> locks; // room -> quest locks on its route
	int target = 0;
	std::vector<Planned*> windowLater;
	// pairs of rooms joined by a bridge after the Grower (lower id first)
	std::set<std::pair<double, double>> bridged;
};
std::unordered_map<const DirectorState*, LevelPlan> plans;

bool Subset(const std::vector<Table*>& a, const std::vector<Table*>& b)
{
	return std::includes(b.begin(), b.end(), a.begin(), a.end());
}

// Room_pick_edge_prefab would find a prefab for this connection (the same
// requirements, without drawing from the generator)
bool DoorPrefabExists(Context& c, Table* LEVEL, Table* front, Table* back, Table* lock, bool barred = false, int width = 1)
{
	Table* reqs = c.New();
	reqs->Set("kind", lock || barred ? "door" : "arch");
	if (barred) reqs->Set("key", "barred");
	// Room_pick_edge_prefab: a switch lock between two outdoor rooms is a fence
	if (barred && Get(front, "is_outdoor") && Get(back, "is_outdoor")) reqs->Set("kind", "fence");
	reqs->Set("seed_w", width);
	reqs->Set("where", "edge");
	reqs->Set("env", Room_get_env(front));
	reqs->Set("neighbor", Room_get_env(back));
	reqs->Set("game", c.Global("OB_CONFIG")["game"]);
	if (lock)
	{
		const Value goals = Get(lock, "goals");
		if (!goals.IsTable()) return false;
		const size_t n = T(goals)->Length();
		if (n == 3) reqs->Set("key", "k_ALL");
		else if (n == 1) reqs->Set("key", T(goals)->Get(1.0)["item"]);
		else return false;
	}
	auto found = [&]() {
		Table* state = c.New();
		state->Set("rank", 0);
		return !Fab_find_matches(c, LEVEL, reqs, state)->Empty();
	};
	if (found()) return true;
	const Value generic = c.Global("GAME")["GENERIC_REQS"];
	if (lock && generic.IsTable())
		for (const auto& [_, v] : T(generic)->Pairs())
			if (reqs->Get("key") == v["rkind"])
			{
				reqs->Set("key", v["kind"]);
				return found();
			}
	return false;
}

const char* const Patterns[] = { "main_loop", "hub", "hub_web", "figure_eight", "nested", "spiral", "parallel", "vertical_return",
								 "visible_goal", "shortcut_route", "perspectives", "arena" };
const double PatternWeights[] = { 3, 3, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2 };

// a closed route as the patterns see it
struct RouteInfo
{
	Table* R1 = nullptr;
	Table* R2 = nullptr;
	const std::vector<Table*>* path = nullptr;
	std::string relation;
	std::string mode; // empty while planned; loop, steps, keyed, shortcut, drop, window
};

bool HasGoals(Table* R)
{
	const Value goals = Get(R, "goals");
	if (!goals.IsTable()) return false;
	for (const auto& [_, G] : T(goals)->Pairs())
		if (!Is(G["kind"], "START")) return true;
	return false;
}

// whether a set of closed routes shows a pattern (structure of the room
// graph; the views of visible_goal are checked again on the map)
bool PatternHolds(const std::string& pat, const std::vector<RouteInfo>& routes, Table* hub, const std::vector<Table*>& landmarks, int arenaEncounters,
				  std::string* why)
{
	auto set = [](const RouteInfo& r) { return std::set<Table*>(r.path->begin(), r.path->end()); };
	auto isRoute = [](const RouteInfo& r) { return r.mode.empty() || (r.mode != "window" && r.mode != "wall"); };
	auto say = [&](const std::string& t) { if (why) *why = t; };
	std::vector<const RouteInfo*> rs;
	for (const auto& r : routes)
		if (isRoute(r)) rs.push_back(&r);
	if (pat == "main_loop")
	{
		for (const auto* r : rs)
			if (r->path->size() >= 4) { say("route over " + std::to_string(r->path->size()) + " rooms"); return true; }
		return false;
	}
	if (pat == "hub" || pat == "hub_web" || pat == "spiral")
	{
		if (!hub) return false;
		int through = 0, inner = 0, ends = 0;
		for (const auto* r : rs)
		{
			const bool in = std::find(r->path->begin(), r->path->end(), hub) != r->path->end();
			const bool end = r->R1 == hub || r->R2 == hub;
			through += in;
			inner += in && !end;
			ends += end;
		}
		say("routes through the hub " + std::to_string(through) + ", ending at it " + std::to_string(ends));
		if (pat == "hub") return through >= 2;
		if (pat == "hub_web") return inner >= 1;
		return ends >= 2;
	}
	if (pat == "figure_eight" || pat == "nested" || pat == "parallel")
	{
		for (size_t i = 0; i < rs.size(); ++i)
			for (size_t j = 0; j < rs.size(); ++j)
			{
				if (i == j) continue;
				const auto a = set(*rs[i]), b = set(*rs[j]);
				int common = 0;
				for (Table* R : a) common += b.count(R) ? 1 : 0;
				if (pat == "figure_eight" && i < j && common == 1) { say("two routes sharing one room"); return true; }
				if (pat == "parallel" && i < j && common >= 2) { say("two routes sharing " + std::to_string(common) + " rooms"); return true; }
				if (pat == "nested" && common == int(a.size()) && a.size() < b.size()) { say("a route inside another"); return true; }
			}
		return false;
	}
	if (pat == "vertical_return")
	{
		for (const auto* r : rs)
			if (r->mode.empty() ? r->relation == "other_locks" || r->relation == "same_locks" : (r->mode == "drop" || r->mode == "steps"))
			{
				say(r->mode.empty() ? "candidate over a height" : "a " + r->mode + " return");
				return true;
			}
		return false;
	}
	if (pat == "visible_goal")
	{
		for (const auto& r : routes)
			if ((r.mode.empty() || r.mode == "window" || r.mode == "keyed" || r.mode == "shortcut") && (HasGoals(r.R2) || HasGoals(r.R1)) && r.relation != "same_locks")
			{
				say("view or barred return into a goal room");
				return true;
			}
		return false;
	}
	if (pat == "shortcut_route")
	{
		// a barred passage opened from the later side, or a one-way drop from
		// the side behind more locks back to the earlier area (a drop is only
		// built in that direction)
		for (const auto* r : rs)
			if (r->mode.empty() ? r->relation == "shortcut" || r->relation == "one_lock" || r->relation == "other_locks"
								: r->mode == "shortcut" || (r->mode == "drop" && r->relation != "same_locks"))
			{
				say(r->mode == "drop" ? "a drop back to the earlier area" : "an unlockable shortcut");
				return true;
			}
		return false;
	}
	if (pat == "perspectives")
	{
		std::unordered_map<Table*, int> ends;
		for (const auto& r : routes)
		{
			const bool other = !r.mode.empty() && (r.mode == "drop" || r.mode == "steps" || r.mode == "window");
			ends[r.R1] += other ? 2 : 1;
			ends[r.R2] += other ? 2 : 1;
		}
		for (const auto& [R, n] : ends)
			if (n >= 2) { say("a room reached or seen from another place"); return true; }
		return false;
	}
	if (pat == "arena")
	{
		for (const auto* r : rs)
			for (Table* R : { r->R1, r->R2 })
				if (R == hub || std::find(landmarks.begin(), landmarks.end(), R) != landmarks.end())
				{
					say(arenaEncounters ? "a return into the arena, with a new encounter" : "a return into the arena");
					return arenaEncounters > 0 || r->mode.empty();
				}
		return false;
	}
	return false;
}
} // namespace

std::string DirectorReport::Text() const
{
	std::ostringstream out;
	out << "UZBloom director " << level << ": pattern " << pattern << ", rooms " << rooms << " (" << eligibleRooms
		<< " eligible), bridges " << bridges << "/" << bridgeCandidates << ", candidate pairs " << candidatePairs << ", planned " << planned << "; loops " << loops << " (" << stepLoops << " with steps), keyed "
		<< keyed << ", shortcuts " << shortcuts << ", drops " << drops << ", windows " << windows << ", dropped " << walls << "; longest loop " << longestLoop
		<< " rooms; verified loops " << verifiedLoops << ", verified drops " << verifiedDrops << ", failures " << verifyFailures
		<< "; reachable sectors " << reachableSectors << "/" << sectors << ", keys " << keysReachable << "/" << keys << ", exit " << (exitReachable ? "reachable" : "NOT reachable") << "\n";
	if (!rejected.empty())
	{
		out << "  rejected sides:";
		for (const auto& [why, n] : rejected) out << " " << why << " " << n << ";";
		out << "\n";
	}
	for (const auto& cy : cycles)
	{
		char line[512];
		std::snprintf(line, sizeof line, "  %s <-> %s: route %d rooms, %s, %s, floors %g/%g at (%g,%g) dir %d%s%s\n", cy.r1.c_str(), cy.r2.c_str(),
					  cy.treeDistance, cy.relation.c_str(), cy.result.c_str(), cy.h1, cy.h2, cy.x, cy.y, cy.dir,
					  cy.verified ? ", verified" : "", cy.evidence.empty() ? "" : (" (" + cy.evidence + ")").c_str());
		out << line;
	}
	if (!pattern.empty() && pattern.find("classic") == std::string::npos)
	{
		out << "  pattern " << pattern << (patternRealized ? " built" : " not built") << (pattern2.empty() ? "" : ", second pattern " + pattern2 + (pattern2Realized ? " built" : " not built"))
			<< " (" << patternAttempts << " attempt" << (patternAttempts == 1 ? "" : "s") << "; " << patternEvidence << ")\n";
		out << "  design: landmarks [" << landmarkNames << "], monuments " << monuments << "; room roles changed " << roleChanges << ", rewards " << rewardRooms
			<< "; ceiling intents " << heightIntents << ", light changes " << lightChanges << "; return encounters " << returnEncounters << ", arena encounters "
			<< arenaEncounters << "; secrets style " << (secretStyle.empty() ? "v20" : secretStyle) << ", secret hints " << secretHints << "; way-back encounters " << wayBackEncounters << " (target of transformations " << transformTarget << ")" << "; landmark windows " << landmarkWindows << "; railings on " << pitRegions
			<< " dead-end pits (" << pitGuards << " lines)\n";
	}
	if (accepted || !rejections.empty())
	{
		out << "  mandatory checks: " << (accepted ? "passed" : "FAILED") << " (attempt " << attempt << ")";
		for (const auto& r : rejections) out << "; failed " << r;
		out << "\n";
	}
	out << eval.Text();
	if (!roomInfo.empty())
	{
		out << "  rooms along the progression (role/pressure/light/height, monsters, mean light, mean height):";
		for (const auto& r : roomInfo)
		{
			char line[256];
			std::snprintf(line, sizeof line, " %s%s[%s/%s/%s/%s %d %.0f %.0f]", r.name.c_str(), r.landmark ? "*" : "", r.role.c_str(), r.pressure.c_str(), r.light.c_str(),
						  r.height.c_str(), r.monsters, r.meanLight, r.meanHeight);
			out << line;
		}
		out << "\n";
	}
	return out.str();
}

// --------------------------------------------------------------------------
// Director_begin_level

void Director_begin_level(Context& c, Table* LEVEL)
{
	DirectorState& d = *c.director;
	if (!d.options.plan)
	{
		d.current = DirectorReport{};
		d.current.level = Get(LEVEL, "name").IsString() ? Get(LEVEL, "name").AsString() : "";
		d.current.pattern = "none (classic)";
		return;
	}
	d.current = DirectorReport{};
	d.current.level = Get(LEVEL, "name").IsString() ? Get(LEVEL, "name").AsString() : "";
	d.planned.clear();
	d.hub = nullptr;
	plans[&d] = LevelPlan{};
	// a stream of its own, from the seed, the recipe and the level name
	uint64_t h = 1469598103934665603ull;
	for (const char ch : d.current.level) h = (h ^ uint8_t(ch)) * 1099511628211ull;
	d.rng = d.seed * 0x9E3779B97F4A7C15ull ^ h ^ (uint64_t(DirectorRecipe) << 56) ^ (uint64_t(c.attempt) * 0xD1B54A32D192ED03ull);
	d.Next();

	if (!d.options.pattern.empty()) d.current.pattern = d.options.pattern;
	else
	{
		double total = 0;
		for (double w : PatternWeights) total += w;
		double r = d.Unit() * total;
		size_t i = 0;
		for (; i + 1 < std::size(Patterns); ++i)
		{
			if (r < PatternWeights[i]) break;
			r -= PatternWeights[i];
		}
		d.current.pattern = Patterns[i];
	}
	// a second pattern combined with the first (half weight)
	if (!d.options.pattern2.empty()) d.current.pattern2 = d.options.pattern2;
	else if (d.Unit() < 0.5)
	{
		const size_t n = std::size(Patterns);
		size_t j = size_t(d.Unit() * n) % n;
		if (Patterns[j] == d.current.pattern) j = (j + 1) % n;
		d.current.pattern2 = Patterns[j];
	}
	// Romero: several secrets in every level (v20 style keyword)
	const double sec = d.options.secrets * d.options.romero;
	if (sec >= 0.25 && c.Global("STYLE").IsTable())
	{
		const std::string style = sec >= 0.75 ? "heaps" : sec >= 0.45 ? "more" : "some";
		T(c.Global("STYLE"))->Set("secrets", Value(style));
		d.current.secretStyle = style;
	}
	c.Print("UZBloom director: level pattern " + d.current.pattern + (d.current.pattern2.empty() ? "" : " + " + d.current.pattern2) + "\n");
}

// --------------------------------------------------------------------------
// Director_after_grower: bridges
//
// v20 leaves free seeds between the grown rooms, which Area_divvy_up_borders
// turns into void or scenic borders, so rooms rarely touch. Where a floor
// area of a room faces a floor area of a room far away in the room tree
// across one or two free seeds, the director extends the floor area over
// them. The rest of the pipeline builds the passage (borders, heights,
// doors) as part of the room; Director_after_quests then sees the two rooms
// touching and plans the loop.

void Director_after_grower(Context& c, Table* LEVEL, Table* SEEDS)
{
	DirectorState& d = *c.director;
	if (!d.options.plan) return;
	LevelPlan& plan = plans[&d];
	DirectorReport& rep = d.current;
	const Value SEEDSv(SEEDS);
	constexpr int MaxGap = 2;

	const std::vector<Table*> rooms = Seq(Get(LEVEL, "rooms"));
	std::unordered_map<Table*, std::vector<Table*>> adj;
	for (Table* P : Seq(Get(LEVEL, "prelim_conns")))
	{
		Table* R1 = TT(Get(P, "R1"));
		Table* R2 = TT(Get(P, "R2"));
		if (!R1 || !R2) continue;
		adj[R1].push_back(R2);
		adj[R2].push_back(R1);
	}
	if (rooms.empty()) return;
	std::unordered_map<Table*, Table*> parent;
	std::unordered_map<Table*, int> depth;
	std::deque<Table*> queue{ rooms[0] };
	parent[rooms[0]] = nullptr;
	depth[rooms[0]] = 0;
	while (!queue.empty())
	{
		Table* R = queue.front();
		queue.pop_front();
		for (Table* N_ : adj[R])
			if (!parent.count(N_))
			{
				parent[N_] = R;
				depth[N_] = depth[R] + 1;
				queue.push_back(N_);
			}
	}
	auto distance = [&](Table* a, Table* b) {
		int n = 0;
		while (depth[a] > depth[b]) { a = parent[a]; ++n; }
		while (depth[b] > depth[a]) { b = parent[b]; ++n; }
		while (a != b) { a = parent[a]; b = parent[b]; n += 2; }
		return n;
	};
	auto free_seed = [&](const Value& G) {
		if (!G.IsTable() || G["area"] || G["diagonal"] || G["top"]) return false;
		return Seed_inside_boundary(LEVEL, N(G["sx"]), N(G["sy"]));
	};

	struct Bridge
	{
		Table* R = nullptr;
		Table* A = nullptr;
		Table* R2 = nullptr;
		std::vector<Table*> gap;
		int dist = 0;
		double score = 0;
	};
	std::map<std::pair<double, double>, std::vector<Bridge>> found;
	for (Table* R : rooms)
	{
		if (!Eligible(R) || !parent.count(R)) continue;
		for (Table* A : Seq(Get(R, "areas")))
		{
			if (!Is(Get(A, "mode"), "floor")) continue;
			for (Table* S : Seq(Get(A, "seeds")))
			{
				if (Get(S, "diagonal")) continue;
				for (int dir = 2; dir <= 8; dir += 2)
				{
					std::vector<Table*> gap;
					Value G = Seed_neighbor(c, S, dir, Value{}, SEEDSv);
					while (int(gap.size()) < MaxGap && free_seed(G))
					{
						gap.push_back(T(G));
						G = Seed_neighbor(c, T(G), dir, Value{}, SEEDSv);
					}
					if (gap.empty() || !G.IsTable() || G["diagonal"]) continue;
					const Value A2 = G["area"];
					if (!A2.IsTable() || !Is(A2["mode"], "floor")) continue;
					Table* R2 = TT(A2["room"]);
					if (!R2 || R2 == R || !Eligible(Value(R2)) || !parent.count(R2)) continue;
					const int dist = distance(R, R2);
					if (dist < 3) continue;
					const double id1 = N(Get(R, "id")), id2 = N(Get(R2, "id"));
					found[{ std::min(id1, id2), std::max(id1, id2) }].push_back({ R, A, R2, gap, dist, 0 });
				}
			}
		}
	}

	// one bridge per pair: the shortest gap, in the middle of the run
	std::vector<Bridge> list;
	for (auto& [key, v] : found)
	{
		size_t shortest = MaxGap;
		for (const auto& b : v) shortest = std::min(shortest, b.gap.size());
		std::vector<Bridge> best;
		for (const auto& b : v)
			if (b.gap.size() == shortest) best.push_back(b);
		Bridge b = best[best.size() / 2];
		b.score = std::min(b.dist, 8) - 0.75 * double(b.gap.size()) + std::min(RoomSize(b.R) + RoomSize(b.R2), 60.0) / 30;
		list.push_back(std::move(b));
	}
	const int budget = std::clamp(int(std::lround(d.options.circularity * (1.0 + double(rooms.size()) / 4.0))), 1, 10);
	std::unordered_map<Table*, int> used;
	std::set<Table*> taken;
	int made = 0;
	while (made < budget)
	{
		int bestIndex = -1;
		double bestScore = -1e9;
		for (int i = 0; i < int(list.size()); ++i)
		{
			const Bridge& b = list[i];
			if (!b.R) continue;
			bool clash = false;
			for (Table* G : b.gap)
				if (taken.count(G) || Get(G, "area")) clash = true;
			if (clash) continue;
			const double s = b.score - 2.5 * (used[b.R] + used[b.R2]) + d.Unit();
			if (s > bestScore) { bestScore = s; bestIndex = i; }
		}
		if (bestIndex < 0) break;
		Bridge b = list[bestIndex];
		list[bestIndex].R = nullptr;
		for (Table* G : b.gap)
		{
			// as grower.lua set_seed
			G->Set("area", b.A);
			G->Set("uzb_bridge", B(true));
			T(Get(b.A, "seeds"))->Insert(G);
			const double sx = N(Get(G, "sx")), sy = N(Get(G, "sy"));
			Table* R = b.R;
			if (!Get(R, "gx1") || sx < N(Get(R, "gx1"))) R->Set("gx1", sx);
			if (!Get(R, "gy1") || sy < N(Get(R, "gy1"))) R->Set("gy1", sy);
			if (!Get(R, "gx2") || sx > N(Get(R, "gx2"))) R->Set("gx2", sx);
			if (!Get(R, "gy2") || sy > N(Get(R, "gy2"))) R->Set("gy2", sy);
			taken.insert(G);
		}
		used[b.R] += 1;
		used[b.R2] += 1;
		const double id1 = N(Get(b.R, "id")), id2 = N(Get(b.R2, "id"));
		plan.bridged.insert({ std::min(id1, id2), std::max(id1, id2) });
		++made;
	}
	rep.bridges = made;
	rep.bridgeCandidates = int(list.size());
	c.Print("UZBloom director: " + std::to_string(made) + " bridges between rooms\n");
}

// --------------------------------------------------------------------------
// Director_after_quests: plan the circular connections

void Director_after_quests(Context& c, Table* LEVEL, Table* SEEDS)
{
	DirectorState& d = *c.director;
	if (!d.options.plan) return;
	LevelPlan& plan = plans[&d];
	DirectorReport& rep = d.current;
	const Value SEEDSv(SEEDS);
	const std::string& pattern = rep.pattern;

	const std::vector<Table*> rooms = Seq(Get(LEVEL, "rooms"));
	rep.rooms = int(rooms.size());

	// the room graph of v20 (a tree) and the quest locks on each route
	std::unordered_map<Table*, std::vector<std::pair<Table*, Table*>>> adj;
	for (Table* C : Seq(Get(LEVEL, "conns")))
	{
		Table* R1 = TT(Get(C, "R1"));
		Table* R2 = TT(Get(C, "R2"));
		if (!R1 || !R2) continue;
		adj[R1].push_back({ R2, C });
		adj[R2].push_back({ R1, C });
	}
	Table* start = Get(LEVEL, "start_room").IsTable() ? T(Get(LEVEL, "start_room")) : (rooms.empty() ? nullptr : rooms[0]);
	if (!start) return;
	std::unordered_map<Table*, Table*> parent;
	std::unordered_map<Table*, int> depth;
	std::deque<Table*> queue{ start };
	parent[start] = nullptr;
	depth[start] = 0;
	plan.locks[start] = {};
	while (!queue.empty())
	{
		Table* R = queue.front();
		queue.pop_front();
		for (auto [N_, C] : adj[R])
		{
			if (parent.count(N_)) continue;
			parent[N_] = R;
			depth[N_] = depth[R] + 1;
			std::vector<Table*> locks = plan.locks[R];
			const Value L = Get(C, "lock");
			if (L.IsTable() && Is(L["kind"], "quest"))
			{
				locks.push_back(T(L));
				std::sort(locks.begin(), locks.end());
			}
			plan.locks[N_] = std::move(locks);
			queue.push_back(N_);
		}
	}
	auto route = [&](Table* a, Table* b) {
		std::vector<Table*> left, right;
		while (depth[a] > depth[b]) { left.push_back(a); a = parent[a]; }
		while (depth[b] > depth[a]) { right.push_back(b); b = parent[b]; }
		while (a != b) { left.push_back(a); right.push_back(b); a = parent[a]; b = parent[b]; }
		left.push_back(a);
		left.insert(left.end(), right.rbegin(), right.rend());
		return left;
	};

	// the hub: a large, well connected room in the middle of the level
	double best = -1;
	for (Table* R : rooms)
	{
		if (!Eligible(R) || !parent.count(R)) continue;
		++rep.eligibleRooms;
		const double along = N(Or(Get(R, "lev_along"), Value(0.5)));
		const double degree = double(adj[R].size());
		if (degree < 2 || along < 0.1 || along > 0.8) continue;
		const double s = degree * 3 + RoomSize(R) / 8;
		if (s > best) { best = s; d.hub = R; }
	}

	// landmarks are chosen before the pairs: routes and views into them
	// are preferred, so that they can be recognised from several places
	Director_choose_landmarks(c, LEVEL);

	// candidate edges: full seeds of two floor areas of different rooms
	std::map<std::pair<double, double>, Pair> pairs;
	auto free_side = [&](const Value& S, int dir) {
		if (!S.IsTable()) return false;
		if (S["diagonal"]) { ++rep.rejected["diagonal seed"]; return false; }
		if (!S["edge"].IsTable() || S["edge"][Value(double(dir))]) { ++rep.rejected["edge in use"]; return false; }
		const Value CK = S["chunk"];
		if (CK.IsTable() && !Is(CK["kind"], "floor")) { ++rep.rejected["chunk " + ToString(CK["kind"])]; return false; }
		return true;
	};
	for (Table* R : rooms)
	{
		if (!Eligible(R) || !parent.count(R)) continue;
		for (Table* A : Seq(Get(R, "areas")))
		{
			if (!Is(Get(A, "mode"), "floor")) continue;
			for (Table* S : Seq(Get(A, "seeds")))
				for (int dir = 2; dir <= 8; dir += 2)
				{
					// only sides on the border with another room or area of
					// another room are counted
					const Value Nb = Seed_neighbor(c, S, dir, Value{}, SEEDSv);
					if (!Nb.IsTable()) continue;
					const Value A2 = Nb["area"];
					if (!A2.IsTable()) continue;
					Table* R2 = TT(A2["room"]);
					if (R2 == R) continue;
					if (!Is(A2["mode"], "floor")) { ++rep.rejected["area " + ToString(A2["mode"])]; continue; }
					if (!R2 || !Eligible(Value(R2)) || !parent.count(R2)) { ++rep.rejected["room kind"]; continue; }
					if (!free_side(Value(S), dir) || !free_side(Nb, 10 - dir)) continue;
					// keep apart from other doors along the same wall
					bool crowded = false;
					for (int side : { Geom::Left(dir), Geom::Right(dir) })
					{
						const Value L = Seed_neighbor(c, S, side, Value{}, SEEDSv);
						if (L.IsTable() && L["edge"].IsTable() && L["edge"][Value(double(dir))]) crowded = true;
					}
					if (crowded) { ++rep.rejected["next to a door"]; continue; }
					const double id1 = N(Get(R, "id")), id2 = N(Get(R2, "id"));
					Pair& p = pairs[{ std::min(id1, id2), std::max(id1, id2) }];
					// one orientation per pair: from the room with the lower id
					if (id1 < id2)
					{
						p.R1 = R;
						p.R2 = R2;
						p.edges.push_back({ S, dir, R, R2 });
					}
				}
		}
	}

	std::vector<Pair> list;
	for (auto& [key, p] : pairs)
	{
		if (p.edges.empty()) continue;
		bool direct = false;
		for (auto [N_, C] : adj[p.R1])
			if (N_ == p.R2) direct = true;
		if (direct) { ++rep.rejected["pair already connected"]; continue; }
		// R1: the earlier room along the level
		if (N(Or(Get(p.R1, "lev_along"), Value(0))) > N(Or(Get(p.R2, "lev_along"), Value(0))))
		{
			std::swap(p.R1, p.R2);
			for (auto& e : p.edges)
			{
				const Value Nb = Seed_neighbor(c, e.S, e.dir, Value{}, SEEDSv);
				e = { T(Nb), 10 - e.dir, p.R1, p.R2 };
			}
		}
		p.path = route(p.R1, p.R2);
		const auto& l1 = plan.locks[p.R1];
		const auto& l2 = plan.locks[p.R2];
		if (l1 == l2) p.relation = "same_locks";
		else if ((Subset(l1, l2) && l2.size() == l1.size() + 1) || (Subset(l2, l1) && l1.size() == l2.size() + 1))
		{
			const auto& big = l2.size() > l1.size() ? l2 : l1;
			const auto& small = l2.size() > l1.size() ? l1 : l2;
			for (Table* L : big)
				if (!std::binary_search(small.begin(), small.end(), L)) p.lock = L;
			const double goals = Get(p.lock, "goals").IsTable() ? double(T(Get(p.lock, "goals"))->Length()) : 0;
			p.relation = (goals == 1 || goals == 3) ? "one_lock" : "other_locks";
			if (p.relation != "one_lock") p.lock = nullptr;
			// the main route with an unlockable shortcut: instead of a second
			// locked door, bars opened by a switch on the side behind the lock
			const double wantShortcut = d.options.shortcuts * (pattern == "shortcut_route" || rep.pattern2 == "shortcut_route" ? 1.6 : 1.0);
			if (p.relation == "one_lock" && d.Unit() < wantShortcut)
			{
				p.late = l2.size() > l1.size() ? p.R2 : p.R1;
				p.fallback = p.lock;
				p.relation = "shortcut_pending";
			}
		}
		else p.relation = "other_locks";
		// one side behind more locks than the other: a shortcut opened by a
		// switch on that side (bars seen from the earlier side)
		if (p.relation == "other_locks" || p.relation == "shortcut_pending")
		{
			if (p.relation == "shortcut_pending") {}
			else if (Subset(l1, l2)) p.late = p.R2;
			else if (Subset(l2, l1)) p.late = p.R1;
			if (p.late && DoorPrefabExists(c, LEVEL, p.R1, p.R2, nullptr, true, p.wideIndex >= 0 ? 2 : 1))
			{
				p.relation = "shortcut";
				p.lock = nullptr;
			}
			else
			{
				++rep.rejected[p.late ? "shortcut without barred prefab" : "rooms on different lock branches"];
				p.late = nullptr;
				if (p.relation == "shortcut_pending") p.relation = "one_lock";
				else p.relation = "other_locks";
			}
		}
		// two seeds wide: an edge whose right-hand neighbour along the wall
		// is a candidate too (Edge_new runs to the right of its seed)
		for (int i = 0; i < int(p.edges.size()) && p.wideIndex < 0; ++i)
		{
			const Candidate& e = p.edges[i];
			const Value next = Seed_neighbor(c, e.S, Geom::Right(e.dir), Value{}, SEEDSv);
			for (const Candidate& f : p.edges)
				if (f.dir == e.dir && next.IsTable() && T(next) == f.S) p.wideIndex = i;
		}
		const int width = p.wideIndex >= 0 ? 2 : 1;
		if (!DoorPrefabExists(c, LEVEL, p.R1, p.R2, nullptr, false, width)) { ++rep.rejected["pair without arch prefab"]; continue; }
		if (p.relation == "one_lock" && !DoorPrefabExists(c, LEVEL, p.R1, p.R2, p.lock, false, width))
		{
			++rep.rejected["one lock without door prefab"];
			p.relation = "other_locks";
			p.lock = nullptr;
		}
		list.push_back(std::move(p));
	}
	rep.candidatePairs = int(list.size());
	if (list.empty())
	{
		c.Print("UZBloom director: no candidate loops\n");
		rep.patternEvidence = "no rooms close enough for a closure";
		Director_plan_design(c, LEVEL);
		return;
	}

	plan.target = std::clamp(int(std::lround(d.options.circularity * (1.0 + rep.eligibleRooms / 5.0))), 1, 8);
	// every candidate up to 12: the heights decide later which can be routes
	const int provision = std::min(int(list.size()), std::max(plan.target * 2 + 1, 12));
	const std::vector<Table*>& landmarks = d.landmarks;
	auto isLandmark = [&](Table* R) { return std::find(landmarks.begin(), landmarks.end(), R) != landmarks.end(); };

	// the bonus of a pattern for a pair, given the pairs already chosen
	auto pattern_bonus = [&](const std::string& pat, const Pair& p, int dist, double a1, double a2, bool hubInPath, bool hubEnd, int overlapBest,
							 bool inside, std::unordered_map<Table*, int>& used, bool first) -> double {
		double s = 0;
		if (pat == "main_loop" && first) s += 2 * dist + (std::find(p.path.begin(), p.path.end(), start) != p.path.end() ? 3 : 0);
		if (pat == "hub" && hubInPath && !hubEnd) s += 4;
		if (pat == "hub" && hubEnd) s += 3 + 3 * std::min(used[d.hub], 3);
		if (pat == "hub_web") s += hubInPath && !hubEnd ? 5 : -1;
		if (pat == "spiral" && hubEnd) s += 3 + 4 * std::max(a1, a2) + 3 * std::min(used[d.hub], 3);
		if (pat == "vertical_return" && p.relation == "other_locks") s += 2;
		if (pat == "figure_eight") s += first ? (dist >= 3 ? 1 : 0) : (overlapBest == 1 ? 5 : -1);
		if (pat == "nested" && !first) s += inside ? 4 : -1;
		if (pat == "parallel" && !first) s += overlapBest >= 2 ? 3 : 0;
		if (pat == "visible_goal" && p.relation != "same_locks" && (HasGoals(p.R2) || HasGoals(p.R1))) s += 3;
		if (pat == "shortcut_route") s += p.relation == "shortcut" ? 4 : p.relation == "one_lock" ? 1 : 0;
		if (pat == "perspectives" && used[p.R1] + used[p.R2] > 0) s += 3 + 3 * (used[p.R1] + used[p.R2]);
		if (pat == "arena" && (hubEnd || isLandmark(p.R1) || isLandmark(p.R2))) s += 4;
		return s;
	};
	auto overlapping = [](const std::string& pat) { return pat == "figure_eight" || pat == "nested" || pat == "parallel"; };
	auto reusing = [](const std::string& pat) { return pat == "perspectives" || pat == "hub" || pat == "spiral" || pat == "arena"; };

	struct Selection
	{
		std::string pattern;
		std::vector<int> picks;
		std::vector<double> scores;
		bool holds = false, holds2 = false;
		std::string why;
	};
	auto select = [&](const std::string& pat, const std::string& pat2) {
		Selection sel;
		sel.pattern = pat;
		std::vector<char> taken(list.size(), 0);
		std::vector<double> jitter(list.size());
		for (double& j : jitter) j = d.Unit();
		std::unordered_map<Table*, int> used; // rooms at an end of a planned loop
		std::vector<std::set<Table*>> paths;
		for (int pick = 0; pick < provision; ++pick)
		{
			int bestIndex = -1;
			double bestScore = -1e9;
			for (int i = 0; i < int(list.size()); ++i)
			{
				const Pair& p = list[i];
				if (taken[i] || p.edges.empty()) continue;
				const int dist = int(p.path.size()) - 1;
				if (dist < 2) continue;
				const double a1 = N(Or(Get(p.R1, "lev_along"), Value(0))), a2 = N(Or(Get(p.R2, "lev_along"), Value(0)));
				const bool hubInPath = d.hub && std::find(p.path.begin(), p.path.end(), d.hub) != p.path.end();
				const bool hubEnd = d.hub && (p.R1 == d.hub || p.R2 == d.hub);
				double s = std::min(dist, 8);
				if (dist == 2) s -= (pat == "nested" || pat2 == "nested") ? 0 : 2;
				if (p.relation == "same_locks") s += 2;
				// a bridge was built for this pair
				if (plan.bridged.count({ std::min(N(Get(p.R1, "id")), N(Get(p.R2, "id"))), std::max(N(Get(p.R1, "id")), N(Get(p.R2, "id"))) }))
					s += 3;
				else if (p.relation == "one_lock") s += 1.5;
				else if (p.relation == "shortcut") s += 1.5 + d.options.shortcuts;
				else s += 0.5 + d.options.vertical;
				// a return to an early area from a later one
				if (a1 < 0.35 && a2 > 0.5) s += 3 * d.options.shortcuts;
				// reuse: returns into early rooms, the hub and the landmarks
				if (a1 < 0.35 || hubEnd || isLandmark(p.R1) || isLandmark(p.R2)) s += 2 * d.options.reuse;
				if (isLandmark(p.R1) || isLandmark(p.R2)) s += 2 * d.options.landmarks;
				s += std::min(RoomSize(p.R1) + RoomSize(p.R2), 60.0) / 30;
				int overlapBest = 0;
				bool inside = false;
				for (const auto& q : paths)
				{
					int overlap = 0;
					for (Table* R : p.path) overlap += q.count(R) ? 1 : 0;
					overlapBest = std::max(overlapBest, overlap);
					if (q.count(p.R1) && q.count(p.R2)) inside = true;
				}
				s += pattern_bonus(pat, p, dist, a1, a2, hubInPath, hubEnd, overlapBest, inside, used, paths.empty());
				if (!pat2.empty()) s += 0.5 * pattern_bonus(pat2, p, dist, a1, a2, hubInPath, hubEnd, overlapBest, inside, used, paths.empty());
				if (!overlapping(pat) && !overlapping(pat2)) s -= 0.4 * overlapBest;
				if (!reusing(pat)) s -= 3 * (used[p.R1] + used[p.R2]);
				s += jitter[i];
				if (s > bestScore) { bestScore = s; bestIndex = i; }
			}
			if (bestIndex < 0) break;
			taken[bestIndex] = 1;
			const Pair& p = list[bestIndex];
			used[p.R1] += 1;
			used[p.R2] += 1;
			paths.emplace_back(p.path.begin(), p.path.end());
			sel.picks.push_back(bestIndex);
			sel.scores.push_back(bestScore);
		}
		std::vector<RouteInfo> routes;
		for (int i : sel.picks) routes.push_back({ list[i].R1, list[i].R2, &list[i].path, list[i].relation, "" });
		sel.holds = PatternHolds(pat, routes, d.hub, landmarks, 0, &sel.why);
		sel.holds2 = pat2.empty() || PatternHolds(pat2, routes, d.hub, landmarks, 0, nullptr);
		return sel;
	};

	// the level's pattern, or (when it came from the seed and the rooms do
	// not allow it) the next patterns in order, within a budget of attempts
	const int PatternAttempts = int(std::size(Patterns)); // every pattern, in order from the seed's
	Selection chosen = select(pattern, rep.pattern2);
	rep.patternAttempts = 1;
	if (!chosen.holds && d.options.pattern.empty())
	{
		const size_t n = std::size(Patterns);
		size_t at = 0;
		for (size_t i = 0; i < n; ++i)
			if (Patterns[i] == pattern) at = i;
		for (int attempt = 1; attempt < PatternAttempts; ++attempt)
		{
			const std::string alt = Patterns[(at + attempt) % n];
			if (alt == rep.pattern2) continue;
			Selection s2 = select(alt, rep.pattern2);
			++rep.patternAttempts;
			if (s2.holds)
			{
				c.Print("UZBloom director: pattern " + pattern + " not realisable, using " + alt + "\n");
				rep.patternEvidence = pattern + " not realisable here; ";
				chosen = std::move(s2);
				rep.pattern = alt;
				break;
			}
		}
	}
	rep.patternEvidence += chosen.holds ? "planned: " + chosen.why : "planned without the pattern";

	for (size_t k = 0; k < chosen.picks.size(); ++k)
	{
		Pair p = list[chosen.picks[k]];
		const double bestScore = chosen.scores[k];
		list[chosen.picks[k]].edges.clear();

		// the wide edge when there is one, else the one in the middle of the wall
		const Candidate e = p.wideIndex >= 0 ? p.edges[p.wideIndex] : p.edges[p.edges.size() / 2];
		const int width = p.wideIndex >= 0 ? 2 : 1;
		Table* S = e.S;
		const Value Nb = Seed_neighbor(c, S, e.dir, Value{}, SEEDSv);
		if (!Nb.IsTable()) continue;
		Table* C = Conn_new(c, LEVEL, "edge", Value(p.R1), Value(p.R2));
		T(Get(p.R1, "conns"))->Insert(C);
		T(Get(p.R2, "conns"))->Insert(C);
		auto [E1, E2] = Edge_new_pair(c, "doorway", "nothing", S, e.dir, width, LEVEL, SEEDSv);
		C->Set("E1", E1);
		E1->Set("conn", C);
		C->Set("E2", E2);
		E2->Set("conn", C);
		C->Set("A1", Get(S, "area"));
		C->Set("A2", Nb["area"]);
		C->Set("is_cycle", B(true));
		C->Set("uzb_cycle", Value(p.relation));
		if (p.lock) C->Set("lock", p.lock);
		Edge_mark_walk(c, E1, SEEDSv);
		Edge_mark_walk(c, E2, SEEDSv);

		plan.planned.push_back({ C, p, e, bestScore, "" });
		d.planned.push_back(C);
	}
	rep.planned = int(plan.planned.size());
	c.Print("UZBloom director: planned " + std::to_string(rep.planned) + " loops for a target of " + std::to_string(plan.target) + "\n");
	Director_plan_design(c, LEVEL);
}

// --------------------------------------------------------------------------
// Director_after_heights: keep what the heights allow

void Director_after_heights(Context& c, Table* LEVEL, Table* SEEDS)
{
	DirectorState& d = *c.director;
	if (!d.options.plan) return;
	LevelPlan& plan = plans[&d];
	DirectorReport& rep = d.current;
	(void)SEEDS;

	struct Option
	{
		Planned* p;
		std::string mode; // loop, keyed, drop, window, wall
		double score;
	};
	std::vector<Option> options;
	for (Planned& p : plan.planned)
	{
		Table* C = p.C;
		const Value A1 = Get(C, "A1"), A2 = Get(C, "A2");
		const Value f1 = A1["floor_h"], f2 = A2["floor_h"], c1 = A1["ceil_h"], c2 = A2["ceil_h"];
		std::string mode = "wall";
		if (f1.IsNumber() && f2.IsNumber() && c1.IsNumber() && c2.IsNumber())
		{
			const double h1 = N(f1), h2 = N(f2);
			const double hi = std::max(h1, h2);
			const double headroom = std::min(N(c1), N(c2)) - hi;
			const double dz = std::abs(h1 - h2);
			Table* high = h1 >= h2 ? p.pair.R1 : p.pair.R2;
			Table* low = h1 >= h2 ? p.pair.R2 : p.pair.R1;
			if (headroom >= DoorHeadroom)
			{
				if (dz <= MaxDoorStep && p.pair.relation == "same_locks") mode = "loop";
				// a free loop over a moderate height: steps across the edge
				else if (dz <= MaxStepsRise && p.pair.relation == "same_locks") mode = "steps";
				else if (dz <= MaxDoorStep && p.pair.relation == "one_lock") mode = "keyed";
				else if (dz <= MaxDoorStep && p.pair.relation == "shortcut") mode = "shortcut";
				else if (dz > MinDrop && Subset(plan.locks[low], plan.locks[high])) mode = "drop";
			}
			// a view instead: more likely into exteriors (Romero: an outdoor
			// area seen first, then visited) and into goal rooms (anticipation)
			double view = d.options.anticipation;
			if (Get(p.pair.R1, "is_outdoor").Truthy() != Get(p.pair.R2, "is_outdoor").Truthy()) view *= 1.5;
			if (HasGoals(p.pair.R2) || HasGoals(p.pair.R1)) view *= 1.5;
			if (mode == "wall" && headroom >= WindowHeadroom && d.Unit() < view) mode = "window";
		}
		double s = p.score;
		auto pat = [&](const char* name) { return rep.pattern == name ? 1.0 : rep.pattern2 == name ? 0.5 : 0.0; };
		if (mode == "drop") s += (1 + 3 * pat("vertical_return") + 2 * pat("perspectives")) * (0.5 + d.options.vertical);
		if (mode == "steps") s += 0.5 + 2 * pat("vertical_return") + 1.5 * pat("perspectives");
		if (mode == "keyed") s += 1 + 2 * pat("visible_goal");
		if (mode == "shortcut") s += 1 + 2 * d.options.shortcuts + 3 * pat("shortcut_route") + 1.5 * pat("visible_goal");
		options.push_back({ &p, mode, s });
	}
	// keep the best realisable loops up to the target
	std::vector<Option*> order;
	for (auto& o : options) order.push_back(&o);
	std::stable_sort(order.begin(), order.end(), [](const Option* a, const Option* b) { return a->score > b->score; });
	// the level pattern decides when the target of circularity would drop
	// the connections that make it: then every realisable one is kept
	auto holdsWith = [&](int target) {
		std::vector<RouteInfo> routes;
		int k = 0;
		for (Option* o : order)
		{
			std::string m = o->mode;
			const bool route = m == "loop" || m == "keyed" || m == "drop" || m == "shortcut" || m == "steps";
			if (route && k >= target) m = "wall";
			else if (route) ++k;
			routes.push_back({ o->p->pair.R1, o->p->pair.R2, &o->p->pair.path, o->p->pair.relation, m });
		}
		return PatternHolds(rep.pattern, routes, d.hub, d.landmarks, 1, nullptr);
	};
	if (!holdsWith(plan.target) && holdsWith(int(order.size())))
	{
		c.Print("UZBloom director: keeping every realisable loop for the pattern " + rep.pattern + "\n");
		plan.target = int(order.size());
	}
	int kept = 0;
	for (Option* o : order)
	{
		// the switch of a shortcut needs a free closet on the later side
		if (o->mode == "shortcut" && kept < plan.target)
		{
			Planned& p = *o->p;
			const Value chunk = Layout_spot_for_wotsit(c, LEVEL, p.pair.late, "LOCAL_SWITCH", Value(SEEDS));
			if (chunk)
			{
				Table* goal = Goal_new(c, LEVEL, "LOCAL_SWITCH");
				goal->Set("item", "sw_metal");
				goal->Set("room", p.pair.late);
				goal->Set("tag", AllocId(LEVEL, "tag"));
				T(chunk)->Set("goal", goal);
				Table* lock = Lock_new(c, LEVEL, "intraroom", Value(p.C));
				lock->Set("conn", p.C);
				lock->Set("goals", c.List({ goal }));
				// the door was picked as an open one by Room_reckon_doors
				Room_pick_edge_prefab(c, LEVEL, Value(p.C));
			}
			else if (p.pair.fallback && DoorPrefabExists(c, LEVEL, p.pair.R1, p.pair.R2, p.pair.fallback, false, int(N(Or(Get(T(Get(p.C, "E1")), "long"), Value(1))))))
			{
				// no closet for the switch: the alternative of the same pair is
				// a second door with the quest lock between the rooms
				p.C->Set("lock", p.pair.fallback);
				p.C->Set("uzb_cycle", Value("one_lock"));
				p.pair.relation = "one_lock";
				Room_pick_edge_prefab(c, LEVEL, Value(p.C));
				o->mode = "keyed";
			}
			else o->mode = d.Unit() < d.options.anticipation ? "window" : "wall";
		}
		const bool route = o->mode == "loop" || o->mode == "keyed" || o->mode == "drop" || o->mode == "shortcut" || o->mode == "steps";
		if (route && kept >= plan.target) o->mode = d.Unit() < d.options.anticipation ? "window" : "wall";
		if (o->mode == "window")
		{
			const Value A1 = Get(o->p->C, "A1"), A2 = Get(o->p->C, "A2");
			const double hi = std::max(N(Or(A1["floor_h"], Value(0))), N(Or(A2["floor_h"], Value(0))));
			if (!(A1["ceil_h"].IsNumber() && A2["ceil_h"].IsNumber()) ||
				std::min(N(A1["ceil_h"]), N(A2["ceil_h"])) - hi < WindowHeadroom)
				o->mode = "wall";
		}
		if (o->mode == "loop" || o->mode == "keyed" || o->mode == "drop" || o->mode == "shortcut" || o->mode == "steps") ++kept;
	}

	for (Option& o : options)
	{
		Planned& p = *o.p;
		Table* C = p.C;
		p.result = o.mode;
		const Value A1 = Get(C, "A1"), A2 = Get(C, "A2");
		DirectorCycle cy;
		cy.r1 = Name(Value(p.pair.R1));
		cy.r2 = Name(Value(p.pair.R2));
		cy.treeDistance = int(p.pair.path.size());
		cy.relation = p.pair.relation;
		cy.result = o.mode;
		cy.h1 = N(Or(A1["floor_h"], Value(0)));
		cy.h2 = N(Or(A2["floor_h"], Value(0)));
		Table* E1 = T(Get(C, "E1"));
		const auto [mx, my] = Seed_edge_mid_coord(T(Get(E1, "S")), int(N(Get(E1, "dir"))));
		cy.dir = int(N(Get(E1, "dir")));
		cy.width = int(N(Or(Get(E1, "long"), Value(1))));
		// the middle of the whole edge (Edge_new runs to the right of its seed)
		const auto [ax, ay] = Geom::Delta(Geom::Right(cy.dir));
		cy.x = mx + ax * 64.0 * (cy.width - 1);
		cy.y = my + ay * 64.0 * (cy.width - 1);
		if (o.mode == "steps")
		{
			// no door: the lower side gets the steps (render.lua edge_steps)
			Table* E1 = T(Get(C, "E1"));
			Table* E2 = T(Get(C, "E2"));
			const bool firstLow = cy.h1 < cy.h2;
			Table* low = firstLow ? E1 : E2;
			Table* high = firstLow ? E2 : E1;
			const Value Alow = Get(low, "area");
			low->Set("kind", "steps");
			low->Set("steps_mat", Or(Or(Alow["zone"]["steps_mat"], c.Global("THEME")["steps_mat"]), Get(T(Get(high, "area")), "floor_mat")));
			low->Set("steps_z1", std::min(cy.h1, cy.h2));
			low->Set("steps_z2", std::max(cy.h1, cy.h2));
			high->Set("kind", "nothing");
			C->Set("uzb_result", Value("steps"));
			++rep.loops;
			++rep.stepLoops;
			rep.longestLoop = std::max(rep.longestLoop, cy.treeDistance);
		}
		else if (o.mode == "loop" || o.mode == "keyed" || o.mode == "drop" || o.mode == "shortcut")
		{
			C->Set("door_h", std::max(cy.h1, cy.h2));
			C->Set("uzb_result", Value(o.mode));
			if (o.mode == "loop") ++rep.loops;
			if (o.mode == "keyed") ++rep.keyed;
			if (o.mode == "drop") ++rep.drops;
			if (o.mode == "shortcut") ++rep.shortcuts;
			rep.longestLoop = std::max(rep.longestLoop, cy.treeDistance);
		}
		else
		{
			// undo the connection; a window is installed after the borders
			RemoveFrom(Get(LEVEL, "conns"), Value(C));
			RemoveFrom(Get(p.pair.R1, "conns"), Value(C));
			RemoveFrom(Get(p.pair.R2, "conns"), Value(C));
			for (const char* key : { "E1", "E2" })
			{
				Table* E = T(Get(C, key));
				T(Get(T(Get(E, "S")), "edge"))->Set(Get(E, "dir"), Value{});
			}
			if (o.mode == "window")
			{
				++rep.windows;
				plan.windowLater.push_back(&p);
			}
			else ++rep.walls;
		}
		rep.cycles.push_back(cy);
	}
	c.Print("UZBloom director: " + std::to_string(rep.loops) + " loops, " + std::to_string(rep.keyed) + " keyed, " +
			std::to_string(rep.drops) + " drops, " + std::to_string(rep.windows) + " windows\n");

	// return encounters, arena encounters and secret hints use the routes
	Director_design_after_heights(c, LEVEL, SEEDS);

	// the patterns, with what the heights allowed
	std::vector<RouteInfo> routes;
	for (const Planned& p : plan.planned) routes.push_back({ p.pair.R1, p.pair.R2, &p.pair.path, p.pair.relation, p.result });
	std::string why;
	rep.patternRealized = PatternHolds(rep.pattern, routes, d.hub, d.landmarks, rep.arenaEncounters, &why);
	rep.pattern2Realized = !rep.pattern2.empty() && PatternHolds(rep.pattern2, routes, d.hub, d.landmarks, rep.arenaEncounters, nullptr);
	rep.patternEvidence += rep.patternRealized ? "; built: " + why : "; not built with the real heights";
}

// Director_after_borders: the windows (zones have their window groups now)
void Director_after_borders(Context& c, Table* LEVEL, Table* SEEDS)
{
	DirectorState& d = *c.director;
	if (!d.options.plan) return;
	LevelPlan& plan = plans[&d];
	const Value SEEDSv(SEEDS);
	for (Planned* p : plan.windowLater)
	{
		Table* C = p->C;
		const Value A1 = Get(C, "A1"), A2 = Get(C, "A2");
		Table* E1old = T(Get(C, "E1"));
		Table* S = T(Get(E1old, "S"));
		const int dir = int(N(Get(E1old, "dir")));
		const Value Nb = Seed_neighbor(c, S, dir, Value{}, SEEDSv);
		Value group = Or(A1["zone"]["window_group"], A2["zone"]["window_group"]);
		auto mark = [&](const char* result) {
			for (auto& cy : d.current.cycles)
				if (cy.r1 == Name(Value(p->pair.R1)) && cy.r2 == Name(Value(p->pair.R2)) && cy.result == "window")
				{
					cy.result = result;
					return;
				}
		};
		if (!group || !Nb.IsTable() || Get(S, "edge")[Value(double(dir))] || Nb["edge"][Value(double(10 - dir))])
		{
			mark("wall");
			--d.current.windows;
			++d.current.walls;
			continue;
		}
		const double f1 = N(Or(A1["max_floor_h"], A1["floor_h"])), f2 = N(Or(A2["max_floor_h"], A2["floor_h"]));
		const double z = std::max(f1, f2);
		const double height = std::min(N(A1["ceil_h"]), N(A2["ceil_h"])) - z;
		auto [E1, E2] = Edge_new_pair(c, "window", "nothing", S, dir, 1, LEVEL, SEEDSv);
		E1->Set("window_z", z);
		E1->Set("window_group", group);
		E1->Set("window_height", height);
		E1->Set("wall_mat", Junction_calc_wall_tex(A1, A2));
		E2->Set("wall_mat", Junction_calc_wall_tex(A2, A1));
	}
	plan.windowLater.clear();

	// large windows onto each landmark from the rooms it touches (one per
	// neighbouring room), so that it is recognised from several places
	if (d.options.landmarks <= 0.05) return;
	const int perLandmark = d.options.landmarks >= 0.7 ? 4 : 3;
	for (Table* L : d.landmarks)
	{
		std::set<Table*> done;
		int made = 0;
		for (Table* A : Seq(Get(L, "areas")))
		{
			if (!Is(Get(A, "mode"), "floor")) continue;
			for (Table* S : Seq(Get(A, "seeds")))
				for (int dir = 2; dir <= 8 && made < perLandmark; dir += 2)
				{
					if (Get(S, "diagonal").Truthy() || !Get(S, "edge").IsTable() || Get(S, "edge")[Value(double(dir))]) continue;
					const Value Nb = Seed_neighbor(c, S, dir, Value{}, SEEDSv);
					if (!Nb.IsTable() || Nb["diagonal"] || !Nb["edge"].IsTable() || Nb["edge"][Value(double(10 - dir))]) continue;
					const Value A2 = Nb["area"];
					if (!A2.IsTable() || !Is(A2["mode"], "floor")) continue;
					Table* R2 = TT(A2["room"]);
					if (!R2 || R2 == L || done.count(R2) || Get(R2, "is_secret").Truthy()) continue;
					const Value CK1 = Get(S, "chunk"), CK2 = Nb["chunk"];
					if ((CK1.IsTable() && !Is(CK1["kind"], "floor")) || (CK2.IsTable() && !Is(CK2["kind"], "floor"))) continue;
					const Value A1 = Value(A);
					if (!A1["floor_h"].IsNumber() || !A2["floor_h"].IsNumber() || !A1["ceil_h"].IsNumber() || !A2["ceil_h"].IsNumber()) continue;
					const double z = std::max(N(Or(A1["max_floor_h"], A1["floor_h"])), N(Or(A2["max_floor_h"], A2["floor_h"])));
					const double height = std::min(N(A1["ceil_h"]), N(A2["ceil_h"])) - z;
					if (height < WindowHeadroom) continue;
					const Value group = Or(A1["zone"]["window_group"], A2["zone"]["window_group"]);
					if (!group) continue;
					auto [E1, E2] = Edge_new_pair(c, "window", "nothing", S, dir, 1, LEVEL, SEEDSv);
					E1->Set("window_z", z);
					E1->Set("window_group", group);
					E1->Set("window_height", height);
					E1->Set("wall_mat", Junction_calc_wall_tex(A1, A2));
					E2->Set("wall_mat", Junction_calc_wall_tex(A2, A1));
					done.insert(R2);
					++made;
					++d.current.landmarkWindows;
				}
		}
	}
}

// --------------------------------------------------------------------------
// Director_verify: the routes on the Doom map

using namespace DirectorNav;

void Director_verify(Context& c, Table* LEVEL, Csg::Doom::MapOutput& map)
{
	DirectorState& d = *c.director;
	DirectorReport& rep = d.current;
	// advanced profile: no dead-end pits (the classic map is only analysed)
	if (d.options.plan) Director_guard_pits(c, map, rep);
	Nav nav(map);
	rep.sectors = int(map.sectors.size());

	auto all = [](int) { return true; };
	int startSector = -1, startRegion = -1;
	for (const auto& t : map.things)
		if (t.type == 1) startSector = nav.SectorAt(t.x, t.y), startRegion = nav.RegionAt(t.x, t.y);
	// every mechanism at its moved position; the walk runs over regions
	const auto fromStartN = nav.ReachRegions({ startRegion });
	const auto fromStart = nav.SectorsOf(fromStartN);
	rep.reachableSectors = int(std::count(fromStart.begin(), fromStart.end(), 1));
	if (const char* path = std::getenv("UZB_NAV_REACH"))
	{
		// one character per sector: 1 reachable from the start, 0 not
		if (FILE* f = std::fopen(path, "wb"))
		{
			for (char r : fromStart) std::fputc(r ? '1' : '0', f);
			std::fclose(f);
		}
	}
	if (std::getenv("UZB_NAV_DEBUG"))
	{
		// the border of the reachable region: why each line stops the walk
		int shown = 0;
		for (size_t s = 0; s < map.sectors.size() && shown < 4000; ++s)
		{
			if (!fromStart[s]) continue;
			for (auto [t, li] : nav.links[s])
			{
				if (fromStart[t]) continue;
				const auto& l = map.linedefs[li];
				const auto& v = map.vertexes[l.start];
				char line[256];
				std::snprintf(line, sizeof line, "nav: %zu (%g..%g, c%g) -> %d (%g..%g, c%g) line %d flags %d type %d tag %d at (%d,%d)\n", s, nav.floor[s],
							  nav.floorHi[s], nav.ceil[s], t, nav.floor[t], nav.floorHi[t], nav.ceil[t], li, l.flags, l.type, l.tag, v.x, v.y);
				c.Print(line);
				std::fputs(line, stderr);
				++shown;
			}
		}
		char line[128];
		std::snprintf(line, sizeof line, "nav: start sector %d\n", startSector);
		std::fputs(line, stderr);
	}
	for (const auto& t : map.things)
		if (IsIn(t.type, { 5, 6, 13, 38, 39, 40 }))
		{
			++rep.keys;
			if (nav.Touchable(t.x, t.y, fromStartN)) ++rep.keysReachable;
		}
	rep.exitReachable = nav.ExitIn(fromStartN);

	for (auto& cy : rep.cycles)
	{
		if (cy.result != "loop" && cy.result != "keyed" && cy.result != "drop" && cy.result != "shortcut" && cy.result != "steps") continue;
		// points in the middle of the seeds on both sides of the edge
		double dx = 0, dy = 0;
		if (cy.dir == 2) dy = -1;
		if (cy.dir == 8) dy = 1;
		if (cy.dir == 4) dx = -1;
		if (cy.dir == 6) dx = 1;
		const int s1 = nav.SectorAt(cy.x - dx * 64, cy.y - dy * 64);
		const int s2 = nav.SectorAt(cy.x + dx * 64, cy.y + dy * 64);
		const int r1 = nav.RegionAt(cy.x - dx * 64, cy.y - dy * 64);
		const int r2 = nav.RegionAt(cy.x + dx * 64, cy.y + dy * 64);
		if (s1 < 0 || s2 < 0 || s1 == s2 || r1 < 0 || r2 < 0)
		{
			cy.evidence = "no distinct sectors at the edge";
			++rep.verifyFailures;
			continue;
		}
		// the door region: a box 128 wide across the edge, 96 deep each side
		const double along = 64.0 * cy.width;
		const double bx1 = cy.x - (dx ? 96 : along), bx2 = cy.x + (dx ? 96 : along);
		const double by1 = cy.y - (dy ? 96 : along), by2 = cy.y + (dy ? 96 : along);
		auto inBox = [&](double x, double y) { return x >= bx1 && x <= bx2 && y >= by1 && y <= by2; };
		std::vector<char> local(nav.nodeSector.size(), 0);
		std::vector<char> lineInBox(map.linedefs.size(), 0);
		for (size_t li = 0; li < map.linedefs.size(); ++li)
		{
			const auto& l = map.linedefs[li];
			const auto& v1 = map.vertexes[l.start];
			const auto& v2 = map.vertexes[l.end];
			// regions with a line touching the box are local (a long strip
			// crossing the door region counts); lines inside it are the door
			const bool touches = std::max(v1.x, v2.x) >= bx1 && std::min(v1.x, v2.x) <= bx2 && std::max(v1.y, v2.y) >= by1 && std::min(v1.y, v2.y) <= by2;
			if (!touches) continue;
			for (int r : nav.lineNodes[li])
				if (r >= 0) local[r] = 1;
			if (!inBox(v1.x, v1.y) || !inBox(v2.x, v2.y)) continue;
			lineInBox[li] = 1;
		}
		auto localOnly = [&](int r) { return local[r] || r == r1 || r == r2; };
		auto lineOutside = [&](int li) { return !lineInBox[li]; };
		const bool through12 = nav.ReachRegionsIf({ r1 }, localOnly, all)[r2];
		const bool through21 = nav.ReachRegionsIf({ r2 }, localOnly, all)[r1];
		// the original route: no line of the door region may be crossed
		const bool around = nav.ReachRegionsIf({ r1 }, all, lineOutside)[r2] || nav.ReachRegionsIf({ r2 }, all, lineOutside)[r1];
		const bool reached = fromStartN[r1] || fromStartN[r2];
		// the original route is built by v20 (a tree of rooms); the map model
		// can only judge it when it reaches both sides without the new door
		const auto withoutDoor = nav.ReachRegionsIf({ startRegion }, all, lineOutside);
		const bool modelled = withoutDoor[r1] && withoutDoor[r2];

		std::ostringstream ev;
		ev << "sectors " << s1 << "/" << s2 << ", through the door " << (through12 ? "1>2 " : "") << (through21 ? "2>1 " : "")
		   << (through12 || through21 ? "" : "none ") << ", original route " << (around ? "yes" : modelled ? "no" : "not modelled")
		   << (reached ? "" : ", not reached from start");
		cy.evidence = ev.str();
		bool ok = false;
		if (cy.result == "drop")
		{
			const bool highFirst = cy.h1 > cy.h2;
			ok = (around || !modelled) && (highFirst ? (through12 && !through21) : (through21 && !through12));
			if (ok) ++rep.verifiedDrops;
		}
		else
		{
			ok = (around || !modelled) && through12 && through21;
			if (ok) ++rep.verifiedLoops;
		}
		cy.verified = ok;
		if (!ok) ++rep.verifyFailures;
	}
	// windows: the two sides see each other on the map
	for (auto& cy : rep.cycles)
	{
		if (cy.result != "window") continue;
		double dx = 0, dy = 0;
		if (cy.dir == 2) dy = -1;
		if (cy.dir == 8) dy = 1;
		if (cy.dir == 4) dx = -1;
		if (cy.dir == 6) dx = 1;
		// from the eyes of a player near the window, any point of the other
		// room seen through it (its floor area, eye level, higher up)
		const double ax = dy != 0 ? 1 : 0, ay = dx != 0 ? 1 : 0; // along the edge
		bool seen = false;
		for (double back : { 64.0, 128.0 })
			for (double side : { 0.0, -32.0, 32.0 })
				for (double far : { 64.0, 160.0 })
					for (int dir : { 1, -1 })
					{
						if (seen) break;
						const double x1 = cy.x - dir * dx * back + ax * side, y1 = cy.y - dir * dy * back + ay * side;
						const double x2 = cy.x + dir * dx * far + ax * side, y2 = cy.y + dir * dy * far + ay * side;
						const int s1 = nav.SectorAt(x1, y1), s2 = nav.SectorAt(x2, y2);
						if (s1 < 0 || s2 < 0) continue;
						for (double z : { nav.floor0[s2] + 16, nav.floor0[s2] + 41, nav.floor0[s2] + 96, (nav.floor0[s2] + nav.ceil0[s2]) / 2 })
							if (z < nav.ceil0[s2] && nav.Sight(x1, y1, nav.floor0[s1] + 41, x2, y2, z)) { seen = true; break; }
					}
		cy.verified = seen;
		cy.evidence = cy.verified ? "the two rooms see each other" : "no line of sight across the window";
	}
	// the level pattern with what the map shows: only verified connections
	if (d.options.plan)
	{
		LevelPlan& plan = plans[&d];
		std::vector<RouteInfo> routes;
		for (size_t i = 0; i < plan.planned.size() && i < rep.cycles.size(); ++i)
		{
			const auto& cy = rep.cycles[i];
			std::string mode = cy.result;
			if (!cy.verified) mode = "wall";
			routes.push_back({ plan.planned[i].pair.R1, plan.planned[i].pair.R2, &plan.planned[i].pair.path, plan.planned[i].pair.relation, mode });
		}
		Director_evaluate(c, LEVEL, map, rep);
		// "visible goal": a key or the exit seen on the map before it can be
		// reached (the evaluation's rays), or a verified view or locked return
		// into a goal room
		auto holds = [&](const std::string& pat, std::string* why) {
			if (pat == "visible_goal" && rep.eval.goalsAnticipated > 0)
			{
				if (why) *why = std::to_string(rep.eval.goalsAnticipated) + " goals seen before they can be reached";
				return true;
			}
			return PatternHolds(pat, routes, d.hub, d.landmarks, rep.arenaEncounters, why);
		};
		std::string why;
		rep.patternRealized = holds(rep.pattern, &why);
		rep.pattern2Realized = !rep.pattern2.empty() && holds(rep.pattern2, nullptr);
		rep.patternEvidence += rep.patternRealized ? "; on the map: " + why : "; not on the map";
	}
	else Director_evaluate(c, LEVEL, map, rep);
	c.Print(rep.Text());
	d.reports.push_back(rep);
}
}
