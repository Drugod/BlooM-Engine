// SPDX-License-Identifier: GPL-3.0-or-later
// Port of Obsidian v20 scripts/grower.lua and scripts/area.lua (cdb1b64d).
// Copyright (C) 2015-2017 Andrew Apted, 2018-2022 MsrSgtShooterPerson and the
// Obsidian team. GPL-2.0-or-later, used under the GPLv3 option.
#include "v20_grower.h"

#include "v20_area.h"
#include "v20_director.h"
#include "v20_connect.h"
#include "v20_obsidian.h"
#include "v20_seed.h"

#include <algorithm>
#include <cmath>

namespace BloomProc::Obsidian::V20
{
namespace
{
Table* T(const Value& v) { return v.AsTable(); }
double N(const Value& v) { return v.AsNumber(); }
bool Is(const Value& v, std::string_view text) { return v.IsString() && v.AsString() == text; }
bool Matches(const Value& v, std::string_view pattern) { return v.IsString() && v.AsString().find(pattern) != std::string::npos; }

// util.lua:91 math.round
double Round(double x) { return x < 0 ? std::ceil(x - 0.5) : std::floor(x + 0.5); }

bool HasElemOrError(const Value& list, const Value& v)
{
	// table.has_elem(nil, ...) raises in Lua (ipairs on nil).
	if (!list.IsTable()) throw std::runtime_error("bad argument to ipairs (table expected, got nil)");
	return HasElem(list.AsTable(), v);
}
}

// grower.lua:4913
void Grower_setup_caves(Context& c, Table* LEVEL)
{
	Table* STYLE = T(c.Global("STYLE"));
	// the chance that any ROOT pattern will be a cave
	LEVEL->Set("cave_trunk_prob", StyleSel(STYLE, "caves", 0, 10, 35, 90));
	LEVEL->Set("cave_new_factor", StyleSel(STYLE, "caves", 0, 0.1, 1.0, 9.0));
	LEVEL->Set("cave_extend_factor", StyleSel(STYLE, "caves", 0, 0.0, 0.1, 1.0));
}

// grower.lua:790
void Grower_calc_rule_probs(Context& c, Table* LEVEL)
{
	Table* STYLE = T(c.Global("STYLE"));
	Table* PARAM = T(c.Global("PARAM"));
	const Value THEME = c.Global("THEME");
	Table* SHAPE_GRAMMAR = T(c.Global("SHAPE_GRAMMAR"));

	auto style_factor = [&](Table* rule) {
		if (!rule->Get("styles")) return 1.0;
		double factor = 1.0;
		for (const auto& [_, name] : Pairs("scripts/grower.lua:802", T(rule->Get("styles"))))
		{
			if (Index(STYLE, name).IsNil())
				throw std::runtime_error("Unknown style in grammar rule: " + name.AsString());
			factor = factor * StyleSel(STYLE, name.AsString(), 0, 0.28, 1.0, 3.5);
		}
		return factor;
	};

	auto random_factor = [&](Table* rule) {
		if (!rule->Get("prob_skew")) return 1.0;
		const double prob_skew = N(rule->Get("prob_skew"));
		const double half_skew = (1.0 + prob_skew) / 2.0;
		return N(Pick(c, c.List({ 1 / prob_skew, 1 / half_skew, 1.0, half_skew, prob_skew })));
	};

	auto empty_or_nil = [](const Value& t) { return !t.IsTable() || Empty(t.AsTable()); };

	auto calc_prob = [&](Table* rule) -> double {
		if (rule->Get("skip_prob"))
			if (Odds(c, N(rule->Get("skip_prob")))) return 0;

		if (!ob_match_game(c, rule)) return 0;
		if (!ob_match_port(c, rule)) return 0;

		// liquid check
		if (!Index(LEVEL, "liquid") && rule->Get("styles") && HasElem(T(rule->Get("styles")), "liquids"))
			return 0;

		// check hallway types
		const Value new_room = rule->Get("new_room");
		if (new_room && Is(new_room["hall_type"], "narrow") && empty_or_nil(THEME["narrow_halls"])) return 0;
		if (new_room && Is(new_room["hall_type"], "wide") && empty_or_nil(THEME["wide_halls"])) return 0;

		double prob = rule->Get("prob") ? N(rule->Get("prob")) : 0;
		prob = prob * style_factor(rule);
		prob = prob * random_factor(rule);
		return prob;
	};

	PARAM->Set("skipped_rules", 0);

	for (const auto& [_, ruleValue] : Pairs("scripts/grower.lua:869", SHAPE_GRAMMAR))
	{
		Table* rule = T(ruleValue);
		const double new_prob = calc_prob(rule);
		rule->Set("use_prob", new_prob);
		if (new_prob == 0) PARAM->Set("skipped_rules", N(PARAM->Get("skipped_rules")) + 1);

		// attempt to ignore hallway sprouts
		if (Index(LEVEL, "is_nature"))
		{
			const Value new_room = rule->Get("new_room");
			if (new_room && new_room["env"] && Is(new_room["env"], "hallway"))
			{
				rule->Set("use_prob", 0);
				PARAM->Set("skipped_rules", N(PARAM->Get("skipped_rules")) + 1);
			}
		}
	}

	// outdoor openness pass
	if (Index(LEVEL, "outdoor_openness"))
		for (const auto& [_, ruleValue] : Pairs("scripts/grower.lua:889", SHAPE_GRAMMAR))
		{
			Table* rule = T(ruleValue);
			if (Matches(rule->Get("name"), "COLONNADE") || Matches(rule->Get("name"), "PILLAR"))
			{
				rule->Set("env", "building");
				rule->Set("outdoor_openness", "low");
			}
		}

	c.Print("Shape rules skipped for this level: " + NumberText(N(PARAM->Get("skipped_rules"))) + " / " +
		NumberText(N(PARAM->Get("shape_rule_count"))) + "\n");
	c.Print("Rules can be disabled via skip probability or level styles.\n");

	// Shape grouping system
	PARAM->Set("cur_shape_group", "");
	PARAM->Set("cur_shape_group_apply_count", 0);

	// Layout Absurdifier
	if (c.Global("OB_CONFIG")["float_layout_absurdity"]) c.Print("\n--== Layout Absurdity Module ==--\n\n");

	if (!Index(LEVEL, "is_procedural_gotcha") && !Index(LEVEL, "is_nature") && !Index(LEVEL, "has_streets"))
		if (PARAM->Get("float_layout_absurdity"))
			if (Odds(c, N(PARAM->Get("float_layout_absurdity"))))
				LEVEL->Set("is_absurd", Value::Boolean(true));

	if (Index(LEVEL, "is_absurd")) c.Print("This level is absurd!\n\n");

	LEVEL->Set("absurd_grammar_rules", c.New());
	LEVEL->Set("base_set_rules", c.New());
	Table* shape_order = c.New();

	auto Grower_absurdify = [&]() {
		auto Grower_reset_absurdities = [&]() {
			for (const auto& [_, ruleValue] : Pairs("scripts/grower.lua:931", SHAPE_GRAMMAR))
			{
				Table* rule = T(ruleValue);
				rule->Set("is_absurd", Value{});
				if (!rule->Get("initial_env")) continue;
				if (Is(rule->Get("initial_env"), "none")) rule->Set("env", Value{});
				else rule->Set("env", rule->Get("initial_env"));
			}
		};

		Table* absurd_rules = T(LEVEL->Get("absurd_grammar_rules"));

		auto Grower_absurdify_rule = [&](Table* rule, double qty) {
			if (Matches(rule->Get("name"), "ROOT")) return;
			if (Matches(rule->Get("name"), "CAVE")) return;
			if (rule->Get("pass") && !Is(rule->Get("pass"), "grow")) return;
			if (HasElemOrError(rule->Get("styles"), "liquids") && !Index(LEVEL, "liquid")) return;

			const double first = Range(c, 100, 1000000);
			const double new_factor = first * Range(c, 0.75, 1.25);
			rule->Set("use_prob", Round(N(rule->Get("prob")) * new_factor));
			if (rule->Get("new_area")) LEVEL->Set("has_absurd_new_area_rules", Value::Boolean(true));

			// diversify environments. In v20 the last operand reads
			// (not rule.outdoor_openness) == "low", which is always false:
			// only the first odds roll is consumed.
			Value new_env;
			if (Odds(c, 50) && qty > 1 && false)
				new_env = Odds(c, StyleSel(STYLE, "outdoors", 0, 30, 60, 100)) ? Value("outdoor") : Value("building");

			rule->Set("initial_env", rule->Get("env") ? rule->Get("env") : Value("none"));
			rule->Set("env", new_env);
			rule->Set("is_absurd", Value::Boolean(true));

			c.Print(rule->Get("name").AsString() + ": " + NumberText(N(rule->Get("prob"))) + "->" +
				NumberText(Round(N(rule->Get("use_prob")))) + " \n");

			Table* info = c.New();
			info->Set("name", rule->Get("name"));
			info->Set("prob", rule->Get("use_prob"));
			info->Set("env", rule->Get("env"));
			info->Set("order", double(absurd_rules->Length()) + 1);
			absurd_rules->Insert(info);
		};

		Grower_reset_absurdities();

		double rules_to_absurdify = N(Pick(c, c.List({ 1, 1, 2, 2, 2, 3, 3, 4 })));

		// double the amount of absurd rules if it's closer to a balance of
		// outdoor/interior environments based on level style
		if (Odds(c, StyleSel(STYLE, "outdoors", 0, 30, 45, 0))) rules_to_absurdify = rules_to_absurdify * 2;

		c.Print(NumberText(rules_to_absurdify) + " rules will be absurd!\n\n");

		Table* grammarset = c.New();
		for (const auto& [_, ruleValue] : Pairs("scripts/grower.lua:1014", SHAPE_GRAMMAR))
			grammarset->Insert(ruleValue["name"]);

		// pick rules to make absurd
		while (double(absurd_rules->Length()) < rules_to_absurdify)
		{
			const Value absurded_rule = Pick(c, grammarset);
			Grower_absurdify_rule(T(SHAPE_GRAMMAR->Get(absurded_rule)), rules_to_absurdify);
		}

		for (const auto& [_, rule] : Pairs("scripts/grower.lua:1025", absurd_rules))
			shape_order->Set(rule["order"], rule["name"]);

		// collect base set rules and preserve them
		for (const auto& [_, ruleValue] : Pairs("scripts/grower.lua:1030", SHAPE_GRAMMAR))
		{
			Table* rule = T(ruleValue);
			if (rule->Get("base_set") && !rule->Get("is_absurd"))
			{
				Table* info = c.New();
				info->Set("name", rule->Get("name"));
				info->Set("prob", rule->Get("use_prob"));
				T(LEVEL->Get("base_set_rules"))->Insert(info);
			}
		}

		// extra absurdity logic
		if (absurd_rules->Length() > 1)
		{
			if (Odds(c, 75))
			{
				LEVEL->Set("absurdity_round_robin", Value::Boolean(true));
				const Value stack_start = shape_order->Get(1);
				for (size_t i = 1; i <= absurd_rules->Length() - 1; ++i)
					T(absurd_rules->Get(double(i)))->Set("next", shape_order->Get(double(i + 1)));
				T(absurd_rules->Get(double(absurd_rules->Length())))->Set("next", stack_start);
			}
		}
	};

	if (Index(LEVEL, "is_absurd"))
	{
		Grower_absurdify();
		c.Print("\n\n");
	}
}

// grower.lua:1064
void Grower_decide_extents(Context& c, Table* LEVEL)
{
	const Value PARAM = c.Global("PARAM");
	if (Index(LEVEL, "has_streets"))
		if (PARAM["bool_appropriate_street_themes"] && PARAM["bool_appropriate_street_themes"] == Value(1) &&
			!Index(LEVEL, "theme")["streets_friendly"])
			LEVEL->Set("has_streets", Value{});

	const double SEED_W = N(c.Global("SEED_W")), SEED_H = N(c.Global("SEED_H"));
	const double map_W = N(Index(LEVEL, "map_W")), map_H = N(Index(LEVEL, "map_H"));
	if (!(Int(map_W) < SEED_W) || !(Int(map_H) < SEED_H)) throw std::runtime_error("assertion failed: map size");

	const double map_x1 = 1 + Int((SEED_W - map_W) / 2);
	const double map_y1 = 1 + Int((SEED_H - map_H) / 2);
	const double map_x2 = map_x1 + map_W - 1;
	const double map_y2 = map_y1 + map_H - 1;

	double dist = 2;
	LEVEL->Set("sprout_x1", map_x1 + dist);
	LEVEL->Set("sprout_y1", map_y1 + dist);
	LEVEL->Set("sprout_x2", map_x2 - dist);
	LEVEL->Set("sprout_y2", map_y2 - dist);

	dist = 8;
	const double EDGE = 4;
	LEVEL->Set("walkable_x1", std::max(map_x1 - dist, 1 + EDGE));
	LEVEL->Set("walkable_y1", std::max(map_y1 - dist, 1 + EDGE));
	LEVEL->Set("walkable_x2", std::min(map_x2 + dist, SEED_W - EDGE));
	LEVEL->Set("walkable_y2", std::min(map_y2 + dist, SEED_H - EDGE));

	LEVEL->Set("absolute_x1", std::max(N(LEVEL->Get("walkable_x1")) - EDGE, 1.0));
	LEVEL->Set("absolute_y1", std::max(N(LEVEL->Get("walkable_y1")) - EDGE, 1.0));
	LEVEL->Set("absolute_x2", std::min(N(LEVEL->Get("walkable_x2")) + EDGE, SEED_W));
	LEVEL->Set("absolute_y2", std::min(N(LEVEL->Get("walkable_y2")) + EDGE, SEED_H));

	// calculate a minimum and maximum # of rooms
	const double base = (map_W - 12) * 0.72;
	LEVEL->Set("min_rooms", std::max(3.0, Int(base / 3)));
	LEVEL->Set("max_rooms", std::max(6.0, Int(base)));

	// add extra rooms based on extra size and area multiplier
	if (Index(LEVEL, "size_multiplier"))
	{
		if (N(Index(LEVEL, "size_multiplier")) < 1)
			LEVEL->Set("max_rooms", Int(N(LEVEL->Get("max_rooms")) * ((1 - N(Index(LEVEL, "size_multiplier"))) + 1) * 2 / 3));
		if (N(Index(LEVEL, "area_multiplier")) < 1)
			LEVEL->Set("max_rooms", Int(N(LEVEL->Get("max_rooms")) * ((1 - N(Index(LEVEL, "area_multiplier"))) + 1) * 2 / 3));
	}

	// specific instructions for procedural gotcha
	if (Index(LEVEL, "is_procedural_gotcha") == Value::Boolean(true))
	{
		const double rooms = PARAM["bool_boss_gen"] == Value(1) ? 1 : 2;
		LEVEL->Set("min_rooms", rooms);
		LEVEL->Set("max_rooms", rooms);
	}

	c.Print("Target # of rooms : " + NumberText(N(LEVEL->Get("min_rooms"))) + " .. " +
		NumberText(N(LEVEL->Get("max_rooms"))) + "\n\n");

	// calculate the coverage target
	LEVEL->Set("min_coverage", Int(map_W * map_H * 0.65));

	// linear start code
	const Value linear_start = PARAM["linear_start"];
	if (linear_start && !Is(linear_start, "default"))
	{
		if (Is(linear_start, "all")) LEVEL->Set("has_linear_start", Value::Boolean(true));
		else
		{
			// int(PARAM.linear_start) on a numeric string coerces in Lua
			const double chance = linear_start.IsNumber() ? N(linear_start) : std::stod(linear_start.AsString());
			if (Odds(c, Int(chance))) LEVEL->Set("has_linear_start", Value::Boolean(true));
		}
	}
}

// grower.lua:4958
void Grower_create_rooms(Context& c, Table* LEVEL, Table* SEEDS)
{
	LEVEL->Set("prelim_conns", c.New());

	Grower_setup_caves(c, LEVEL);
	c.Reached("Grower_setup_caves(LEVEL)");
	Grower_calc_rule_probs(c, LEVEL);
	c.Reached("Grower_calc_rule_probs(LEVEL)");

	Grower_decide_extents(c, LEVEL);
	c.Reached("Grower_decide_extents(LEVEL)");

	Grower_begin_trunks(c, LEVEL, SEEDS);
	c.Reached("Grower_begin_trunks(LEVEL, SEEDS)");

	Grower_grow_all_rooms(c, SEEDS, LEVEL);
	c.Reached("Grower_grow_all_rooms(SEEDS, LEVEL)");
	Grower_cave_stats(LEVEL);

	Grower_decorate_rooms(c, SEEDS, LEVEL);
	c.Reached("Grower_decorate_rooms(SEEDS, LEVEL)");
	Grower_expand_parks(c, SEEDS, LEVEL);
	c.Reached("Grower_expand_parks(SEEDS, LEVEL)");

	Grower_split_liquids(c, SEEDS, LEVEL);
	c.Reached("Grower_split_liquids(SEEDS, LEVEL)");

	Seed_squarify(c, LEVEL, SEEDS);

	// The SVG dump (OB_CONFIG.svg / bool_save_svg) and Seed_draw_minimap are
	// debugging and GUI output without effect on generation.
	if (c.Global("PARAM")["bool_shape_rule_stats"] == Value(1))
		throw NotPorted("shape rule statistics (table.sort of GROWER_DEBUG_INFO)");
}

// area.lua:2881
void Area_create_rooms(Context& c, Table* LEVEL, Table* SEEDS)
{
	c.Print("\n--==| Creating Rooms |==--\n\n");

	const Value PARAM = c.Global("PARAM"), SHAPES = c.Global("SHAPES");
	Table* level_grammar = c.New();

	if (PARAM["float_grammar_boxes_of_death"] && Odds(c, N(PARAM["float_grammar_boxes_of_death"])))
		AddUnique(level_grammar, SHAPES["BOXES_OF_DEATH"]);

	if (!Empty(level_grammar))
	{
		if (Index(LEVEL, "is_procedural_gotcha") && PARAM["bool_gotcha_boss_fight"] == Value(1))
			c.SetGlobal("SHAPE_GRAMMAR", SHAPES["OBSIDIAN"]);
		else
			c.SetGlobal("SHAPE_GRAMMAR", Pick(c, level_grammar));
	}
	else
		c.SetGlobal("SHAPE_GRAMMAR", SHAPES["OBSIDIAN"]);

	Grower_create_rooms(c, LEVEL, SEEDS);
	c.Reached("Grower_create_rooms(LEVEL, SEEDS)");
	// UZBloom director: bridges between rooms (classic: no director)
	if (c.director) Director_after_grower(c, LEVEL, SEEDS);

	Area_divvy_up_borders(c, LEVEL, SEEDS);
	c.Reached("Area_divvy_up_borders(LEVEL, SEEDS)");

	Area_analyse_areas(c, LEVEL, SEEDS);
	c.Reached("Area_analyse_areas(LEVEL, SEEDS)");

	Junction_init(c, LEVEL, SEEDS);
	c.Reached("Junction_init(LEVEL, SEEDS)");
	Corner_init(c, LEVEL);
	c.Reached("Corner_init(LEVEL)");

	Area_find_inner_points(c, LEVEL, SEEDS);
	c.Reached("Area_find_inner_points(LEVEL, SEEDS)");
	Area_closet_edges(c, LEVEL, SEEDS);
	c.Reached("Area_closet_edges(LEVEL, SEEDS)");

	// Seed_dump_rooms writes the seed map to the log; no state or RNG.
	for (const auto& entry : Pairs("scripts/area.lua:2921", LEVEL->Get("rooms").AsTable())) (void)entry;

	Connect_finalize(c, LEVEL, SEEDS);
	c.Reached("Connect_finalize(LEVEL, SEEDS)");

	Area_locate_chunks(c, LEVEL, SEEDS);
	c.Reached("Area_locate_chunks(LEVEL, SEEDS)");
}
}
