// SPDX-License-Identifier: GPL-3.0-or-later
// Port of Obsidian v20 (cdb1b64d) scripts/room.lua:981-1150
// (Room_detect_porches), 2479-3754 (Room_floor_ceil_heights) and 3895-4189
// (Room_cleanup_stairs_to_nowhere), plus the AREA_CLASS helpers of
// area.lua:345-433 and Area_inner_points_for_group (area.lua:1833).
// Copyright (C) 2006-2017 Andrew Apted, 2018-2022 MsrSgtShooterPerson and the
// Obsidian team. GPL-2.0-or-later, used under the GPLv3 option.
#include "v20_area.h"
#include "v20_cave.h"
#include "v20_quest.h"
#include "v20_room.h"
#include "v20_seed.h"

#include <algorithm>
#include <cmath>
#include <functional>

namespace BloomProc::Obsidian::V20
{
using namespace Lua;

namespace
{
const Value& Need(const Value& v, const char* what = "assertion failed!")
{
	if (!v) throw std::runtime_error(what);
	return v;
}

// util.lua:132 / 139
Value NMin(const Value& a, const Value& b)
{
	if (a.IsNil()) return b;
	if (b.IsNil()) return a;
	return N(b) < N(a) ? b : a;
}
Value NMax(const Value& a, const Value& b)
{
	if (a.IsNil()) return b;
	if (b.IsNil()) return a;
	return N(b) > N(a) ? b : a;
}

bool Ne(const Value& a, const Value& b) { return !(a == b); }
}

// area.lua:345
bool Area_touches(const Value& A, const Value& N_) { return HasElem(T(A["neighbors"]), N_); }

// area.lua:350
bool Area_has_conn(const Value& A, Table* LEVEL)
{
	for (const auto& [_, C] : Pairs("scripts/area.lua:351", T(Get(LEVEL, "conns"))))
		if (!Is(C["kind"], "teleporter") && (C["A1"] == A || C["A2"] == A)) return true;
	return false;
}

// area.lua:382
Value Area_highest_neighbor(const Value& A)
{
	Value best;
	double best_h = 0;
	for (const auto& [_, N_] : Pairs("scripts/area.lua:388", T(A["neighbors"])))
		if (N_["room"] == A["room"] && Is(N_["mode"], "floor") && N_["floor_h"])
		{
			const double f_h = N(Or(N_["max_floor_h"], N_["floor_h"]));
			if (!best || f_h > best_h ||
				(f_h == best_h && N(Or(N_["ceil_h"], 9999)) < N(Or(best["ceil_h"], 9999))))
			{
				best = N_;
				best_h = f_h;
			}
		}
	return best;
}

// area.lua:406
Value Area_lowest_neighbor(const Value& A)
{
	Value best;
	for (const auto& [_, N_] : Pairs("scripts/area.lua:411", T(A["neighbors"])))
		if (N_["room"] == A["room"] && Is(N_["mode"], "floor") && N_["floor_h"])
			if (!best || N(N_["floor_h"]) < N(best["floor_h"]) ||
				(N(N_["floor_h"]) == N(best["floor_h"]) && N(Or(N_["ceil_h"], 9999)) > N(Or(best["ceil_h"], 9999))))
				best = N_;
	return best;
}

// area.lua:426
std::string Area_get_fseed_coord(const Value& A)
{
	if (A["seeds"])
		return "(" + ToString(A["seeds"][1]["mid_x"]) + ", " + ToString(A["seeds"][1]["mid_y"]) + ")";
	return "";
}

// area.lua:1833
void Area_inner_points_for_group(Context& c, Table* LEVEL, const Value& R, const Value& group, const std::string& where, const Value& SEEDS)
{
	const Value area_field(where + "_group");
	const Value corner_field(where + "_inner");
	Table* seeds = c.New();
	double num_inner = 0;

	auto same_group = [&](const Value& S) {
		if (!S) return false;
		if (!S["area"]) return false;
		return S["area"][area_field] == group;
	};

	for (const auto& [_, A] : Pairs("scripts/area.lua:1859", T(R["areas"])))
		if (A[area_field] == group) Append(seeds, T(A["seeds"]));

	for (const auto& [_, S] : Pairs("scripts/area.lua:1868", seeds))
	{
		const Value d = S["diagonal"];
		if (d == Value(9)) continue;
		if (d == Value(3) || d == Value(7)) continue;
		const Value NA = Seed_neighbor(c, T(S), 4, {}, SEEDS);
		const Value NB = Seed_neighbor(c, T(S), 2, {}, SEEDS);
		if (!same_group(NA)) continue;
		if (!same_group(NB)) continue;
		const Value NC = Seed_neighbor(c, T(NA), 2, {}, SEEDS);
		const Value ND = Seed_neighbor(c, T(NB), 4, {}, SEEDS);
		if (!same_group(NC)) continue;
		if (Ne(ND, NC)) continue;
		Table* corner = Corner_lookup(LEVEL, N(S["sx"]), N(S["sy"]));
		if (!corner) throw std::runtime_error("assertion failed: corner");
		corner->Set(corner_field, group);
		num_inner = num_inner + 1;
	}

	T(group)->Set("openness", num_inner / double(seeds->Length()));
}

// room.lua:981
void Room_detect_porches(Context& c, Table* LEVEL, const Value& R)
{
	Table* STYLE = T(c.Global("STYLE"));

	auto set_as_porch = [&](const Value& A) {
		T(A)->Set("is_porch", B(true));
		if (A["peer"]) T(A["peer"])->Set("is_porch", B(true));
		T(A)->Set("is_outdoor", B(false));
		if (!A["room"]["porch_fence_type"])
		{
			Table* probs = c.New();
			probs->Set("fence", 5);
			probs->Set("railing", 3);
			probs->Set("wall", 5);
			T(A["room"])->Set("porch_fence_type", KeyByProbs(c, probs));
		}
	};

	auto detect_hallway_porch = [&]() {
		if (T(R["areas"])->Length() > 1) return false;
		const Value HA = R["areas"][1];
		for (const auto& [_, edge] : Pairs("scripts/room.lua:1028", T(HA["edge_loops"][1])))
		{
			// v20: SEEDS here is the (nil) global
			const Value N_ = Seed_neighbor(c, T(edge["S"]), int(N(edge["dir"])), {}, c.Global("SEEDS"));
			if (!(N_ && N_["area"])) return false;
			const Value A2 = N_["area"];
			if (Is(A2["mode"], "scenic")) continue;
			const Value R2 = A2["room"];
			if (R2 == R) throw std::runtime_error("assertion failed: R2 ~= R");
			if (!R2) return false;
			if (Ne(R2["zone"], R["zone"])) continue;
			if (!R2["is_outdoor"]) return false;
			if (N(HA["floor_h"]) + 64 < N(Or(A2["floor_h"], 0))) return false;
		}
		set_as_porch(HA);
		return true;
	};

	auto eval_porch = [&](const Value& A) -> double {
		if (N(A["room"]["floor_areas"]) <= 1) return -1;
		if (!Is(A["mode"], "floor")) return -1;
		if (T(A["room"]["areas"])->Length() < 2) return -1;
		if (N(A["svolume"]) > N(R["svolume"]) / 2) return -1;
		if (N(A["openness"]) > 0.4) return -1;
		const double score = 100 + N(A["svolume"]) - N(A["openness"]) * 100;
		return score + c.Random();
	};

	auto detect_normal_porch = [&]() {
		Table* porchables = c.New();
		T(R)->Set("floor_areas", 0);
		for (const auto& [_, A] : Pairs("scripts/room.lua:1111", T(R["areas"])))
		{
			if (Is(A["mode"], "floor")) T(R)->Set("floor_areas", N(R["floor_areas"]) + 1);
			T(A)->Set("porch_score", eval_porch(A));
			if (N(A["porch_score"]) > 0) porchables->Insert(A);
		}
		LuaSort(porchables, [](const Value& A, const Value& Bv) { return N(A["porch_score"]) > N(Bv["porch_score"]); });

		T(R)->Set("porch_count", 0);
		for (const auto& [_, A] : Pairs("scripts/room.lua:1127", porchables))
		{
			if (N(R["porch_count"]) > std::floor(N(R["floor_areas"]) / 3)) return;
			double porch_prob = StyleSel(STYLE, "porches", 0, 25, 50, 75);
			porch_prob = porch_prob / (N(Get(LEVEL, "autodetail_group_walls_factor")) / 2);
			if (N(A["porch_score"]) > 0 && Odds(c, porch_prob))
			{
				set_as_porch(A);
				T(R)->Set("porch_count", N(R["porch_count"]) + 1);
			}
		}
	};

	if (R["is_hallway"]) detect_hallway_porch();
	else detect_normal_porch();
}

// room.lua:3895
void Room_cleanup_stairs_to_nowhere(Context& c, const Value& R)
{
	Table* STYLE = T(c.Global("STYLE"));

	auto area_leads_to_nowhere = [&](const Value& A) {
		if (Odds(c, StyleSel(STYLE, "dead_ends", 0, 33, 66, 100))) return false;
		if (!Is(A["mode"], "floor") || !A["room"] || !A["floor_h"]) return false;
		if (N(A["svolume"]) > 8) return false;

		double same_room_neighbors = 0, stair_neighbors = 0;
		const double num_neighbors = double(T(A["neighbors"])->Length());
		for (const auto& [_, N_] : Pairs("scripts/room.lua:3915", T(A["neighbors"])))
		{
			if (N_["room"] == A["room"])
			{
				if (Is(N_["mode"], "floor"))
				{
					same_room_neighbors = same_room_neighbors + 1;
					if (A["floor_h"] == N_["floor_h"]) return false;
				}
				if (Is(N_["mode"], "cage"))
					if (A == N_["cage_neighbor"]) return false;
				if (N_["chunk"])
				{
					if (Is(N_["chunk"]["kind"], "stair")) stair_neighbors = stair_neighbors + 1;
					if (Is(N_["chunk"]["kind"], "joiner"))
					{
						if (N_["chunk"]["from_area"] == A) return false;
						if (N_["chunk"]["dest_area"] == A) return false;
					}
				}
			}
			if (same_room_neighbors == num_neighbors) return false;
			if (stair_neighbors > 1) return false;
		}

		for (const auto& [_, C] : Pairs("scripts/room.lua:3965", T(R["conns"])))
			if (C["A1"] == A || C["A2"] == A) return false;
		return true;
	};

	auto get_area_entry_stair = [&](const Value& A) -> std::pair<Value, Value> {
		for (const auto& [_, N_] : Pairs("scripts/room.lua:3980", T(A["neighbors"])))
			if (N_["chunk"] && Is(N_["chunk"]["kind"], "stair"))
			{
				Value source_stair, stair_source;
				if (A == N_["chunk"]["dest_area"])
				{
					source_stair = N_;
					stair_source = N_["chunk"]["from_area"];
				}
				else if (A == N_["chunk"]["from_area"])
				{
					source_stair = N_;
					stair_source = N_["chunk"]["dest_area"];
				}
				return { source_stair, stair_source };
			}
		return {};
	};

	auto fixup_neighbors = [&](const Value& A) {
		for (const auto& [_, N_] : Pairs("scripts/room.lua:3999", T(A["neighbors"])))
		{
			if (N_["chunk"] && Is(N_["chunk"]["kind"], "closet"))
				if (A == N_["chunk"]["from_area"]) T(N_)->Set("floor_h", N_["chunk"]["from_area"]["floor_h"]);

			if (Is(N_["mode"], "liquid"))
			{
				double initial_height = N(c.Global("EXTREME_H"));
				Value best_LN;
				for (const auto& [_, LN] : Pairs("scripts/room.lua:4011", T(N_["neighbors"])))
					if (LN["room"] == N_["room"])
						if (Is(LN["mode"], "floor") && N(LN["floor_h"]) < initial_height)
						{
							initial_height = N(LN["floor_h"]);
							best_LN = LN;
						}
				Need(best_LN, "attempt to index local 'best_LN' (a nil value)");
				T(N_)->Set("floor_h", N(best_LN["floor_h"]) - 16);
				T(N_)->Set("ceil_h", best_LN["ceil_h"]);
			}
		}
	};

	auto select_porch_floor_mats = [&]() {
		auto same_level_to_outdoor_area = [&](const Value& A) {
			for (const auto& [_, N_] : Pairs("scripts/room.lua:4067", T(A["neighbors"])))
				if (N_["room"])
					if (A["room"] == N_["room"] && Is(N_["mode"], "floor") && A["floor_h"] == N_["floor_h"]) return true;
			return false;
		};

		if (!Is(Room_get_env(T(R)), "outdoor")) return;

		for (const auto& [_, A] : Pairs("scripts/room.lua:4082", T(R["areas"])))
			if (A["is_porch"])
				if (!same_level_to_outdoor_area(A))
				{
					T(A)->Set("uses_porch_floor", B(true));
					if (!A["dead_end"]) T(A)->Set("floor_mat", A["porch_floor_mat"]);
				}

		for (const auto& [_, A1] : Pairs("scripts/room.lua:4094", T(R["areas"])))
			if (A1["uses_porch_floor"] && !A1["porch_floor_infected"])
				for (const auto& [_2, A2] : Pairs("scripts/room.lua:4096", T(R["areas"])))
					if (A1["floor_h"] == A2["floor_h"] && A2["is_porch"])
					{
						T(A1)->Set("porch_floor_infected", B(true));
						T(A2)->Set("floor_mat", A1["floor_mat"]);
					}
	};

	Value SA, SAS;
	for (const auto& [_, A] : Pairs("scripts/room.lua:4112", T(R["areas"])))
	{
		if (!area_leads_to_nowhere(A)) continue;
		std::tie(SA, SAS) = get_area_entry_stair(A);

		c.Print("AREA_" + ToString(A["id"]) + " leads to nowhere. " + Area_get_fseed_coord(A) + "\n");

		if (!SAS) continue;
		Table* a = T(A);
		Table* sa = T(SA);
		a->Set("floor_h", SAS["floor_h"]);
		a->Set("ceil_h", SAS["ceil_h"]);
		a->Set("floor_mat", R["floor_mats"][SAS["floor_h"]]);
		if (Is(Room_get_env(T(A["room"])), "building")) a->Set("is_porch", {});

		sa->Set("mode", "floor");
		T(SA["chunk"])->Set("prefab_def", c.Global("PREFABS")["Completely_nothing"]);
		T(SA["chunk"])->Set("mode", "floor");
		T(SA["chunk"])->Set("occupy", {});
		T(SA["chunk"])->Set("ignore_stairs", B(true));

		const Value env = Room_get_env(T(SA["room"]));
		if (Is(env, "outdoor"))
		{
			if (SA["is_porch_neighbor"])
			{
				sa->Set("is_porch", B(true));
				sa->Set("is_porch_neighbor", {});
			}
		}
		else if (Is(env, "building"))
			sa->Set("is_porch_neighbor", {});

		sa->Set("floor_h", SAS["floor_h"]);
		sa->Set("ceil_h", SAS["ceil_h"]);
		sa->Set("floor_mat", SAS["floor_mat"]);
		sa->Set("floor_group", SAS["floor_group"]);
		sa->Set("ceil_group", SAS["ceil_group"]);

		a->Set("dead_end", B(true));
		sa->Set("dead_end", B(true));

		if (N(A["ceil_h"]) - N(A["floor_h"]) < 96 || N(SA["ceil_h"]) - N(SA["floor_h"]) < 96)
		{
			a->Set("ceil_h", N(A["floor_h"]) + 96);
			sa->Set("ceil_h", A["ceil_h"]);
		}

		if (Is(Room_get_env(T(A["room"])), "outdoor"))
		{
			a->Set("source_mat", R["floor_mats"][A["floor_h"]]);
			sa->Set("source_mat", R["floor_mats"][SA["floor_h"]]);
		}
		if (Is(Room_get_env(T(A["room"])), "building"))
		{
			a->Set("ceil_mat", R["ceil_mats"][A["floor_h"]]); // v20: keyed by floor_h
			sa->Set("ceil_mat", R["ceil_mats"][SA["ceil_h"]]);
		}

		fixup_neighbors(A);
	}

	select_porch_floor_mats();
	// v20: fixup_cages() is commented out
}

// room.lua:2479
void Room_floor_ceil_heights(Context& c, Table* LEVEL, const Value& SEEDS)
{
	const Value THEME = c.Global("THEME");
	const Value PARAM = c.Global("PARAM");
	const double EXTREME_H = N(c.Global("EXTREME_H"));
	const double TRAVERSE_H = 80;

	auto set_floor = [](const Value& A, const Value& h) { T(A)->Set("floor_h", h); };
	auto set_ceil = [](const Value& A, const Value& h) { T(A)->Set("ceil_h", h); };

	auto areaconn_other = [](const Value& IC, const Value& A) -> Value {
		if (IC["A1"] == A) return IC["A2"];
		if (IC["A2"] == A) return IC["A1"];
		return {};
	};

	std::function<void(const Value&, const Value&, Value)> visit_floor_area = [&](const Value& R, const Value& A, Value grp) {
		if (Is(grp, "new"))
		{
			Table* g = c.New();
			g->Set("id", AllocId(LEVEL, "floor_group"));
			grp = g;
		}
		T(A)->Set("floor_group", grp);

		for (const auto& [_, IC] : Pairs("scripts/room.lua:2527", T(R["internal_conns"])))
		{
			const Value A2 = areaconn_other(IC, A);
			if (!A2) continue;
			if (A2["floor_group"]) continue;
			if (R["is_street"])
				if (A["is_road"] && !A2["is_road"]) continue;
			// prob_for_new_floor_group() is always 0
			if (!Is(IC["kind"], "direct") || Odds(c, 0)) visit_floor_area(R, A2, "new");
			else visit_floor_area(R, A2, A["floor_group"]);
		}
	};

	auto group_floors = [&](const Value& R) {
		if (R["is_park"]) return;
		if (R["is_cave"]) return;
		if (R["is_hallway"]) return;
		Value start_area;
		do start_area = Pick(c, T(R["areas"]));
		while (!Is(start_area["mode"], "floor"));
		visit_floor_area(R, start_area, "new");
	};

	auto merge_floor_groups = [&](const Value& R, Value group1, Value group2) {
		if (N(group1["id"]) > N(group2["id"])) std::swap(group1, group2);
		for (const auto& [_, A] : Pairs("scripts/room.lua:2571", T(R["areas"])))
			if (A["floor_group"] == group2) T(A)->Set("floor_group", group1);
		T(group2)->Set("id", "DEAD");
	};

	auto do_floor_groups_touch = [&](const Value& R, const Value& group1, const Value& group2) {
		for (const auto& [_, A3] : Pairs("scripts/room.lua:2582", T(R["areas"])))
			for (const auto& [_2, A4] : Pairs("scripts/room.lua:2583", T(R["areas"])))
				if (A3["floor_group"] == group1 && A4["floor_group"] == group2 && Area_touches(A3, A4)) return true;
		return false;
	};

	auto try_regroup_floors = [&](const Value& R, const Value& A1, const Value& A2) {
		const Value group1 = A1["floor_group"];
		const Value group2 = A2["floor_group"];
		if (R["is_street"]) return;
		if (!(group1 && group2)) return;
		if (group1 == group2) return;
		if (Ne(group1["h"], group2["h"])) return;
		if (do_floor_groups_touch(R, group1, group2)) merge_floor_groups(R, group1, group2);
	};

	auto regroup_floors = [&](const Value& R) {
		for (int pass = 1; pass <= 3; ++pass)
			for (const auto& [_, A1] : Pairs("scripts/room.lua:2620", T(R["areas"])))
				for (const auto& [_2, A2] : Pairs("scripts/room.lua:2621", T(R["areas"])))
					try_regroup_floors(R, A1, A2);

		for (const auto& [_, A] : Pairs("scripts/room.lua:2627", T(R["areas"])))
			if (A["floor_group"])
			{
				if (A["is_road"]) T(A["floor_group"])->Set("is_road", B(true));
				AddUnique(T(R["floor_groups"]), A["floor_group"]);
			}

		for (const auto& [_, group] : Pairs("scripts/room.lua:2636", T(R["floor_groups"])))
			Area_inner_points_for_group(c, LEVEL, R, group, "floor", SEEDS);
	};

	auto ceilings_must_stay_separated = [&](const Value& R, const Value& A1, const Value& A2) {
		if (A1 == A2) throw std::runtime_error("assertion failed: A1 ~= A2");
		for (const auto& [_, IC] : Pairs("scripts/room.lua:2645", T(R["internal_conns"])))
			if ((IC["A1"] == A1 && IC["A2"] == A2) || (IC["A1"] == A2 && IC["A2"] == A1))
			{
				if (IC["foobie_bletch"]) return false;
				return Is(IC["kind"], "direct");
			}
		return false;
	};

	auto merge_ceil_groups = [&](const Value& R, Value group1, Value group2) {
		if (N(group1["id"]) > N(group2["id"])) std::swap(group1, group2);
		for (const auto& [_, A] : Pairs("scripts/room.lua:2671", T(R["areas"])))
			if (A["ceil_group"] == group2) T(A)->Set("ceil_group", group1);
		T(group2)->Set("id", "DEAD");
	};

	auto try_merge_ceil_groups = [&](const Value& R, const Value& group1, const Value& group2) {
		if (group1 == group2) throw std::runtime_error("assertion failed: group1 ~= group2");
		bool do_touch = false;
		for (const auto& [_, A1] : Pairs("scripts/room.lua:2686", T(R["areas"])))
			for (const auto& [_2, A2] : Pairs("scripts/room.lua:2687", T(R["areas"])))
			{
				if (Ne(A1["ceil_group"], group1)) continue;
				if (Ne(A2["ceil_group"], group2)) continue;
				if (ceilings_must_stay_separated(R, A1, A2)) return false;
				if (A1["is_porch"] || A2["is_porch"]) return false;
				if (Area_touches(A1, A2)) do_touch = true;
				for (const auto& [_3, IC] : Pairs("scripts/room.lua:2698", T(R["internal_conns"])))
					if ((IC["A1"] == A1 && IC["A2"] == A2) || (IC["A1"] == A2 && IC["A2"] == A1)) do_touch = true;
			}
		if (!do_touch) return false;
		merge_ceil_groups(R, group1, group2);
		return true;
	};

	auto group_ceiling_pass = [&](const Value& R) {
		Table* groups = c.New();
		for (const auto& [_, A] : Pairs("scripts/room.lua:2719", T(R["areas"])))
			if (A["ceil_group"]) AddUnique(groups, A["ceil_group"]);
		if (groups->Length() < 2) return false;
		Shuffle(c, groups);
		for (size_t i = 2; i <= groups->Length(); ++i)
			for (size_t k = 1; k <= i - 1; ++k)
				if (try_merge_ceil_groups(R, groups->Get(double(i)), groups->Get(double(k)))) return true;
		return false;
	};

	auto group_ceilings = [&](const Value& R) {
		if (R["is_outdoor"]) return;
		for (const auto& [_, A] : Pairs("scripts/room.lua:2744", T(R["areas"])))
			if (Is(A["mode"], "floor"))
			{
				Table* g = c.New();
				g->Set("id", AllocId(LEVEL, "ceil_group"));
				T(A)->Set("ceil_group", g);
			}

		group_ceiling_pass(R);

		for (const auto& [_, A] : Pairs("scripts/room.lua:2764", T(R["areas"])))
			if (A["chunk"] && Is(A["chunk"]["kind"], "stair") && !A["chunk"]["prefab_def"]["plain_ceiling"])
			{
				const Value N1 = A["chunk"]["from_area"];
				const Value N2 = A["chunk"]["dest_area"];
				if (N(N1["floor_h"]) < N(N2["floor_h"])) T(A)->Set("ceil_group", N1["ceil_group"]);
				else T(A)->Set("ceil_group", N2["ceil_group"]);
			}

		for (const auto& [_, A] : Pairs("scripts/room.lua:2779", T(R["areas"])))
			if (A["ceil_group"]) AddUnique(T(R["ceil_groups"]), A["ceil_group"]);

		for (const auto& [_, group] : Pairs("scripts/room.lua:2785", T(R["ceil_groups"])))
			Area_inner_points_for_group(c, LEVEL, R, group, "ceil", SEEDS);
	};

	auto process_room = [&](const Value& R, const Value& entry_area) {
		double base_h = 0;
		if (entry_area) base_h = N(R["entry_h"]) - N(Need(entry_area["prelim_h"]));
		for (const auto& [_, A] : Pairs("scripts/room.lua:2823", T(R["areas"])))
			if (A["prelim_h"]) set_floor(A, base_h + N(A["prelim_h"]));
	};

	auto process_cave = [&](const Value& R) { Cave_build_a_cave(c, R, R["entry_h"], SEEDS, LEVEL); };

	auto process_park = [&](const Value& R) {
		T(R)->Set("walkway_height", 256);
		T(R["areas"][1])->Set("base_light", 144);
		Cave_build_a_park(c, LEVEL, R, R["entry_h"], SEEDS);
	};

	auto maintain_material_across_conn = [&](const Value& C) {
		if (!Is(C["kind"], "edge")) return false;
		if (C["R1"]["is_cave"] || C["R2"]["is_cave"]) return false;
		if (C["R1"]["is_hallway"] || C["R2"]["is_hallway"]) return false;
		if (Ne(C["A1"]["floor_h"], C["A2"]["floor_h"])) return false;
		if (Ne(C["R1"]["is_outdoor"], C["R2"]["is_outdoor"])) return false;
		if (!(Is(C["E1"]["kind"], "nothing") || Is(C["E1"]["kind"], "doorway"))) return false;
		if (!(Is(C["E2"]["kind"], "nothing") || Is(C["E2"]["kind"], "doorway"))) return false;
		return true;
	};

	auto select_floor_mats = [&](const Value& R, const Value& entry_conn) {
		if (!R["theme"]["floors"]) return;

		if (entry_conn && maintain_material_across_conn(entry_conn))
		{
			Value A1 = entry_conn["A1"];
			Value A2 = entry_conn["A2"];
			if (!A1["floor_mat"]) std::swap(A1, A2);
			if (A1["floor_mat"])
			{
				Need(A1["floor_h"]);
				T(R["floor_mats"])->Set(A1["floor_h"], A1["floor_mat"]);
			}
		}

		for (const auto& [_, A] : Pairs("scripts/room.lua:2881", T(R["areas"])))
		{
			if (!Is(A["mode"], "floor")) continue;
			Need(A["floor_h"]);
			if (A["peer"] && A["peer"]["floor_mat"])
			{
				T(A)->Set("floor_mat", A["peer"]["floor_mat"]);
				continue;
			}
			Table* floor_mats = T(R["floor_mats"]);
			if (!floor_mats->Get(A["floor_h"]))
			{
				if (R["is_outdoor"])
				{
					if (Odds(c, 50))
					{
						Table* list = T(R["floor_mat_list"]);
						const Value tex = KeyByProbs(c, list);
						list->Set(tex, N(list->Get(tex)) / 4);
						floor_mats->Set(A["floor_h"], tex);
					}
					else
					{
						Table* list = T(R["floor_mat_list_natural"]);
						const Value tex = KeyByProbs(c, list);
						list->Set(tex, N(list->Get(tex)) / 4);
						floor_mats->Set(A["floor_h"], tex);
					}
				}
				else
					floor_mats->Set(A["floor_h"], KeyByProbs(c, T(R["theme"]["floors"])));
			}

			if (R["is_outdoor"])
			{
				if (R["theme"]["porch_floors"]) T(A)->Set("porch_floor_mat", KeyByProbs(c, T(R["theme"]["porch_floors"])));
				else c.Print(ToString(Get(LEVEL, "theme_name")) + " NEEDS A PORCH_FLOORS table BADLY!!!111\n");
			}

			T(A)->Set("floor_mat", Need(floor_mats->Get(A["floor_h"])));
		}
	};

	auto select_ceiling_mats = [&](const Value& R) {
		if (R["is_outdoor"]) return;
		const Value tab = Need(Or(R["theme"]["ceilings"], R["theme"]["floors"]));
		for (const auto& [_, A] : Pairs("scripts/room.lua:2929", T(R["areas"])))
		{
			if (A["is_outdoor"]) continue;
			if (!Is(A["mode"], "floor")) continue;
			Need(A["ceil_h"]);
			if (A["peer"] && A["peer"]["ceil_mat"])
			{
				T(A)->Set("ceil_mat", A["peer"]["ceil_mat"]);
				continue;
			}
			Table* ceil_mats = T(R["ceil_mats"]);
			if (!ceil_mats->Get(A["ceil_h"])) ceil_mats->Set(A["ceil_h"], KeyByProbs(c, T(tab)));
			T(A)->Set("ceil_mat", Need(ceil_mats->Get(A["ceil_h"])));
		}
	};

	auto visit_joiner = [&](double entry_h, const Value& prev_room, const Value& conn) {
		const Value chunk = Need(conn["joiner_chunk"]);
		Need(chunk["prefab_def"]);
		if (Is(chunk["occupy"], "whole")) T(chunk["area"])->Set("is_outdoor", {});
		double delta_h = N(Or(chunk["prefab_def"]["delta_h"], 0));
		if (Ne(chunk["from_area"]["room"], prev_room)) delta_h = 0 - delta_h;
		const double joiner_h = std::min(entry_h, entry_h + delta_h);
		set_floor(chunk["area"], joiner_h);
		return entry_h + delta_h;
	};

	std::function<void(const Value&, Value, const Value&, const Value&, const Value&)> visit_room =
		[&](const Value& R, Value entry_h, const Value& entry_area, const Value& prev_room, const Value& via_conn) {
			group_floors(R);

			if (entry_area)
			{
				if (Ne(entry_area["room"], R)) throw std::runtime_error("assertion failed: entry_area.room == R");
				if (Is(entry_area["mode"], "joiner")) throw std::runtime_error("assertion failed: entry_area.mode ~= joiner");
			}

			if (!entry_h) entry_h = Irange(c, 0, 4) * 64;
			T(R)->Set("entry_h", entry_h);
			if (via_conn) T(via_conn)->Set("door_h", entry_h);

			if (R["is_hallway"]) process_room(R, entry_area);
			else if (R["is_cave"]) process_cave(R);
			else if (R["is_park"]) process_park(R);
			else
			{
				process_room(R, entry_area);
				select_floor_mats(R, via_conn);
				Room_detect_porches(c, LEVEL, R);
			}

			for (const auto& [_, C] : Pairs("scripts/room.lua:3016", T(R["conns"])))
			{
				if (C["is_cycle"]) continue;
				const Value R2 = Conn_other_room(C, R);
				const Value A1 = C["R1"] == R ? C["A1"] : C["A2"];
				const Value A2 = C["R1"] == R ? C["A2"] : C["A1"];
				if (R2["entry_h"]) continue;

				if (Is(C["kind"], "teleporter"))
				{
					visit_room(R2, {}, {}, R, C);
					continue;
				}

				if (Is(A1["mode"], "joiner") || Is(A2["mode"], "joiner")) throw std::runtime_error("assertion failed: mode ~= joiner");
				Need(A1["floor_h"]);

				double next_h = N(Or(C["conn_h"], A1["floor_h"]));
				if (Is(C["kind"], "joiner")) next_h = visit_joiner(next_h, R, C);
				visit_room(R2, next_h, A2, R, C);
			}
		};

	auto do_liquid_areas = [&](const Value& R) {
		for (const auto& [_, A] : Pairs("scripts/room.lua:3056", T(R["areas"])))
			if (Is(A["mode"], "liquid"))
			{
				const Value N1 = Area_lowest_neighbor(A);
				const Value N2 = Area_highest_neighbor(A);
				if (!N1)
				{
					T(A)->Set("floor_h", 977);
					T(A)->Set("ceil_h", 999);
					continue;
				}
				T(A)->Set("floor_h", N(N1["floor_h"]) - N(Or(THEME["pool_depth"], 16)));
				T(A)->Set("ceil_h", N2["ceil_h"]);
				T(A)->Set("ceil_mat", N2["ceil_mat"]);
			}
	};

	auto get_cage_neighbor = [&](const Value& A) -> Value {
		const Value N1 = Area_highest_neighbor(A);
		if (N1) return N1;
		for (const auto& [_, N2] : Pairs("scripts/room.lua:3083", T(A["neighbors"])))
			if (N2["room"] == A["room"] && Is(N2["mode"], "liquid")) return N2;
		for (const auto& [_, N3] : Pairs("scripts/room.lua:3087", T(A["neighbors"])))
			if (N3["room"] == A["room"] && Is(N3["mode"], "nature")) return N3;
		return {};
	};

	auto kill_cages = [&](const Value& R, bool want_void) {
		for (const auto& [_, A] : Pairs("scripts/room.lua:3099", T(R["areas"])))
		{
			if (!Is(A["mode"], "cage")) continue;
			if (R["is_park"] || R["is_cave"] || want_void)
			{
				T(A)->Set("mode", "void");
				continue;
			}
			Value N1;
			if (A["peer"] && A["peer"]["floor_h"]) N1 = A["peer"];
			else N1 = get_cage_neighbor(A);
			Need(N1, "attempt to index local 'N' (a nil value)");
			Table* a = T(A);
			a->Set("mode", N1["mode"]);
			a->Set("floor_h", N1["floor_h"]);
			a->Set("floor_mat", N1["floor_mat"]);
			a->Set("ceil_h", N1["ceil_h"]);
			a->Set("ceil_mat", N1["ceil_mat"]);
		}
	};

	auto add_cage_lighting = [&](const Value& R, const Value& A) {
		if (!R["cage_light_fx"]) T(R)->Set("cage_light_fx", Pick(c, c.List({ 0, 8, 12, 13, 17 })));
		if (N(R["cage_light_fx"]) == 0)
		{
			T(A)->Set("bump_light", 32);
			return;
		}
		T(A)->Set("bump_light", 48);
		T(A)->Set("sector_fx", R["cage_light_fx"]);
	};

	auto do_a_cage = [&](const Value& R, const Value& A) {
		Table* a = T(A);
		if (A["peer"] && A["peer"]["floor_h"])
		{
			const Value P = A["peer"];
			a->Set("floor_h", P["floor_h"]);
			a->Set("floor_mat", P["floor_mat"]);
			a->Set("ceil_h", P["ceil_h"]);
			a->Set("ceil_mat", P["ceil_mat"]);
			a->Set("bump_light", P["bump_light"]);
			a->Set("sector_fx", P["sector_fx"]);
			if (HasElem(T(R["cage_rail_areas"]), P)) T(R["cage_rail_areas"])->Insert(A);
			return;
		}

		const Value N1 = get_cage_neighbor(A);
		if (!N1)
		{
			a->Set("mode", "void");
			return;
		}

		if (!N1["cage_floor_h"])
		{
			const double offset = N(Pick(c, c.List({ 32, 48 })));
			T(N1)->Set("cage_floor_h", N(Or(N1["floor_h"], N1["max_floor_h"])) + offset);
			if (Is(N1["mode"], "nature")) T(N1)->Set("cage_floor_h", N(N1["max_floor_h"]) + offset);
		}
		a->Set("floor_h", N1["cage_floor_h"]);
		a->Set("cage_neighbor", N1);

		const double rail_h = N(A["room"]["scenic_fences"]["rail_h"]);
		if (N1["ceil_h"])
			a->Set("ceil_h", std::max({ N(A["floor_h"]) + rail_h, N(A["floor_h"]) + 96, N(N1["ceil_h"]) }));

		a->Set("floor_mat", Need(Or(R["cage_mat"], A["zone"]["cage_mat"])));
		a->Set("ceil_mat", Need(Or(R["cage_mat"], A["zone"]["cage_mat"])));

		if (A["cage_mode"] || (T(A["seeds"])->Length() >= 4 && Odds(c, 50)))
		{
			T(R["cage_rail_areas"])->Insert(A);
			if (!R["is_outdoor"])
			{
				if (N1["ceil_h"] && N(N1["ceil_h"]) > N(A["ceil_h"]) + 96) a->Set("ceil_h", N1["ceil_h"]);
				else a->Set("ceil_mat", A["floor_mat"]);
				add_cage_lighting(R, A);
			}
			if (R["cage_floor_level"] && Is(N1["mode"], "floor"))
			{
				a->Set("floor_h", N1["floor_h"]);
				if (!R["is_outdoor"])
					a->Set("ceil_h", std::max(N(A["floor_h"]) + N(A["room"]["scenic_fences"]["rail_h"]), N(A["floor_h"]) + 96));
			}
		}

		if (A["ceil_h"] == N1["ceil_h"]) a->Set("ceil_mat", N1["ceil_mat"]);
		if (A["floor_h"] == N1["floor_h"]) a->Set("floor_mat", N1["floor_mat"]);
	};

	auto do_sink_mats = [&](const Value& R) {
		Value picked_floor_mat, picked_ceil_mat;
		while (!picked_floor_mat)
		{
			for (const auto& [_, A] : Pairs("scripts/room.lua:3240", T(R["areas"])))
				if (A["floor_mat"]) picked_floor_mat = A["floor_mat"];
			if (!picked_floor_mat) picked_floor_mat = R["main_tex"];
			if (!picked_floor_mat) throw std::runtime_error("v20 would loop forever in do_sink_mats");
		}
		T(R)->Set("floor_sink_mat", picked_floor_mat);
		if (R["is_outdoor"]) return;
		while (!picked_ceil_mat)
		{
			for (const auto& [_, A] : Pairs("scripts/room.lua:3253", T(R["areas"])))
				if (A["ceil_mat"]) picked_ceil_mat = A["ceil_mat"];
			if (!picked_ceil_mat) picked_ceil_mat = R["main_tex"];
			if (!picked_ceil_mat) throw std::runtime_error("v20 would loop forever in do_sink_mats");
		}
		T(R)->Set("ceil_sink_mat", picked_ceil_mat);
	};

	auto do_cage_areas = [&](const Value& R) {
		if (R["is_start"])
		{
			kill_cages(R, false);
			return;
		}
		if (R["is_secret"] && Odds(c, 90))
		{
			kill_cages(R, true);
			return;
		}
		T(R)->Set("cage_rail_areas", c.New());
		if (Odds(c, 50) && !R["is_park"]) T(R)->Set("cage_floor_level", B(true));
		for (const auto& [_, A] : Pairs("scripts/room.lua:3283", T(R["areas"])))
			if (Is(A["mode"], "cage")) do_a_cage(R, A);
	};

	auto do_stairs = [&](const Value& R) {
		for (const auto& [_, chunk] : Pairs("scripts/room.lua:3292", T(R["stairs"])))
		{
			const Value A = chunk["area"];
			if (A["is_outdoor"])
			{
				T(A)->Set("ceil_h", N(A["floor_h"]) + N(R["zone"]["sky_add_h"]) - 8);
				continue;
			}
			Value N1 = chunk["from_area"];
			const Value N2 = chunk["dest_area"];
			Need(N1["ceil_h"]);
			Need(N2["ceil_h"]);
			if (N(N1["ceil_h"]) < N(N2["floor_h"]) + 96)
			{
				T(N1)->Set("ceil_h", N2["ceil_h"]);
				N1 = N2;
			}
			T(A)->Set("ceil_h", N1["ceil_h"]);
			T(A)->Set("ceil_mat", N1["ceil_mat"]);
		}
		for (const auto& [_, chunk] : Pairs("scripts/room.lua:3317", T(R["stairs"])))
			T(chunk["area"])->Set("ceil_h", chunk["from_area"]["ceil_h"]);
	};

	auto do_closets = [&](const Value& R) {
		for (const auto& [_, chunk] : Pairs("scripts/room.lua:3327", T(R["closets"])))
		{
			const Value A = chunk["area"];
			Need(chunk["from_area"]);
			T(A)->Set("floor_h", Need(chunk["from_area"]["floor_h"]));
			if (Is(chunk["occupy"], "whole")) T(A)->Set("is_outdoor", {});
		}
	};

	auto calc_min_max_h = [&](const Value& R, bool with_ceil) {
		Table* r = T(R);
		r->Set("max_floor_h", -EXTREME_H);
		r->Set("min_floor_h", EXTREME_H);
		r->Set("max_ceil_h", -EXTREME_H);
		r->Set("min_ceil_h", EXTREME_H);
		for (const auto& [_, A] : Pairs("scripts/room.lua:3347", T(R["areas"])))
		{
			if (A["floor_h"])
			{
				r->Set("max_floor_h", std::max(N(R["max_floor_h"]), N(Or(A["max_floor_h"], A["floor_h"]))));
				r->Set("min_floor_h", std::min(N(R["min_floor_h"]), N(Or(A["min_floor_h"], A["floor_h"]))));
				if (A["floor_group"]) T(A["floor_group"])->Set("h", A["floor_h"]);
			}
			if (with_ceil && A["ceil_h"] && !R["is_hallway"])
			{
				r->Set("max_ceil_h", std::max(N(R["max_ceil_h"]), N(Or(A["max_ceil_h"], A["ceil_h"]))));
				r->Set("min_ceil_h", std::min(N(R["min_ceil_h"]), N(Or(A["min_ceil_h"], A["ceil_h"]))));
			}
		}
		if (!(N(R["max_floor_h"]) >= N(R["min_floor_h"]))) throw std::runtime_error("assertion failed: max_floor_h >= min_floor_h");
		if (with_ceil && !R["is_hallway"])
			if (!(N(R["max_ceil_h"]) >= N(R["min_ceil_h"]))) throw std::runtime_error("assertion failed: max_ceil_h >= min_ceil_h");
		if (R["is_park"] && Is(R["park_type"], "plains")) r->Set("max_floor_h", R["entry_h"]);
	};

	auto check_joiner_nearby_h = [&](const Value& A) -> Value {
		for (const auto& [_, C] : Pairs("scripts/room.lua:3376", T(Get(LEVEL, "conns"))))
			if ((Is(C["kind"], "joiner") || Is(C["kind"], "XXX_terminator")) && (C["A1"] == A || C["A2"] == A))
				return C["joiner_chunk"]["prefab_def"]["nearby_h"];
		return {};
	};

	auto calc_ceil_stuff = [&](const Value& R, const Value& group) {
		Table* g = T(group);
		g->Set("vol", 0);
		for (const auto& [_, A] : Pairs("scripts/room.lua:3391", T(R["areas"])))
			if (A["ceil_group"] == group)
			{
				g->Set("vol", N(group["vol"]) + N(A["svolume"]));
				g->Set("min_floor_h", NMin(A["floor_h"], group["min_floor_h"]));
				g->Set("max_floor_h", NMax(A["floor_h"], group["max_floor_h"]));
			}
		if (R["symmetry"]) g->Set("vol", N(group["vol"]) / 2);
		Need(group["max_floor_h"]);
		g->Set("min_h", 96);
		for (const auto& [_, A] : Pairs("scripts/room.lua:3406", T(R["areas"])))
			if (A["ceil_group"] == group && Area_has_conn(A, LEVEL))
			{
				double min_h = N(A["floor_h"]) + 128 - N(group["max_floor_h"]);
				g->Set("min_h", std::max(N(group["min_h"]), min_h));
				const Value nearby = check_joiner_nearby_h(A);
				if (nearby)
				{
					min_h = N(A["floor_h"]) + N(nearby) - N(group["max_floor_h"]);
					g->Set("min_h", std::max(N(group["min_h"]), min_h));
				}
			}
	};

	auto calc_a_ceiling_height = [&](const Value& R, const Value& group) {
		double add_h;
		if (!R["height_profile"]) T(R)->Set("height_profile", Pick(c, c.List({ "normal", "inverse", "random" })));
		const double vol = N(group["vol"]);
		if (Is(R["height_profile"], "normal"))
		{
			if (vol < 8) add_h = 96;
			else if (vol < 16) add_h = 128;
			else if (vol < 32) add_h = 160;
			else if (vol < 48) add_h = 192;
			else add_h = 256;
		}
		else if (Is(R["height_profile"], "inverse"))
		{
			if (vol < 16) add_h = 256;
			else if (vol < 32) add_h = 192;
			else if (vol < 48) add_h = 160;
			else add_h = 128;
		}
		else
			add_h = N(Pick(c, c.List({ 128, 160, 192, 224, 256 })));

		if (!R["height_style"]) T(R)->Set("height_style", KeyByProbs(c, T(Get(LEVEL, "room_height_style_tab"))));

		if (Is(R["height_style"], "short"))
		{
			if (add_h > 144) add_h = 144;
		}
		else if (Is(R["height_style"], "tall"))
		{
			Table* tall_offsets = c.New();
			tall_offsets->Set(1.5, 3);
			tall_offsets->Set(2, 9);
			tall_offsets->Set(3, 1);
			if (vol > 96) tall_offsets->Set(3, 3);
			else if (vol > 64) tall_offsets->Set(3, 2);
			add_h = add_h * N(KeyByProbs(c, tall_offsets));
		}

		if (add_h > 128 && N(group["max_floor_h"]) >= N(group["min_floor_h"]) + 64) add_h = add_h - 32;
		add_h = std::max(N(group["min_h"]), add_h);
		T(group)->Set("h", N(group["max_floor_h"]) + add_h);
	};

	auto ceil_ensure_traversibility = [&](const Value& R) {
		for (const auto& [_, IC] : Pairs("scripts/room.lua:3493", T(R["internal_conns"])))
		{
			const Value A1 = IC["A1"];
			const Value A2 = IC["A2"];
			double top_z = std::max(N(A1["floor_h"]), N(A2["floor_h"]));
			if (A1["stair_top_h"]) top_z = std::max(top_z, N(A1["stair_top_h"]));
			if (A2["stair_top_h"]) top_z = std::max(top_z, N(A2["stair_top_h"]));
			top_z = top_z + TRAVERSE_H;
			for (const Value& Ax : { A1, A2 })
			{
				if (Ax["ceil_group"])
				{
					Table* g = T(Ax["ceil_group"]);
					while (N(g->Get("h")) < top_z) g->Set("h", N(g->Get("h")) + 32);
				}
				else
					T(Ax)->Set("traverse_ceil_h", top_z);
			}
		}
	};

	auto ceiling_group_heights = [&](const Value& R) {
		Table* groups = c.New();
		for (const auto& [_, A] : Pairs("scripts/room.lua:3531", T(R["areas"])))
			if (A["ceil_group"]) AddUnique(groups, A["ceil_group"]);
		for (const auto& [_, group] : Pairs("scripts/room.lua:3537", groups)) calc_ceil_stuff(R, group);
		Shuffle(c, groups);
		for (const auto& [_, group] : Pairs("scripts/room.lua:3543", groups)) calc_a_ceiling_height(R, group);
		ceil_ensure_traversibility(R);
	};

	auto porch_fixup_neighbors = [&](const Value& R) {
		auto infect_area = [&](const Value& A, const Value& N1) {
			if (!N1["floor_h"] || !N1["ceil_h"]) return;
			Table* a = T(A);
			a->Set("is_outdoor", B(false));
			a->Set("ceil_mat", N1["ceil_mat"]);
			a->Set("is_porch_neighbor", B(true));
			if (Is(A["mode"], "cage"))
			{
				a->Set("ceil_h", N1["ceil_h"]);
				a->Set("floor_h", N(Or(N1["floor_h"], N1["chunk"]["floor_h"])) + 24);
				const double h_diff = N(A["ceil_h"]) - N(A["floor_h"]);
				if (h_diff < 96) a->Set("floor_h", N(A["ceil_h"]) - 96);
				a->Set("cage_mode", "fancy");
			}
			if (A["peer"])
			{
				Table* p = T(A["peer"]);
				p->Set("is_outdoor", B(false));
				p->Set("is_porch_neighbor", B(true));
				p->Set("ceil_mat", A["ceil_mat"]);
				p->Set("ceil_h", A["ceil_h"]);
			}
		};

		auto check_neighboring_porches = [&](const Value& A) -> std::pair<Value, Value> {
			double porch_count = 0;
			const double num = double(T(A["neighbors"])->Length());
			for (const auto& [_, N1] : Pairs("scripts/room.lua:3585", T(A["neighbors"])))
			{
				if (N1["is_porch"]) porch_count = porch_count + 1;
				if (A["chunk"] && Is(A["chunk"]["kind"], "stair"))
					if (A["chunk"]["from_area"]["is_porch"] && A["chunk"]["dest_area"]["is_porch"]) return { A, N1 };
				if (A["room"] == N1["room"])
				{
					if (porch_count == num) return { A, N1 };
					else if (porch_count > 0 && porch_count < num && Odds(c, 50)) return { A, N1 };
				}
			}
			return {};
		};

		if (!R["is_outdoor"]) return;
		for (const auto& [_, A] : Pairs("scripts/room.lua:3614", T(R["areas"])))
		{
			Value A1, A2;
			if (A["chunk"] && Is(A["chunk"]["kind"], "stair"))
				if (A["chunk"]["from_area"]["is_porch"] || A["chunk"]["dest_area"]["is_porch"])
					std::tie(A1, A2) = check_neighboring_porches(A);
			if (Is(A["mode"], "liquid") || Is(A["mode"], "cage")) std::tie(A1, A2) = check_neighboring_porches(A);
			if (A1 && A2) infect_area(A1, A2);
		}
	};

	auto do_ceilings = [&](const Value& R) {
		group_ceilings(R);
		if (!R["is_outdoor"]) ceiling_group_heights(R);

		for (const auto& [_, A] : Pairs("scripts/room.lua:3649", T(R["areas"])))
		{
			if (!Is(A["mode"], "floor")) continue;
			if (A["is_outdoor"])
			{
				T(A)->Set("ceil_h", N(A["floor_h"]) + N(R["zone"]["sky_add_h"]) - 8);
				continue;
			}
			if (A["peer"] && A["peer"]["ceil_h"])
			{
				T(A)->Set("ceil_h", A["peer"]["ceil_h"]);
				continue;
			}
			if (A["ceil_group"])
			{
				set_ceil(A, Need(A["ceil_group"]["h"]));
				continue;
			}
			// v20: the picked height is never used, but the pick consumes RNG
			Pick(c, c.List({ 128, 192, 192, 192, 256, 320 }));
			Need(A["floor_h"]);
			double new_h = N(R["max_floor_h"]) + 128;
			if (A["traverse_ceil_h"]) new_h = std::max(new_h, N(A["traverse_ceil_h"]));
			set_ceil(A, new_h);
		}

		porch_fixup_neighbors(R);
		select_ceiling_mats(R);
	};

	auto sanity_check = [&]() {
		for (const auto& [_, R] : Pairs("scripts/room.lua:3697", T(Get(LEVEL, "rooms"))))
			if (!R["entry_h"]) throw std::runtime_error("Room did not get an entry_h");
	};

	// ---| Room_floor_ceil_heights |---
	const Value first = Or(Or(Get(LEVEL, "start_room"), Get(LEVEL, "blue_base")), Get(LEVEL, "rooms")[1]);
	visit_room(first, {}, {}, {}, {});
	sanity_check();

	Table* STYLE = T(c.Global("STYLE"));
	(void)STYLE;
	for (const auto& [_, R] : Pairs("scripts/room.lua:3720", T(Get(LEVEL, "rooms"))))
	{
		calc_min_max_h(R, false);

		if (!R["is_outdoor"])
		{
			if (Is(PARAM["corner_style"], "random")) T(R)->Set("corner_style", Pick(c, c.List({ "sharp", "curved" })));
			else if (Is(PARAM["corner_style"], "themed")) T(R)->Set("corner_style", KeyByProbs(c, T(THEME["sink_style"])));
			else T(R)->Set("corner_style", PARAM["corner_style"]);
		}
		else if (R["is_outdoor"])
			T(R)->Set("corner_style", "sharp");

		if (!(R["is_cave"] || R["is_park"]))
		{
			regroup_floors(R);
			do_ceilings(R);
			do_liquid_areas(R);
			do_sink_mats(R);
		}

		do_cage_areas(R);
		do_stairs(R);
		do_closets(R);

		Room_cleanup_stairs_to_nowhere(c, R);
		calc_min_max_h(R, true);
	}
}
}
