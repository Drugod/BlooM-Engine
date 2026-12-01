// SPDX-License-Identifier: GPL-3.0-or-later
// Port of Obsidian v20 (cdb1b64d) scripts/grower.lua:1363-1623 and
// 3758-4338 (rooms, prelim conns, growth, sprouts, streets, trunks).
// Copyright (C) 2015-2017 Andrew Apted, 2018-2022 MsrSgtShooterPerson and the
// Obsidian team. GPL-2.0-or-later, used under the GPLv3 option.
#include "v20_grower.h"

#include "v20_seed.h"

#include <cmath>
#include <functional>

namespace BloomProc::Obsidian::V20
{
using namespace Lua;

// grower.lua:1363
Table* Grower_new_prelim_conn(Context& c, Table* LEVEL, Table* R1, Table* R2, const Value& kind)
{
	Table* PC = c.New();
	PC->Set("R1", R1);
	PC->Set("R2", R2);
	PC->Set("kind", kind);
	T(Get(LEVEL, "prelim_conns"))->Insert(PC);
	if (c.traceGrower)
		c.trace.push_back("BLOOM_GROWER conn " + Get(R1, "name").AsString() + " " + Get(R2, "name").AsString() + " " + kind.AsString() + " " + NumberText(double(T(Get(LEVEL, "prelim_conns"))->Length())));
	return PC;
}

// grower.lua:1377
void Grower_kill_prelim_conn(Context& c, Table* LEVEL, Table* PC)
{
	PC->Set("kind", "DEAD");
	PC->Set("is_dead", B(true));
	PC->Set("R1", Value{});
	PC->Set("R2", Value{});
	PC->Set("chunk", Value{});
	KillElem(T(Get(LEVEL, "prelim_conns")), PC);
	if (c.traceGrower) c.trace.push_back("BLOOM_GROWER killconn " + NumberText(double(T(Get(LEVEL, "prelim_conns"))->Length())));
}

// grower.lua:1390
Table* Grower_add_room(Context& c, Table* LEVEL, const Value& parent_R, Table* info, Table* trunk, const Value& rule)
{
	Table* R = Room_new(c, LEVEL);

	if (rule) R->Set("sprout_rule", rule["name"]);

	if (info->Get("force_start"))
	{
		R->Set("is_start", B(true));
		LEVEL->Set("start_room", R);
	}

	if (info->Get("force_exit"))
	{
		R->Set("is_exit", B(true));
		LEVEL->Set("exit_room", R);
	}

	const Value env = info->Get("env");

	// streets you gotta have
	if (Get(LEVEL, "has_streets"))
		if (!Is(env, "hallway") && !Is(env, "cave") && !Get(R, "is_park"))
			if (LuaMod(N(Get(R, "id")), 2) == 0 && Odds(c, 66))
			{
				R->Set("is_street", B(true));
				R->Set("is_outdoor", B(true));
			}

	if (info->Get("force_no_street")) R->Set("is_street", B(false));

	if (!trunk)
	{
		if (!parent_R) throw std::runtime_error("assertion failed: parent_R");
		if (!parent_R["trunk"]) throw std::runtime_error("assertion failed: parent_R.trunk");
		trunk = T(parent_R["trunk"]);
	}

	R->Set("trunk", trunk);
	T(trunk->Get("rooms"))->Insert(R);

	R->Set("grow_parent", parent_R);

	// pick room environment (outdoor / cave)
	bool is_hallway = false, is_outdoor = false, is_cave = false;

	if (Is(env, "hallway")) is_hallway = true;
	else if (Is(env, "outdoor")) is_outdoor = true;
	else if (Is(env, "building")) is_outdoor = false;
	else if (Is(env, "cave")) is_cave = true;
	else is_outdoor = Room_choose_kind(c, R, parent_R, LEVEL);

	Room_set_kind(c, R, is_hallway, is_outdoor, is_cave, LEVEL);

	if (info->Get("force_no_hallway")) R->Set("is_hallway", B(false));

	if (Get(R, "is_street"))
	{
		is_outdoor = true;
		is_hallway = false;
		is_cave = false;
	}

	Room_choose_size(c, LEVEL, R);

	if (is_hallway)
	{
		R->Set("all_links", c.New());

		const Value THEME = c.Global("THEME");
		Value kind_tab;
		if (Is(info->Get("hall_type"), "narrow")) kind_tab = THEME["narrow_halls"];
		if (Is(info->Get("hall_type"), "wide")) kind_tab = THEME["wide_halls"];

		// unusable hallway types are inhibited in prob_for_rule()
		if (!kind_tab || Empty(T(kind_tab))) throw std::runtime_error("assertion failed: kind_tab");

		R->Set("hall_type", info->Get("hall_type"));
		R->Set("hall_group", KeyByProbs(c, T(kind_tab)));
	}
	else
	{
		Table* A = Area_new(c, LEVEL, "floor");
		Room_add_area(R, A);
		A->Set("prelim_h", 0);

		// max size of new area  [ for caves it is whole room ]
		if (Get(R, "is_cave") || Get(R, "is_park")) A->Set("max_size", Get(R, "size_limit"));
		else if (Get(R, "is_big")) A->Set("max_size", Get(R, "size_limit"));
		else A->Set("max_size", Pick(c, c.List({ 16, 24, 32 })));
	}

	R->Set("delta_limit_mode", Sel(c, 50, "positive", "negative"));
	R->Set("delta_up_chance", 50);

	if (Odds(c, 70))
		R->Set("delta_up_chance", Is(Get(R, "delta_limit_mode"), "positive") ? 90 : 10);

	return R;
}

// grower.lua:1521
void Grower_kill_room(Context& c, const Value& SEEDS, Table* LEVEL, Table* R)
{
	Value hallway_neighbor;

	auto kill_joiner = [&](const Value& chunk) {
		const Value A2 = chunk["area"];
		const Value R2 = A2["room"];
		if (!R2) throw std::runtime_error("assertion failed: R2");

		KillElem(T(R2["joiners"]), chunk);

		if (chunk["peer"])
		{
			T(chunk["peer"])->Set("peer", Value{});
			T(chunk)->Set("peer", Value{});
		}

		Area_kill_it(c, T(A2), LEVEL, true, SEEDS);
	};

	auto handle_conn = [&]() {
		// there should be a single prelim-conn : find and kill it
		for (const auto& [_, PC] : Pairs("scripts/grower.lua:1567", T(Get(LEVEL, "prelim_conns"))))
		{
			if (PC["R1"] == Value(R) || PC["R2"] == Value(R))
			{
				const Value other = PC["R1"] == Value(R) ? PC["R2"] : PC["R1"];

				if (other["is_hallway"])
				{
					hallway_neighbor = other;
					if (!PC["chunk"]) throw std::runtime_error("assertion failed: PC.chunk");
					if (!PC["chunk"]["is_terminator"]) throw std::runtime_error("assertion failed: PC.chunk.is_terminator");
					T(PC["chunk"])->Set("cut_off", B(true));
				}

				if (Is(PC["kind"], "joiner") && PC["chunk"]["area"]["room"] != Value(R)) kill_joiner(PC["chunk"]);

				Grower_kill_prelim_conn(c, LEVEL, T(PC));
				break;
			}
		}

		// sanity check
		for (const auto& [_, PC] : Pairs("scripts/grower.lua:1592", T(Get(LEVEL, "prelim_conns"))))
			if (PC["R1"] == Value(R) || PC["R2"] == Value(R)) throw std::runtime_error("assertion failed: prelim conn of killed room");
	};

	if (Value(R) == Get(LEVEL, "start_room")) throw std::runtime_error("assertion failed: R ~= LEVEL.start_room");
	if (Value(R) == Get(LEVEL, "exit_room")) throw std::runtime_error("assertion failed: R ~= LEVEL.exit_room");

	handle_conn();

	Room_kill_it(c, R, LEVEL, SEEDS);

	// if this room was connected to a hallway, we should prune it too
	if (hallway_neighbor) Grower_prune_hallway(c, SEEDS, LEVEL, T(hallway_neighbor));

	if (Empty(T(Get(LEVEL, "rooms")))) throw std::runtime_error("All rooms were pruned!");

	// make any split diagonals seeds whole again
	Seed_squarify(c, LEVEL, SEEDS);
}

// grower.lua:3758
void Grower_grammatical_room(Context& c, const Value& SEEDS, Table* LEVEL, Table* R, std::string pass, bool is_emergency)
{
	double apply_num = 0;

	if (pass == "grow")
	{
		apply_num = N(Pick(c, c.List({ 10, 20, 30 })));
		if (Get(R, "is_hallway"))
		{
			if (!Get(R, "grow_pass")) throw std::runtime_error("assertion failed: R.grow_pass");
			pass = Get(R, "grow_pass").AsString();
			apply_num = Is(Get(R, "hall_type"), "narrow") ? Irange(c, 5, 15) : Irange(c, 3, 8);
		}
	}
	else if (pass == "sprout")
	{
		apply_num = Get(R, "is_exit") ? 1 : N(Pick(c, c.List({ 1, 2, 2, 3 })));
		if (Get(R, "is_hallway")) pass = Get(R, "grow_pass").AsString() + "_sprout";
		if (Get(R, "is_street")) apply_num = Irange(c, 6, 20);
		if (Get(LEVEL, "is_linear")) apply_num = 1;
	}
	else if (pass == "decorate")
	{
		// v20: the outdoor/cave and natural park values are overwritten
		const double tmp_num = Get(R, "is_big") ? 10 : 6;
		apply_num = tmp_num;
	}
	else if (pass == "filler") apply_num = 30;
	else if (pass == "smoother") apply_num = 15;
	else if (pass == "streets") apply_num = Irange(c, 5, 10);
	else if (pass == "streets_entry_4" || pass == "streets_entry_6" || pass == "streets_entry_8") apply_num = 1;
	else if (pass == "sidewalk")
	{
		Table* A1 = T(At(Get(R, "areas"), 1));
		Area_calc_volume(A1);
		apply_num = std::ceil(N(A1->Get("svolume")) / 4.5);
		c.Print("Road volume: " + NumberText(N(A1->Get("svolume"))) + "\n");
	}
	else if (pass == "street_fixer") apply_num = 15;
	else if (pass == "building_entrance") apply_num = Irange(c, 5, 10);
	else if (pass == "square_out")
	{
		for (const auto& [_, A] : Pairs("scripts/grower.lua:3828", T(Get(R, "areas"))))
		{
			Area_calc_volume(T(A));
			R->Set("svolume", N(Get(R, "svolume")) + N(A["svolume"]));
		}
		apply_num = std::floor(N(Get(R, "svolume")) / Irange(c, 4, 8));
		if (Get(LEVEL, "is_procedural_gotcha")) apply_num = std::ceil(apply_num * 0.25);
	}
	else throw std::runtime_error("unknown grammar pass: " + pass);

	double stop_prob = 0;
	if (pass == "grow") stop_prob = 5;
	if (pass == "decorate") stop_prob = 10;

	if (Get(LEVEL, "is_procedural_gotcha"))
	{
		if (pass == "grow" || pass == "sprout") apply_num = 50;
		else if (pass == "decorate") apply_num = 15;
	}

	Grower_grammatical_pass(c, SEEDS, LEVEL, R, pass, apply_num, stop_prob, {}, false, is_emergency);
}

// grower.lua:3864
void Grower_clean_up_links(Context& c, const Value& SEEDS, Table* LEVEL, Table* R, bool do_all)
{
	Table* links = T(Get(R, "all_links"));
	if (!do_all) Shuffle(c, links);

	const double step = do_all ? -1 : -2;
	for (double i = double(links->Length()); i >= 1; i += step)
	{
		const Value chunk = links->Remove(size_t(i));
		if (!chunk["is_dead"]) Area_kill_it(c, T(chunk["area"]), LEVEL, true, SEEDS);
	}
}

// grower.lua:3893
void Grower_prune_hallway(Context& c, const Value& SEEDS, Table* LEVEL, Table* R)
{
	auto kill_a_piece = [&](const Value& piece) {
		if (piece["is_dead"]) throw std::runtime_error("assertion failed: not piece.is_dead");
		for (const auto& [dir, P2] : Pairs("scripts/grower.lua:3902", T(piece["h_join"])))
		{
			if (!P2["is_dead"])
			{
				if (P2["h_join"][Value(10 - N(dir))] != piece) throw std::runtime_error("assertion failed: h_join peer");
				T(P2["h_join"])->Set(10 - N(dir), Value{});
			}
		}
		Area_kill_it(c, T(piece["area"]), LEVEL, true, SEEDS);
	};

	std::function<void(const Value&, Table*, const Value&)> dead_end_flow = [&](const Value& piece, Table* seen, const Value& last_piece) {
		seen->Set(piece["id"], 1);

		// recurse to neighbors FIRST
		Table* neighbors = T(Copy(c, piece["h_join"]));
		for (const auto& [dir, P] : Pairs("scripts/grower.lua:3921", neighbors))
			if (!seen->Get(P["id"])) dead_end_flow(P, seen, piece);

		// terminating pieces are OK, unless attached room was killed
		if (piece["is_terminator"] && !piece["cut_off"]) return;

		// count number of REAL destinations
		double count = 0;
		for (const auto& [dir, P2] : Pairs("scripts/grower.lua:3935", T(piece["h_join"])))
			if (!P2["delay_pruned"]) count = count + 1;

		if (count >= 2) return;

		// kill any neighbors that delayed being pruned
		neighbors = T(Copy(c, piece["h_join"]));
		for (const auto& [dir, P2] : Pairs("scripts/grower.lua:3949", neighbors))
			if (P2["delay_pruned"]) kill_a_piece(P2);

		// does last piece wants to keep its original shape?
		if (last_piece && last_piece["keep_shape"] && !piece["is_terminator"])
		{
			T(piece)->Set("delay_pruned", B(true));
			return;
		}

		kill_a_piece(piece);
	};

	Grower_clean_up_links(c, SEEDS, LEVEL, R, true);

	if (Room_prelim_conn_num(R, LEVEL) < 2)
	{
		Grower_kill_room(c, SEEDS, LEVEL, R);
		return;
	}

	dead_end_flow(Get(R, "first_piece"), c.New(), {});
}

// grower.lua:3980
void Grower_grow_room(Context& c, const Value& SEEDS, Table* LEVEL, Table* R)
{
	if (Get(R, "is_street"))
	{
		R->Set("is_grown", B(true));
		return;
	}

	auto is_too_small = [&](Table* room) {
		if (Get(room, "is_root")) return false;
		if (Get(LEVEL, "is_procedural_gotcha")) return Room_calc_walk_vol(room) < 128;
		if (Get(LEVEL, "is_linear")) return false;
		return Room_calc_walk_vol(room) < 8;
	};

	Grower_grammatical_room(c, SEEDS, LEVEL, R, "grow");

	// if room too small, try another grow pass, then kill it
	if (!Get(R, "is_hallway") && is_too_small(R))
	{
		Grower_grammatical_room(c, SEEDS, LEVEL, R, "grow");

		if (is_too_small(R) && !Get(LEVEL, "is_linear"))
		{
			if (Get(R, "grow_parent") && Get(R, "grow_parent")["is_start"] && Get(R, "small_room")) return;
			// v20: R.prelim_conn_num is the method itself, never equal to 1
		}
	}

	// Linear Mode, kill mirrored sprouts of symmetric rooms
	if (Get(LEVEL, "is_linear") && Get(R, "grow_parent"))
		Room_prelim_conn_num(T(Get(R, "grow_parent")), LEVEL); // v20: comparison with the method never holds

	if (Get(LEVEL, "is_linear") || Get(LEVEL, "is_procedural_gotcha"))
		if (Get(R, "grow_parent") && Get(R, "grow_parent")["is_start"])
			Room_prelim_conn_num(T(Get(R, "grow_parent")), LEVEL);

	if (Get(LEVEL, "has_linear_start") && T(Get(LEVEL, "rooms"))->Length() == 4)
		for (const auto& [_, R2] : Pairs("scripts/grower.lua:4054", T(Get(LEVEL, "rooms"))))
		{
			// v20: R.prelim_conn_num == 1 never holds; R2.grow_parent may be nil
			if (T(R2["conns"])->Length() == 1 && R2["grow_parent"].AsTable() && R2["grow_parent"]["is_start"]) {}
		}

	R->Set("is_grown", B(true));
}

// grower.lua:4072
void Grower_sprout_room(Context& c, const Value& SEEDS, Table* LEVEL, Table* R)
{
	if (Get(R, "is_dead")) return;

	if (Odds(c, N(Get(LEVEL, "squareishness"))) && !Get(R, "is_cave") && !Get(R, "is_park") &&
		!Get(R, "is_hallway") && !Get(R, "is_street"))
	{
		// square_out pass - makes rooms a bit more buff and square
		Grower_grammatical_room(c, SEEDS, LEVEL, R, "square_out");
		R->Set("is_squarified", B(true));
	}

	Grower_grammatical_room(c, SEEDS, LEVEL, R, "sprout");

	// if hallway did not sprout, try again
	if (Get(R, "is_hallway") && Room_prelim_conn_num(R, LEVEL) < 2)
	{
		Grower_clean_up_links(c, SEEDS, LEVEL, R, false);
		Grower_grammatical_room(c, SEEDS, LEVEL, R, "sprout");
	}

	if (Get(R, "is_street") && Room_prelim_conn_num(R, LEVEL) < Clamp(1, Int(N(Get(R, "svolume")) / 64), 10))
		Grower_grammatical_room(c, SEEDS, LEVEL, R, "sprout");

	R->Set("is_sprouted", B(true));

	if (Get(R, "is_hallway")) Grower_prune_hallway(c, SEEDS, LEVEL, R);
}

// grower.lua:4105
void Grower_make_street(Context& c, Table* R, const Value& SEEDS, Table* LEVEL)
{
	if (Get(R, "is_streeted")) return;

	Table* A1 = T(At(Get(R, "areas"), 1));
	Area_calc_volume(A1);
	R->Set("svolume", A1->Get("svolume"));
	const double svolume = N(Get(R, "svolume"));
	if (svolume == 4) Grower_grammatical_room(c, SEEDS, LEVEL, R, "streets_entry_4");
	else if (svolume == 6) Grower_grammatical_room(c, SEEDS, LEVEL, R, "streets_entry_6");
	else if (svolume == 8) Grower_grammatical_room(c, SEEDS, LEVEL, R, "streets_entry_8");

	Grower_grammatical_room(c, SEEDS, LEVEL, R, "streets");

	// sanity check: failed street rooms shall now become just regular rooms
	A1 = T(At(Get(R, "areas"), 1));
	Area_calc_volume(A1);
	if (N(A1->Get("svolume")) < 96)
	{
		R->Set("is_street", B(false));
		return;
	}

	Grower_grammatical_room(c, SEEDS, LEVEL, R, "street_fixer");

	for (const auto& [_, A] : Pairs("scripts/grower.lua:4130", T(Get(R, "areas"))))
		if (!A["is_sidewalk"]) T(A)->Set("is_road", B(true));

	R->Set("floor_limit", Clamp(5, N(T(At(Get(R, "areas"), 1))->Get("svolume")) / 16, 100));

	Grower_grammatical_room(c, SEEDS, LEVEL, R, "sidewalk");

	for (const auto& [_, A] : Pairs("scripts/grower.lua:4144", T(Get(R, "areas"))))
		if (!A["is_road"]) T(A)->Set("is_sidewalk", B(true));

	R->Set("is_streeted", B(true));
}

// grower.lua:4155
Table* Grower_create_and_grow_room(Context& c, const Value& SEEDS, Table* LEVEL, Table* trunk, const Value& mode, Table* info)
{
	Table* R = Grower_add_room(c, LEVEL, {}, info, trunk, {});
	R->Set("is_root", B(true));

	// apply a root rule for it
	const std::string pass = Is(mode, "exit") ? "exit" : "root";
	Grower_grammatical_pass(c, SEEDS, LEVEL, R, pass, 1, 0, {}, true, false);

	// if a root failed to establish itself, kill the room
	if (Get(R, "gx1").IsNil())
	{
		if (Is(mode, "exit")) throw std::runtime_error("Exit room could not be placed!");
		Room_kill_it(c, R, LEVEL, {}); // v20: called without SEEDS
		Grower_kill_a_trunk(LEVEL, trunk);
		return R;
	}

	if (Get(R, "is_street")) Grower_make_street(c, R, SEEDS, LEVEL);

	Grower_grow_room(c, SEEDS, LEVEL, R);
	Grower_sprout_room(c, SEEDS, LEVEL, R);
	return R;
}

// grower.lua:4201
Table* Grower_add_a_trunk(Context& c, Table* LEVEL)
{
	Table* trunk = c.New();
	trunk->Set("id", AllocId(LEVEL, "trunk"));
	trunk->Set("rooms", c.New());
	trunk->Set("name", "TRUNK_" + NumberText(N(trunk->Get("id"))));

	trunk->Set("stair_z_dir", Sel(c, 50, 1, -1));
	trunk->Set("stair_z_dir_fudge_prob", Pick(c, c.List({ 0, 13, 25, 33, 50 })));
	trunk->Set("consistent_stairs", 100 - N(trunk->Get("stair_z_dir_fudge_prob")));

	T(Get(LEVEL, "trunks"))->Insert(trunk);
	return trunk;
}

// grower.lua:4222
void Grower_kill_a_trunk(Table* LEVEL, Table* TR)
{
	TR->Set("name", "DEAD_" + TR->Get("name").AsString());
	TR->Set("is_dead", B(true));
	KillElem(T(Get(LEVEL, "trunks")), TR);

	for (const auto& [_, R] : Pairs("scripts/grower.lua:4229", T(Get(LEVEL, "rooms"))))
		if (R["trunk"] == Value(TR)) throw std::runtime_error("assertion failed: R.trunk ~= TR");
}

// grower.lua:4236
void Grower_begin_trunks(Context& c, Table* LEVEL, const Value& SEEDS)
{
	Table* STYLE = T(c.Global("STYLE"));
	double max_trunks = 1;

	const double some_prob = StyleSel(STYLE, "teleporters", 0, 20, 50, 100);
	const double extra_prob = StyleSel(STYLE, "teleporters", 0, 10, 35, 70);
	const double many_prob = StyleSel(STYLE, "teleporters", 0, 0, 5, 50);

	if (c.Global("PARAM")["teleporters"] && Odds(c, some_prob))
	{
		max_trunks = 2;
		if (Odds(c, extra_prob)) max_trunks = max_trunks + 1;
		if (Odds(c, extra_prob)) max_trunks = max_trunks + 1;
		if (Odds(c, many_prob)) max_trunks = 9;
	}

	if (Get(LEVEL, "is_linear")) max_trunks = 1;

	LEVEL->Set("trunks", c.New());
	LEVEL->Set("max_trunks", max_trunks);

	// create first trunk and the exit room
	Table* trunk = Grower_add_a_trunk(c, LEVEL);
	Table* info = c.New();
	info->Set("force_start", B(true));
	info->Set("force_exit", B(false));

	Table* R = Grower_create_and_grow_room(c, SEEDS, LEVEL, trunk, {}, info);

	// Last ditch to save the level
	if (Get(R, "is_dead"))
	{
		LEVEL->Set("max_trunks", 9);
		Grower_kill_a_trunk(LEVEL, trunk);
		Table* new_trunk = Grower_add_a_trunk(c, LEVEL);
		R = Grower_create_and_grow_room(c, SEEDS, LEVEL, new_trunk, {}, info);
	}

	if (Get(R, "is_dead")) throw std::runtime_error("assertion failed: not R.is_dead");

	// ensure the first floor of an exit room is kept usable for bosses
	if (Get(R, "is_exit"))
		for (const auto& [_, A] : Pairs("scripts/grower.lua:4302", T(Get(R, "areas"))))
			if (Is(A["mode"], "floor"))
			{
				T(A)->Set("is_bossy", B(true));
				break;
			}
}

// grower.lua:4313
void Grower_add_teleporter_trunk(Context& c, const Value& SEEDS, Table* LEVEL, Table* parent_R, bool is_emergency)
{
	Table* trunk = Grower_add_a_trunk(c, LEVEL);
	Table* info = c.New();
	if (is_emergency) info->Set("force_no_street", B(true));

	Table* R = Grower_create_and_grow_room(c, SEEDS, LEVEL, trunk, "normal", info);
	if (Get(R, "is_dead")) return;

	Grower_new_prelim_conn(c, LEVEL, parent_R, R, "teleporter");
}
}
