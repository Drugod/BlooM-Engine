// SPDX-License-Identifier: GPL-3.0-or-later
// Port of Obsidian v20 scripts/level.lua (cdb1b64d). Copyright (C) 2006-2017
// Andrew Apted, 2018-2022 MsrSgtShooterPerson and the Obsidian team.
// GPL-2.0-or-later, used under the GPLv3 option.
#include "v20_level.h"

#include <array>
#include <cmath>

namespace BloomProc::Obsidian::V20
{
namespace
{
Table* T(const Value& v) { return v.AsTable(); }
double Num(const Value& v, double fallback) { return v.IsNil() ? fallback : v.AsNumber(); }
bool Is(const Value& v, std::string_view text) { return v.IsString() && v.AsString() == text; }
}

// level.lua:2258
void Level_choose_liquid(Context& c, Table* LEVEL)
{
	const Value GAME = c.Global("GAME"), THEME = c.Global("THEME"), STYLE = c.Global("STYLE");
	Table* MATERIALS = T(GAME["MATERIALS"]);
	// always have a '_LIQUID' material.
	MATERIALS->Set("_LIQUID", MATERIALS->Get("_ERROR"));

	LEVEL->Set("liquid_usage", 0);

	if (!THEME["liquids"])
	{
		c.Print("Liquid: disabled by theme.\n\n");
		return;
	}

	const double usage = StyleSel(T(STYLE), "liquids", 0, 25, 50, 90);
	const double skip_prob = StyleSel(T(STYLE), "liquids", 100, 30, 10, 0);

	if (Odds(c, skip_prob))
	{
		c.Print("Liquid: skipped for level (by style).\n\n");
		return;
	}

	// allow liquids, but control how much we use
	LEVEL->Set("liquid_usage", usage);

	// pick the liquid to use
	Table* liq_tab = T(THEME["liquids"]);

	// exclude liquids from certain environment themes
	const Value outdoor_theme = Index(LEVEL, "outdoor_theme");
	if (outdoor_theme)
	{
		const Value ARMAETUS_LIQUIDS = c.Global("ARMAETUS_LIQUIDS");
		if (ARMAETUS_LIQUIDS)
		{
			const Value exclusions = ARMAETUS_LIQUIDS["exclusions"][outdoor_theme];
			if (exclusions)
				for (const auto& [_, L] : Pairs("scripts/level.lua:2287", T(exclusions)))
					liq_tab->Set(L, 0);
		}
	}

	const Value name = KeyByProbs(c, liq_tab);
	const Value liquid = GAME["LIQUIDS"][name];
	if (!liquid) throw std::runtime_error("No such liquid: " + name.AsString());

	LEVEL->Set("liquid", liquid);

	c.Print("Liquid: " + name.AsString() + ", usage: " + NumberText(Index(LEVEL, "liquid_usage").AsNumber()) + "%%\n\n");

	// setup the special '_LIQUID' material
	if (!liquid["mat"] || !MATERIALS->Get(liquid["mat"])) throw std::runtime_error("assertion failed: liquid.mat");
	MATERIALS->Set("_LIQUID", MATERIALS->Get(liquid["mat"]));
}

// level.lua:2316
void Level_choose_darkness(Context& c, Table* LEVEL)
{
	const Value EPISODE = c.Global("EPISODE"), STYLE = c.Global("STYLE"), PARAM = c.Global("PARAM");
	const Value OB_CONFIG = c.Global("OB_CONFIG");
	double prob = Num(EPISODE["dark_prob"], 0);

	// NOTE: this style is only set via the Level Control module
	if (STYLE["darkness"] && PARAM["bool_influence_map_darkness"] == Value(0))
		prob = StyleSel(T(STYLE), "darkness", 0, 15, 35, 100);

	const double mult = PARAM["float_overall_lighting_mult"].AsNumber();
	LEVEL->Set("sky_light", Int(Pick(c, T(c.Global("SKY_LIGHT_NORMAL"))).AsNumber() * mult));
	LEVEL->Set("sky_shadow", 32);

	if (Odds(c, prob))
	{
		c.Print("Level is dark.\n");
		LEVEL->Set("is_dark", Value::Boolean(true));
		LEVEL->Set("sky_light", Int(Pick(c, T(c.Global("SKY_LIGHT_DARK"))).AsNumber() * mult));
		LEVEL->Set("sky_shadow", 32);
	}

	if (!Is(OB_CONFIG["port"], "zdoom") && !Is(OB_CONFIG["port"], "edge"))
	{
		const double sky_light = LEVEL->Get("sky_light").AsNumber();
		const double rounder = LuaMod(sky_light, 16);
		if (rounder != 0)
		{
			if (rounder > 8) LEVEL->Set("sky_light", sky_light + (16 - rounder));
			else LEVEL->Set("sky_light", sky_light - rounder);
		}
	}

	const double minimum = Num(PARAM["wad_minimum_brightness"], 0);
	LEVEL->Set("sky_light", Clamp(minimum, LEVEL->Get("sky_light").AsNumber(), Num(PARAM["wad_maximum_brightness"], 255)));

	if ((LEVEL->Get("sky_light").AsNumber() - LEVEL->Get("sky_shadow").AsNumber()) <= minimum)
		LEVEL->Set("sky_shadow", LEVEL->Get("sky_light").AsNumber() - minimum);
}

// level.lua:2357
void Level_choose_misc(Context& c, Table* LEVEL)
{
	const Value STYLE = c.Global("STYLE"), PARAM = c.Global("PARAM");
	LEVEL->Set("squareishness", Pick(c, c.List({ 0, 25, 50, 75, 90 })));

	const Value room_heights = PARAM["room_heights"];
	LEVEL->Set("room_height_style", room_heights ? room_heights : Value("mixed"));

	if (Odds(c, StyleSel(T(STYLE), "outdoors", 0, 33, 66, 100)))
	{
		LEVEL->Set("has_outdoors", Value::Boolean(true));
		if (Odds(c, StyleSel(T(STYLE), "outdoors", 0, 15, 25, 0)))
		{
			LEVEL->Set("alternating_outdoors", Value::Boolean(true));
			c.Print("-- Alternating Outdoors! --\n\n");
		}
	}

	// Table constructor: fields are evaluated left to right.
	Table* style_tab = c.New();
	style_tab->Set("tall", Pick(c, c.List({ 0.8, 0.9, 1, 1.1, 1.2 })));
	style_tab->Set("normal", Pick(c, c.List({ 1, 1.5, 2, 3, 4, 6 })));
	style_tab->Set("short", Pick(c, c.List({ 0.8, 0.9, 1, 1.1, 1.2 })));
	LEVEL->Set("room_height_style_tab", style_tab);

	if (Is(room_heights, "tall"))
	{
		style_tab->Set("normal", style_tab->Get("normal").AsNumber() / 8);
		style_tab->Set("short", 0);
	}
	else if (Is(room_heights, "short"))
	{
		style_tab->Set("tall", 0);
		style_tab->Set("normal", style_tab->Get("normal").AsNumber() / 8);
	}
	else if (Is(room_heights, "tall-ish"))
		style_tab->Set("short", 0);
	else if (Is(room_heights, "short-ish"))
		style_tab->Set("tall", 0);

	LEVEL->Set("shape_transform_mode", Pick(c, c.List({ "linear", "random" })));

	if (Index(LEVEL, "is_procedural_gotcha")) LEVEL->Set("shape_transform_mode", "random");

	Table* possibilities = c.New();
	for (const auto& row : { std::array{0, 0, 0}, {0, 0, 1}, {0, 1, 0}, {0, 1, 1}, {1, 0, 0}, {1, 0, 1}, {1, 1, 0}, {1, 1, 1} })
		possibilities->Insert(c.List({ row[0], row[1], row[2] }));
	LEVEL->Set("shape_transform_possiblities", possibilities);

	c.Print("Level shape transform mode: " + LEVEL->Get("shape_transform_mode").AsString() + "\n");
	Shuffle(c, possibilities);
}

// level.lua:2411
void Level_choose_skybox(Context& c, Table* LEVEL)
{
	const Value OB_CONFIG = c.Global("OB_CONFIG"), THEME = c.Global("THEME");
	if (Is(OB_CONFIG["port"], "limit_removing")) return;

	if (!THEME["skyboxes"] || Empty(T(THEME["skyboxes"])))
	{
		c.Print("WARNING! No skybox table for theme: " + Index(LEVEL, "theme_name").AsString() + "\n");
		return;
	}

	if (Is(OB_CONFIG["zdoom_skybox"], "disable")) return;

	// Episodic, random (Fab_pick), themed and generic selections and the
	// ARMAETUS_SKYBOX_EXCLUSIONS loop of level.lua:2425-2502.
	throw NotPorted("Level_choose_skybox for zdoom_skybox = " +
		(OB_CONFIG["zdoom_skybox"].IsString() ? OB_CONFIG["zdoom_skybox"].AsString() : std::string("nil")));
}

// brush.lua:116
void Ambient_reset(Context& c)
{
	c.SetGlobal("AMBIENT_LIGHT", c.New());
}

// level.lua:2511
void Level_init(Context& c, Table* LEVEL)
{
	LEVEL->Set("ids", c.New());

	LEVEL->Set("areas", c.New());
	LEVEL->Set("rooms", c.New());
	LEVEL->Set("conns", c.New());

	LEVEL->Set("map_borders", c.New());
	LEVEL->Set("depots", c.New());

	LEVEL->Set("unplaced_weapons", c.New());

	Level_choose_liquid(c, LEVEL);
	Level_choose_darkness(c, LEVEL);
	Level_choose_misc(c, LEVEL);

	Level_choose_skybox(c, LEVEL);

	Ambient_reset(c);
}
}
