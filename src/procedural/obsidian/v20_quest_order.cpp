// SPDX-License-Identifier: GPL-3.0-or-later
// Port of Obsidian v20 (cdb1b64d) scripts/quest.lua:1349-1876 (exit
// distances, start room, visit order, backtracks) and room.lua:350.
// Copyright (C) 2006-2017 Andrew Apted, 2018-2022 MsrSgtShooterPerson and the
// Obsidian team. GPL-2.0-or-later, used under the GPLv3 option.
#include "v20_quest.h"

#include <functional>

namespace BloomProc::Obsidian::V20
{
using namespace Lua;

// room.lua:350
bool Room_has_teleporter(Table* R)
{
	for (const auto& [_, C] : Pairs("scripts/room.lua:351", T(Get(R, "conns"))))
		if (Is(C["kind"], "teleporter")) return true;
	return false;
}

// quest.lua:1349
void Quest_calc_exit_dists(Table* LEVEL)
{
	auto mark_exit_to_quest = [&](const Value& Q) {
		Value exit_R;
		for (const auto& [_, C] : Pairs("scripts/quest.lua:1361", T(Get(LEVEL, "conns"))))
		{
			if (C["R1"] == Q["entry"] && C["R2"]["quest"] != Q) { exit_R = C["R2"]; break; }
			if (C["R2"] == Q["entry"] && C["R1"]["quest"] != Q) { exit_R = C["R1"]; break; }
		}
		if (exit_R)
		{
			if (exit_R["quest"] == Q) throw std::runtime_error("assertion failed: exit_R.quest ~= Q");
			T(exit_R)->Set("dist_to_exit", 0);
		}
	};

	auto spread_through_conn = [&](const Value& C) {
		Value R1 = C["R1"], R2 = C["R2"];
		// NEVER cross quest boundaries
		if (R1["quest"] != R2["quest"]) return false;
		if (!R1["dist_to_exit"]) std::swap(R1, R2);
		if (!R1["dist_to_exit"]) return false;
		double step = 1.0;
		if (R1["is_hallway"] || R2["is_hallway"]) step = 0.3;
		const double new_dist = N(R1["dist_to_exit"]) + step;
		if (!R2["dist_to_exit"] || N(R2["dist_to_exit"]) > new_dist)
		{
			T(R2)->Set("dist_to_exit", new_dist);
			return true;
		}
		return false;
	};

	auto spread_dists = [&]() {
		bool did_spread = false;
		for (const auto& [_, C] : Pairs("scripts/quest.lua:1415", T(Get(LEVEL, "conns"))))
			if (spread_through_conn(C)) did_spread = true;
		return did_spread;
	};

	T(Get(LEVEL, "exit_room"))->Set("dist_to_exit", 0);
	for (const auto& [_, Q] : Pairs("scripts/quest.lua:1429", T(Get(LEVEL, "quests")))) mark_exit_to_quest(Q);
	for (int loop = 1; loop <= 99; ++loop)
		if (!spread_dists()) break;
}

// quest.lua:1440
void Quest_start_room(Context& c, Table* LEVEL)
{
	Value start_quest;

	auto find_start_quest = [&]() {
		for (const auto& [_, Q] : Pairs("scripts/quest.lua:1447", T(Get(LEVEL, "quests"))))
			if (!Q["entry"])
			{
				start_quest = Q;
				return;
			}
		throw std::runtime_error("Failed to find starting quest");
	};

	auto eval_start_room = [&](const Value& R, bool alt_mode) -> double {
		double score = 1;
		if (R["is_hallway"]) return -1;
		if (R["is_secret_exit"]) return -1;
		if (T(R["goals"])->Length() > 0)
		{
			if (alt_mode) return -1;
		}
		else score = score + 1000;

		const double space = std::min(3.0, Room_usable_chunks(T(R)));
		score = score + space * 20;
		score = score + N(Or(R["dist_to_exit"], 0)) * 25;
		if (!R["is_outdoor"]) score = score + 7;
		if (!Room_has_teleporter(T(R))) score = score + 1;
		return score + c.Random() * 2;
	};

	auto pick_best_start = [&](bool alt_mode) -> Value {
		Value best_R;
		double best_score = 0;
		for (const auto& [_, R] : Pairs("scripts/quest.lua:1503", T(Get(LEVEL, "rooms"))))
		{
			if (R["quest"] != start_quest) continue;
			const double score = eval_start_room(R, alt_mode);
			if (score > best_score)
			{
				best_R = R;
				best_score = score;
			}
		}
		return best_R;
	};

	auto add_normal_start = [&]() {
		Value R = Get(LEVEL, "start_room");
		if (!R) R = pick_best_start(false);
		if (!R) throw std::runtime_error("Could not find a usable start room");

		c.Print("Start room: " + R["name"].AsString() + "\n");
		T(R)->Set("is_start", B(true));
		if (!Get(LEVEL, "start_room")) LEVEL->Set("start_room", R);

		if (!start_quest)
		{
			start_quest = R["quest"];
			if (!start_quest) throw std::runtime_error("assertion failed: R.quest");
			if (start_quest["entry"] != R) throw std::runtime_error("assertion failed: start_quest.entry == R");
		}
		T(start_quest)->Set("entry", R);

		Table* GOAL = Goal_new(c, LEVEL, "START");
		T(R["goals"])->Insert(GOAL);
		T(R)->Set("used_chunks", N(R["used_chunks"]) + 1);
	};

	auto find_alternate_start = [&]() {
		const Value R = pick_best_start(true);
		if (!R) return;
		c.Print("Alternate Start room: " + R["name"].AsString() + "\n");
		T(R)->Set("is_start", B(true));
		LEVEL->Set("alt_start", R);
		Table* GOAL = Goal_new(c, LEVEL, "START");
		GOAL->Set("alt_start", B(true));
		T(R["goals"])->Insert(GOAL);

		// partition_coop_players: "local set1, set2, set1 = {...}" declares a
		// second set1 (nil) that shadows the first, so the main start room
		// gets a nil player_set.
		Table* set2 = c.New();
		set2->Insert("player2");
		set2->Insert("player4");
		T(Get(LEVEL, "start_room"))->Set("player_set", Value{});
		T(Get(LEVEL, "alt_start"))->Set("player_set", set2);

		T(R)->Set("used_chunks", N(R["used_chunks"]) + 1);
	};

	Quest_calc_exit_dists(LEVEL);
	if (!Get(LEVEL, "start_room")) find_start_quest();
	add_normal_start();
	if (c.Global("PARAM")["bool_alt_starts"] == Value(1)) find_alternate_start();
}

// quest.lua:1614
void Quest_order_by_visit(Context& c, Table* LEVEL)
{
	double room_along = 1, quest_along = 1;
	Table* next_locs = c.New();
	Table* quests = T(Get(LEVEL, "quests"));
	Table* rooms = T(Get(LEVEL, "rooms"));

	std::function<void(const Value&)> visit_quest_node = [&](const Value& Q) {
		if (Q["node_id"])
		{
			visit_quest_node(Q["before"]);
			visit_quest_node(Q["after"]);
			return;
		}
		T(Q)->Set("lev_along", quest_along / double(quests->Length()));
		quest_along = quest_along + 1;
	};

	auto visit_next_room = [&]() {
		LuaSort(next_locs, [](const Value& A, const Value& B) { return N(A["cost"]) < N(B["cost"]); });
		const Value loc = next_locs->Remove(1);
		if (!loc) throw std::runtime_error("assertion failed: table.remove(next_locs, 1)");
		const Value R = loc["R"];

		T(R)->Set("lev_along", room_along / double(rooms->Length()));
		room_along = room_along + 1;

		// collect which rooms to visit next
		for (const auto& [_, C] : Pairs("scripts/quest.lua:1655", T(R["conns"])))
		{
			const Value R2 = Conn_other_room(C, R);
			if (R2["lev_along"]) continue;

			Table* next = c.New();
			next->Set("R", R2);
			double cost;
			if (R2["quest"] != R["quest"]) cost = 100 + 100 * std::max(N(R2["quest"]["lev_along"]), N(R["quest"]["lev_along"]));
			else if (R2["rough_exit_dist"]) cost = 80 - N(R2["rough_exit_dist"]);
			else cost = 0;
			// tie breaker
			cost = cost + c.Random() * 0.1;
			next->Set("cost", cost);
			next_locs->Insert(next);
		}
	};

	std::function<void(const Value&, const Value&, Table*)> do_entry_conns = [&](const Value& R, const Value& entry_conn, Table* seen) {
		T(R)->Set("entry_conn", entry_conn);
		seen->Set(R, 1);
		for (const auto& [_, C] : Pairs("scripts/quest.lua:1707", T(R["conns"])))
		{
			const Value R2 = Conn_other_room(C, R);
			if (!seen->Get(R2)) do_entry_conns(R2, C, seen);
		}
	};

	auto mark_rough_path_to_exit = [&]() {
		Value R = Get(LEVEL, "exit_room");
		double dist = 0;
		while (true)
		{
			T(R)->Set("rough_exit_dist", dist);
			if (!R["entry_conn"]) break;
			R = Conn_other_room(R["entry_conn"], R);
			dist = dist + 1;
		}
	};

	do_entry_conns(Get(LEVEL, "start_room"), {}, c.New());
	mark_rough_path_to_exit();

	visit_quest_node(Get(LEVEL, "quest_root"));

	for (const auto& [_, Q] : Pairs("scripts/quest.lua:1747", quests))
		if (!Q["lev_along"]) throw std::runtime_error("assertion failed: Q.lev_along");

	LuaSort(quests, [](const Value& A, const Value& B) { return N(A["lev_along"]) < N(B["lev_along"]); });

	// dump_quests
	c.Print("Quest list:\n");
	for (const auto& [_, Q] : Pairs("scripts/quest.lua:1686", quests))
		c.Print("  " + Q["name"].AsString() + " : svolume:" + NumberText(Int(N(Q["svolume"]))) + "\n");

	Table* first = c.New();
	first->Set("R", Get(LEVEL, "start_room"));
	first->Set("cost", 0);
	next_locs->Insert(first);

	while (next_locs->Get(1)) visit_next_room();

	for (const auto& [_, R] : Pairs("scripts/quest.lua:1766", rooms))
		if (!R["lev_along"]) throw std::runtime_error("Room not visited: " + R["name"].AsString());

	LuaSort(rooms, [](const Value& A, const Value& B) { return N(A["lev_along"]) < N(B["lev_along"]); });

	// dump_room_order (debug output; its traversal remains)
	for (const auto& entry : Pairs("scripts/quest.lua:1695", rooms)) (void)entry;
}

// quest.lua:1780
void Quest_find_backtracks(Context& c, Table* LEVEL)
{
	auto get_locked_conn = [&](const Value& goal) -> Value {
		for (const auto& [_, C] : Pairs("scripts/quest.lua:1783", T(Get(LEVEL, "conns"))))
			if (C["lock"] && HasElem(T(C["lock"]["goals"]), goal)) return C;
		throw std::runtime_error("cannot find locked connection for a goal");
	};

	std::function<Value(const Value&, const Value&, Table*)> find_path_between_rooms = [&](const Value& R1, const Value& R2, Table* seen) -> Value {
		if (R1 == R2) throw std::runtime_error("assertion failed: R1 ~= R2");
		for (const auto& [_, C] : Pairs("scripts/quest.lua:1798", T(R1["conns"])))
		{
			const Value N_ = Conn_other_room(C, R1);
			if (N_ == R2)
			{
				Table* list = c.New();
				list->Insert(C);
				return list;
			}
			if (seen->Get(N_)) continue;

			Table* seen2 = T(Copy(c, seen));
			seen2->Set(R1, B(true));

			const Value list = find_path_between_rooms(N_, R2, seen2);
			if (list)
			{
				T(list)->Insert(1, C);
				return list;
			}
		}
		return {};
	};

	auto look_for_path = [&](const Value& R, const Value& goal) {
		const Value C = get_locked_conn(goal);
		Value R2 = C["R1"];
		if (N(C["R2"]["lev_along"]) < N(C["R1"]["lev_along"])) R2 = C["R2"];
		if (R == R2) return;

		const Value path = find_path_between_rooms(R, R2, c.New());
		if (!path) return;

		// debug output of the path; its traversal remains
		for (const auto& entry : Pairs("scripts/quest.lua:1841", T(path))) (void)entry;

		Table* backtrack = c.New();
		T(goal)->Set("backtrack", backtrack);
		Value cur_room = R;
		for (const auto& [_, C2] : Pairs("scripts/quest.lua:1852", T(path)))
		{
			if (!(cur_room == C2["R1"] || cur_room == C2["R2"])) throw std::runtime_error("assertion failed: cur_room in C2");
			cur_room = Conn_other_room(C2, cur_room);
			backtrack->Insert(cur_room);
		}
	};

	for (const auto& [_, R] : Pairs("scripts/quest.lua:1864", T(Get(LEVEL, "rooms"))))
		for (const auto& [_2, goal] : Pairs("scripts/quest.lua:1865", T(R["goals"])))
			if (Is(goal["kind"], "KEY") || Is(goal["kind"], "SWITCH")) look_for_path(R, goal);
}
}
