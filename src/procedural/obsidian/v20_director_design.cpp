// SPDX-License-Identifier: GPL-3.0-or-later
// UZBloom Advanced Level Design Director (FASE 1.4.2-1.4.4): design rules
// applied through the decisions v20 already makes. See v20_director.h.
//
// The director does not draw rooms: it sets the fields v20 reads later
// (R.pressure for Monster_fill_room, R.height_style for the ceilings,
// A.base_light after Layout_indoor_lighting, chunk contents for
// Fabricate, trap closets and triggers as Layout_add_traps makes them) so
// the architecture stays the one of Obsidian.
//
//   - pacing (1.4.4): every room gets a role along the progression (intro,
//     exploration, tension, combat, rest, arena, climax); the role sets the
//     monster pressure of v20 and, for rest rooms after a fight, a health
//     reward (Item_pickups_for_class reads R.uzb_reward);
//   - spatial contrast (Romero, 1.4.2): compression before expansion, as
//     height_style intents (short for small rooms and tension rooms before
//     a larger room, tall for larger rooms, landmarks and the climax);
//   - light contrast (Romero, 1.4.2): neighbouring rooms differ, goal rooms
//     and landmarks are bright, tension rooms dark;
//   - landmarks (1.4.3): the hub and the best connected large rooms, with
//     the largest decor prefab of the theme that fits (a monument), tall
//     ceilings and light; routes and views into them are preferred;
//   - transformations (1.4.4): a later goal opens trap closets in a room the
//     player crosses again through a director route (return encounter) or
//     in the hub (arena encounter), with v20's trap closets and triggers;
//   - secrets (Romero, 1.4.2): more secrets (style keyword, see
//     Director_begin_level) and a hint on each secret door (the wall
//     material of the room behind it).
#include "v20_director.h"

#include "v20_prefab.h"
#include "v20_quest.h"
#include "v20_room.h"
#include "v20_seed.h"
#include "v20_util.h"

#include <algorithm>
#include <cmath>
#include <set>
#include <unordered_map>

namespace BloomProc::Obsidian::V20
{
using namespace Lua;

namespace
{
Table* TT(const Value& v) { return v.IsTable() ? v.AsTable() : nullptr; }

std::vector<Table*> Seq(const Value& list)
{
	std::vector<Table*> out;
	if (!list.IsTable()) return out;
	const Table* t = list.AsTable();
	for (size_t i = 1; i <= t->Length(); ++i)
		if (Table* x = TT(t->Get(double(i)))) out.push_back(x);
	return out;
}

std::string Str(const Value& v) { return v.IsString() ? v.AsString() : std::string(); }

std::pair<double, double> RoomCenter(Table* R)
{
	double x = 0, y = 0, n = 0;
	for (Table* A : Seq(Get(R, "areas")))
		for (Table* S : Seq(Get(A, "seeds")))
		{
			x += (N(Get(S, "x1")) + N(Get(S, "x2"))) / 2;
			y += (N(Get(S, "y1")) + N(Get(S, "y2"))) / 2;
			++n;
		}
	return n > 0 ? std::pair{ x / n, y / n } : std::pair{ 0.0, 0.0 };
}

double RoomSize(Table* R)
{
	double n = 0;
	for (Table* A : Seq(Get(R, "areas"))) n += double(Seq(Get(A, "seeds")).size());
	return n;
}

bool Designable(Table* R) { return !Get(R, "is_secret").Truthy(); }

bool HasRealGoals(Table* R)
{
	for (Table* G : Seq(Get(R, "goals")))
		if (!Is(Get(G, "kind"), "START")) return true;
	return false;
}

// the first room before R on its entry route that is not a hallway
Table* Predecessor(Table* R)
{
	Value cur(R);
	for (int guard = 0; guard < 64; ++guard)
	{
		const Value C = cur["entry_conn"];
		if (!C.IsTable()) return nullptr;
		cur = Conn_other_room(C, cur);
		if (!cur.IsTable()) return nullptr;
		if (!cur["is_hallway"]) return T(cur);
	}
	return nullptr;
}

const char* const LightNames[] = { "verydark", "dark", "normal", "bright" };
int LightIndex(const Value& kw)
{
	for (int i = 0; i < 4; ++i)
		if (Is(kw, LightNames[i])) return i;
	return -1;
}
} // namespace

// --------------------------------------------------------------------------
// Landmarks: the hub and the large, well connected rooms in the middle of
// the level (chosen in Director_after_quests before the loops, so that the
// loops and views prefer them)

void Director_choose_landmarks(Context& c, Table* LEVEL)
{
	DirectorState& d = *c.director;
	d.landmarks.clear();
	const double want = d.options.landmarks;
	if (want <= 0.05) return;
	const int count = want >= 0.7 ? 2 : 1;
	struct Cand
	{
		Table* R;
		double score;
	};
	std::vector<Cand> list;
	for (Table* R : Seq(Get(LEVEL, "rooms")))
	{
		if (!Designable(R) || Get(R, "is_hallway").Truthy() || Get(R, "is_start").Truthy()) continue;
		const double size = RoomSize(R);
		if (size < 6) continue;
		const double along = N(Or(Get(R, "lev_along"), Value(0.5)));
		// large rooms and courtyards are seen from many places, above all
		// those that touch many rooms (where windows can open onto them);
		// the hub and well connected rooms are crossed often
		std::set<Table*> touching;
		for (Table* A : Seq(Get(R, "areas")))
			for (Table* S : Seq(Get(A, "seeds")))
				for (int dir = 2; dir <= 8; dir += 2)
				{
					const Value Nb = Seed_neighbor(c, S, dir, Value{}, c.Global("SEEDS"));
					if (!Nb.IsTable() || !Nb["area"].IsTable()) continue;
					Table* R2 = TT(Nb["area"]["room"]);
					if (R2 && R2 != R && !Get(R2, "is_secret").Truthy()) touching.insert(R2);
				}
		double s = size / 3 + double(Seq(Get(R, "conns")).size()) + 2.0 * touching.size();
		if (R == d.hub) s += 3;
		if (along > 0.2 && along < 0.75) s += 1;
		if (Get(R, "is_outdoor").Truthy()) s += 6;
		list.push_back({ R, s + d.Unit() * 0.5 });
	}
	std::stable_sort(list.begin(), list.end(), [](const Cand& a, const Cand& b) { return a.score > b.score; });
	// the first landmark is the largest room of the level (the hall the
	// player is most likely to see again), the others by their score
	if (!list.empty())
	{
		size_t big = 0;
		for (size_t i = 1; i < list.size(); ++i)
			if (RoomSize(list[i].R) > RoomSize(list[big].R)) big = i;
		std::rotate(list.begin(), list.begin() + big, list.begin() + big + 1);
	}
	for (const Cand& k : list)
	{
		if (int(d.landmarks.size()) >= count) break;
		// not next to another landmark
		bool near = false;
		for (Table* C : Seq(Get(k.R, "conns")))
			for (Table* L : d.landmarks)
				if (TT(Get(C, "R1")) == L || TT(Get(C, "R2")) == L) near = true;
		if (near) continue;
		d.landmarks.push_back(k.R);
		k.R->Set("uzb_landmark", B(true));
	}
	std::string names;
	for (Table* L : d.landmarks) names += (names.empty() ? "" : ", ") + Str(Get(L, "name"));
	d.current.landmarkNames = names;
}

// --------------------------------------------------------------------------
// Roles, pressure and ceiling intents (end of Director_after_quests)

void Director_plan_design(Context& c, Table* LEVEL)
{
	DirectorState& d = *c.director;
	DirectorReport& rep = d.current;
	std::vector<Table*> rooms;
	for (Table* R : Seq(Get(LEVEL, "rooms")))
		if (Designable(R)) rooms.push_back(R);
	std::stable_sort(rooms.begin(), rooms.end(), [](Table* a, Table* b) { return N(Or(Get(a, "lev_along"), Value(0))) < N(Or(Get(b, "lev_along"), Value(0))); });
	Table* exitRoom = TT(Get(LEVEL, "exit_room"));
	auto isLandmark = [&](Table* R) { return std::find(d.landmarks.begin(), d.landmarks.end(), R) != d.landmarks.end(); };

	// rooms whose next room on the route holds a goal: tension before it
	std::unordered_map<Table*, bool> beforeGoal, afterFight;
	for (Table* R : rooms)
	{
		if (!(HasRealGoals(R) || R == exitRoom)) continue;
		if (Table* P = Predecessor(R)) beforeGoal[P] = true;
	}
	for (Table* R : rooms)
	{
		Table* P = Predecessor(R);
		if (P && (HasRealGoals(P) || isLandmark(P)) && !HasRealGoals(R) && R != exitRoom) afterFight[R] = true;
	}

	// roles along the progression; the forced ones first, then alternation
	const double pacing = d.options.pacing;
	std::string last1, last2;
	for (Table* R : rooms)
	{
		std::string role, pressure;
		if (Get(R, "is_hallway").Truthy()) role = "transit";
		else if (Get(R, "is_start").Truthy()) { role = "intro"; pressure = "low"; }
		else if (R == exitRoom) { role = "climax"; pressure = "high"; }
		else if (HasRealGoals(R)) { role = "combat"; pressure = "high"; }
		else if (isLandmark(R) || R == d.hub) { role = "arena"; pressure = "medium"; }
		else if (beforeGoal.count(R) && d.Unit() < 0.5 + 0.5 * pacing) { role = "tension"; pressure = "low"; }
		else if (afterFight.count(R) && d.Unit() < 0.5 + 0.5 * pacing) { role = "rest"; pressure = "low"; }
		else
		{
			// alternate exploration and fights; never three alike in a row
			if (last1 == "high" && last2 == "high") pressure = "low";
			else if (last1 == "high") pressure = "medium";
			else if (last1 == "medium" && last2 == "medium") pressure = "high";
			else if (last1 == "low" && last2 == "low") pressure = "high";
			else pressure = d.Unit() < 0.5 ? "medium" : "high";
			role = pressure == "high" ? "combat" : pressure == "low" ? "rest" : "exploration";
		}
		R->Set("uzb_role", Value(role));
		if (!pressure.empty() && pacing > 0.05)
		{
			if (!Is(Get(R, "pressure"), pressure.c_str())) ++rep.roleChanges;
			R->Set("pressure", Value(pressure));
		}
		if (role == "rest" && pacing > 0.05)
		{
			// a reward after the fight: extra health for this room
			R->Set("uzb_reward", 10 + 30 * pacing);
			++rep.rewardRooms;
		}
		if (role != "transit")
		{
			last2 = last1;
			last1 = Str(Get(R, "pressure"));
		}
	}

	// compression and expansion of the ceilings (Room_floor_ceil_heights
	// keeps any height_style already set)
	const double sc = d.options.spatial_contrast * d.options.romero;
	if (sc <= 0.05) return;
	for (Table* R : rooms)
	{
		if (Get(R, "is_outdoor").Truthy() || Get(R, "is_cave").Truthy() || Get(R, "is_hallway").Truthy()) continue;
		const std::string role = Str(Get(R, "uzb_role"));
		Table* P = Predecessor(R);
		const double size = RoomSize(R), psize = P ? RoomSize(P) : 0;
		std::string style;
		if (isLandmark(R) || role == "climax" || role == "arena" || (P && size >= 1.5 * psize && size >= 8)) style = "tall";
		else if (role == "tension" || (P && size * 1.6 <= psize) || size < 6) style = "short";
		if (style.empty() || d.Unit() >= sc) continue;
		R->Set("height_style", Value(style));
		if (style == "tall") R->Set("height_profile", "normal");
		++rep.heightIntents;
	}
	// hallways leading into a tall room are kept low: compression before it
	for (Table* R : rooms)
	{
		if (!Is(Get(R, "height_style"), "tall")) continue;
		const Value C = Get(R, "entry_conn");
		if (!C.IsTable()) continue;
		const Value H = Conn_other_room(C, Value(R));
		if (H.IsTable() && H["is_hallway"] && !H["height_style"] && d.Unit() < sc)
		{
			T(H)->Set("height_style", "short");
			++rep.heightIntents;
		}
	}
}

// --------------------------------------------------------------------------
// Light contrast and light on goals (after Layout_indoor_lighting)

void Director_after_lighting(Context& c, Table* LEVEL)
{
	DirectorState& d = *c.director;
	if (!d.options.plan) return;
	DirectorReport& rep = d.current;
	const double lc = d.options.light_contrast * d.options.romero;
	if (lc <= 0.05) return;
	const Value PARAM = c.Global("PARAM");
	const double mult = N(Or(PARAM["float_overall_lighting_mult"], Value(1)));
	const double lo = N(Or(PARAM["wad_minimum_brightness"], Value(0))), hi = N(Or(PARAM["wad_maximum_brightness"], Value(255)));
	static const double Base[] = { 128, 160, 192, 224 };

	std::vector<Table*> rooms;
	for (Table* R : Seq(Get(LEVEL, "rooms")))
		if (Designable(R)) rooms.push_back(R);
	std::stable_sort(rooms.begin(), rooms.end(), [](Table* a, Table* b) { return N(Or(Get(a, "lev_along"), Value(0))) < N(Or(Get(b, "lev_along"), Value(0))); });

	auto set_level = [&](Table* R, int to) {
		const int from = LightIndex(Get(R, "light_level"));
		if (from < 0 || from == to) return;
		const double delta = (Base[to] - Base[from]) * mult;
		for (Table* A : Seq(Get(R, "areas")))
			if (Get(A, "base_light").IsNumber()) A->Set("base_light", std::clamp(N(Get(A, "base_light")) + delta, lo, hi));
		R->Set("light_level", Value(LightNames[to]));
		++rep.lightChanges;
	};
	for (Table* R : rooms)
	{
		if (Get(R, "is_outdoor").Truthy()) continue;
		const int cur = LightIndex(Get(R, "light_level"));
		if (cur < 0) continue;
		// attention (goals, landmarks, tension) always; contrast by intensity
		const bool contrast = d.Unit() < lc;
		const std::string role = Str(Get(R, "uzb_role"));
		Table* P = Predecessor(R);
		const int prev = P && !Get(P, "is_outdoor").Truthy() ? LightIndex(Get(P, "light_level")) : -1;
		int want = cur;
		// light directs attention to goals and landmarks; tension is dark
		if (role == "combat" && HasRealGoals(R)) want = 3;
		else if (role == "climax" || Get(R, "uzb_landmark").Truthy()) want = 3;
		else if (role == "tension") want = prev >= 2 ? 0 : 1;
		else if (role == "intro") want = std::max(cur, 2);
		else if (contrast && prev >= 0 && std::abs(cur - prev) < 1)
			want = prev >= 2 ? prev - 1 : prev + 1; // contrast with the room before
		want = std::clamp(want, Get(R, "is_start").Truthy() ? 1 : 0, 3);
		set_level(R, want);
	}
}

// --------------------------------------------------------------------------
// Return encounters, arena encounters and secret hints (end of
// Director_after_heights, when the routes are known)

void Director_design_after_heights(Context& c, Table* LEVEL, Table* SEEDS)
{
	DirectorState& d = *c.director;
	if (!d.options.plan) return;
	DirectorReport& rep = d.current;
	(void)SEEDS;

	// the trigger of a goal (the one of Layout_add_traps when it made one)
	auto trigger_of = [&](Table* R, Table* G) -> Table* {
		Table* chunk = TT(Get(G, "chunk"));
		if (!chunk) return nullptr;
		for (Table* trig : Seq(Get(R, "triggers")))
			if (TT(Get(trig, "spot")) == chunk && Get(trig, "tag").IsNumber()) return trig;
		Table* TRIG = c.New();
		if (Is(Get(chunk, "kind"), "closet"))
		{
			if (!Get(chunk, "edges").IsTable()) return nullptr;
			TRIG->Set("kind", "edge");
			TRIG->Set("edges", Get(chunk, "edges"));
		}
		else TRIG->Set("kind", "spot");
		TRIG->Set("spot", chunk);
		TRIG->Set("action", "W1_OpenDoorFast");
		TRIG->Set("tag", AllocId(LEVEL, "tag"));
		T(Get(R, "triggers"))->Insert(TRIG);
		return TRIG;
	};
	// a free closet of a room, the nearest to a point
	auto free_closet = [&](Table* R, double x, double y) -> Table* {
		Table* best = nullptr;
		double bestD = 1e18;
		for (Table* ck : Seq(Get(R, "closets")))
		{
			if (Get(ck, "content").Truthy() || Chunk_is_slave(ck) || Get(ck, "peer").IsTable()) continue;
			const double dx = N(Or(Get(ck, "mx"), Value(0))) - x, dy = N(Or(Get(ck, "my"), Value(0))) - y;
			if (dx * dx + dy * dy < bestD) { bestD = dx * dx + dy * dy; best = ck; }
		}
		return best;
	};
	auto goal_of = [&](Table* R) -> Table* {
		for (Table* G : Seq(Get(R, "goals")))
		{
			const Value k = Get(G, "kind");
			if (Is(k, "KEY") || Is(k, "SWITCH") || Is(k, "LOCAL_SWITCH")) return G;
		}
		return nullptr;
	};
	auto install = [&](Table* goalRoom, Table* G, Table* inRoom, double x, double y) {
		Table* closet = free_closet(inRoom, x, y);
		if (!closet) return false;
		Table* trig = trigger_of(goalRoom, G);
		if (!trig) return false;
		closet->Set("content", "TRAP");
		closet->Set("trigger", trig);
		closet->Set("uzb_encounter", B(true));
		const int tag = int(N(Get(trig, "tag")));
		if (std::find(rep.encounterTags.begin(), rep.encounterTags.end(), tag) == rep.encounterTags.end()) rep.encounterTags.push_back(tag);
		return true;
	};

	const double tf = d.options.transformations;
	if (tf > 0.05)
	{
		// the later room of each route holds a goal: taking it releases
		// monsters in the earlier room, which the route makes the player
		// cross again
		for (Table* C : d.planned)
		{
			const std::string result = Str(Get(C, "uzb_result"));
			if (result.empty()) continue;
			Table* R1 = TT(Get(C, "R1"));
			Table* R2 = TT(Get(C, "R2"));
			if (!R1 || !R2 || Get(R1, "is_start").Truthy()) continue;
			if (N(Or(Get(R1, "lev_along"), Value(0))) > N(Or(Get(R2, "lev_along"), Value(0)))) std::swap(R1, R2);
			Table* G = goal_of(R2);
			if (!G || d.Unit() >= tf) continue;
			Table* E1 = TT(Get(C, "E1"));
			const Value S = E1 ? Get(E1, "S") : Value{};
			const double x = S.IsTable() ? (N(S["x1"]) + N(S["x2"])) / 2 : 0, y = S.IsTable() ? (N(S["y1"]) + N(S["y2"])) / 2 : 0;
			if (install(R2, G, R1, x, y))
			{
				++rep.returnEncounters;
				C->Set("uzb_encounter", B(true));
			}
		}
		// the arena: the hub or a landmark, crossed again when a later goal is
		// taken, gets an encounter released by that goal
		for (Table* A : d.landmarks.empty() ? std::vector<Table*>{ d.hub } : d.landmarks)
		{
			// the arena of an "arena" level always gets its encounter
			const bool arenaLevel = rep.pattern == "arena" || rep.pattern2 == "arena";
			if (!A || Get(A, "is_start").Truthy() || (!arenaLevel && d.Unit() >= tf * (0.5 + d.options.reuse))) continue;
			const double along = N(Or(Get(A, "lev_along"), Value(0)));
			Table* best = nullptr;
			Table* bestG = nullptr;
			double bestAlong = 2;
			for (Table* R : Seq(Get(LEVEL, "rooms")))
			{
				const double a = N(Or(Get(R, "lev_along"), Value(0)));
				Table* G = goal_of(R);
				if (!G || a <= along || a >= bestAlong) continue;
				// A lies on the route from the start to R (the way back)
				bool through = false;
				Value cur(R);
				for (int guard = 0; guard < 64 && cur.IsTable(); ++guard)
				{
					if (T(cur) == A) { through = true; break; }
					const Value E = cur["entry_conn"];
					if (!E.IsTable()) break;
					cur = Conn_other_room(E, cur);
				}
				if (!through) continue;
				best = R;
				bestG = G;
				bestAlong = a;
			}
			const auto [ax, ay] = RoomCenter(A);
			if (best && install(best, bestG, A, ax, ay)) ++rep.arenaEncounters;
		}
		// the target of the intensity: encounters on the way back from later
		// goals, in the rooms between the goal room and the start
		rep.transformTarget = int(std::lround(tf * 4));
		std::vector<Table*> goalRooms;
		for (Table* R : Seq(Get(LEVEL, "rooms")))
			if (goal_of(R) && !Get(R, "is_start").Truthy()) goalRooms.push_back(R);
		std::stable_sort(goalRooms.begin(), goalRooms.end(), [](Table* a, Table* b) { return N(Or(Get(a, "lev_along"), Value(0))) > N(Or(Get(b, "lev_along"), Value(0))); });
		for (Table* R : goalRooms)
		{
			if (rep.returnEncounters + rep.arenaEncounters + rep.wayBackEncounters >= rep.transformTarget) break;
			Table* G = goal_of(R);
			Value cur(R);
			for (int guard = 0; guard < 64; ++guard)
			{
				const Value E = cur["entry_conn"];
				if (!E.IsTable()) break;
				cur = Conn_other_room(E, cur);
				if (!cur.IsTable() || cur["is_start"]) break;
				if (cur["is_hallway"] || cur["is_secret"]) continue;
				const auto [x, y] = RoomCenter(T(cur));
				if (install(R, G, T(cur), x, y))
				{
					++rep.wayBackEncounters;
					break;
				}
			}
		}
	}

	// secrets: the secret door shows the wall material of the room behind
	// it (a visible difference on a wall, not an arbitrary one)
	const double sec = d.options.secrets * d.options.romero;
	if (sec > 0.05)
		for (Table* C : Seq(Get(LEVEL, "conns")))
		{
			if (!Get(C, "is_secret").Truthy()) continue;
			Table* E1 = TT(Get(C, "E1"));
			Table* E2 = TT(Get(C, "E2"));
			if (!E1 || !E2) continue;
			for (auto [E, other] : { std::pair{ E1, E2 }, std::pair{ E2, E1 } })
			{
				const Value A = Get(E, "area");
				if (!A.IsTable() || !A["room"].IsTable() || A["room"]["is_secret"]) continue;
				const Value hidden = Get(other, "area")["room"];
				Value mat = hidden.IsTable() ? hidden["main_tex"] : Value{};
				if (!mat.IsString() || mat == Get(E, "wall_mat")) mat = A["zone"]["facade_mat"];
				if (!mat.IsString() || mat == Get(E, "wall_mat")) continue;
				E->Set("wall_mat", mat);
				E->Set("uzb_secret_hint", B(true));
				++rep.secretHints;
			}
		}
}

// --------------------------------------------------------------------------
// Monuments of the landmarks (after Layout_decorate_rooms pass 2)

void Director_after_decorate(Context& c, Table* LEVEL, Table* SEEDS)
{
	DirectorState& d = *c.director;
	if (!d.options.plan) return;
	DirectorReport& rep = d.current;
	const Value SEEDSv(SEEDS);
	const Value PARAM = c.Global("PARAM");
	const Value PREFABS = c.Global("PREFABS");
	for (Table* R : d.landmarks)
	{
		if (Get(R, "is_cave").Truthy()) continue;
		// the largest free floor chunk (or one with ordinary decoration)
		Table* best = nullptr;
		double bestSpace = 0;
		for (Table* ck : Seq(Get(R, "floor_chunks")))
		{
			const Value content = Get(ck, "content");
			if (content.Truthy() && !Is(content, "DECORATION")) continue;
			if (Chunk_is_slave(ck) || Chunk_is_must_walk(ck, SEEDSv) || Get(ck, "peer").IsTable()) continue;
			if (N(Or(Get(ck, "sw"), Value(0))) < 2 || N(Or(Get(ck, "sh"), Value(0))) < 2) continue;
			const Value A = Get(ck, "area");
			if (!A.IsTable() || A["is_road"] || (A["floor_group"].IsTable() && A["floor_group"]["sink"])) continue;
			if (!Get(ck, "space").IsNumber() || !A["ceil_h"].IsNumber() || !A["floor_h"].IsNumber()) continue;
			const double space = N(Get(ck, "space"));
			if (space > bestSpace) { bestSpace = space; best = ck; }
		}
		if (!best) continue;
		const Value A = Get(best, "area");
		Table* reqs = c.New();
		reqs->Set("kind", "decor");
		reqs->Set("where", "point");
		reqs->Set("size", bestSpace);
		reqs->Set("height", N(A["ceil_h"]) - N(A["floor_h"]) - 1);
		reqs->Set("env", Room_get_env(R));
		if (Get(R, "theme")["theme_override"]) reqs->Set("theme_override", Get(R, "theme")["theme_override"]);
		if (PARAM["environment_themes"] && A["is_outdoor"]) reqs->Set("outdoor_theme", Get(LEVEL, "outdoor_theme"));
		reqs->Set("game", c.Global("OB_CONFIG")["game"]);
		Table* state = c.New();
		state->Set("rank", 0);
		Table* matches = Fab_find_matches(c, LEVEL, reqs, state);
		// the largest prefab, then the tallest, then the most likely
		Value pick, pickName;
		double pickSize = -1, pickH = -1, pickProb = -1;
		for (const auto& [name, prob] : matches->Pairs())
		{
			const Value def = PREFABS[name];
			if (!def.IsTable()) continue;
			if (def["z_fit"] && Get(best, "ceil_above").IsTable() && Get(best, "ceil_above")["content"]) continue;
			const double size = N(Or(def["size"], Value(0)));
			const Value h = def["height"];
			const double height = h.IsTable() ? N(At(h, 1)) : N(Or(h, Value(0)));
			if (size > pickSize || (size == pickSize && (height > pickH || (height == pickH && N(prob) > pickProb))))
			{
				pick = def;
				pickName = name;
				pickSize = size;
				pickH = height;
				pickProb = N(prob);
			}
		}
		if (!pick.IsTable() || pickSize < 96) continue;
		best->Set("content", "DECORATION");
		best->Set("prefab_def", pick);
		static const int Dirs[] = { 2, 4, 6, 8 };
		best->Set("prefab_dir", Dirs[d.Next() % 4]);
		best->Set("uzb_monument", B(true));
		++rep.monuments;
		rep.landmarkNames += " (monument " + Str(pickName) + " at " + std::to_string(int(N(Get(best, "mx")))) + "," + std::to_string(int(N(Get(best, "my")))) + ")";
		R->Set("uzb_monument_x", Get(best, "mx"));
		R->Set("uzb_monument_y", Get(best, "my"));
		R->Set("uzb_monument_z", N(A["floor_h"]) + std::min(pickH > 0 ? pickH / 2 : 64.0, 96.0));
	}
}
}
