// SPDX-License-Identifier: GPL-3.0-or-later
// Port of Obsidian v20 (cdb1b64d) scripts/layout.lua:2763-2903
// (Layout_indoor_lighting) and autodetail.lua:42 (Autodetail_get_level_svolume).
// Copyright (C) 2006-2017 Andrew Apted, 2018-2022 MsrSgtShooterPerson and the
// Obsidian team. GPL-2.0-or-later, used under the GPLv3 option.
#include "v20_quest.h"
#include "v20_room.h"

#include <cmath>
#include <functional>

namespace BloomProc::Obsidian::V20
{
using namespace Lua;

// layout.lua:2763
void Layout_indoor_lighting(Context& c, Table* LEVEL)
{
	const Value PARAM = c.Global("PARAM"), OB_CONFIG = c.Global("OB_CONFIG");
	const double mult = N(PARAM["float_overall_lighting_mult"]);

	auto light_level = [&](bool cave, const std::string& what) -> double {
		const double base = what == "bright" ? 224 : what == "normal" ? 192 : what == "dark" ? 160 : what == "verydark" ? 128 : -1;
		if (base < 0) throw std::runtime_error("assertion failed: base_light");
		return Int((cave ? base - 32 : base) * mult);
	};

	auto sky_light_to_keyword = [&]() -> Value {
		const double sky = N(Get(LEVEL, "sky_light"));
		if (sky >= 168) return "bright";
		if (sky >= 136) return "normal";
		if (sky >= 120) return "dark";
		return "verydark";
	};

	auto set_room = [&](const Value& R, const Value& what) {
		T(R)->Set("light_level", what);
		double base_light = light_level(R["is_cave"].Truthy(), what.AsString());

		if (!Is(OB_CONFIG["port"], "zdoom") && !Is(OB_CONFIG["port"], "edge"))
		{
			const double rounder = LuaMod(base_light, 16);
			if (rounder != 0)
			{
				if (rounder > 8) base_light = base_light + (16 - rounder);
				else base_light = base_light - rounder;
			}
			base_light = base_light + N(Pick(c, c.List({ 0, 0, 0, -16, 16 })));
		}
		else
			base_light = base_light + N(Pick(c, c.List({ 0, 0, 0, -Int(base_light * 0.1), Int(base_light * 0.1) })));

		if (R["theme"]["light_adjusts"]) base_light = base_light + N(Pick(c, T(R["theme"]["light_adjusts"])));

		for (const auto& [_, A] : Pairs("scripts/layout.lua:2836", T(R["areas"])))
			T(A)->Set("base_light", Clamp(N(Or(PARAM["wad_minimum_brightness"], 0)), base_light, N(Or(PARAM["wad_maximum_brightness"], 255))));
	};

	std::function<void(const Value&, const Value&)> visit_room = [&](const Value& R, const Value& prev_room) {
		Table* tab = c.New();
		tab->Set("bright", 25);
		tab->Set("normal", 50);
		tab->Set("dark", 50);
		tab->Set("verydark", 25);

		if (R["is_start"]) tab->Set("verydark", Value{});

		if (prev_room)
		{
			if (!prev_room["light_level"]) throw std::runtime_error("assertion failed: prev_room.light_level");
			const Value level = prev_room["light_level"];
			if (Is(level, "bright")) { tab->Set("dark", Value{}); tab->Set("verydark", Value{}); }
			else if (Is(level, "normal")) { tab->Set("verydark", Value{}); tab->Set("dark", 25); }
			else if (Is(level, "dark")) { tab->Set("bright", Value{}); tab->Set("normal", 25); }
			else { tab->Set("bright", Value{}); tab->Set("normal", Value{}); }
		}

		if (!R["light_level"]) set_room(R, KeyByProbs(c, tab));

		for (const auto& [_, C] : Pairs("scripts/layout.lua:2876", T(R["conns"])))
		{
			if (C["is_cycle"]) continue;
			const Value R2 = Conn_other_room(C, R);
			if (N(R2["lev_along"]) > N(R["lev_along"])) visit_room(R2, R);
		}
	};

	for (const auto& [_, R] : Pairs("scripts/layout.lua:2892", T(Get(LEVEL, "rooms"))))
		if (R["is_outdoor"]) T(R)->Set("light_level", sky_light_to_keyword());

	visit_room(Get(LEVEL, "start_room"), {});
}

// autodetail.lua:42
void Autodetail_get_level_svolume(Context& c, Table* LEVEL)
{
	const Value PARAM = c.Global("PARAM"), OB_CONFIG = c.Global("OB_CONFIG");
	LEVEL->Set("autodetail_group_walls_factor", 1);

	if (PARAM["bool_autodetail"] == Value(0)) return;
	if (!PARAM["bool_autodetail"] && OB_CONFIG["map_format"] && Is(OB_CONFIG["map_format"], "udmf")) return;

	double total = 0;
	for (const auto& [_, R] : Pairs("scripts/autodetail.lua:52", T(Get(LEVEL, "rooms")))) total = total + N(R["svolume"]);
	LEVEL->Set("total_svolume", total);

	const double kickin = N(c.Global("LEVEL_SVOLUME_KICKIN"));
	if (total > kickin)
		LEVEL->Set("autodetail_group_walls_factor", std::pow(total / kickin, N(c.Global("GROUPED_WALL_TONE_DOWN_EXP"))));
}
}
