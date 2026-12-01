// SPDX-License-Identifier: GPL-3.0-or-later
// Port of Obsidian v20 (cdb1b64d) scripts/fight.lua (Fight_Simulator),
// item.lua:443-614 (Item_simulate_battle) and monster.lua:2581-2607
// (Monster_show_stats). Copyright (C) 2006-2017 Andrew Apted, 2018-2022
// MsrSgtShooterPerson and the Obsidian team. GPL-2.0-or-later, used under the
// GPLv3 option.
#include "v20_battle.h"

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

// fight.lua:83
void Fight_Simulator(Context& c, const Value& monsters, Table* weapons, Table* stats)
{
	Table* active_mons = c.New();
	const double DEFAULT_ACCURACY = 70, DEFAULT_INFIGHT_DAMAGE = 20;
	const Value GAME = c.Global("GAME");

	auto remove_dead_mon = [&]() {
		for (size_t i = active_mons->Length(); i >= 1; --i)
			if (N(active_mons->Get(double(i))["health"]) <= 0) active_mons->Remove(i);
	};

	auto select_weapon = [&]() -> Value {
		const Value first_mon = Need(active_mons->Get(1)["info"]);
		std::vector<double> prob_tab;
		for (const auto& [_, W] : Pairs("scripts/fight.lua:108", weapons))
		{
			double prob = N(W["info"]["pref"]);
			prob = prob * N(Or(W["factor"], 1));
			if (first_mon["weap_prefs"]) prob = prob * N(Or(first_mon["weap_prefs"][W["info"]["name"]], 1));
			const double W_damage = N(W["info"]["rate"]) * N(W["info"]["damage"]);
			if (first_mon["weap_needed"] && !first_mon["weap_needed"][W["info"]["name"]]) prob = prob / 200;
			else if (first_mon["weap_min_damage"] && N(first_mon["weap_min_damage"]) > W_damage) prob = prob / 20;
			prob_tab.push_back(prob);
		}
		if (prob_tab.size() != weapons->Length()) throw std::runtime_error("assertion failed: #prob_tab == #weapons");
		const size_t index = IndexByProbs(c, prob_tab);
		return Need(weapons->Get(double(index)));
	};

	auto hurt_mon = [&](double idx, const Value& W, double damage) {
		const Value M = active_mons->Get(idx);
		if (!M) return;
		damage = damage * N(Or(W["info"]["accuracy"], DEFAULT_ACCURACY)) / 100;
		if (M["info"]["immunity"] && M["info"]["immunity"][W["info"]["name"]])
			damage = damage * (1 - N(M["info"]["immunity"][W["info"]["name"]]));
		T(M)->Set("health", N(M["health"]) - damage);
	};

	auto player_shoot = [&](const Value& W) {
		const Value info = W["info"];
		hurt_mon(1, W, N(info["damage"]));
		if (info["splash"])
			for (size_t i = 1; i <= T(info["splash"])->Length(); ++i) hurt_mon(double(1 + i), W, N(info["splash"][double(i)]));
		if (info["ammo"]) stats->Set(info["ammo"], N(Or(stats->Get(info["ammo"]), 0)) + N(Or(info["per"], 1)));
	};

	auto can_infight = [&](const Value& info1, const Value& info2) -> bool {
		const Value species1 = Or(info1["species"], info1["name"]);
		const Value species2 = Or(info2["species"], info2["name"]);
		if (species1 == species2) return info1["disloyal"].Truthy();
		const Value sheet = GAME["INFIGHT_SHEET"];
		if (sheet)
		{
			Value result = sheet["paired"][Value(ToString(species1) + "__" + ToString(species2))];
			if (!result.IsNil()) return result.Truthy();
			result = sheet["paired"][Value(ToString(species2) + "__" + ToString(species1))];
			if (!result.IsNil()) return result.Truthy();
			result = sheet["defaults"][species1];
			if (!result.IsNil()) return result.Truthy();
			result = sheet["defaults"]["ALL"];
			if (!result.IsNil()) return result.Truthy();
		}
		return true;
	};

	auto monster_infight = [&](const Value& M) {
		Table* others = c.New();
		double total_weight = 0;
		for (const auto& [_, P] : Pairs("scripts/fight.lua:216", active_mons))
		{
			if (P == M) continue;
			if (can_infight(M["info"], P["info"]))
			{
				others->Insert(P);
				total_weight = total_weight + N(P["info"]["health"]);
			}
		}
		if (Empty(others)) return;
		if (!(total_weight > 0)) throw std::runtime_error("assertion failed: total_weight > 0");
		double damage = N(Or(M["info"]["infight_damage"], DEFAULT_INFIGHT_DAMAGE));
		damage = damage * 1.5;
		for (const auto& [_, P] : Pairs("scripts/fight.lua:239", others))
		{
			const double factor = N(P["info"]["health"]) / total_weight;
			T(P)->Set("health", N(P["health"]) - damage * factor);
		}
	};

	stats->Set("health", Or(stats->Get("health"), 0));
	for (const auto& [_, M] : Pairs("scripts/fight.lua:261", T(monsters)))
	{
		Table* MON = T(Copy(c, M));
		MON->Set("health", MON->Get("info")["health"]);
		MON->Set("order", N(MON->Get("info")["health"]) + c.Random());
		active_mons->Insert(MON);
	}
	LuaSort(active_mons, [](const Value& A, const Value& Bv) { return N(A["order"]) > N(Bv["order"]); });
	for (const auto& [_, M] : Pairs("scripts/fight.lua:275", active_mons)) stats->Set("health", N(stats->Get("health")) + N(M["info"]["damage"]));
	for (const auto& [_, M] : Pairs("scripts/fight.lua:282", active_mons)) monster_infight(M);
	remove_dead_mon();
	while (active_mons->Length() > 0)
	{
		const Value W = select_weapon();
		player_shoot(W);
		remove_dead_mon();
	}
	if (stats->Get("dual_mana")) throw NotPorted("hexen mana");
}

// item.lua:443
void Item_simulate_battle(Context& c, Table* LEVEL, const Value& R)
{
	const Value GAME = c.Global("GAME");
	const Value PARAM = c.Global("PARAM");
	const Value OB_CONFIG = c.Global("OB_CONFIG");

	auto user_adjust_result = [&](Table* stats) {
		double heal_mul = N(c.Global("HEALTH_FACTORS")[OB_CONFIG["health"]]);
		double ammo_mul = N(c.Global("AMMO_FACTORS")[OB_CONFIG["ammo"]]);
		heal_mul = heal_mul * N(Or(PARAM["health_factor"], 1));
		ammo_mul = ammo_mul * N(Or(PARAM["ammo_factor"], 1));
		if (Get(LEVEL, "is_procedural_gotcha") && PARAM["bool_boss_gen"] == Value(1)) throw NotPorted("boss gen ammo");
		if (PARAM["bool_pistol_starts"] == Value(0))
		{
			const double along = Clamp(0, N(Get(LEVEL, "ep_along")) - 0.2, 0.8);
			ammo_mul = ammo_mul * (1.1 - along * 0.25);
		}
		if (PARAM["bool_scale_items_with_map_size"] && PARAM["bool_scale_items_with_map_size"] == Value(1))
		{
			heal_mul = heal_mul * (1 + N(Get(LEVEL, "map_W")) / 75);
			ammo_mul = ammo_mul * (1 + N(Get(LEVEL, "map_W")) / 75);
		}
		for (const auto& [name, qty] : Pairs("scripts/item.lua:484", stats))
			stats->Set(name, N(qty) * (Is(name, "health") ? heal_mul : ammo_mul));
	};

	auto battle_for_class = [&](const Value& CL, const Value& hmodel) {
		const Value mon_list = R["monster_list"];
		// collect_weapons
		Table* list = c.New();
		Table* seen = c.New();
		for (const auto& [name, _] : Pairs("scripts/item.lua:534", T(hmodel["weapons"])))
		{
			const Value info = Need(GAME["WEAPONS"][name]);
			const Value factor = R["zone"]["weap_palette"][name];
			if (info["pref"])
			{
				Table* e = c.New();
				e->Set("info", info);
				e->Set("factor", factor);
				list->Insert(e);
				seen->Set(name, B(true));
			}
		}
		if (PARAM["bool_pistol_starts"] == Value(0))
			for (const auto& [name, _] : Pairs("scripts/item.lua:547", T(c.Global("EPISODE")["seen_weapons"])))
				if (!seen->Get(name))
				{
					const Value info = Need(GAME["WEAPONS"][name]);
					Need(info["pref"]);
					Table* e = c.New();
					e->Set("info", info);
					e->Set("factor", 0.5);
					list->Insert(e);
				}
		if (list->Length() == 0) throw std::runtime_error("No usable weapons???");
		for (size_t i = list->Length(); i >= 1; --i)
		{
			const Value name = list->Get(double(i))["info"]["name"];
			bool upgraded = false;
			for (const auto& [_, W] : Pairs("scripts/item.lua:520", list))
				if (W["info"]["upgrades"] == name)
				{
					upgraded = true;
					break;
				}
			if (upgraded) list->Remove(i);
		}

		Table* stats = T(R["item_stats"][CL]);
		for (const auto& [_, W] : Pairs("scripts/item.lua:583", list)) (void)W; // gui.debugf
		Fight_Simulator(c, mon_list, list, stats);
		user_adjust_result(stats);
		for (const auto& [_, M] : Pairs("scripts/item.lua:508", T(mon_list)))
		{
			if (M["is_cage"]) continue;
			if (M["info"]["give"]) Player_give_stuff(c, hmodel, M["info"]["give"]);
		}
		for (const auto& [name, have_qty] : Pairs("scripts/item.lua:495", T(hmodel["stats"])))
		{
			const double need_qty = N(Or(stats->Get(name), 0));
			if (N(have_qty) > 0 && need_qty > 0)
			{
				const double min_q = std::min(N(have_qty), need_qty);
				stats->Set(name, N(stats->Get(name)) - min_q);
				T(hmodel["stats"])->Set(name, N(hmodel["stats"][name]) - min_q);
			}
		}
	};

	Need(R["monster_list"]);
	Table* item_stats = c.New();
	for (const auto& [CL, _] : Pairs("scripts/item.lua:449", T(GAME["PLAYER_MODEL"]))) item_stats->Set(CL, c.New());
	T(R)->Set("item_stats", item_stats);
	if (T(R["monster_list"])->Length() >= 1)
		for (const auto& [CL, hmodel] : Pairs("scripts/item.lua:608", T(Get(LEVEL, "hmodels")))) battle_for_class(CL, hmodel);
}

// monster.lua:2581
void Monster_show_stats(Context& c, Table* LEVEL)
{
	for (const auto& [_, count] : Pairs("scripts/monster.lua:2584", T(Get(LEVEL, "mon_stats")))) (void)count;
	c.Print(ToString(Get(LEVEL, "mon_count")) + " hostile entities detected.\n");
}
}
