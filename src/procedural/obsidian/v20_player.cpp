// SPDX-License-Identifier: GPL-3.0-or-later
// Port of Obsidian v20 (cdb1b64d) scripts/item.lua:88-440 (player model and
// weapon palettes) and monster.lua:401-555 (Monster_zone_palettes).
// Copyright (C) 2006-2017 Andrew Apted, 2018-2022 MsrSgtShooterPerson and the
// Obsidian team. GPL-2.0-or-later, used under the GPLv3 option.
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

// item.lua:88
void Player_init(Context& c, Table* LEVEL)
{
	LEVEL->Set("hmodels", DeepCopy(c, c.Global("GAME")["PLAYER_MODEL"]));
	for (const auto& [CL, hmodel] : Pairs("scripts/item.lua:91", T(Get(LEVEL, "hmodels")))) T(hmodel)->Set("class", CL);
}

// item.lua:97
void Player_give_weapon(Context& c, Table* LEVEL, const Value& weapon, const Value& only_CL)
{
	c.Print("Giving weapon: " + ToString(weapon) + "\n");
	for (const auto& [CL, hmodel] : Pairs("scripts/item.lua:100", T(Get(LEVEL, "hmodels"))))
		if (!only_CL || only_CL == CL) T(hmodel["weapons"])->Set(weapon, 1);
}

// item.lua:119
void Player_give_map_stuff(Context& c, Table* LEVEL)
{
	(void)c;
	// v20 passes wrong arguments here (and uses a nil global LEVEL)
	if (Get(LEVEL, "assume_weapons")) throw NotPorted("Player_give_map_stuff with assume_weapons");
}

// item.lua:174
void Player_give_stuff(Context& c, const Value& hmodel, const Value& give_list)
{
	(void)c;
	for (const auto& [_, give] : Pairs("scripts/item.lua:175", T(give_list)))
	{
		Table* stats = T(hmodel["stats"]);
		if (give["health"]) stats->Set("health", N(stats->Get("health")) + N(give["health"]));
		else if (give["ammo"]) stats->Set(give["ammo"], N(Or(stats->Get(give["ammo"]), 0)) + N(give["count"]));
		else if (give["weapon"]) T(hmodel["weapons"])->Set(give["weapon"], 1);
		else throw std::runtime_error("Bad give item : not health, ammo or weapon");
	}
}

// item.lua:133
void Player_give_room_stuff(Context& c, Table* LEVEL, const Value& R)
{
	const Value GAME = c.Global("GAME");
	for (const auto& [_, name] : Pairs("scripts/item.lua:135", T(R["weapons"])))
	{
		Player_give_weapon(c, LEVEL, name, {});
		const Value weap = GAME["WEAPONS"][name];
		if (weap && weap["give"])
			for (const auto& [CL, hmodel] : Pairs("scripts/item.lua:140", T(Get(LEVEL, "hmodels")))) Player_give_stuff(c, hmodel, weap["give"]);
		T(c.Global("EPISODE")["seen_weapons"])->Set(name, 1);
	}
	// v20: tests R.is_secrets (a typo), which is never set
	for (const auto& [_, name] : Pairs("scripts/item.lua:150", T(R["items"])))
	{
		const Value info = Or(GAME["NICE_ITEMS"][name], GAME["PICKUPS"][name]);
		if (info && info["give"])
			for (const auto& [CL, hmodel] : Pairs("scripts/item.lua:153", T(Get(LEVEL, "hmodels")))) Player_give_stuff(c, hmodel, info["give"]);
	}
	if (R["storage_items"])
		for (const auto& [_, pair] : Pairs("scripts/item.lua:162", T(R["storage_items"])))
		{
			const Value info = Need(pair["item"]);
			if (info["give"])
				for (const auto& [CL, hmodel] : Pairs("scripts/item.lua:165", T(Get(LEVEL, "hmodels")))) Player_give_stuff(c, hmodel, info["give"]);
		}
}

// item.lua:199
double Player_firepower(Context& c, Table* LEVEL)
{
	const Value WEAPONS = c.Global("GAME")["WEAPONS"];
	double fp_total = 0, class_num = 0;
	for (const auto& [CL, hmodel] : Pairs("scripts/item.lua:250", T(Get(LEVEL, "hmodels"))))
	{
		double firepower = 0, divisor = 0;
		for (const auto& [weapon, _] : Pairs("scripts/item.lua:212", T(hmodel["weapons"])))
		{
			const Value info = WEAPONS[weapon];
			if (!info) throw std::runtime_error("Missing weapon info for: " + ToString(weapon));
			double dm = N(info["damage"]) * N(info["rate"]);
			if (info["splash"]) dm = dm + N(info["splash"][1]);
			if (Is(info["attack"], "melee")) dm = dm / 3.0;
			else if (Is(info["attack"], "missile")) dm = dm / 1.3;
			const double pref = N(Or(info["pref"], 1));
			firepower = firepower + dm * pref;
			divisor = divisor + pref;
		}
		if (divisor == 0) throw std::runtime_error("Player_firepower: no weapons???");
		fp_total = fp_total + firepower / divisor;
		class_num = class_num + 1;
	}
	if (!(class_num > 0)) throw std::runtime_error("assertion failed: class_num > 0");
	return fp_total / class_num;
}

// item.lua:261
bool Player_has_weapon(Context& c, Table* LEVEL, const Value& weap_needed)
{
	(void)c;
	for (const auto& [CL, hmodel] : Pairs("scripts/item.lua:276", T(Get(LEVEL, "hmodels"))))
	{
		bool has = false;
		for (const auto& [name, _] : Pairs("scripts/item.lua:264", T(hmodel["weapons"])))
			if (weap_needed[name])
			{
				has = true;
				break;
			}
		if (!has) return false;
	}
	return true;
}

// item.lua:286
double Player_max_damage(Context& c, Table* LEVEL)
{
	double result = 5;
	for (const auto& [name, info] : Pairs("scripts/item.lua:289", T(c.Global("GAME")["WEAPONS"])))
	{
		const double W_damage = N(info["rate"]) * N(info["damage"]);
		if (W_damage > result)
		{
			Table* need = c.New();
			need->Set(name, 1);
			if (Player_has_weapon(c, LEVEL, need)) result = W_damage;
		}
	}
	return result;
}

// item.lua:301
Table* Player_find_initial_weapons(Context& c, Table* LEVEL)
{
	Table* list = c.New();
	for (const auto& [CL, hmodel] : Pairs("scripts/item.lua:305", T(Get(LEVEL, "hmodels"))))
		for (const auto& [name, _] : Pairs("scripts/item.lua:306", T(hmodel["weapons"]))) list->Set(name, 1);
	return list;
}

// item.lua:326
void Player_weapon_palettes(Context& c, Table* LEVEL)
{
	const double Middle = 1.00, High = 2.20, Highest = 4.80, Low = 0.44, Lowest = 0.21;
	const Value THEME = c.Global("THEME");

	auto decide_quantities = [&](double total) {
		Table* list = c.New();
		const double num_low = Int(total / 2 + c.Random());
		const double num_high = total - num_low;
		for (double i = 1; i <= num_low; ++i) list->Insert(Low);
		for (double i = 1; i <= num_high; ++i) list->Insert(High);
		if (total >= 2)
		{
			const double num_very = Int(total / 6 + c.Random());
			for (double i = 1; i <= num_very; ++i) list->Insert(Lowest);
			for (double i = 1; i <= num_very; ++i) list->Insert(Highest);
		}
		if (!(double(list->Length()) >= total)) throw std::runtime_error("assertion failed: #list >= total");
		Shuffle(c, list);
		return list;
	};

	auto apply_pref_table = [&](Table* pal, const Value& prefs) {
		if (!prefs) return;
		for (const auto& [name, factor] : Pairs("scripts/item.lua:371", T(prefs)))
			if (pal->Get(name)) pal->Set(name, N(pal->Get(name)) * N(factor));
	};

	auto gen_palette = [&](Table* got) -> Table* {
		double total = double(Size(got));
		if (total < 2) return c.New();
		Table* pal = c.New();
		double normal_num = Int(total / 3 + c.Random());
		if (normal_num < 1) normal_num = 1;
		Table* got_weaps = T(Copy(c, got));
		for (double n = 1; n <= normal_num; ++n)
		{
			const Value name = KeyByProbs(c, got_weaps);
			pal->Set(name, Middle);
			got_weaps->Set(name, {});
		}
		total = total - normal_num;
		Table* quants = decide_quantities(total);
		for (const auto& [name, _] : Pairs("scripts/item.lua:404", got_weaps)) pal->Set(name, quants->Remove(1));
		apply_pref_table(pal, Get(LEVEL, "weap_prefs"));
		apply_pref_table(pal, THEME["weap_prefs"]);
		return pal;
	};

	Table* got_weaps = c.New();
	for (const auto& [_, Z] : Pairs("scripts/item.lua:429", T(Get(LEVEL, "zones"))))
	{
		for (const auto& [_2, R] : Pairs("scripts/item.lua:317", T(Z["rooms"])))
			for (const auto& [_3, name] : Pairs("scripts/item.lua:318", T(R["weapons"]))) got_weaps->Set(name, 1);
		T(Z)->Set("weap_palette", gen_palette(got_weaps));
		for (const auto& [_2, qty] : Pairs("scripts/item.lua:417", T(Z["weap_palette"]))) (void)qty; // dump_palette
	}
}

// monster.lua:401
void Monster_zone_palettes(Context& c, Table* LEVEL)
{
	const Value GAME = c.Global("GAME");
	const Value PARAM = c.Global("PARAM");

	auto palette_toughness = [&](Table* pal) {
		double total = 0;
		const double size = double(Size(pal));
		for (const auto& [mon, qty] : Pairs("scripts/monster.lua:424", pal))
		{
			if (N(qty) <= 0) continue;
			const Value info = Need(GAME["MONSTERS"][mon]);
			total = total + N(info["damage"]) * N(qty);
		}
		if (size == 0) return c.Random();
		return (total / size) * 10 + c.Random();
	};

	auto gen_quantity_set = [&](double total) {
		std::array<double, 4> quants{};
		double skip_perc = N(Pick(c, T(Or(PARAM["skip_monsters"], c.List({ 25 })))));
		if (T(Get(LEVEL, "zones"))->Length() == 1 && N(Get(LEVEL, "monster_level")) < 5) skip_perc = skip_perc / 2;
		quants[0] = Int(total * skip_perc / 100 + c.Random() * 0.7);
		total = total - quants[0];
		// Lua evaluates left to right; C++ leaves the order of the operands of
		// "+" unspecified, so the two draws are sequenced explicitly.
		const double r2 = Range(c, 0.3, 0.7);
		quants[2] = Int(total * r2 + c.Random());
		total = total - quants[2];
		const double r1 = Range(c, 0.3, 0.7);
		quants[1] = Int(total * r1 + c.Random());
		total = total - quants[1];
		quants[3] = total;
		if (!(total >= 0)) throw std::runtime_error("assertion failed: total >= 0");
		return quants;
	};

	static const double QUANT_VALUES[] = { 0.0, 0.4, 1.0, 2.2 };

	auto pick_quant = [&](std::array<double, 4>& quants) {
		if (!(quants[0] + quants[1] + quants[2] + quants[3] > 0)) throw std::runtime_error("assertion failed: quants > 0");
		int idx;
		do idx = int(Irange(c, 0, 3));
		while (!(quants[size_t(idx)] > 0));
		quants[size_t(idx)] = quants[size_t(idx)] - 1;
		return QUANT_VALUES[idx];
	};

	auto generate_palette = [&](const Value& base_pal) -> Table* {
		const double total = double(Size(T(base_pal)));
		if (total <= 1) return T(Copy(c, base_pal));
		Table* pal = c.New();
		auto quants = gen_quantity_set(total);
		do
		{
			for (const auto& [mon, _] : Pairs("scripts/monster.lua:500", T(base_pal)))
			{
				const double qty = pick_quant(quants);
				if (qty > 0)
				{
					const Value skip = GAME["MONSTERS"][mon]["skip_prob"];
					if (skip)
					{
						if (Odds(c, N(skip))) pal->Set(mon, 0);
					}
					else
						pal->Set(mon, qty);
				}
			}
		} while (Empty(pal));
		return pal;
	};

	struct ZonePal
	{
		Table* pal;
		double tough;
	};
	Table* zone_pals = c.New();
	const size_t nz = T(Get(LEVEL, "zones"))->Length();
	for (size_t i = 1; i <= nz; ++i)
	{
		Table* pal = generate_palette(Get(LEVEL, "global_pal"));
		const double tough = palette_toughness(pal);
		Table* zp = c.New();
		zp->Set("pal", pal);
		zp->Set("tough", tough);
		zone_pals->Set(double(i), zp);
	}
	LuaSort(zone_pals, [](const Value& A, const Value& Bv) { return N(A["tough"]) < N(Bv["tough"]); });
	for (size_t i = 1; i <= nz; ++i)
	{
		const Value Z = Get(LEVEL, "zones")[double(i)];
		T(Z)->Set("mon_palette", zone_pals->Get(double(i))["pal"]);
		Table* pal = T(Z["mon_palette"]);
		for (const auto& [mon, qty] : Pairs("scripts/monster.lua:521", pal)) (void)qty; // dump_palette
		palette_toughness(pal); // dump_palette's TOUGHNESS line
	}
}

// monster.lua:2610
void Monster_make_battles(Context& c, Table* LEVEL, const Value& SEEDS)
{
	c.Print("\n--==| Make Battles |==--\n\n");
	Player_init(c, LEVEL);
	c.Reached("Player_init(LEVEL)");
	Player_give_map_stuff(c, LEVEL);
	Player_weapon_palettes(c, LEVEL);
	c.Reached("Player_weapon_palettes(LEVEL)");
	Monster_zone_palettes(c, LEVEL);
	c.Reached("Monster_zone_palettes(LEVEL)");

	for (const auto& [_, R] : Pairs("scripts/monster.lua:2627", T(Get(LEVEL, "rooms"))))
	{
		Player_give_room_stuff(c, LEVEL, R);
		c.Reached("Player_give_room_stuff(LEVEL, R)");
		Monster_collect_big_spots(c, R);
		c.Reached("Monster_collect_big_spots(R)");
		Monster_visibility(c, R);
		c.Reached("Monster_visibility(R)");
		Monster_fill_room(c, LEVEL, R, SEEDS);
		c.Reached("Monster_fill_room(LEVEL, R, SEEDS)");
		Item_simulate_battle(c, LEVEL, R);
		c.Reached("Item_simulate_battle(LEVEL, R)");
	}
	Monster_show_stats(c, LEVEL);
}
}
