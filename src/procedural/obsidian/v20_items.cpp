// SPDX-License-Identifier: GPL-3.0-or-later
// Port of Obsidian v20 (cdb1b64d) scripts/item.lua:616-1110
// (Item_distribute_stats, Item_pickups_for_class, Item_add_pickups).
// Copyright (C) 2006-2017 Andrew Apted, 2018-2022 MsrSgtShooterPerson and the
// Obsidian team. GPL-2.0-or-later, used under the GPLv3 option.
#include "v20_battle.h"

#include "v20_quest.h"
#include "v20_trans.h"

#include <cmath>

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
}

// item.lua:616
void Item_distribute_stats(Context& c, Table* LEVEL)
{
	const double HEALTH_RATIO = 0.35, AMMO_RATIO = 0.90;

	auto get_earlier_rooms = [&](const Value& R) {
		Table* list = c.New();
		double ratio = 1.0, total = 0.0;
		Value Nr = R;
		while (Nr["entry_conn"])
		{
			Nr = Conn_other_room(Nr["entry_conn"], Nr);
			if (!(Nr["zone"] == R["zone"])) break;
			if (Nr["is_hallway"]) continue;
			const double val = ratio * std::pow(N(Nr["svolume"]), 0.7);
			Table* loc = c.New();
			loc->Set("room", Nr);
			loc->Set("ratio", val);
			list->Insert(loc);
			total = total + val;
			ratio = ratio * 0.7;
		}
		if (R["is_hallway"] && Empty(list))
		{
			// v20: other_room() is called with the last N, not R
			Nr = Conn_other_room(R["entry_conn"], Nr);
			Table* loc = c.New();
			loc->Set("room", Nr);
			loc->Set("ratio", 1.0);
			list->Insert(loc);
			total = 1.0;
		}
		if (total > 0)
			for (const auto& [_, loc] : Pairs("scripts/item.lua:667", list)) T(loc)->Set("ratio", N(loc["ratio"]) / total);
		return list;
	};

	auto distribute_to_room = [&](const Value& R, const Value& Nr, double ratio) {
		for (const auto& [CL, R_stats] : Pairs("scripts/item.lua:680", T(R["item_stats"])))
		{
			Table* N_stats = T(Nr["item_stats"][CL]);
			for (const auto& [stat, qty] : Pairs("scripts/item.lua:683", T(R_stats)))
			{
				if (N(qty) <= 0) continue;
				double value = N(qty) * ratio;
				if (R["is_hallway"]) {}
				else if (Is(stat, "health")) value = value * HEALTH_RATIO;
				else value = value * AMMO_RATIO;
				N_stats->Set(stat, N(Or(N_stats->Get(stat), 0)) + value);
				T(R_stats)->Set(stat, N(R_stats[stat]) - value);
			}
		}
	};

	for (const auto& [_, R] : Pairs("scripts/item.lua:731", T(Get(LEVEL, "rooms"))))
	{
		if (!R["item_stats"]) continue;
		for (const auto& [_2, loc] : Pairs("scripts/item.lua:713", get_earlier_rooms(R))) distribute_to_room(R, loc["room"], N(loc["ratio"]));
	}
}

// item.lua:741
void Item_pickups_for_class(Context& c, Table* LEVEL, const Value& CL)
{
	const Value GAME = c.Global("GAME");
	const Value PARAM = c.Global("PARAM");
	const Value OB_CONFIG = c.Global("OB_CONFIG");
	Table* excess = c.New();

	auto grab_a_big_spot = [&](const Value& R) -> Value {
		Table* big = T(R["big_spots"]);
		// table.pick_best (util.lua:462)
		const size_t n = big->Length();
		Value result;
		if (n > 0)
		{
			size_t best = 1;
			for (size_t idx = 2; idx <= n; ++idx)
				if (!(N(big->Get(double(best))["score"]) > N(big->Get(double(idx))["score"]))) best = idx;
			result = big->Get(double(best));
			big->Remove(best);
		}
		for (const auto& [_, spot] : Pairs("scripts/item.lua:759", big))
		{
			const double dist = Monster_dist_between_spots(spot, result, 80) / 256;
			T(spot)->Set("score", N(spot["score"]) + dist);
		}
		return result;
	};

	auto place_item_in_spot = [&](const Value& item_name, const Value& spot) {
		const double x = Int((N(spot["x1"]) + N(spot["x2"])) / 2), y = Int((N(spot["y1"]) + N(spot["y2"])) / 2);
		Table* props = c.New();
		if (!PARAM["use_spawnflags"])
		{
			const Value F = c.Global("DOOM_FLAGS");
			props->Set("flags", N(F["EASY"]) + N(F["MEDIUM"]) + N(F["HARD"]));
		}
		Trans_entity(c, item_name, x, y, N(spot["z1"]), props);
	};

	auto find_cluster_spot = [&](const Value& R, Table* prev_spots) -> Value {
		Table* item_spots = T(R["item_spots"]);
		if (prev_spots->Length() == 0)
		{
			const Value spot = item_spots->Remove(1);
			prev_spots->Insert(spot);
			return spot;
		}
		size_t best_idx = 0;
		double best_dist = 0;
		for (size_t index = 1; index <= item_spots->Length(); ++index)
		{
			const Value spot = item_spots->Get(double(index));
			double dist = 9e9;
			for (const auto& [_, prev] : Pairs("scripts/item.lua:804", prev_spots)) dist = std::min(dist, Monster_dist_between_spots(prev, spot));
			if (spot["wall_dist"]) dist = dist + N(spot["wall_dist"]) * 200;
			if (spot["used"]) dist = dist + 100000;
			if (best_idx == 0 || dist < best_dist)
			{
				best_idx = index;
				best_dist = dist;
			}
		}
		if (best_idx == 0) throw std::runtime_error("assertion failed: best_idx");
		const Value spot = item_spots->Remove(best_idx);
		if (prev_spots->Length() >= 3) prev_spots->Remove(1);
		prev_spots->Insert(spot);
		return spot;
	};

	auto place_item_list = [&](const Value& R, const Value& item_list) {
		for (const auto& [_, pair] : Pairs("scripts/item.lua:838", T(item_list)))
		{
			const Value item = pair["item"];
			const double count = N(pair["count"]);
			if ((N(Or(item["rank"], 0)) >= 2 || pair["is_storage"]) && count == 1 && !Empty(T(R["big_spots"])))
			{
				place_item_in_spot(item["name"], grab_a_big_spot(R));
				continue;
			}
			Table* prev_spots = c.New();
			for (double i = 1; i <= count; ++i)
			{
				if (Empty(T(R["item_spots"])))
				{
					c.Print("Unable to place items: " + ToString(item["name"]) + " x " + NumberText(count + 1 - i) + "\n");
					break;
				}
				const Value spot = find_cluster_spot(R, prev_spots);
				place_item_in_spot(item["name"], spot);
				T(spot)->Set("used", B(true));
				T(R["item_spots"])->Insert(spot);
			}
		}
	};

	auto decide_pickup = [&](const Value& R, const Value& stat, double qty) -> std::pair<Value, double> {
		Table* item_tab = c.New();
		for (const auto& [name, info] : Pairs("scripts/item.lua:877", T(GAME["PICKUPS"])))
		{
			const Value prob = Or(info["add_prob"], 0);
			// v20 precedence: (prob > 0 and health) or (ammo == stat)
			if ((N(prob) > 0 && Is(stat, "health") && info["give"] && info["give"][1]["health"]) ||
				(info["give"] && info["give"][1]["ammo"] == stat))
			{
				item_tab->Set(name, prob);
				if (R["is_start"] && info["start_prob"]) item_tab->Set(name, info["start_prob"]);
			}
		}
		if (Empty(item_tab)) return { {}, 0 };
		const Value name = KeyByProbs(c, item_tab);
		const Value info = GAME["PICKUPS"][name];
		double count = 1;
		if (info["cluster"])
		{
			const double each_qty = N(Or(info["give"][1]["health"], info["give"][1]["count"]));
			const double min_num = N(info["cluster"][1]), max_num = N(info["cluster"][2]);
			if (max_num > 9) throw std::runtime_error("Cannot handle a cluster of more than 9 for pickup " + ToString(stat) + "!");
			if (min_num * each_qty >= qty) count = min_num;
			else if (max_num * each_qty <= qty) count = max_num - N(Sel(c, 20, 1, 0));
			else count = 1 + Int(qty / each_qty);
		}
		return { info, count };
	};

	auto bonus_for_room = [&](const Value& R, const Value& stat) {
		double bonus = 0;
		const double hf = N(c.Global("HEALTH_FACTORS")[OB_CONFIG["health"]]);
		if (R["is_start"] && Is(stat, "health")) bonus = 20 * hf;
		if (R["weapons"])
			for (const auto& [_, name] : Pairs("scripts/item.lua:938", T(R["weapons"])))
			{
				const Value info = GAME["WEAPONS"][name];
				if (info["ammo"] && info["ammo"] == stat && info["bonus_ammo"])
					bonus = bonus + N(info["bonus_ammo"]) * N(c.Global("AMMO_FACTORS")[OB_CONFIG["ammo"]]);
			}
		if (PARAM["float_strength"] == Value(12)) bonus = bonus * 2;
		if (Is(stat, "health") && R["hazard_health"]) bonus = bonus + N(R["hazard_health"]) * hf;
		// UZBloom director (FASE 1.4.4): a reward after a fight (never set
		// by the classic profile)
		if (Is(stat, "health") && R["uzb_reward"]) bonus = bonus + N(R["uzb_reward"]) * hf;
		if (PARAM["bool_scale_items_with_map_size"] && PARAM["bool_scale_items_with_map_size"] == Value(1))
			bonus = bonus * (1 + N(Get(LEVEL, "map_W")) / 75);
		return bonus;
	};

	auto do_select_pickups = [&](const Value& R, Table* item_list, const Value& stat, double qty) {
		if (!(qty >= 0)) throw std::runtime_error("assertion failed: qty >= 0");
		while (qty > 0)
		{
			const auto [item, count] = decide_pickup(R, stat, qty);
			if (item)
			{
				Table* e = c.New();
				e->Set("item", item);
				e->Set("count", count);
				e->Set("random", c.Random());
				item_list->Insert(e);
			}
			if (Is(stat, "health"))
				qty = item ? qty - N(item["give"][1]["health"]) * count : 0;
			else
			{
				if (item)
				{
					Need(item["give"][1]["ammo"]);
					qty = qty - N(item["give"][1]["count"]) * count;
				}
				else
					qty = 0;
			}
		}
		return -qty;
	};

	auto select_pickups = [&](const Value& R, Table* item_list, const Value& stat, double qty) {
		if (!(qty >= 0)) throw std::runtime_error("assertion failed: qty >= 0");
		if (excess->Get(stat).IsNil()) excess->Set(stat, 0);
		qty = qty + bonus_for_room(R, stat);
		if (N(excess->Get(stat)) >= qty)
		{
			excess->Set(stat, N(excess->Get(stat)) - qty);
			return;
		}
		qty = qty - N(excess->Get(stat));
		if (!(qty > 0)) throw std::runtime_error("assertion failed: qty > 0");
		const double excess_qty = do_select_pickups(R, item_list, stat, qty);
		excess->Set(stat, N(excess->Get(stat)) + excess_qty);
	};

	for (const auto& [_, R] : Pairs("scripts/item.lua:1085", T(Get(LEVEL, "rooms"))))
	{
		if (Empty(T(GAME["PICKUPS"]))) continue;
		Table* stats = T(R["item_stats"][CL]);
		Table* item_list = c.New();
		if (R["is_secret"] && !stats->Get("health")) stats->Set("health", 1);
		for (const auto& [stat, qty0] : Pairs("scripts/item.lua:1050", stats))
		{
			double qty = N(qty0);
			if (R["is_secret"]) qty = N(R["svolume"]) * N(c.Global("SECRET_BONUS_FACTORS")[OB_CONFIG["secrets_bonus"]]);
			select_pickups(R, item_list, stat, qty);
			for (const auto& [_2, pair] : Pairs("scripts/item.lua:1061", item_list)) (void)pair; // gui.debugf
		}
		Shuffle(c, T(R["item_spots"]));
		if (R["storage_items"]) place_item_list(R, R["storage_items"]);
		LuaSort(item_list, [](const Value& A, const Value& Bv) {
			const double A_rank = N(Or(A["item"]["rank"], 0)), B_rank = N(Or(Bv["item"]["rank"], 0));
			if (A_rank != B_rank) return A_rank > B_rank;
			return (N(A["count"]) + N(A["random"])) > (N(Bv["count"]) + N(Bv["random"]));
		});
		place_item_list(R, item_list);
	}
}

// item.lua:1092
void Item_add_pickups(Context& c, Table* LEVEL)
{
	c.Print("\n--==| Item Pickups |==--\n\n");
	Item_distribute_stats(c, LEVEL);
	for (const auto& [_, R] : Pairs("scripts/item.lua:1103", T(Get(LEVEL, "rooms"))))
		T(R)->Set("item_spots", Monster_split_spots(c, R["item_spots"], 25));
	for (const auto& [CL, _] : Pairs("scripts/item.lua:1107", T(Get(LEVEL, "hmodels")))) Item_pickups_for_class(c, LEVEL, CL);
}
}
