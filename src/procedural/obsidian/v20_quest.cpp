// SPDX-License-Identifier: GPL-3.0-or-later
// Port of Obsidian v20 (cdb1b64d) scripts/quest.lua and the monster setup of
// scripts/monster.lua. Copyright (C) 2006-2017 Andrew Apted, 2018-2022
// MsrSgtShooterPerson and the Obsidian team. GPL-2.0-or-later, used under the
// GPLv3 option.
#include "v20_quest.h"

#include "v20_seed.h"

#include <algorithm>
#include <functional>

namespace BloomProc::Obsidian::V20
{
using namespace Lua;

// ---------------------------------------------------------------- room / conn methods

// room.lua:391
double Room_total_conns(Table* R, bool ignore_secrets)
{
	double count = 0;
	for (const auto& [_, C] : Pairs("scripts/room.lua:394", T(Get(R, "conns"))))
	{
		if (ignore_secrets && C["is_secret"]) continue;
		count = count + 1;
	}
	return count;
}

// room.lua:421
Value Room_hallway_other_conn(Table* H, const Value& C1)
{
	Table* conns = T(Get(H, "conns"));
	if (conns->Length() == 2)
	{
		if (conns->Get(1) == C1) return conns->Get(2);
		if (conns->Get(2) == C1) return conns->Get(1);
	}
	return {};
}

// connect.lua: CONN_CLASS.other_room
Value Conn_other_room(const Value& C, const Value& R)
{
	if (R == C["R1"]) return C["R2"];
	if (R == C["R2"]) return C["R1"];
	throw std::runtime_error("wrong room for CONN_CLASS.other_room");
}

// connect.lua: CONN_CLASS.other_area
Value Conn_other_area(const Value& C, const Value& A)
{
	if (A == C["A1"]) return C["A2"];
	if (A == C["A2"]) return C["A1"];
	throw std::runtime_error("wrong area for CONN_CLASS.other_area");
}

// room.lua:434
Value Room_secret_entry_conn(Table* R, const Value& skip_room)
{
	for (const auto& [_, C] : Pairs("scripts/room.lua:438", T(Get(R, "conns"))))
	{
		const Value R2 = Conn_other_room(C, R);
		if (R2 == skip_room) continue;
		if (C) return C;
	}
	throw std::runtime_error("Cannot find entry conn for secret room");
}

// ---------------------------------------------------------------- monster.lua

// monster.lua:23
void Monster_init(Context& c, Table* LEVEL)
{
	LEVEL->Set("mon_stats", c.New());
	LEVEL->Set("mon_count", 0);
	LEVEL->Set("mon_replacement", c.New());

	Table* dead_ones = c.New();
	Table* MONSTERS = T(c.Global("GAME")["MONSTERS"]);
	Table* replacement = T(Get(LEVEL, "mon_replacement"));

	for (const auto& [name, info] : Pairs("scripts/monster.lua:33", MONSTERS))
	{
		const Value orig = info["replaces"];
		if (orig)
		{
			if (!info["replace_prob"]) throw std::runtime_error("assertion failed: info.replace_prob");
			if (!MONSTERS->Get(orig)) dead_ones->Set(name, B(true));
			else
			{
				if (!replacement->Get(orig))
				{
					Table* tab = c.New();
					tab->Set(orig, 70);
					replacement->Set(orig, tab);
				}
				T(replacement->Get(orig))->Set(name, info["replace_prob"]);
			}
		}
	}

	for (const auto& [name, _] : Pairs("scripts/monster.lua:52", dead_ones))
		T(MONSTERS->Get(name))->Set("replaces", Value{});
}

// monster.lua:59
void Monster_prepare(Context& c, Table* LEVEL)
{
	Monster_init(c, LEVEL);
}

// ---------------------------------------------------------------- quest.lua

// quest.lua:131
Table* Quest_new(Context& c, Table* LEVEL)
{
	const double id = 1 + double(T(Get(LEVEL, "quests"))->Length());
	Table* QUEST = c.New();
	QUEST->Set("id", id);
	QUEST->Set("name", "QUEST_" + NumberText(id));
	QUEST->Set("rooms", c.New());
	QUEST->Set("goals", c.New());
	QUEST->Set("svolume", 0);
	T(Get(LEVEL, "quests"))->Insert(QUEST);
	return QUEST;
}

// quest.lua:149
Table* QuestNode_new(Context& c, Table* LEVEL)
{
	Table* NODE = c.New();
	NODE->Set("node_id", AllocId(LEVEL, "quest_node"));
	return NODE;
}

// quest.lua:159
Table* Zone_new(Context& c, Table* LEVEL)
{
	const double id = 1 + double(T(Get(LEVEL, "zones"))->Length());
	Table* ZONE = c.New();
	ZONE->Set("id", id);
	ZONE->Set("name", "ZONE_" + NumberText(id));
	ZONE->Set("rooms", c.New());
	ZONE->Set("areas", c.New());
	T(Get(LEVEL, "zones"))->Insert(ZONE);
	return ZONE;
}

// quest.lua:176
Table* Goal_new(Context& c, Table* LEVEL, const Value& kind)
{
	const double id = AllocId(LEVEL, "goal");
	Table* GOAL = c.New();
	GOAL->Set("id", id);
	GOAL->Set("name", "GOAL_" + (kind ? ToString(kind) : std::string("XX")) + "_" + NumberText(id));
	GOAL->Set("kind", kind);
	return GOAL;
}

// quest.lua:191
double Quest_size_of_room_set(Table* rooms)
{
	double total = 0;
	for (const auto& [id, R] : Pairs("scripts/quest.lua:194", rooms)) total = total + N(R["svolume"]);
	return total;
}

// quest.lua:2718
void Quest_make_room_secret(Table* R)
{
	R->Set("is_secret", B(true));
	for (const auto& [_, A] : Pairs("scripts/quest.lua:2724", T(Get(R, "areas"))))
	{
		T(A)->Set("is_porch", B(false));
		if (Get(R, "is_outdoor")) T(A)->Set("is_outdoor", B(true));
	}

	Value C = Room_secret_entry_conn(R, {});
	if (!C) throw std::runtime_error("assertion failed: C");

	// when connected to a hallway, make the hallway secret too
	const Value H = Conn_other_room(C, R);
	if (H["is_hallway"] && Room_total_conns(T(H), false) == 2)
	{
		T(H)->Set("is_secret", B(true));
		C = Room_hallway_other_conn(T(H), C);
		if (!C) throw std::runtime_error("assertion failed: C");
	}

	// mark connection to get a secret door
	T(C)->Set("is_secret", B(true));
}

// quest.lua:203
void Quest_create_initial_quest(Context& c, Table* LEVEL)
{
	Table* rooms = T(Get(LEVEL, "rooms"));

	std::function<double(const Value&, double)> recurse_to_start = [&](const Value& R, double mult) {
		mult = mult * Clamp(1, N(R["svolume"]) / 128, 9001);
		// v20: the value of the recursive call is discarded
		if (R["grow_parent"]) recurse_to_start(R["grow_parent"], mult);
		return mult;
	};

	auto eval_exit_room = [&](const Value& R, bool secret_mode) -> double {
		if (R["is_exit"]) return -1;
		if (R["is_hallway"]) return -1;
		if (R["is_start"] && rooms->Length() > 1) return -1;
		if (Room_total_conns(T(R), false) > 1) return -1;

		const Value conn = At(R["conns"], 1);

		if (secret_mode)
		{
			if (R["is_start"]) return -1;
			if (Is(conn["kind"], "teleporter")) return -1;
			if (Is(conn["kind"], "joiner") && !Is(conn["joiner_chunk"]["shape"], "I")) return -1;
			const double score = 200 - std::min(N(R["svolume"]), 190.0);
			return score + c.Random();
		}

		if (R["is_start"]) return c.Random() / 100;

		if (Is(conn["kind"], "teleporter"))
		{
			const double score = R["is_cave"] ? 1 : 2;
			return score + c.Random();
		}

		double score = N(R["svolume"]);
		Value score_mult;
		if (R["grow_parent"]) score_mult = recurse_to_start(R["grow_parent"], 1);
		if (!score_mult) throw std::runtime_error("attempt to perform arithmetic on local 'score_mult' (a nil value)");
		score = score * N(score_mult);

		if (R["is_cave"]) score = score / 4;
		if (R["is_sub_room"] && N(R["svolume"]) < 16 && !secret_mode) score = score / 48;

		return score + c.Random() * 10;
	};

	auto pick_exit_room = [&](bool secret_mode) -> Value {
		Value best;
		double best_score = 0;
		if (rooms->Length() == 1) return rooms->Get(1);
		for (const auto& [_, R] : Pairs("scripts/quest.lua:290", rooms))
		{
			const double score = eval_exit_room(R, secret_mode);
			if (score > best_score)
			{
				best = R;
				best_score = score;
			}
		}
		return best;
	};

	auto mark_exit_connection = [&](const Value& R) {
		Value C = At(R["conns"], 1);
		if (C)
		{
			const Value H = Conn_other_room(C, R);
			if (H["is_hallway"] && Room_total_conns(T(H), false) == 2) C = Room_hallway_other_conn(T(H), C);
		}
		if (C)
		{
			T(C)->Set("leads_to_exit", B(true));
			if (Odds(c, 90)) T(C)->Set("prefer_locked", B(true));
		}
	};

	auto add_normal_exit = [&](Table* quest) {
		Value R = Get(LEVEL, "exit_room");
		if (!R) R = pick_exit_room(false);
		if (!R) throw std::runtime_error("Unable to pick exit room!");

		if (Room_total_conns(T(R), false) > 1) c.Print("WARNING: Exit room has multiple conns!\n");

		c.Print("Exit room: " + R["name"].AsString() + "\n");

		T(R)->Set("is_exit", B(true));
		if (!Get(LEVEL, "exit_room")) LEVEL->Set("exit_room", R);

		Table* GOAL = Goal_new(c, LEVEL, "EXIT");
		GOAL->Set("room", R);
		T(R["goals"])->Insert(GOAL);
		T(quest->Get("goals"))->Insert(GOAL);

		T(R)->Set("used_chunks", N(R["used_chunks"]) + 1);

		mark_exit_connection(R);
	};

	auto add_secret_exit = [&]() {
		const Value R = pick_exit_room(true);
		if (!R)
		{
			LEVEL->Set("need_secret_exit", B(true));
			return;
		}
		c.Print("Secret Exit: " + R["name"].AsString() + "\n");
		T(R)->Set("is_exit", B(true));
		T(R)->Set("is_secret_exit", B(true));
		Quest_make_room_secret(T(R));
		Table* GOAL = Goal_new(c, LEVEL, "SECRET_EXIT");
		T(R["goals"])->Insert(GOAL);
		T(R)->Set("used_chunks", N(R["used_chunks"]) + 1);
	};

	Table* Q = Quest_new(c, LEVEL);
	LEVEL->Set("quest_root", Q);

	for (const auto& [_, R] : Pairs("scripts/quest.lua:393", rooms))
	{
		T(R)->Set("quest", Q);
		T(Q->Get("rooms"))->Set(R["id"], R);
		Q->Set("svolume", N(Q->Get("svolume")) + N(R["svolume"]));
	}

	Q->Set("entry", Get(LEVEL, "start_room"));

	add_normal_exit(Q);

	if (Get(LEVEL, "secret_exit")) add_secret_exit();
}

// quest.lua:3422
void Quest_make_quests(Context& c, Table* LEVEL)
{
	c.Print("\n--==| Make Quests |==--\n\n");

	Monster_prepare(c, LEVEL);
	c.Reached("Monster_prepare(LEVEL)");

	LEVEL->Set("quests", c.New());
	LEVEL->Set("zones", c.New());

	Quest_create_initial_quest(c, LEVEL);
	c.Reached("Quest_create_initial_quest(LEVEL)");

	Quest_add_major_quests(c, LEVEL);
	c.Reached("Quest_add_major_quests(LEVEL)");

	Quest_start_room(c, LEVEL);
	c.Reached("Quest_start_room(LEVEL)");
	Quest_order_by_visit(c, LEVEL);
	c.Reached("Quest_order_by_visit(LEVEL)");
	Quest_find_backtracks(c, LEVEL);
	c.Reached("Quest_find_backtracks(LEVEL)");

	Quest_create_zones(c, LEVEL);
	c.Reached("Quest_create_zones(LEVEL)");

	Quest_big_secrets(c, LEVEL);
	c.Reached("Quest_big_secrets(LEVEL)");

	Quest_room_themes(c, LEVEL);
	c.Reached("Quest_room_themes(LEVEL)");

	Quest_add_weapons(c, LEVEL);
	c.Reached("Quest_add_weapons(LEVEL)");

	Quest_nice_items(c, LEVEL);
	c.Reached("Quest_nice_items(LEVEL)");

	Monster_pacing(c, LEVEL);
	c.Reached("Monster_pacing(LEVEL)");
	Monster_assign_bosses(c, LEVEL);
	c.Reached("Monster_assign_bosses(LEVEL)");
}
}
