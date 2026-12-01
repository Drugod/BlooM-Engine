// SPDX-License-Identifier: GPL-3.0-or-later
// Port of Obsidian v20 (cdb1b64d) scripts/quest.lua:412-1131 (division of
// quests at connections, locks and major quests) and room.lua:407, 500.
// Copyright (C) 2006-2017 Andrew Apted, 2018-2022 MsrSgtShooterPerson and the
// Obsidian team. GPL-2.0-or-later, used under the GPLv3 option.
#include "v20_connect.h"
#include "v20_quest.h"

#include <array>
#include <functional>

namespace BloomProc::Obsidian::V20
{
using namespace Lua;

// room.lua:407
bool Room_is_unused_leaf(Table* R)
{
	if (Get(R, "is_hallway")) return false;
	if (Get(R, "is_secret")) return false;
	if (Get(R, "is_start")) return false;
	if (Room_total_conns(R, true) >= 2) return false;
	if (T(Get(R, "goals"))->Length() > 0) return false;
	if (T(Get(R, "weapons"))->Length() > 0) return false;
	return true;
}

// room.lua:500
double Room_usable_chunks(Table* R)
{
	double num = double(T(Get(R, "floor_chunks"))->Length()) + double(T(Get(R, "closets"))->Length()) - N(Get(R, "used_chunks"));
	if (num < 0) num = 0;
	return num;
}

// quest.lua:412
void Quest_eval_divide_at_conn(Context& c, const Value& C, const Value& goal, Table* info)
{
	Value quest;

	auto same_quest = [](const Value& C2) { return C2["R1"]["quest"] == C2["R2"]["quest"]; };

	std::function<Table*(const Value&, Table*)> collect_rooms = [&](const Value& R, Table* list) {
		list->Set(R["id"], R);
		for (const auto& [_, C2] : Pairs("scripts/quest.lua:446", T(R["conns"])))
		{
			if (C2 == C) continue;
			if (!same_quest(C2)) continue;
			const Value R2 = C2["R1"] == R ? C2["R2"] : C2["R1"];
			if (list->Get(R2["id"])) continue;
			collect_rooms(R2, list);
		}
		return list;
	};

	auto room_exits_in_set = [&](const Value& R, Table* rooms) {
		double count = 0;
		for (const auto& [_, C2] : Pairs("scripts/quest.lua:473", T(R["conns"])))
		{
			const Value R2 = Conn_other_room(C2, R);
			if (rooms->Get(R2["id"])) count = count + 1;
		}
		if (!(count > 0)) throw std::runtime_error("assertion failed: count > 0");
		return count;
	};

	auto unused_rooms_in_set = [&](Table* rooms) {
		Table* leafs = c.New();
		for (const auto& [id, R] : Pairs("scripts/quest.lua:488", rooms))
		{
			if (R["is_secret"]) continue;
			if (R["is_hallway"]) continue;
			if (T(R["goals"])->Length() > 0) continue;
			if (quest["entry"] && quest["entry"] == R) continue;
			if (C["R1"] == R || C["R2"] == R) continue;
			if (room_exits_in_set(R, rooms) == 1) AddUnique(leafs, R);
		}
		return leafs;
	};

	auto check_has_goal = [&](Table* rooms) {
		return goal["room"] && rooms->Get(goal["room"]["id"]).Truthy();
	};

	auto eval_split_possibility = [&](Table* before, Table* after, const Value& after_R) {
		const double before_size = Quest_size_of_room_set(before);
		const double after_size = Quest_size_of_room_set(after);
		double score = 200;
		if (C["prefer_locked"]) score = 400;
		if (after_R["is_hallway"]) score = score - 100;
		const double min_size = std::min(before_size, after_size);
		const double total_size = before_size + after_size;
		const double frac = min_size / total_size;
		if (frac < 0.166) score = score - 20;
		else if (frac < 0.333) score = score - 10;
		return score + c.Random();
	};

	if (C["R1"]["quest"] != C["R2"]["quest"]) throw std::runtime_error("assertion failed: C.R1.quest == C.R2.quest");
	if (Is(C["kind"], "teleporter")) return;

	quest = C["R1"]["quest"];
	if (C["R1"] == C["R2"]) return;

	Table* before = collect_rooms(C["R1"], c.New());
	Table* after = collect_rooms(C["R2"], c.New());

	Value before_R = C["R1"], after_R = C["R2"];

	if (check_has_goal(after)) {}
	else if (check_has_goal(before))
	{
		std::swap(before, after);
		std::swap(before_R, after_R);
	}
	else throw std::runtime_error("Cannot find goal inside quest");

	if (quest["entry"])
	{
		if (!before->Get(quest["entry"]["id"]))
		{
			if (!after->Get(quest["entry"]["id"])) throw std::runtime_error("assertion failed: after[quest.entry.id]");
			return;
		}
	}

	if (before_R["is_hallway"])
	{
		if (T(before_R["conns"])->Length() < 3) return;
		if (!after_R["is_exit"]) return;
		if (after_R["is_secret"]) return;
	}

	Table* leafs = unused_rooms_in_set(before);
	if (leafs->Length() < T(info->Get("new_goals"))->Length()) return;

	const double score = eval_split_possibility(before, after, after_R);

	if (score > N(info->Get("score")))
	{
		info->Set("score", score);
		info->Set("conn", C);
		info->Set("goal", goal);
		info->Set("quest", quest);
		info->Set("leafs", leafs);
		info->Set("before", before);
		info->Set("before_R", before_R);
		info->Set("after", after);
		info->Set("after_R", after_R);
	}
}

// quest.lua:636
void Quest_perform_division(Context& c, Table* LEVEL, Table* info)
{
	auto replace_with_node = [&](Table* Q, Table* new_node) {
		const Value parent = Get(Q, "parent_node");
		if (!parent)
		{
			if (Get(LEVEL, "quest_root") != Value(Q)) throw std::runtime_error("assertion failed: LEVEL.quest_root == Q");
			LEVEL->Set("quest_root", new_node);
			return;
		}
		if (parent["before"] == Value(Q)) { T(parent)->Set("before", new_node); return; }
		if (parent["after"] == Value(Q)) { T(parent)->Set("after", new_node); return; }
		throw std::runtime_error("Bad parent_node in quest");
	};

	auto assign_quest = [&](Table* Q) {
		for (const auto& [id, R] : Pairs("scripts/quest.lua:664", T(Get(Q, "rooms")))) T(R)->Set("quest", Q);
	};

	auto transfer_existing_goals = [&](Table* Q1, Table* Q2) {
		Table* goals2 = T(Get(Q2, "goals"));
		for (size_t i = goals2->Length(); i >= 1; --i)
		{
			const Value targ = goals2->Get(double(i));
			if (targ["room"] && targ["room"]["quest"] == Value(Q1)) T(Get(Q1, "goals"))->Insert(goals2->Remove(i));
		}
	};

	auto eval_goal_room = [&](const Value& R) {
		double score = 100;
		score = score + Room_usable_chunks(T(R)) * 10;
		return score + c.Random();
	};

	auto pick_room_for_goal = [&]() {
		Value best;
		double best_score = 0;
		for (const auto& [_, R] : Pairs("scripts/quest.lua:699", T(info->Get("leafs"))))
		{
			const double score = eval_goal_room(R);
			if (score > best_score)
			{
				best = R;
				best_score = score;
			}
		}
		if (!best) throw std::runtime_error("assertion failed: best");
		KillElem(T(info->Get("leafs")), best);
		return best;
	};

	auto place_goal_in_room = [&](Table* Q1, const Value& R, const Value& goal) {
		T(goal)->Set("room", R);
		T(R["goals"])->Insert(goal);
		T(Get(Q1, "goals"))->Insert(goal);
		T(R)->Set("used_chunks", N(R["used_chunks"]) + 1);
		if (goal["same_tag"])
		{
			const Value tag = At(info->Get("new_goals"), 1)["tag"];
			if (!tag) throw std::runtime_error("assertion failed: info.new_goals[1].tag");
			T(goal)->Set("tag", tag);
		}
		else if (Is(goal["kind"], "SWITCH")) T(goal)->Set("tag", AllocId(LEVEL, "tag"));
	};

	auto place_new_goals = [&](Table* Q1) {
		if (T(info->Get("leafs"))->Length() < T(info->Get("new_goals"))->Length())
			throw std::runtime_error("assertion failed: #info.leafs >= #info.new_goals");
		Shuffle(c, T(info->Get("leafs")));
		for (const auto& [_, goal] : Pairs("scripts/quest.lua:741", T(info->Get("new_goals"))))
		{
			const Value R = pick_room_for_goal();
			place_goal_in_room(Q1, R, goal);
		}
	};

	Table* node = QuestNode_new(c, LEVEL);
	if (!info->Get("quest")) throw std::runtime_error("assertion failed: info.quest");
	Table* Q2 = T(info->Get("quest"));
	Table* Q1 = Quest_new(c, LEVEL);

	node->Set("before", Q1);
	node->Set("after", Q2);
	node->Set("conn", info->Get("conn"));

	replace_with_node(Q2, node);

	Q1->Set("parent_node", node);
	Q2->Set("parent_node", node);

	Q1->Set("entry", Get(Q2, "entry"));
	Q2->Set("entry", info->Get("after_R"));

	Q1->Set("rooms", info->Get("before"));
	Q2->Set("rooms", info->Get("after"));

	Q1->Set("svolume", Quest_size_of_room_set(T(Get(Q1, "rooms"))));
	Q2->Set("svolume", Quest_size_of_room_set(T(Get(Q2, "rooms"))));

	assign_quest(Q1);
	assign_quest(Q2);

	transfer_existing_goals(Q1, Q2);
	place_new_goals(Q1);

	if (Empty(T(Get(Q1, "goals")))) throw std::runtime_error("assertion failed: not table.empty(Q1.goals)");
	if (Empty(T(Get(Q2, "goals")))) throw std::runtime_error("assertion failed: not table.empty(Q2.goals)");

	Table* lock = Lock_new(c, LEVEL, "quest", info->Get("conn"));
	lock->Set("goals", info->Get("new_goals"));
}

// quest.lua:811
bool Quest_scan_all_conns(Context& c, Table* LEVEL, Table* new_goals, const Value& do_quest)
{
	Table* info = c.New();
	info->Set("new_goals", new_goals);
	info->Set("score", 0);

	const bool need_joiner = new_goals->Length() >= 2 || Is(new_goals->Get(1)["kind"], "SWITCH");

	for (const auto& [_, C] : Pairs("scripts/quest.lua:826", T(Get(LEVEL, "conns"))))
	{
		const Value quest = C["R1"]["quest"];
		if (!quest) throw std::runtime_error("assertion failed: quest");
		if (do_quest && quest != do_quest) continue;

		if (need_joiner &&
			!(Is(C["kind"], "joiner") && Is(C["joiner_chunk"]["shape"], "I") &&
				(N(C["joiner_chunk"]["sw"]) >= 2 || N(C["joiner_chunk"]["sh"]) >= 2)))
			continue;

		if (C["R2"]["quest"] != quest) continue;

		for (const auto& [_2, goal] : Pairs("scripts/quest.lua:843", T(quest["goals"])))
			Quest_eval_divide_at_conn(c, C, goal, info);
	}

	if (!info->Get("conn")) return false;

	c.Print("Dividing " + info->Get("quest")["name"].AsString() + " @ " + info->Get("conn")["name"].AsString() + " (" +
		info->Get("conn")["R1"]["name"].AsString() + " -- " + info->Get("conn")["R2"]["name"].AsString() + ")\n");

	Quest_perform_division(c, LEVEL, info);
	return true;
}

// quest.lua:870
void Quest_add_major_quests(Context& c, Table* LEVEL)
{
	Table* STYLE = T(c.Global("STYLE"));
	const Value THEME = c.Global("THEME");

	auto count_unused_leafs = [&](const Value& quest) {
		double unused = 0;
		for (const auto& [id, R] : Pairs("scripts/quest.lua:879", T(quest["rooms"])))
			if (Room_is_unused_leaf(T(R)) && !R["is_sub_room"]) unused = unused + 1;
		return unused;
	};

	auto collect_key_goals = [&](Table* list) {
		Value key_tab = Or(Get(LEVEL, "usable_keys"), THEME["keys"]);
		if (!key_tab) key_tab = c.New();
		const double each_prob = StyleSel(STYLE, "keys", 0, 40, 80, 100);
		for (const auto& [name, _] : Pairs("scripts/quest.lua:898", T(key_tab)))
		{
			if (Odds(c, each_prob))
			{
				Table* GOAL = Goal_new(c, LEVEL, "KEY");
				GOAL->Set("item", name);
				GOAL->Set("prob", 50);
				list->Insert(GOAL);
			}
		}
		c.Print("Maximum of " + NumberText(double(list->Length())) + " key goals.\n");
	};

	auto collect_switch_goals = [&](Table* list) {
		if (THEME["no_switches"]) return;
		const double any_prob = StyleSel(STYLE, "switches", 0, 50, 75, 100);
		const double each_prob = StyleSel(STYLE, "switches", 0, 35, 65, 95);
		if (!Odds(c, any_prob)) return; // v20 returns a table nobody reads
		const double max_num = 1 + Int(double(T(Get(LEVEL, "rooms"))->Length()) / 5);
		for (double i = 1; i <= max_num; ++i)
		{
			if (Odds(c, each_prob))
			{
				Table* GOAL = Goal_new(c, LEVEL, "SWITCH");
				GOAL->Set("item", "sw_metal");
				GOAL->Set("prob", 50);
				list->Insert(GOAL);
			}
		}
		c.Print("Maximum of " + NumberText(double(list->Length())) + " switch goals.\n");
	};

	auto pick_goal = [&](Table* list) -> Value {
		if (Empty(list)) return {};
		Table* prob_tab = c.New();
		for (const auto& [index, goal] : Pairs("scripts/quest.lua:946", list))
		{
			if (!goal["prob"]) throw std::runtime_error("assertion failed: goal.prob");
			prob_tab->Set(index, goal["prob"]);
		}
		const size_t idx = IndexByProbs(c, prob_tab);
		return list->Remove(idx);
	};

	auto add_triple_key_door = [&](Table* key_list) {
		if (key_list->Length() < 3) return false;
		if (!THEME["has_triple_key_door"]) return false;
		const double prob = StyleSel(STYLE, "trikeys", 0, 35, 70, 100);
		if (!Odds(c, prob)) return false;

		Shuffle(c, key_list);
		const Value K1 = key_list->Get(1), K2 = key_list->Get(2), K3 = key_list->Get(3);
		if (!(K1 && K2 && K3)) throw std::runtime_error("assertion failed: K1 and K2 and K3");
		if (!Is(K1["kind"], "KEY")) throw std::runtime_error("assertion failed: K1.kind == KEY");

		Table* goals = c.New();
		goals->Insert(K1);
		goals->Insert(K2);
		goals->Insert(K3);
		if (!Quest_scan_all_conns(c, LEVEL, goals, {})) return false;

		key_list->Remove(3);
		key_list->Remove(2);
		key_list->Remove(1);
		c.Print("Added triple-key quest.\n");
		return true;
	};

	constexpr std::array<double, 4> LOCK_PROBS{ 10, 60, 90, 100 };

	auto lock_up_a_quest = [&](const Value& quest, Table* goal_list) {
		double unused = count_unused_leafs(quest);
		if (quest["no_more_locks"]) return;
		if (unused < 1) return;
		if (unused > 4) unused = 4;
		// v20: the LOCK_PROBS odds check (quest.lua:1055-1060) is commented out
		(void)LOCK_PROBS;
		const Value goal = pick_goal(goal_list);
		if (goal)
		{
			Table* goals = c.New();
			goals->Insert(goal);
			Quest_scan_all_conns(c, LEVEL, goals, quest);
		}
	};

	auto lock_up_quests = [&](Table* goal_list) {
		Table* list = T(Copy(c, Get(LEVEL, "quests")));
		Shuffle(c, list);
		for (const auto& [_, Q] : Pairs("scripts/quest.lua:1074", list)) lock_up_a_quest(Q, goal_list);
	};

	Table* goal_list = c.New();
	collect_key_goals(goal_list);

	if (add_triple_key_door(goal_list))
	{
		LEVEL->Set("has_triple_key", B(true));
		goal_list = c.New();
	}

	for (int pass = 1; pass <= 4; ++pass) lock_up_quests(goal_list);

	goal_list = c.New();
	collect_switch_goals(goal_list);
	// v20: lock_up_double_doors has an empty body

	for (int pass = 1; pass <= 4; ++pass) lock_up_quests(goal_list);

	for (const auto& [_, Q] : Pairs("scripts/quest.lua:1125", T(Get(LEVEL, "quests"))))
		T(Q)->Set("svolume", Quest_size_of_room_set(T(Q["rooms"])));
}
}
