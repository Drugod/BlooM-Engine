// SPDX-License-Identifier: GPL-3.0-or-later
// Port of Obsidian v20 (cdb1b64d) scripts/monster.lua:68-400
// (Monster_pacing, Monster_assign_bosses). Copyright (C) 2006-2017 Andrew
// Apted, 2018-2022 MsrSgtShooterPerson and the Obsidian team.
// GPL-2.0-or-later, used under the GPLv3 option.
#include "v20_quest.h"

namespace BloomProc::Obsidian::V20
{
using namespace Lua;

// monster.lua:68
void Monster_pacing(Context& c, Table* LEVEL)
{
	const Value PARAM = c.Global("PARAM"), OB_CONFIG = c.Global("OB_CONFIG");
	Table* room_list = nullptr;
	double low_quota = 0, high_quota = 0;

	Table* amounts = c.New();
	amounts->Set("low", 0);
	amounts->Set("medium", 0);
	amounts->Set("high", 0);

	auto collect_rooms = [&]() {
		room_list = c.New();
		for (const auto& [_, R] : Pairs("scripts/monster.lua:97", T(Get(LEVEL, "rooms"))))
		{
			if (R["is_hallway"] || R["is_secret"])
			{
				T(R)->Set("pressure", "low");
				if (R["is_secret"] && Is(OB_CONFIG["secret_monsters"], "yesyes"))
					T(R)->Set("pressure", Sel(c, 75, "medium", "high"));
				continue;
			}
			room_list->Insert(R);
		}
	};

	auto mark_connections = [&]() {
		for (const auto& [_, C] : Pairs("scripts/monster.lua:113", T(Get(LEVEL, "conns"))))
		{
			Value R1 = C["R1"], R2 = C["R2"];
			if (N(R1["lev_along"]) > N(R2["lev_along"])) std::swap(R1, R2);
			if (Is(C["kind"], "teleporter")) T(R2)->Set("is_teleport_dest", B(true));
			if (R1["zone"] != R2["zone"]) T(R2)->Set("is_zone_entry", B(true));
			if (R1["is_start"]) T(R2)->Set("is_after_start", B(true));
		}
	};

	auto set_room = [&](const Value& R, const Value& what) {
		if (R["pressure"]) amounts->Set(R["pressure"], N(amounts->Get(R["pressure"])) - 1);
		T(R)->Set("pressure", what);
		amounts->Set(what, N(Or(amounts->Get(what), 0)) + 1);
	};

	auto handle_known_room = [&](const Value& R) {
		if (R == Get(LEVEL, "exit_room") || (Get(LEVEL, "is_procedural_gotcha") && PARAM["bool_boss_gen"] == Value(1)))
		{
			set_room(R, "high");
			return;
		}
		if (R["is_start"])
		{
			set_room(R, "low");
			return;
		}
		if (At(R["goals"], 1))
		{
			double high_prob = 90;
			if (R["is_teleport_dest"]) high_prob = 40;
			else if (R["zone"] == Get(LEVEL, "exit_room")["zone"]) high_prob = 60;
			set_room(R, Sel(c, high_prob, "high", "medium"));
		}
	};

	auto is_isolated = [&](const Value& R) {
		if (R["is_teleport_dest"]) return false;
		if (R["is_zone_entry"]) return false;
		if (R["is_after_start"]) return false;
		double count = 0;
		for (const auto& [_, C] : Pairs("scripts/monster.lua:183", T(R["conns"])))
		{
			if (C["lock"]) continue;
			if (C["is_secret"]) continue;
			if (Is(C["kind"], "teleporter")) continue;
			if (Conn_other_room(C, R)["pressure"]) return false;
			count = count + 1;
		}
		return count >= 2;
	};

	auto handle_isolated_room = [&](const Value& R) {
		Table* tab = c.New();
		tab->Set("low", 60);
		tab->Set("high", 40);
		tab->Set("medium", 2);
		if (N(amounts->Get("low")) >= low_quota) tab->Set("low", Value{});
		if (N(amounts->Get("high")) >= high_quota) tab->Set("high", Value{});
		KeyByProbs(c, tab); // v20: the pick is discarded
		set_room(R, "medium");
	};

	auto find_isolated_rooms = [&]() {
		Shuffle(c, room_list);
		for (const auto& [_, R] : Pairs("scripts/monster.lua:215", room_list))
			if (!R["pressure"] && is_isolated(R)) handle_isolated_room(R);
	};

	auto handle_remaining_room = [&](const Value& R) {
		Table* tab = c.New();
		tab->Set("none", 0);
		tab->Set("low", 32);
		tab->Set("medium", 64);
		tab->Set("high", 32);

		for (const auto& [_, C] : Pairs("scripts/monster.lua:227", T(R["conns"])))
		{
			if (C["lock"]) continue;
			if (C["is_secret"]) continue;
			const Value N_ = Conn_other_room(C, R);
			if (N_["pressure"]) tab->Set(N_["pressure"], N(tab->Get(N_["pressure"])) / 4);
		}

		if (N(amounts->Get("low")) >= low_quota) tab->Set("low", Value{});
		if (N(amounts->Get("high")) >= high_quota) tab->Set("high", Value{});
		if (R["is_after_start"]) tab->Set("low", Value{});
		if (R["is_teleport_dest"]) tab->Set("high", Value{});

		set_room(R, KeyByProbs(c, tab));
	};

	auto visit_the_rest = [&]() {
		Shuffle(c, room_list);
		for (const auto& [_, R] : Pairs("scripts/monster.lua:256", room_list))
			if (!R["pressure"]) handle_remaining_room(R);
	};

	collect_rooms();

	low_quota = RandInt(c, double(room_list->Length()) * N(Pick(c, c.List({ 0.17, 0.25, 0.33 }))) + 1);
	high_quota = RandInt(c, double(room_list->Length()) * N(Pick(c, c.List({ 0.17, 0.25, 0.33 }))) + 1);

	mark_connections();

	for (const auto& [_, R] : Pairs("scripts/monster.lua:292", room_list)) handle_known_room(R);

	find_isolated_rooms();
	visit_the_rest();

	// dump_pacing (debug output; its traversals remain)
	for (const auto& [_, Z] : Pairs("scripts/monster.lua:270", T(Get(LEVEL, "zones"))))
		for (const auto& entry : Pairs("scripts/monster.lua:273", T(Z["rooms"]))) (void)entry;
}

// monster.lua:305
void Monster_assign_bosses(Context& c, Table* LEVEL)
{
	const Value PARAM = c.Global("PARAM");

	auto eval_room = [&](const Value& R, const Value& bf) -> double {
		if (R["is_secret"]) return -2;
		if (R["no_monsters"]) return -2;
		if (R["boss_fight"]) return -1;
		if (Get(LEVEL, "is_procedural_gotcha") && PARAM["bool_boss_gen"] == Value(1)) return 1;
		if (T(R["goals"])->Length() == 0) return -1;
		if (N(R["svolume"]) < 30 && Is(bf["boss_type"], "tough")) return -3;
		if (N(R["svolume"]) < 15 && Is(bf["boss_type"], "nasty")) return -3;
		if (R["is_start"] && !Is(bf["boss_type"], "guard")) return -3;
		double score = 1;
		if (!R["is_start"]) score = score + 500;
		if (R["is_exit"]) score = score + 40;
		score = score + N(R["svolume"]);
		return score + c.Random() * 3;
	};

	auto pick_room = [&](const Value& bf) -> Value {
		Value best;
		double best_score = 0;
		for (const auto& [_, R] : Pairs("scripts/monster.lua:349", T(Get(LEVEL, "rooms"))))
		{
			const double score = eval_room(R, bf);
			if (score > best_score)
			{
				best = R;
				best_score = score;
			}
		}
		return best;
	};

	auto avoid_guard_monster = [&](Value R, const Value& mon) {
		T(R["avoid_mons"])->Set(mon, B(true));
		for (const auto& [_, N_] : Pairs("scripts/monster.lua:368", T(R["quest"]["rooms"])))
			T(N_["avoid_mons"])->Set(mon, B(true));
		for (int loop = 1; loop <= 2; ++loop)
			if (R["entry_conn"])
			{
				R = Conn_other_room(R["entry_conn"], R);
				T(R["avoid_mons"])->Set(mon, B(true));
			}
	};

	for (const auto& [_, bf] : Pairs("scripts/monster.lua:384", T(Get(LEVEL, "boss_fights"))))
	{
		const Value R = pick_room(bf);
		if (R)
		{
			T(R)->Set("boss_fight", bf);
			if (Is(bf["boss_type"], "guard")) avoid_guard_monster(R, bf["mon"]);
		}
	}
}
}
