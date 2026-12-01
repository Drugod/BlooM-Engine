// SPDX-License-Identifier: GPL-3.0-or-later
// Port of Obsidian v20 (cdb1b64d) scripts/level.lua:141-1875: map sizes,
// episode names and specials, monster, boss, weapon and item planning
// (Episode_plan_game). Copyright (C) 2006-2017 Andrew Apted, 2018-2022
// MsrSgtShooterPerson and the Obsidian team. GPL-2.0-or-later, used under
// the GPLv3 option.
#include "v20_prepare.h"

#include "v20_level.h"

#include <algorithm>
#include <cmath>
#include <stdexcept>

namespace BloomProc::Obsidian::V20
{
namespace
{
Table* T(const Value& v) { return v.AsTable(); }
double N(const Value& v) { return v.AsNumber(); }
bool Is(const Value& v, std::string_view text) { return v.IsString() && v.AsString() == text; }
void Assert(bool ok)
{
	if (!ok) throw std::runtime_error("assertion failed!");
}
// Lua "a == b" where b is a number literal
bool EqNum(const Value& v, double n) { return v.IsNumber() && v.AsNumber() == n; }
// tonumber(x) of a string option
double ToNumber(const Value& v)
{
	if (v.IsNumber()) return v.AsNumber();
	if (v.IsString()) return std::stod(v.AsString());
	throw std::runtime_error("tonumber: not a number");
}
// value or fallback ("x or y")
Value Or(const Value& v, const Value& fallback) { return v ? v : fallback; }
}

// level.lua:141
std::pair<double, double> Level_determine_map_size(Context& c, Table* LEV)
{
	const Value PARAM = c.Global("PARAM"), OB_CONFIG = c.Global("OB_CONFIG");
	Value ob_size = PARAM["float_size"];

	Value W;
	if (LEV->Get("custom_size"))
	{
		ob_size = LEV->Get("custom_size");
		W = ob_size;
		goto customsize;
	}

	if (LEV->Get("custom_w"))
	{
		if (LEV->Get("custom_h")) return { N(LEV->Get("custom_w")), N(LEV->Get("custom_h")) };
		ob_size = LEV->Get("custom_size");
		W = ob_size;
		goto customsize;
	}

	// there is no real "progression" when making a single level.
	// hence use the average size instead.
	if (Is(OB_CONFIG["length"], "single"))
	{
		if (Is(ob_size, "Episodic") || Is(ob_size, "Progressive")) ob_size = 36;
	}

	// Mix It Up --
	if (Is(ob_size, "Mix It Up"))
	{
		double result_skew = 1.0;
		const double low = N(Or(PARAM["float_level_lower_bound"], 10));
		const double high = N(Or(PARAM["float_level_upper_bound"], 75));

		if (OB_CONFIG["level_size_bias"])
		{
			if (Is(OB_CONFIG["level_size_bias"], "small"))
				result_skew = .80;
			else if (Is(OB_CONFIG["level_size_bias"], "large"))
				result_skew = 1.20;
		}

		ob_size = Clamp(low, Int(Irange(c, low, high) * result_skew), high);
	}

	if (Is(ob_size, "Episodic") || Is(ob_size, "Progressive"))
	{
		// Progressive --
		double ramp_factor = 0.66;
		if (OB_CONFIG["level_size_ramp_factor"]) ramp_factor = ToNumber(OB_CONFIG["level_size_ramp_factor"]);

		double along = std::pow(N(LEV->Get("game_along")), ramp_factor);
		if (Is(ob_size, "Episodic")) along = N(LEV->Get("ep_along"));
		along = Clamp(0, along, 1);

		const double def_small = N(Or(PARAM["float_level_lower_bound"], 30));
		const double def_large = N(PARAM["float_level_upper_bound"]) - def_small;

		W = Int(def_small + along * def_large);
	}
	else
	{
		// Single Size --
		W = ob_size;
	}

customsize:
	if (!W) throw std::runtime_error("Invalid value for size : " + ToString(ob_size));

	double w = ToNumber(W);
	// Try to prevent grower failures with Micro levels
	if (LEV->Get("is_nature")) w = std::max(w, 16.0);

	c.Print("Initial size for " + LEV->Get("name").AsString() + ": " + NumberText(w) + "\n");

	const double H = 1 + Int(w * 0.8);
	return { w, H };
}

// level.lua:255
void Episode_determine_map_sizes(Context& c)
{
	const Value PARAM = c.Global("PARAM"), GAME = c.Global("GAME");
	for (const auto& [_, levv] : Pairs("scripts/level.lua:256", T(GAME["levels"])))
	{
		Table* LEV = T(levv);
		auto [W, H] = Level_determine_map_size(c, LEV);

		if (LEV->Get("is_procedural_gotcha") == Value::Boolean(true))
		{
			W = 26; // defualt for proc gotchas
			if (PARAM["gotcha_map_size"]) W = N(c.Global("PROC_GOTCHA_MAP_SIZES")[PARAM["gotcha_map_size"]]);
			if (EqNum(PARAM["bool_boss_gen"], 1)) W = 16;
			H = W;
		}

		Assert(W + 4 <= N(c.Global("SEED_W")));
		Assert(H + 4 <= N(c.Global("SEED_H")));

		LEV->Set("map_W", W);
		LEV->Set("map_H", H);

		// part of the experimental size multiplier experiments
		LEV->Set("size_multiplier", 1);
		LEV->Set("area_multiplier", 1);
		LEV->Set("size_consistency", "normal");

		const Value rsm = PARAM["room_size_multiplier"];
		if (rsm && !Is(rsm, "vanilla") && !Is(rsm, "mixed")) LEV->Set("size_multiplier", ToNumber(rsm));

		const Value ram = PARAM["room_area_multiplier"];
		if (ram && !Is(ram, "vanilla") && !Is(ram, "mixed")) LEV->Set("area_multiplier", ToNumber(ram));

		if (PARAM["room_size_mix_type"] && Is(rsm, "mixed"))
			LEV->Set("size_multiplier", KeyByProbs(c, T(c.Global("ROOM_SIZE_MULTIPLIER_MIXED_PROBS")[PARAM["room_size_mix_type"]])));

		if (PARAM["room_area_mix_type"] && Is(ram, "mixed"))
			LEV->Set("area_multiplier", KeyByProbs(c, T(c.Global("ROOM_AREA_MULTIPLIER_MIXED_PROBS")[PARAM["room_area_mix_type"]])));

		if (PARAM["room_size_consistency"])
		{
			if (Is(PARAM["room_size_consistency"], "mixed"))
				LEV->Set("size_consistency", KeyByProbs(c, T(c.Global("SIZE_CONSISTENCY_MIXED_PROBS"))));
			else
				LEV->Set("size_consistency", PARAM["room_size_consistency"]);
		}

		c.Print("size_multiplier: " + ToString(LEV->Get("size_multiplier")) + "\n" + "area_multiplier: " + ToString(LEV->Get("area_multiplier")) +
				"\n" + "size_consistency: " + ToString(LEV->Get("size_consistency")) + "\n\n");
	}
}

// level.lua:320
void Episode_pick_names(Context& c)
{
	Table* GAME = T(c.Global("GAME"));
	// game name (for title screen)
	if (!GAME->Get("title")) GAME->Set("title", Naming_grab_one(c, "TITLE"));
	if (!GAME->Get("sub_title")) GAME->Set("sub_title", Naming_grab_one(c, "SUB_TITLE"));

	c.Print("Game title: " + ToString(GAME->Get("title")) + "\n\n");
	c.Print("Game sub-title: " + ToString(GAME->Get("sub_title")) + "\n\n");

	for (const auto& [index, epiv] : Pairs("scripts/level.lua:335", T(GAME->Get("episodes"))))
	{
		Table* EPI = T(epiv);
		// only generate names for used episodes
		if (Empty(T(EPI->Get("levels")))) continue;

		EPI->Set("description", Naming_grab_one(c, "EPISODE"));

		c.Print("Episode " + ToString(index) + " title: " + ToString(EPI->Get("description")) + "\n\n");
	}
}

// level.lua:348
void Episode_decide_specials(Context& c)
{
	const Value GAME = c.Global("GAME");
	for (const auto& [_, EPI] : Pairs("scripts/level.lua:353", T(GAME["episodes"])))
	{
		// TODO
	}

	// dump the results
	// v20: "local count = 0," also evaluates the following gui.printf
	double count = 0;
	c.Print("\nSpecial levels:\n");

	for (const auto& [_, LEV] : Pairs("scripts/level.lua:363", T(GAME["levels"])))
	{
		if (LEV["special"])
		{
			c.Print("  " + ToString(LEV["name"]) + " : " + ToString(LEV["special"]) + "\n");
			count = count + 1;
		}
	}

	if (count == 0) c.Print("  none\n");
}

// level.lua:377
void Episode_plan_monsters(Context& c)
{
	const Value GAME = c.Global("GAME"), PARAM = c.Global("PARAM"), OB_CONFIG = c.Global("OB_CONFIG");
	Table* MONSTERS = T(GAME["MONSTERS"]);

	Table* used_types = c.New();
	Table* used_bosses = c.New();
	Table* used_guards = c.New();

	double BOSS_AHEAD = 2.2;

	auto default_level = [](const Value& info) -> double {
		const double hp = N(info["health"]);
		if (hp < 45) return 1;
		if (hp < 130) return 3;
		if (hp < 450) return 5;
		return 7;
	};

	auto init_monsters = [&]() {
		for (const auto& [name, infov] : Pairs("scripts/level.lua:407", MONSTERS))
		{
			Table* info = T(infov);
			if (!info->Get("id")) throw std::runtime_error("Monster '" + ToString(name) + "' lacks an id field");

			// default probability
			if (!Index(info, "prob") && !Index(info, "replaces")) info->Set("prob", 50);

			// default level
			if (!Index(info, "level")) info->Set("level", default_level(infov));
		}
	};

	auto calc_monster_level = [&](Table* LEV) {
		const Value mon_strength = PARAM["float_strength"];

		if (EqNum(mon_strength, 12))
		{
			LEV->Set("monster_level", mon_strength);
			return;
		}

		double mon_along = N(LEV->Get("game_along"));

		const Value ramp_up = PARAM["float_ramp_up"];

		// this is for Doom 1 / Ultimate Doom / Heretic
		if (PARAM["episodic_monsters"] || Is(ramp_up, "Episodic")) mon_along = (N(LEV->Get("ep_along")) + N(LEV->Get("game_along"))) / 2;

		if (LEV->Get("is_secret"))
			// secret levels are easier
			mon_along = mon_along * 0.75;
		else if (Is(OB_CONFIG["length"], "single"))
			// for single level, use skew to occasionally make extremes
			mon_along = Skew(c, 0.6, 0.3);
		else if (Is(OB_CONFIG["length"], "game"))
			// reach peak strength about 2/3rds along
			mon_along = mon_along * 1.7;

		Assert(mon_along >= 0);

		double factor;
		if (!Is(ramp_up, "Episodic"))
			factor = N(ramp_up);
		else
			factor = 1.0;

		mon_along = mon_along * factor;

		// New adjustments for Monster Strength slider...may need to tune
		mon_along = mon_along + (N(mon_strength) / 10);

		mon_along = 1.0 + N(Or(PARAM["mon_along_factor"], 8.0)) * mon_along;

		// add some randomness
		mon_along = mon_along + 0.7 * std::pow(c.Random(), 2);

		if (LEV->Get("is_procedural_gotcha"))
		{
			double gotcha_strength = 2;

			if (EqNum(PARAM["bool_boss_gen"], 1))
			{
				const Value r = PARAM["boss_gen_reinforce"];
				if (Is(r, "weaker"))
					gotcha_strength = std::max(8.0, mon_along * 0.9) * -1;
				else if (Is(r, "default"))
					gotcha_strength = std::max(4.0, mon_along * 0.75) * -1;
				else if (Is(r, "harder"))
					gotcha_strength = std::max(2.0, mon_along * 0.5) * -1;
				else if (Is(r, "tougher"))
					gotcha_strength = 2;
				else if (Is(r, "nightmare"))
					gotcha_strength = 16;
			}
			else if (PARAM["float_gotcha_strength"])
				gotcha_strength = N(PARAM["float_gotcha_strength"]);

			LEV->Set("monster_level", mon_along + gotcha_strength);
			if (N(LEV->Get("monster_level")) < 1) LEV->Set("monster_level", 1);
		}
		else
		{
			// used by standard levels
			LEV->Set("monster_level", mon_along);
		}
	};

	auto check_theme = [&](Table* LEV, const Value& info) -> bool {
		// if no theme specified, monster is usable in all themes
		if (!info["theme"]) return true;
		// anything goes in CRAZY mode
		if (EqNum(PARAM["float_strength"], 12)) return true;
		return info["theme"] == LEV->Get("theme_name");
	};

	auto is_monster_usable = [&](Table* LEV, const Value&, const Value& info) -> bool {
		if (!info["prob"] || N(info["prob"]) <= 0) return false;

		if (N(info["level"]) > N(LEV->Get("monster_level")) + N(Or(c.Global("MONSTER_KIND_JUMPSTART_LEVELS")[OB_CONFIG["mon_variety_jumpstart"]], 0)))
			return false;

		if (info["weap_min_damage"] && N(info["weap_min_damage"]) > N(LEV->Get("weap_max_damage"))) return false;

		if (!check_theme(LEV, info)) return false;

		return true;
	};

	auto mark_new_monsters = [&]() {
		// for each level, determine what monsters can be used, and also
		// which ones are NEW for that level.
		Table* seen_monsters = c.New();

		for (const auto& [_, levv] : Pairs("scripts/level.lua:543", T(GAME["levels"])))
		{
			Table* LEV = T(levv);
			LEV->Set("new_monsters", c.New());

			if (!(LEV->Get("prebuilt") || LEV->Get("is_secret")))
			{
				for (const auto& [mon, info] : Pairs("scripts/level.lua:547", MONSTERS))
				{
					if (!seen_monsters->Get(mon) && is_monster_usable(LEV, mon, info))
					{
						T(LEV->Get("new_monsters"))->Insert(mon);
						seen_monsters->Set(mon, Value::Boolean(true));
					}
				}
			}

			LEV->Set("seen_monsters", Copy(c, seen_monsters));
		}
	};

	auto pick_single_for_level = [&](Table* LEV) {
		Table* tab = c.New();
		Table* episode = T(LEV->Get("episode"));

		if (!episode->Get("single_mons")) episode->Set("single_mons", c.New());

		for (const auto& [name, _] : Pairs("scripts/level.lua:567", T(LEV->Get("seen_monsters"))))
		{
			const Value info = MONSTERS->Get(name);
			tab->Set(name, info["prob"]);

			// prefer monsters which have not been used before
			if (T(episode->Get("single_mons"))->Get(name)) tab->Set(name, N(tab->Get(name)) / 100);
		}

		if (Empty(tab)) return;

		const Value name = KeyByProbs(c, tab);
		T(LEV->Get("global_pal"))->Set(name, 1);

		// mark it as used
		T(episode->Get("single_mons"))->Set(name, 1);
	};

	auto pick_global_palette = [&](Table* LEV) {
		LEV->Set("global_pal", c.New());
		Table* global_pal = T(LEV->Get("global_pal"));

		// only one kind of monster in this level?
		if (Is(c.Global("STYLE")["mon_variety"], "none"))
		{
			pick_single_for_level(LEV);
			return;
		}

		for (const auto& [name, _] : Pairs("scripts/level.lua:606", T(LEV->Get("seen_monsters"))))
		{
			const Value info = MONSTERS->Get(name);
			const Value bossesnormal = OB_CONFIG["bossesnormal"];
			if (!info["boss_type"] || EqNum(PARAM["float_strength"], 12) || LEV->Get("is_procedural_gotcha"))
				global_pal->Set(name, 1);
			else if (info["boss_type"] && !Is(bossesnormal, "no"))
			{
				if (Is(info["boss_type"], "minor"))
					global_pal->Set(name, 1);
				else if (Is(info["boss_type"], "nasty"))
				{
					if (Is(bossesnormal, "nasty") || Is(bossesnormal, "all")) global_pal->Set(name, 1);
				}
				else if (Is(info["boss_type"], "tough") && Is(bossesnormal, "all"))
					global_pal->Set(name, 1);
			}
		}

		// actually skip some monsters (esp. when # is high)
		LEV->Set("skip_monsters", c.New());

		double skip_num = (double(Size(global_pal)) - 9) / 6;

		skip_num = RandInt(c, skip_num + N(LEV->Get("game_along")) + 0.02);

		// MSSP: Sometimes, *don't* skip monsters later on in the map
		if (N(LEV->Get("game_along")) > 0.5)
		{
			if (Odds(c, 50 * (N(LEV->Get("game_along")) + 0.25))) skip_num = Irange(c, 0, skip_num);
		}

		for (double i = 1; i <= skip_num; ++i)
		{
			const Value mon = KeyByProbs(c, global_pal);
			global_pal->Set(mon, Value{});
			T(LEV->Get("skip_monsters"))->Insert(mon);
		}

		// v20: 'mon' below is the undefined global (the loop variable is out of
		// scope), so monster_prefs[nil] is nil and nothing is removed.
	};

	auto is_boss_usable = [&](Table* LEV, const Value&, const Value& info) -> bool {
		if (LEV->Get("is_procedural_gotcha")) return true;
		if (N(info["prob"]) <= 0) return false;
		if (EqNum(info["boss_prob"], 0)) return false;
		if (N(info["level"]) > N(LEV->Get("monster_level")) + BOSS_AHEAD) return false;
		if (info["weap_min_damage"] && N(info["weap_min_damage"]) > N(LEV->Get("weap_max_damage"))) return false;
		return true;
	};

	auto collect_usable_bosses = [&](Table* LEV, const std::string& what) -> Table* {
		Table* tab = c.New();
		const Value theme = LEV->Get("theme");

		for (const auto& [name, info] : Pairs("scripts/level.lua:676", MONSTERS))
		{
			if (theme["monster_prefs"] && theme["monster_prefs"][name] && EqNum(theme["monster_prefs"][name], 0)) continue;
			if (LEV->Get("is_procedural_gotcha") && EqNum(PARAM["bool_boss_gen"], 1))
				throw NotPorted("Episode_plan_monsters: procedural gotcha boss generator");
			if (Is(info["boss_type"], what) && is_boss_usable(LEV, name, info)) tab->Set(name, Or(info["boss_prob"], 50));
		}

		return tab;
	};

	auto prob_for_guard = [&](Table* LEV, const Value& info) -> double {
		if (!info["prob"] || N(info["prob"]) <= 0) return 0;

		// simply too weak
		if (N(info["health"]) < 45) return 0;

		if (info["weap_min_damage"] && N(info["weap_min_damage"]) > N(LEV->Get("weap_max_damage"))) return 0;

		if (N(info["level"]) > N(LEV->Get("monster_level")) + BOSS_AHEAD) return 0;

		// ignore theme-specific monsters (SS NAZI)
		if (info["theme"]) return 0;

		// already used on this map?
		if (T(LEV->Get("seen_guards"))->Get(info["name"])) return 0;

		double prob = N(Or(info["damage"], 1));

		if (Is(OB_CONFIG["bosses"], "easier"))
			prob = std::pow(prob, 0.3);
		else if (Is(OB_CONFIG["bosses"], "harder"))
			prob = std::pow(prob, 1.2);
		else
			prob = std::pow(prob, 0.6);

		if (T(LEV->Get("seen_monsters"))->Get(info["name"]))
			prob = prob / 10;
		else if (!used_guards->Get(info["name"]))
			prob = prob * 5;

		return prob;
	};

	auto collect_usable_guards = [&](Table* LEV) -> Table* {
		Table* tab = c.New();
		const Value theme = LEV->Get("theme");

		for (const auto& [name, info] : Pairs("scripts/level.lua:791", MONSTERS))
		{
			// skip the real boss monsters
			if (info["boss_type"])
			{
				const Value bossesnormal = OB_CONFIG["bossesnormal"];
				if (Is(bossesnormal, "no")) continue;
				else if (Is(info["boss_type"], "nasty") && Is(bossesnormal, "minor"))
					continue;
				else if (Is(info["boss_type"], "tough") && !Is(bossesnormal, "all"))
					continue;
			}

			if (theme["monster_prefs"] && theme["monster_prefs"][name] && EqNum(theme["monster_prefs"][name], 0)) continue;

			const double prob = prob_for_guard(LEV, info);
			if (prob > 0) tab->Set(name, prob);
		}

		return tab;
	};

	auto count_boss_type = [&](Table* LEV, const std::string& what) -> double { return double(Size(collect_usable_bosses(LEV, what))); };

	auto pick_boss_quotas = [&](Table* LEV) {
		const double c_minor = count_boss_type(LEV, "minor");
		const double c_nasty = count_boss_type(LEV, "nasty");
		const double c_tough = count_boss_type(LEV, "tough");

		const Value uf = c.Global("BOSS_FACTORS")[OB_CONFIG["bosses"]];
		Assert(bool(uf));
		const double user_factor = N(uf);
		Table* quotas = T(LEV->Get("boss_quotas"));
		const double game_along = N(LEV->Get("game_along"));

		// Tough quota
		double prob1 = 0;

		if (LEV->Get("dist_to_end"))
		{
			const double factor = c_tough < 2 ? 40 : 20;
			prob1 = 100 - (N(LEV->Get("dist_to_end")) - 1) * factor;
			prob1 = prob1 * user_factor;
		}

		if (c_tough > 0 && Odds(c, prob1))
		{
			quotas->Set("tough", 1);
			prob1 = prob1 * game_along * user_factor;
			if (Odds(c, prob1) && used_types->Get("tough")) quotas->Set("tough", 2);
		}

		if (N(quotas->Get("tough")) > 0) used_types->Set("tough", Value::Boolean(true));

		// Nasty quota
		double prob2 = c_nasty < 2 ? 25 : 40;
		if (EqNum(LEV->Get("dist_to_end"), 2)) prob2 = 90;
		prob2 = prob2 * user_factor;

		if (c_nasty > 0 && Odds(c, prob2))
		{
			quotas->Set("nasty", 1);
			prob2 = prob2 * game_along * user_factor;
			if (Odds(c, prob2) && used_types->Get("nasty")) quotas->Set("nasty", 2);
		}

		if (N(quotas->Get("nasty")) > 0) used_types->Set("nasty", Value::Boolean(true));

		// Minor quota
		double prob3 = c_minor < 2 ? 40 : 70;
		if (EqNum(LEV->Get("dist_to_end"), 3)) prob3 = 99;
		prob3 = prob3 * user_factor;

		if (c_minor > 0 && Odds(c, prob3))
		{
			quotas->Set("minor", 1);
			prob3 = prob3 * game_along * user_factor;
			if (Odds(c, prob3) && used_types->Get("minor")) quotas->Set("minor", 2);
		}

		if (N(quotas->Get("minor")) > 0) used_types->Set("minor", Value::Boolean(true));

		// Guard quota
		const double total = N(quotas->Get("tough")) + N(quotas->Get("nasty")) + N(quotas->Get("minor"));
		quotas->Set("guard", Clamp(2, 4 - total, 4));
	};

	auto quantity_factor = [&]() -> double {
		double factor = N(Or(c.Global("MONSTER_QUANTITIES")[OB_CONFIG["mons"]], 1));
		if (factor > 1) factor = (factor + 1) / 2;
		return factor;
	};

	auto create_fight = [&](Table* LEV, const std::string& boss_type, double along) -> bool {
		Table* bosses = collect_usable_bosses(LEV, boss_type);
		if (Empty(bosses)) return false;

		const Value mon = KeyByProbs(c, bosses);
		const Value info = MONSTERS->Get(mon);

		// select how many
		double count = 1 + N(LEV->Get("game_along"));
		if (boss_type != "tough") count = std::pow(count, 1.5);

		count = count * quantity_factor();

		if (Is(OB_CONFIG["bosses"], "easier")) count = count / 1.6;
		if (Is(OB_CONFIG["bosses"], "harder")) count = count * 1.6;

		count = RandInt(c, count);

		if (boss_type == "tough")
			count = Clamp(1, count, 2);
		else if (boss_type == "nasty")
			count = Clamp(1, count, 4);
		else
			count = Clamp(1, count, 6);

		// secondary boss fights should be weaker than primary one
		if (along >= 3)
			count = 1;
		else if (along == 2)
		{
			if (count == 2 || count == 3)
				count = N(Sel(c, 75, 1, 2));
			else if (count > 1)
				count = N(Sel(c, 50, 2, std::ceil(count / 2)));
		}

		// this is to prevent Masterminds infighting
		if (info["boss_limit"]) count = std::min(count, N(info["boss_limit"]));

		// ensure first encounter with a boss only uses a single one
		count = std::min(count, 1 + N(Or(used_bosses->Get(mon), 0)));

		if (LEV->Get("is_procedural_gotcha") && EqNum(PARAM["bool_boss_gen"], 1)) count = 1;

		Table* FIGHT = c.New();
		FIGHT->Set("mon", mon);
		FIGHT->Set("count", count);
		FIGHT->Set("boss_type", Value(boss_type));

		T(LEV->Get("boss_fights"))->Insert(FIGHT);

		used_bosses->Set(mon, std::max(N(Or(used_bosses->Get(mon), 0)), count));
		return true; // ok
	};

	auto create_guard = [&](Table* LEV, double along) {
		Table* guards = collect_usable_guards(LEV);
		if (Empty(guards)) return;

		const Value mon = KeyByProbs(c, guards);
		const Value info = MONSTERS->Get(mon);

		// select how many
		double count = 2 * (1.5 + N(LEV->Get("game_along")));

		count = count * quantity_factor();

		if (Is(OB_CONFIG["bosses"], "easier")) count = count / 1.6;
		if (Is(OB_CONFIG["bosses"], "harder")) count = count * 1.6;

		// secondary boss fights should be weaker than primary one
		count = count / std::pow(1.8, along - 1);

		// bump large monsters down a bit
		if (N(info["r"]) > 32) count = count / 1.6;

		count = RandInt(c, count);
		count = Clamp(1, count, 8);

		// ensure first encounter with a guard only uses a single one
		count = std::min(count, 1 + N(Or(used_guards->Get(mon), 0)));

		Table* FIGHT = c.New();
		FIGHT->Set("mon", mon);
		FIGHT->Set("count", count);
		FIGHT->Set("boss_type", "guard");

		T(LEV->Get("boss_fights"))->Insert(FIGHT);

		T(LEV->Get("seen_guards"))->Set(mon, Value::Boolean(true));

		used_guards->Set(mon, std::max(N(Or(used_guards->Get(mon), 0)), count));
	};

	auto decide_boss_fights = [&]() {
		for (const auto& [_, levv] : Pairs("scripts/level.lua:1037", T(GAME["levels"])))
		{
			Table* LEV = T(levv);
			LEV->Set("boss_fights", c.New());
			LEV->Set("seen_guards", c.New());

			Table* quotas = c.New();
			quotas->Set("minor", 0);
			quotas->Set("nasty", 0);
			quotas->Set("tough", 0);
			LEV->Set("boss_quotas", quotas);

			if (LEV->Get("is_procedural_gotcha") && EqNum(PARAM["bool_boss_gen"], 1))
			{
				create_fight(LEV, "tough", 1);
				continue;
			}

			if (LEV->Get("prebuilt")) continue;
			if (LEV->Get("is_secret")) continue;

			if (EqNum(PARAM["float_strength"], 12)) continue;
			if (Is(OB_CONFIG["bosses"], "none")) continue;

			pick_boss_quotas(LEV);

			// hax for procedural gotchas
			if (LEV->Get("is_procedural_gotcha") && EqNum(PARAM["bool_gotcha_boss_fight"], 1))
			{
				const double ga = N(LEV->Get("game_along"));
				if (ga <= 0.33)
				{
					if (N(quotas->Get("minor")) < 1) quotas->Set("minor", 1);
				}
				else if (ga > 0.33 && ga <= 0.66)
				{
					if (N(quotas->Get("nasty")) < 1) quotas->Set("nasty", 1);
				}
				else if (ga > 0.66)
				{
					if (N(quotas->Get("tough")) < 1) quotas->Set("tough", 1);
				}

				// v20: rand.int(2, 4) ignores the second argument
				if (N(quotas->Get("guard")) < 2) quotas->Set("guard", RandInt(c, 2));
			}

			for (double i = 1; i <= N(quotas->Get("tough")); ++i) create_fight(LEV, "tough", i);
			for (double i = 1; i <= N(quotas->Get("nasty")); ++i) create_fight(LEV, "nasty", i);
			for (double i = 1; i <= N(quotas->Get("minor")); ++i) create_fight(LEV, "minor", i);

			for (double k = 1; k <= N(quotas->Get("guard")); ++k) create_guard(LEV, k);
		}
	};

	auto dump_monster_info = [&]() {
		// gui.debugf: only the table traversals of its arguments matter
		for (const auto& [_, levv] : Pairs("scripts/level.lua:1117", T(GAME["levels"])))
		{
			Table* LEV = T(levv);
			// palette_str: table.keys_sorted(LEV.global_pal)
			Keys(c, T(LEV->Get("global_pal")));
			// boss_fight_str
			for (const auto& entry : Pairs("scripts/level.lua:1102", T(LEV->Get("boss_fights")))) (void)entry;
		}
	};

	// Episode_plan_monsters
	init_monsters();

	if (Is(OB_CONFIG["bosses"], "easier")) BOSS_AHEAD = 1.9;
	if (Is(OB_CONFIG["bosses"], "harder")) BOSS_AHEAD = 2.7;

	for (const auto& [_, LEV] : Pairs("scripts/level.lua:1139", T(GAME["levels"]))) calc_monster_level(T(LEV));

	mark_new_monsters();

	for (const auto& [_, LEV] : Pairs("scripts/level.lua:1145", T(GAME["levels"]))) pick_global_palette(T(LEV));

	decide_boss_fights();

	dump_monster_info();
}

// level.lua:1156
void Episode_plan_weapons(Context& c)
{
	const Value GAME = c.Global("GAME"), PARAM = c.Global("PARAM"), OB_CONFIG = c.Global("OB_CONFIG");
	Table* WEAPONS = T(GAME["WEAPONS"]);
	Table* levels = T(GAME["levels"]);
	const Value weapons_opt = OB_CONFIG["weapons"];

	auto quota_adjust = [&]() -> double {
		if (Is(weapons_opt, "very_late")) return 0.55;
		if (Is(weapons_opt, "later")) return 0.70;
		if (Is(weapons_opt, "sooner")) return 1.50;
		if (Is(weapons_opt, "very_soon")) return 2.00;
		return 1.0;
	};
	auto place_adjust = [&]() -> double {
		if (Is(weapons_opt, "very_late")) return 1.70;
		if (Is(weapons_opt, "later")) return 1.30;
		if (Is(weapons_opt, "sooner")) return 0.50;
		if (Is(weapons_opt, "very_soon")) return 0.20;
		return 1.0;
	};

	auto calc_weapon_quota = [&](Table* LEV) {
		if (Is(weapons_opt, "none"))
		{
			LEV->Set("weapon_quota", 0);
			return;
		}

		const double lev_size = Clamp(30, N(LEV->Get("map_W")) + N(LEV->Get("map_H")), 100);

		double quota = (lev_size - 12) / 25 + c.Random();

		quota = quota * quota_adjust();

		if (Is(weapons_opt, "mixed")) quota = quota * N(Pick(c, c.List({ 0.6, 1.0, 1.6 })));

		// more as game progresses
		if (EqNum(PARAM["bool_pistol_starts"], 1))
			quota = quota + Clamp(0, N(LEV->Get("game_along")), 0.5) * 3.1;
		else
			quota = quota + Clamp(0, N(LEV->Get("game_along")), 0.5) * 6.1;

		quota = quota * N(Or(PARAM["weapon_factor"], 1));
		quota = Int(quota);

		if (quota < 1) quota = 1;

		// be more generous in the very first level
		if (N(LEV->Get("id")) <= 2 && quota == 1 && !(Is(weapons_opt, "later") || Is(weapons_opt, "very_late"))) quota = 2;

		if (PARAM["bool_scale_items_with_map_size"] && EqNum(PARAM["bool_scale_items_with_map_size"], 1))
		{
			const double x = quota * (1 + (N(LEV->Get("map_W")) / 75));
			quota = std::min(1.0, x < 0 ? std::ceil(x - 0.5) : std::floor(x + 0.5));
		}

		LEV->Set("weapon_quota", quota);
	};

	auto next_level_in_episode = [&](double lev_idx) -> Table* {
		while (true)
		{
			const Value LEV = levels->Get(lev_idx + 1);
			if (!LEV) return nullptr;
			if (!(LEV["episode"] == levels->Get(lev_idx)["episode"])) return nullptr;

			lev_idx = lev_idx + 1;

			if (LEV["is_secret"]) continue;
			if (LEV["prebuilt"]) continue;

			return T(LEV);
		}
	};

	auto next_next_level = [&](double lev_idx) -> Table* {
		Table* NL = next_level_in_episode(lev_idx);
		if (!NL) return nullptr;

		for (double i = 1; i <= 3; ++i)
		{
			Table* PL = next_level_in_episode(lev_idx + i);
			if (PL && PL != NL) return PL;
		}

		return nullptr;
	};

	auto should_swap = [&](const Value& name1, const Value& name2) -> bool {
		const Value info1 = WEAPONS->Get(name1);
		const Value info2 = WEAPONS->Get(name2);
		return info1["upgrades"] && info1["upgrades"] == info2["name"];
	};

	auto swap_upgraded_weapons = [&](Table* L1, Table* L2) {
		Table* n1 = T(L1->Get("new_weapons"));
		Table* n2 = T(L2->Get("new_weapons"));
		for (double idx1 = 1; idx1 <= double(n1->Length()); ++idx1)
			for (double idx2 = 1; idx2 <= double(n2->Length()); ++idx2)
			{
				const Value name1 = n1->Get(idx1);
				const Value name2 = n2->Get(idx2);
				if (should_swap(name1, name2))
				{
					n1->Set(idx1, name2);
					n2->Set(idx2, name1);
				}
			}
	};

	auto calc_new_weapon_place = [&](const Value& info, Table* level_list) -> Value {
		// handle short list of maps
		if (level_list->Length() <= 5) return Pick(c, level_list);

		Value li = info["level"];
		Assert(bool(li));
		double lev_idx = N(li);

		if (lev_idx > 1)
		{
			double factor = place_adjust();
			if (Is(OB_CONFIG["length"], "episode")) factor = factor * 0.75;

			lev_idx = 1 + (lev_idx - 1) * factor;

			if (Odds(c, 30)) lev_idx = lev_idx + 1;

			lev_idx = Int(lev_idx * N(Pick(c, c.List({ 1.0, 1.3, 1.6 }))));
		}

		lev_idx = Clamp(1, lev_idx, double(level_list->Length()));
		return level_list->Get(lev_idx);
	};

	auto check_new_weapon_at_start = [&]() {
		// ensure the very first level has a new weapon
		const Value LEV = levels->Get(1);
		if (!Empty(T(LEV["new_weapons"]))) return;

		for (double i = 2; i <= double(levels->Length()); ++i)
		{
			const Value NEXT = levels->Get(i);
			if (!Empty(T(NEXT["new_weapons"])))
			{
				const Value weap = T(NEXT["new_weapons"])->Remove(1);
				T(LEV["new_weapons"])->Insert(weap);
				return;
			}
		}
	};

	auto eval_push_away_offset = [&](Table* level_list, double idx, double ofs) -> double {
		const Value LEV = level_list->Get(idx);
		idx = idx + ofs;

		// no such map?
		if (idx < 1 || idx > double(level_list->Length())) return -1;

		// prevent moving too far when user wants lots of weapons
		if (std::fabs(ofs) >= 2 && (Is(weapons_opt, "sooner") || Is(weapons_opt, "very_soon"))) return -1;

		const Value NEXT = level_list->Get(idx);
		Assert(bool(NEXT));

		// no point moving when destination is just as full as source
		const double src_count = double(Size(T(LEV["new_weapons"])));
		const double dest_count = double(Size(T(NEXT["new_weapons"])));

		if (dest_count >= src_count - 1) return -2;

		// best places have no weapons at all
		double score = 90 - std::min(dest_count, 5.0) * 10;

		// check if destination is in middle of a run of empty maps
		if (idx - 1 >= 1 && idx + 1 <= double(level_list->Length()) && dest_count == 0 && Empty(T(level_list->Get(idx - 1)["new_weapons"])) &&
			Empty(T(level_list->Get(idx + 1)["new_weapons"])))
			score = score + 2;
		else if (std::fabs(ofs) < 2)
			score = score + 1;

		// tie breaker
		return score + c.Random();
	};

	auto push_away_a_weapon = [&](Table* level_list, double idx) {
		const Value LEV = level_list->Get(idx);
		Assert(!Empty(T(LEV["new_weapons"])));

		double best_ofs = 0;
		bool have_best = false;
		double best_score = 0;

		for (double ofs = -2; ofs <= 2; ++ofs)
		{
			if (ofs != 0)
			{
				const double score = eval_push_away_offset(level_list, idx, ofs);
				if (score > best_score)
				{
					best_ofs = ofs;
					have_best = true;
					best_score = score;
				}
			}
		}

		if (!have_best) return;

		const Value NEXT = level_list->Get(idx + best_ofs);
		Assert(bool(NEXT));

		const Value weap = T(LEV["new_weapons"])->Remove(1);
		T(NEXT["new_weapons"])->Insert(weap);
		Shuffle(c, T(NEXT["new_weapons"]));
	};

	auto spread_new_weapons = [&](Table* level_list) {
		if (Is(weapons_opt, "very_soon")) return;

		for (double idx = 1; idx <= double(level_list->Length()); ++idx)
			for (int loop = 1; loop <= 5; ++loop)
				if (Size(T(level_list->Get(idx)["new_weapons"])) >= 2) push_away_a_weapon(level_list, idx);
	};

	auto detect_a_weapon_gap = [&](Table* level_list, double start) -> double {
		if (Empty(T(level_list->Get(start)["new_weapons"]))) return -1;

		double finish = start + 1;
		while (true)
		{
			if (finish > double(level_list->Length())) return -1;
			if (!Empty(T(level_list->Get(finish)["new_weapons"]))) break;
			finish = finish + 1;
		}

		return finish - start - 1;
	};

	auto shift_new_weapons_down = [&](Table* level_list, double start) {
		while (start < double(level_list->Length()))
		{
			const Value LEV = level_list->Get(start);
			Assert(bool(LEV));
			const Value NEXT = level_list->Get(start + 1);
			Assert(bool(NEXT));

			Append(T(LEV["new_weapons"]), T(NEXT["new_weapons"]));
			T(NEXT)->Set("new_weapons", c.New());

			start = start + 1;
		}
	};

	auto reduce_weapon_gaps = [&](Table* level_list) {
		double max_gap = 2;
		max_gap = max_gap + Int(double(level_list->Length()) / 20);

		if (Is(weapons_opt, "very_late")) max_gap = max_gap + 2;
		if (Is(weapons_opt, "later")) max_gap = max_gap + 1;
		if (Is(weapons_opt, "sooner")) max_gap = 1;
		if (Is(weapons_opt, "very_soon")) max_gap = 1;

		for (double start = 1; start <= double(level_list->Length()); ++start)
		{
			double gap = detect_a_weapon_gap(level_list, start);

			// lesser gaps near start
			double max_gap2 = max_gap;
			if (max_gap2 >= 2 && start <= 4) max_gap2 = max_gap2 - 1;

			while (gap > max_gap2)
			{
				shift_new_weapons_down(level_list, start + 1);
				gap = gap - 1;
			}
		}
	};

	auto check_upgraded_weapons = [&]() {
		for (double idx1 = 1; idx1 <= double(levels->Length()); ++idx1)
			for (double idx2 = idx1 + 1; idx2 <= double(levels->Length()); ++idx2)
				swap_upgraded_weapons(T(levels->Get(idx1)), T(levels->Get(idx2)));
	};

	auto place_new_weapons = [&]() {
		Table* level_list = c.New();

		for (const auto& [_, levv] : Pairs("scripts/level.lua:1556", levels))
		{
			Table* LEV = T(levv);
			LEV->Set("new_weapons", c.New());
			if (LEV->Get("prebuilt")) continue;
			if (LEV->Get("is_secret")) continue;
			level_list->Insert(LEV);
		}

		Assert(level_list->Length() >= 1);

		for (const auto& [name, info] : Pairs("scripts/level.lua:1568", WEAPONS))
		{
			// skip non-item and disabled weapons
			if (N(Or(info["add_prob"], 0)) == 0) continue;

			const Value LEV = calc_new_weapon_place(info, level_list);
			Assert(bool(LEV));

			T(LEV["new_weapons"])->Insert(name);
			Shuffle(c, T(LEV["new_weapons"]));
		}

		spread_new_weapons(level_list);
		check_new_weapon_at_start();
		check_upgraded_weapons();
		reduce_weapon_gaps(level_list);
	};

	auto calc_max_damage = [&](Table* LEV) {
		double max_damage = N(Or(c.Global("MONSTER_KIND_JUMPSTART")[OB_CONFIG["mon_variety_jumpstart"]], 0));

		for (const auto& [name, _] : Pairs("scripts/level.lua:1597", T(LEV->Get("seen_weapons"))))
		{
			const Value info = WEAPONS->Get(name);
			const double W_damage = N(info["rate"]) * N(info["damage"]);
			max_damage = std::max(max_damage, W_damage);
		}

		LEV->Set("weap_max_damage", max_damage);
	};

	auto determine_seen_weapons = [&]() {
		Table* seen_weapons = c.New();

		for (const auto& [_, levv] : Pairs("scripts/level.lua:1614", levels))
		{
			Table* LEV = T(levv);
			LEV->Set("seen_weapons", Copy(c, seen_weapons));

			for (const auto& [__, name] : Pairs("scripts/level.lua:1617", T(LEV->Get("new_weapons")))) seen_weapons->Set(name, Value::Boolean(true));

			calc_max_damage(LEV);
		}
	};

	auto choose_hidden_weapon = [&](Table* LEV) {
		Table* tab = c.New();
		tab->Set("NONE", 100);

		for (const auto& [name, info] : Pairs("scripts/level.lua:1631", WEAPONS))
		{
			if (!T(LEV->Get("seen_weapons"))->Get(name)) continue;
			const double prob = N(Or(info["hide_prob"], 0));
			if (prob > 0) tab->Set(name, prob);
		}

		const Value weapon = KeyByProbs(c, tab);
		if (!Is(weapon, "NONE")) LEV->Set("secret_weapon", weapon);
	};

	auto pick_secret_weapons = [&]() {
		Value last_one;

		for (const auto& [index, levv] : Pairs("scripts/level.lua:1653", levels))
		{
			Table* LEV = T(levv);
			Table* NL = next_level_in_episode(N(index));
			Table* PL = next_next_level(N(index));

			// build up a probability table
			Table* tab = c.New();

			if (NL)
				for (const auto& [_, name] : Pairs("scripts/level.lua:1660", T(NL->Get("new_weapons")))) tab->Set(name, 200);
			if (PL)
				for (const auto& [_, name] : Pairs("scripts/level.lua:1661", T(PL->Get("new_weapons")))) tab->Set(name, 100);

			if (last_one && tab->Get(last_one)) tab->Set(last_one, N(tab->Get(last_one)) / 100);

			if (!Empty(tab))
			{
				LEV->Set("secret_weapon", KeyByProbs(c, tab));
				last_one = LEV->Get("secret_weapon");
			}
			else
				choose_hidden_weapon(LEV);
		}
	};

	auto prob_for_weapon = [&](Table* LEV, const Value& name, const Value& info, bool is_start) -> double {
		double prob = N(Or(info["add_prob"], 0));
		const double level = N(Or(info["level"], 1));

		// ignore weapons which lack a pick-up item
		if (prob <= 0) return 0;

		// must be NEW or given in a previous map
		if (!HasElem(T(LEV->Get("new_weapons")), name) && !T(LEV->Get("seen_weapons"))->Get(name)) return 0;

		// must not be used already in this map
		if (LEV->Get("start_weapons") && HasElem(T(LEV->Get("start_weapons")), name)) return 0;
		if (LEV->Get("other_weapons") && HasElem(T(LEV->Get("other_weapons")), name)) return 0;

		if (name == LEV->Get("secret_weapon")) return 0;

		// v20: "is_start and strength < 12 or gotcha ~= 'true'" is always true
		if ((is_start && N(PARAM["float_strength"]) < 12) || !Is(LEV->Get("is_procedural_gotcha"), "true"))
		{
			if (level <= 2) prob = prob * 4;
			if (level == 3) prob = prob * 2;

			// also want NEW weapons to appear elsewhere in the level
			if (level >= 3 && HasElem(T(LEV->Get("new_weapons")), name)) prob = prob / 1000;
		}

		return prob;
	};

	auto decide_weapon = [&](Table* LEV, bool is_start) -> Value {
		Table* tab = c.New();

		for (const auto& [name, info] : Pairs("scripts/level.lua:1718", WEAPONS))
		{
			const double prob = prob_for_weapon(LEV, name, info, is_start);
			if (prob > 0) tab->Set(name, prob);
		}

		// nothing is possible? ok...
		if (Empty(tab)) return {};

		return KeyByProbs(c, tab);
	};

	auto pick_start_weapons = [&]() {
		for (const auto& [_, levv] : Pairs("scripts/level.lua:1742", levels))
		{
			Table* LEV = T(levv);
			LEV->Set("start_weapons", c.New());

			double want_num = 1;

			const double ga = N(LEV->Get("game_along"));
			const double extra_prob1 = 15 + 85 * Clamp(0, ga, 1);
			const double extra_prob2 = 5 + 45 * Clamp(0, ga, 1);

			if (Odds(c, extra_prob1)) want_num = want_num + 1;
			if (Odds(c, extra_prob2)) want_num = want_num + 1;

			// in very first few maps, only give a single start weapon
			if ((N(LEV->Get("id")) <= 2 || ga < 0.2) && T(LEV->Get("new_weapons"))->Get(1)) want_num = 1;

			if (want_num > N(LEV->Get("weapon_quota"))) want_num = N(LEV->Get("weapon_quota"));

			for (double i = 1; i <= want_num; ++i)
			{
				const Value name = decide_weapon(LEV, true);
				if (name) T(LEV->Get("start_weapons"))->Insert(name);
			}
		}
	};

	auto pick_other_weapons = [&]() {
		for (const auto& [_, levv] : Pairs("scripts/level.lua:1792", levels))
		{
			Table* LEV = T(levv);
			// collect the ones we *must* give
			LEV->Set("other_weapons", Copy(c, LEV->Get("new_weapons")));

			// v20: kills the undefined global 'sw' (nil), so nothing is removed
			for (const auto& [__, w] : Pairs("scripts/level.lua:1797", T(LEV->Get("start_weapons")))) KillElem(T(LEV->Get("other_weapons")), Value{});

			const double extra_num =
				N(LEV->Get("weapon_quota")) - (double(T(LEV->Get("start_weapons"))->Length()) + double(T(LEV->Get("other_weapons"))->Length()));

			for (double i = 1; i <= extra_num; ++i)
			{
				const Value name = decide_weapon(LEV, false);
				if (name) T(LEV->Get("other_weapons"))->Insert(name);
			}
		}
	};

	auto dump_weapon_info = [&]() {
		// gui.debugf only; table.list_str does not traverse with pairs
		for (const auto& entry : Pairs("scripts/level.lua:1252", levels)) (void)entry;
	};

	// Episode_plan_weapons
	for (const auto& [_, LEV] : Pairs("scripts/level.lua:1821", levels)) calc_weapon_quota(T(LEV));

	place_new_weapons();
	determine_seen_weapons();
	pick_secret_weapons();
	pick_start_weapons();
	pick_other_weapons();
	dump_weapon_info();
}

// level.lua:1838
void Episode_plan_items(Context&)
{
	// TODO in v20
}

// level.lua:1851
void Episode_plan_game(Context& c)
{
	const Value GAME = c.Global("GAME");
	NameUp(T(GAME["MONSTERS"]));
	NameUp(T(GAME["WEAPONS"]));
	NameUp(T(GAME["PICKUPS"]));

	Episode_decide_specials(c);
	Episode_determine_map_sizes(c);
	Episode_pick_names(c);
	Episode_plan_weapons(c);
	Episode_plan_items(c);
	Episode_plan_monsters(c);
}
}
