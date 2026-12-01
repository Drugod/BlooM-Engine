// SPDX-License-Identifier: GPL-3.0-or-later
// Port of Obsidian v20 (cdb1b64d) scripts/grower.lua:1200-1362 and
// 4339-4660, 4927-4957 (coverage, liquid splitting, growth of all rooms,
// decoration and parks). Copyright (C) 2015-2017 Andrew Apted, 2018-2022
// MsrSgtShooterPerson and the Obsidian team. GPL-2.0-or-later, used under the
// GPLv3 option.
#include "v20_grower.h"

#include "v20_geom.h"
#include "v20_seed.h"

#include <algorithm>
#include <functional>
#include <tuple>

namespace BloomProc::Obsidian::V20
{
using namespace Lua;

// grower.lua:1200
std::pair<double, double> Grower_determine_coverage(Context& c, const Value& SEEDS, Table* LEVEL)
{
	double seed_count = 0, room_count = 0;
	const double SEED_W = N(c.Global("SEED_W")), SEED_H = N(c.Global("SEED_H"));
	for (double sx = 1; sx <= SEED_W; ++sx)
		for (double sy = 1; sy <= SEED_H; ++sy)
		{
			const Value S = SeedAt(SEEDS, sx, sy);
			if (S["area"] || (S["top"] && S["top"]["area"])) seed_count = seed_count + 1;
		}

	// ignore hallways when counting rooms
	for (const auto& [_, R] : Pairs("scripts/grower.lua:1215", T(Get(LEVEL, "rooms"))))
		if (R["is_grown"] && !R["is_hallway"]) room_count = room_count + 1;

	return { seed_count, room_count };
}

// grower.lua:1226
void Grower_split_liquids(Context& c, const Value& SEEDS, Table* LEVEL)
{
	Table* good_areas = c.New();

	std::function<void(const Value&, Table*)> grow_contiguous_area = [&](const Value& S, Table* list) {
		T(S)->Set("mark_contiguous", B(true));
		list->Insert(S);
		for (const int dir : Geom::ALL_DIRS) // pairs(geom.ALL_DIRS) at grower.lua:1242, a plain sequence
		{
			const Value N_ = Seed_neighbor(c, T(S), dir, {}, SEEDS);
			if (N_ && N_["area"] == S["area"] && !N_["mark_contiguous"]) grow_contiguous_area(N_, list);
		}
	};

	auto split_area = [&](const Value& A, const Value& mode, Table* seed_list) {
		Table* A2 = Area_new(c, LEVEL, mode);
		A2->Set("room", A["room"]);
		Room_add_area(T(A2->Get("room")), A2);
		A2->Set("cage_mode", A["cage_mode"]);
		A2->Set("seeds", seed_list);
		for (const auto& [_, S] : Pairs("scripts/grower.lua:1262", seed_list))
		{
			T(S)->Set("area", A2);
			KillElem(T(A["seeds"]), S);
		}
		return A2;
	};

	auto check_at_seed = [&](const Value& S, const Value& mode) {
		const Value A = S["area"];
		if (!A) return;
		if (!A["room"]) return;
		if (A["mode"] != mode) return;

		// already known to be contiguous?
		if (good_areas->Get(A)) return;

		Table* list = c.New();
		grow_contiguous_area(S, list);

		// clear the marking flag
		for (const auto& [_, S2] : Pairs("scripts/grower.lua:1288", list)) T(S2)->Set("mark_contiguous", B(false));

		// all seeds in the area are contiguous?
		if (list->Length() >= T(A["seeds"])->Length())
		{
			good_areas->Set(A, B(true));
			return;
		}

		Table* A2 = split_area(A, mode, list);
		good_areas->Set(A2, B(true));
	};

	auto check_all_seeds = [&](const Value& mode) {
		const double SEED_W = N(c.Global("SEED_W")), SEED_H = N(c.Global("SEED_H"));
		for (double sx = 1; sx <= SEED_W; ++sx)
			for (double sy = 1; sy <= SEED_H; ++sy)
			{
				const Value S = SeedAt(SEEDS, sx, sy);
				check_at_seed(S, mode);
				if (S["top"]) check_at_seed(S["top"], mode);
			}
	};

	auto handle_symmetry = [&](Table* R) {
		for (const auto& [_, A] : Pairs("scripts/grower.lua:1322", T(Get(R, "areas"))))
		{
			if (A["peer"]) continue;
			if (Is(A["mode"], "liquid") || Is(A["mode"], "cage"))
			{
				const Value S = At(A["seeds"], 1);
				if (!S)
				{
					T(A)->Set("mode", "void");
					return;
				}
				if (S["area"] != A) throw std::runtime_error("assertion failed: S.area == A");

				const Value T_ = Symmetry_transform(c, T(Get(R, "symmetry")), T(S), SEEDS);
				if (T_ && T_["area"] && T_["area"]["room"] == Value(R) && T_["area"]["mode"] == A["mode"])
				{
					T(A)->Set("peer", T_["area"]);
					T(T_["area"])->Set("peer", A);
				}
			}
		}
	};

	check_all_seeds("liquid");
	check_all_seeds("cage");

	// in symmetrical rooms, peer up the mirrored parts
	for (const auto& [_, R] : Pairs("scripts/grower.lua:1354", T(Get(LEVEL, "rooms"))))
		if (R["symmetry"]) handle_symmetry(T(R));
}

// grower.lua:4339
void Grower_grow_all_rooms(Context& c, const Value& SEEDS, Table* LEVEL)
{
	double coverage = 0, cov_rooms = 0;

	auto reached_coverage = [&]() {
		return coverage >= N(Get(LEVEL, "min_coverage")) && cov_rooms >= N(Get(LEVEL, "min_rooms"));
	};

	auto grow_teleport_trunk = [&]() {
		for (const auto& [_, R] : Pairs("scripts/grower.lua:4356", T(Get(LEVEL, "rooms"))))
			if (N(R["need_teleports"]) > 0)
			{
				T(R)->Set("need_teleports", N(R["need_teleports"]) - 1);
				Grower_add_teleporter_trunk(c, SEEDS, LEVEL, T(R), false);
				return true;
			}
		return false;
	};

	auto emergency_sprouts = [&]() {
		Table* room_list = T(Copy(c, Get(LEVEL, "rooms")));
		Shuffle(c, room_list);
		for (const auto& [_, R] : Pairs("scripts/grower.lua:4373", room_list))
		{
			// hallways cannot be regrown or resprouted
			if (R["is_hallway"]) continue;
			Grower_grammatical_room(c, SEEDS, LEVEL, T(R), "sprout", true);
		}
	};

	auto check_initial_room = [&]() {
		const Value R = Or(Get(LEVEL, "start_room"), Get(LEVEL, "exit_room"));
		if (!R) return true;

		if (Room_prelim_conn_num(T(R), LEVEL) == 0)
		{
			Grower_sprout_room(c, SEEDS, LEVEL, T(R));
			for (const auto& [_, PC] : Pairs("scripts/grower.lua:4393", T(Get(LEVEL, "prelim_conns"))))
			{
				if (PC["R1"] == R || PC["R2"] == R)
				{
					const Value other = PC["R1"] == R ? PC["R2"] : PC["R1"];
					if (other["is_street"]) Grower_make_street(c, T(R), SEEDS, LEVEL);
					Grower_grow_room(c, SEEDS, LEVEL, T(other));
					Grower_sprout_room(c, SEEDS, LEVEL, T(other));
					break;
				}
			}
			return false;
		}
		return true;
	};

	auto handle_next_room = [&]() -> std::string {
		std::tie(coverage, cov_rooms) = Grower_determine_coverage(c, SEEDS, LEVEL);
		LEVEL->Set("cur_coverage", coverage);

		if (reached_coverage()) return "reached";
		if (grow_teleport_trunk()) return "ok";

		for (const auto& [_, R] : Pairs("scripts/grower.lua:4424", T(Get(LEVEL, "rooms"))))
		{
			if (R["is_street"]) Grower_make_street(c, T(R), SEEDS, LEVEL);
			if (!R["is_grown"])
			{
				Grower_grow_room(c, SEEDS, LEVEL, T(R));
				Grower_sprout_room(c, SEEDS, LEVEL, T(R));
				return "ok";
			}
		}
		return "none";
	};

	auto kill_surplus_rooms = [&]() {
		Table* list = T(Copy(c, Get(LEVEL, "rooms")));
		for (const auto& [_, R] : Pairs("scripts/grower.lua:4447", list))
		{
			if (!R["is_grown"])
			{
				if (R["is_hallway"]) Grower_kill_room(c, SEEDS, LEVEL, T(R));
				// v20: "R.prelim_conn_num == 1" compares the method with 1, so the
				// sub_rooms odds roll is never evaluated.
				else
				{
					T(R)->Set("is_sub_room", B(true));
					if (c.traceGrower) c.trace.push_back("BLOOM_GROWER subroom " + R["name"].AsString());
				}
			}
			if (Room_prelim_conn_num(T(R), LEVEL) == 1 && N(At(R["areas"], 1)["svolume"]) <= 8 &&
				T(R["closets"])->Length() == 0 && T(R["areas"])->Length() == 1 && !R["is_start"])
			{
				// v20 prints the conn count and table.tostr(R, 2); both traverse tables.
				c.Print("Prelim conn num: " + NumberText(Room_prelim_conn_num(T(R), LEVEL)) + "\n");
				c.Print(Tostr(c, R, 2));
				Grower_kill_room(c, SEEDS, LEVEL, T(R));
			}
		}
	};

	auto expand_limits = [&]() {
		LEVEL->Set("sprout_x1", std::max(N(Get(LEVEL, "sprout_x1")) - 2, N(Get(LEVEL, "walkable_x1"))));
		LEVEL->Set("sprout_y1", std::max(N(Get(LEVEL, "sprout_y1")) - 2, N(Get(LEVEL, "walkable_y1"))));
		LEVEL->Set("sprout_x2", std::min(N(Get(LEVEL, "sprout_x2")) + 2, N(Get(LEVEL, "walkable_x2"))));
		LEVEL->Set("sprout_y2", std::min(N(Get(LEVEL, "sprout_y2")) + 2, N(Get(LEVEL, "walkable_y2"))));
		if (cov_rooms >= N(Get(LEVEL, "max_rooms")) && !Get(LEVEL, "is_procedural_gotcha"))
			LEVEL->Set("max_rooms", cov_rooms + 1);
	};

	auto emergency_teleport_break = [&]() {
		Table* rooms = T(Get(LEVEL, "rooms"));
		const Value final_R = rooms->Get(double(rooms->Length()));
		// v20: the search loop reads LEVEL.rooms[id] with an undefined 'id'
		// and assigns the misspelt final_r, so it never changes final_R.
		if (final_R["is_hallway"] || final_R["is_grown"]) return;

		if (c.Global("PARAM")["bool_allow_teleporter_emergency_breaks"] == Value(1))
		{
			T(final_R)->Set("has_teleporter_break", B(true));
			Grower_add_teleporter_trunk(c, SEEDS, LEVEL, T(final_R), true);
		}
	};

	auto emergency_linear_sprouts = [&]() -> std::string {
		Table* rooms = T(Get(LEVEL, "rooms"));
		const Value R = rooms->Get(double(rooms->Length()));
		if (!reached_coverage())
		{
			if (R["is_hallway"]) return "";
			c.Print("Oh noes! Attempting emergency sprout in ROOM_" + NumberText(N(R["id"])) + "!!!\n");
			Grower_grammatical_room(c, SEEDS, LEVEL, T(R), "sprout", true);
		}
		if (!R["emergency_sprout_attempts"]) return "oof";
		if (N(R["emergency_sprout_attempts"]) > 1) return "oof";
		return "yas queen";
	};

	const double MAX_LOOP = 10;
	double MAX_RETRIES = 5;

	check_initial_room();

	for (double loop_counter = 1; loop_counter <= MAX_LOOP; ++loop_counter)
	{
		// v20: assigning the numeric for variable only changes this iteration's copy
		double loop = loop_counter;
		std::string kw;

		if (loop == 9)
		{
			loop = 1;
			MAX_RETRIES = MAX_RETRIES - 1;
			Shuffle(c, T(Get(LEVEL, "shape_transform_possiblities")));
			if (MAX_RETRIES == 0) throw std::runtime_error("Unable to sprout more rooms.");
		}

		// v20: gui.debugf discards the text, but its table.tostr argument
		// (grower.lua:4564) is evaluated and traverses the tables.
		Tostr(c, Get(LEVEL, "shape_transform_possiblities"), 2);

		do kw = handle_next_room();
		while (kw == "ok");

		if (kw == "reached")
		{
			kill_surplus_rooms();
			// v20: check_initial_room never returns "resprout"
			check_initial_room();
			break;
		}

		if (loop == MAX_LOOP) break;

		expand_limits();
		emergency_sprouts();

		const double rooms = double(T(Get(LEVEL, "rooms"))->Length());
		if (Get(LEVEL, "is_linear") && !Get(LEVEL, "is_procedural_gotcha") &&
			rooms < (N(Get(LEVEL, "min_rooms")) + N(Get(LEVEL, "max_rooms"))) / 2)
		{
			if (emergency_linear_sprouts() == "oof") emergency_teleport_break();
		}
		else if (rooms <= 3 && !Get(LEVEL, "is_procedural_gotcha") &&
			N(Get(LEVEL, "cur_coverage")) <= N(Get(LEVEL, "min_coverage")))
		{
			if (emergency_linear_sprouts() == "oof") emergency_teleport_break();
		}
	}
}

// grower.lua:4927
void Grower_cave_stats(Table* LEVEL)
{
	for (const auto& [_, R] : Pairs("scripts/grower.lua:4934", T(Get(LEVEL, "rooms"))))
		Room_rough_size(T(R)); // statistics only; the traversal is kept
}

// grower.lua:4602
void Grower_decorate_rooms(Context& c, const Value& SEEDS, Table* LEVEL)
{
	Table* room_list = T(Copy(c, Get(LEVEL, "rooms")));
	Shuffle(c, room_list);
	for (const auto& [_, R] : Pairs("scripts/grower.lua:4611", room_list))
		if (!R["is_hallway"] && !R["is_street"]) Grower_grammatical_room(c, SEEDS, LEVEL, T(R), "decorate");
}

// grower.lua:4623
void Grower_expand_parks(Context& c, const Value& SEEDS, Table* LEVEL)
{
	Table* room_list = T(Copy(c, Get(LEVEL, "rooms")));
	Shuffle(c, room_list);

	for (const auto& [_, R] : Pairs("scripts/grower.lua:4628", room_list))
	{
		if (R["is_outdoor"] && !R["is_street"])
		{
			// disable the seed limit
			for (const auto& [_2, A] : Pairs("scripts/grower.lua:4631", T(R["areas"])))
				if (A["max_size"]) T(A)->Set("max_size", 999);
			Grower_grammatical_room(c, SEEDS, LEVEL, T(R), "filler");
		}
	}

	for (const auto& [_, R] : Pairs("scripts/grower.lua:4639", room_list))
		if (R["is_outdoor"] && !R["is_street"]) Grower_grammatical_room(c, SEEDS, LEVEL, T(R), "smoother");

	// fix area modes
	for (const auto& [_, R] : Pairs("scripts/grower.lua:4649", room_list))
		if (R["is_park"] || R["is_cave"])
			for (const auto& [_2, A] : Pairs("scripts/grower.lua:4651", T(R["areas"])))
				if (Is(A["mode"], "floor")) T(A)->Set("mode", "nature");
}
}
