// SPDX-License-Identifier: GPL-3.0-or-later
// Port of the random parts of Obsidian v20 (cdb1b64d) ob_build_setup:
// games/doom/factory.lua DOOM.get_factory_levels and the level loop of
// DOOM.factory_setup, scripts/094/planner.lua std_decide_quests (Oblige v2
// quest plans, drawn even when the historical mode is off) and the
// probability pass of prefab.lua Fab_load_all_definitions (calc_prob).
// Copyright (C) 2006-2017 Andrew Apted, 2018-2022 the Obsidian team.
// GPL-2.0-or-later, used under the GPLv3 option.
#include "v20_prepare.h"

#include "v20_level.h"
#include "v20_obsidian.h"

#include <cmath>
#include <cstdio>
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
const Value& NonNil(const Value& v)
{
	if (v.IsNil()) throw std::runtime_error("Illegal NIL value found.");
	return v;
}
double Round(double x) { return x < 0 ? std::ceil(x - 0.5) : std::floor(x + 0.5); } // math.round

// planner.lua:312
void std_decide_quests(Context& c, Table* Level, const Value& QUEST_TAB, const Value& LEN_PROBS)
{
	const Value PARAM = c.Global("PARAM"), OB_CONFIG = c.Global("OB_CONFIG");

	auto prob_tab_to_list = [&](const Value& prob_tab) -> Table* {
		Table* tab = T(Copy(c, prob_tab));
		Table* list = c.New();
		while (!Empty(tab))
		{
			const Value name = KeyByProbs(c, tab);
			list->Insert(name);
			tab->Set(name, Value{});
		}
		return list;
	};

	Table* ky_list = prob_tab_to_list(QUEST_TAB["key"]);
	Table* sw_list = prob_tab_to_list(QUEST_TAB["switch"]);
	Table* wp_list = prob_tab_to_list(QUEST_TAB["weapon"]);
	Table* it_list = prob_tab_to_list(QUEST_TAB["item"]);

	// decide how many keys, switches, weapons & items
	Value ob_size = PARAM["float_size"];

	if (Is(OB_CONFIG["length"], "single") && (Is(ob_size, "Episodic") || Is(ob_size, "Progressive"))) ob_size = 36;
	else if (Is(ob_size, "Mix It Up"))
	{
		double result_skew = 1.0;
		const double low = N(PARAM["float_level_lower_bound"] ? PARAM["float_level_lower_bound"] : Value(10));
		const double high = N(PARAM["float_level_upper_bound"] ? PARAM["float_level_upper_bound"] : Value(75));
		if (Is(OB_CONFIG["level_size_bias"], "small")) result_skew = .80;
		else if (Is(OB_CONFIG["level_size_bias"], "large"))
			result_skew = 1.20;
		ob_size = Clamp(low, Int(Irange(c, low, high) * result_skew), high);
	}
	else if (Is(ob_size, "Episodic") || Is(ob_size, "Progressive"))
	{
		// Progressive --
		double ramp_factor = 0.66;
		if (OB_CONFIG["level_size_ramp_factor"])
		{
			const Value r = OB_CONFIG["level_size_ramp_factor"];
			ramp_factor = r.IsNumber() ? r.AsNumber() : std::stod(r.AsString());
		}

		const double ep_along = N(Level->Get("ep_along")), ep_length = N(Level->Get("ep_length"));
		double along;
		if (Is(OB_CONFIG["length"], "few"))
			along = ep_along / 4;
		else if (Is(OB_CONFIG["length"], "episode"))
			along = ep_along / ep_length;
		else
		{
			const double episodes = N(c.Global("GAME")["FACTORY"]["episodes"]);
			along = ((ep_length * (episodes - 1)) + ep_along) / (ep_length * episodes);
		}

		along = std::pow(along, ramp_factor);
		if (Is(ob_size, "Episodic")) along = ep_along / ep_length;
		along = Clamp(0, along, 1);

		// Level Control fine tune for Prog/Epi
		const double def_small = N(PARAM["float_level_lower_bound"] ? PARAM["float_level_lower_bound"] : Value(30));
		const double def_large = N(PARAM["float_level_upper_bound"]) - def_small;

		// this basically ramps up
		ob_size = Int(def_small + along * def_large);
	}

	const double size = N(ob_size);
	const double tot_min = Round(size / 10);
	const double tot_max = Round(size / 5);
	Assert(tot_min <= tot_max);
	Assert(double(ky_list->Length() + sw_list->Length() + wp_list->Length() + it_list->Length()) >= tot_min);

	auto ratio = [](std::string_view name, bool maximum) -> double {
		static const std::pair<const char*, std::pair<double, double>> table[] = {
			{ "none", { 0.0, 0.0 } }, { "rare", { 0.1, 0.2 } }, { "few", { 0.2, 0.4 } }, { "less", { 0.3, 0.6 } },
			{ "some", { 0.4, 1.2 } }, { "more", { 1.0, 2.5 } }, { "heaps", { 1.5, 3.5 } },
		};
		for (const auto& [n, v] : table)
			if (name == n) return maximum ? v.second : v.first;
		throw std::runtime_error("assertion failed!");
	};

	double ratio_min, ratio_max;
	if (Is(OB_CONFIG["traps"], "mixed"))
	{
		// rand.table_pair over the RATIO_MINIMUMS constructor
		Table* RATIO_MINIMUMS = c.New();
		for (const char* name : { "none", "rare", "few", "less", "some", "more", "heaps" }) RATIO_MINIMUMS->Set(name, ratio(name, false));
		const Value rando = TablePair(c, RATIO_MINIMUMS).first;
		ratio_min = ratio(rando.AsString(), false);
		ratio_max = ratio(rando.AsString(), true);
	}
	else
	{
		ratio_min = ratio(OB_CONFIG["traps"].AsString(), false);
		ratio_max = ratio(OB_CONFIG["traps"].AsString(), true);
	}
	Assert(ratio_min <= ratio_max);

	double keys = 0, switches = 0, weapons = 0, items = 0;
	const double ky_min = 1;

	for (int loop = 1; loop <= 999; ++loop)
	{
		keys = Irange(c, ky_min, double(ky_list->Length()));
		switches = Irange(c, 0, double(sw_list->Length()));
		weapons = Irange(c, 1, double(wp_list->Length()));
		items = Irange(c, 0, double(it_list->Length()));

		const double total = keys + switches + weapons + items;
		const double r = (keys + switches) / (weapons + items);

		if ((tot_min <= total && total <= tot_max) && ((ratio_min <= r && r <= ratio_max) || loop >= 900)) break;
	}

	// build the quest list
	Level->Set("quests", c.New());

	auto add_quest = [&](const char* kind, const Value& item) -> Table* {
		const Value len_probs = NonNil(LEN_PROBS[kind]);
		Table* Quest = c.New();
		Quest->Set("kind", kind);
		Quest->Set("item", item);
		Quest->Set("want_len", 1 + double(IndexByProbs(c, T(len_probs))));
		Quest->Set("ob_size", ob_size);
		const std::string_view k = kind;
		if (Is(item, "secret") || (k == "weapon" && Odds(c, 2)) || (k == "item" && Odds(c, 30))) Quest->Set("is_secret", Value::Boolean(true));
		T(Level->Get("quests"))->Insert(Quest);
		return Quest;
	};

	for (double i = 1; i <= tot_max; ++i)
	{
		if (i <= keys) add_quest("key", ky_list->Get(i));
		if (i <= switches) add_quest("switch", sw_list->Get(i));
		if (i <= weapons) add_quest("weapon", wp_list->Get(i));
		if (i <= items) add_quest("item", it_list->Get(i));
	}

	if (Level->Get("secret_exit")) add_quest("exit", "secret");

	if (Level->Get("boss_kind"))
		add_quest("exit", "normal")->Set("needs_boss", Value::Boolean(true));
	else
		add_quest("exit", "normal");
}

// factory.lua:9370
Table* DOOM_get_factory_levels(Context& c, double episode)
{
	const Value GAME = c.Global("GAME"), OB_CONFIG = c.Global("OB_CONFIG");
	const Value FACTORY = c.Global("DOOM")["FACTORY"];
	Assert(bool(GAME["FACTORY"]["sky_info"]));

	Table* level_list = c.New();

	Value theme_probs = FACTORY["D2_EPISODE_THEMES"][episode];
	if (!Is(OB_CONFIG["length"], "full")) theme_probs = FACTORY["D2_EPISODE_THEMES"][4];
	Assert(bool(theme_probs));

	const double ep_start = N(FACTORY["D2_EPISODE_INFO"][episode]["start"]);
	const double ep_length = N(FACTORY["D2_EPISODE_INFO"][episode]["len"]);

	for (double map = 1; map <= ep_length; ++map)
	{
		char name[16];
		std::snprintf(name, sizeof(name), "MAP%02d", int(ep_start + map - 1));

		Table* Level = c.New();
		Level->Set("name", name);
		Level->Set("episode", episode);
		Level->Set("ep_along", map);
		Level->Set("ep_length", ep_length);
		Level->Set("theme_probs", theme_probs);
		// allow TNT and Plutonia to override the sky stuff
		Level->Set("sky_info", GAME["FACTORY"]["sky_info"][episode]);
		Level->Set("toughness_factor", 1 + 1.5 * (map - 1) / (ep_length - 1));

		// fixup for secret levels
		if (episode == 2 && map >= 10)
		{
			std::snprintf(name, sizeof(name), "MAP%02d", int(21 + map));
			Level->Set("name", name);
			Level->Set("sky_info", FACTORY["D2_SKY_INFO"][3]);
			Table* probs = c.New();
			probs->Set("WOLF", 10);
			Level->Set("theme_probs", probs);
			Level->Set("toughness_factor", 1.2);
		}

		Level->Set("secret_kind", FACTORY["D2_SECRET_KINDS"][Level->Get("name")]);
		Level->Set("secret_exit", FACTORY["D2_SECRET_EXITS"][Level->Get("name")]);

		std_decide_quests(c, Level, FACTORY["D2_QUESTS"], FACTORY["DM_QUEST_LEN_PROBS"]);

		level_list->Insert(Level);
	}

	return level_list;
}
}

// factory.lua:9607, the level plans at the end of DOOM.factory_setup
void Factory_plan_levels(Context& c)
{
	const Value OB_CONFIG = c.Global("OB_CONFIG");
	Table* FACTORY = T(c.Global("GAME")["FACTORY"]);

	double episode_num;
	if (Is(OB_CONFIG["length"], "single"))
		episode_num = 1;
	else if (Is(OB_CONFIG["length"], "episode"))
		episode_num = FACTORY->Get("min_episodes") ? N(FACTORY->Get("min_episodes")) : 1;
	else
		episode_num = N(FACTORY->Get("episodes"));

	if (!(FACTORY->Get("level_func").IsFunction() && FACTORY->Get("level_func").AsString() == "games/doom/factory.lua:9370"))
		throw NotPorted("GAME.FACTORY.level_func " + ToString(FACTORY->Get("level_func")));

	FACTORY->Set("all_levels", c.New());
	for (double epi = 1; epi <= episode_num; ++epi)
	{
		Table* levels = DOOM_get_factory_levels(c, epi);
		for (size_t i = 1; i <= levels->Length(); ++i) T(FACTORY->Get("all_levels"))->Insert(levels->Get(double(i)));
	}
}

// prefab.lua:268, the probability pass of preprocess_all
void Fab_calc_all_probs(Context& c)
{
	auto random_factor = [&](Table* def) -> double {
		const Value prob_skew_v = Index(def, "prob_skew");
		if (!prob_skew_v) return 1;
		const double prob_skew = N(prob_skew_v);
		const double half_skew = (1.0 + prob_skew) / 2.0;
		return N(Pick(c, c.List({ 1 / prob_skew, 1 / half_skew, 1.0, half_skew, prob_skew })));
	};

	auto calc_prob = [&](Table* def) -> double {
		if (Index(def, "skip_prob"))
			if (Odds(c, N(Index(def, "skip_prob")))) return 0;

		// check against current game, engine, theme (etc...)
		if (!ob_match_game(c, def)) return 0;
		if (!ob_match_port(c, def)) return 0;

		// normal logic --
		double prob = Index(def, "prob") ? N(Index(def, "prob")) : 0;
		prob = prob * random_factor(def);
		return prob;
	};

	for (const auto& [_, defv] : Pairs("scripts/prefab.lua:268", T(c.Global("PREFABS"))))
	{
		Table* def = T(defv);
		if (Index(def, "delete")) throw std::runtime_error("prefab marked for deletion");
		if (!Index(def, "kind")) throw NotPorted("Fab_load_all_definitions: kind_from_filename");
		def->Set("use_prob", calc_prob(def));
	}
}
}
