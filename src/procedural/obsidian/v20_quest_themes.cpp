// SPDX-License-Identifier: GPL-3.0-or-later
// Port of Obsidian v20 (cdb1b64d) scripts/quest.lua:2869-3421
// (Quest_room_themes) and obsidian.lua:499 (ob_resolve_theme_keyword).
// Copyright (C) 2006-2017 Andrew Apted, 2018-2022 MsrSgtShooterPerson and the
// Obsidian team. GPL-2.0-or-later, used under the GPLv3 option.
#include "v20_prefab.h"
#include "v20_quest.h"
#include "v20_seed.h"

#include <functional>

namespace BloomProc::Obsidian::V20
{
using namespace Lua;

// obsidian.lua:499
Value ob_resolve_theme_keyword(Context& c, const Value& T_)
{
	if (Is(T_, "deimos")) return Pick(c, c.List({ "tech", "hell" }));
	if (Is(T_, "industrial")) return Pick(c, c.List({ "tech", "urban" }));
	if (Is(T_, "flesh")) return Pick(c, c.List({ "hell", "urban" }));
	return T_;
}

// quest.lua:2869
void Quest_room_themes(Context& c, Table* LEVEL)
{
	const Value GAME = c.Global("GAME"), THEME = c.Global("THEME"), PARAM = c.Global("PARAM");
	Table* ROOM_THEMES = T(GAME["ROOM_THEMES"]);

	auto match_level_theme = [&](const Value& name, const Value& override) {
		const Value keyword = override ? override : Get(LEVEL, "theme_name");
		const std::string& text = name.AsString();
		return text.starts_with("any_") || text.starts_with(ToString(keyword) + "_");
	};

	auto collect_usable_themes = [&](const Value& env, const Value& group, const Value& override) {
		Table* tab = c.New();
		for (const auto& [name, info] : Pairs("scripts/quest.lua:2911", ROOM_THEMES))
		{
			if (info["kind"]) throw std::runtime_error("Room theme uses old 'kind' keyword: " + ToString(name));
			if (info["prob"] && info["env"] == env && info["group"] == group && match_level_theme(name, override))
				tab->Set(name, info["prob"]);
		}
		if (Empty(tab)) throw std::runtime_error("No rooms themes found for env: " + ToString(env) + " group: " + ToString(group));
		return tab;
	};

	auto pick_zone_theme = [&](Table* theme_tab) {
		Table* tab = T(Copy(c, theme_tab));
		// previous is always nil in v20
		const Value name = KeyByProbs(c, tab);
		const Value theme = ROOM_THEMES->Get(name);
		if (!theme) throw std::runtime_error("assertion failed: GAME.ROOM_THEMES[name]");
		return theme;
	};

	auto pick_building_theme = [&](const Value& R, const Value& last_R, const Value& conn, Table* tab) {
		Value last_theme;
		if (last_R && Is(Room_get_env(T(last_R)), "building")) last_theme = last_R["theme"];

		if (last_theme && Size(tab) >= 2)
		{
			if (!conn) throw std::runtime_error("assertion failed: conn");
			double keep_prob = 65;
			if (last_theme["keep_prob"]) keep_prob = N(last_theme["keep_prob"]);
			// force theme change over zone boundaries or teleporters
			if (R["zone"] != last_R["zone"] || Is(conn["keyword"], "teleporter")) keep_prob = 0;
			if (Odds(c, keep_prob))
			{
				T(R)->Set("theme", last_theme);
				return;
			}
			tab = T(Copy(c, tab));
			tab->Set(last_theme["name"], Value{});
		}

		const Value name = KeyByProbs(c, tab);
		T(R)->Set("theme", ROOM_THEMES->Get(name));
		if (!R["theme"]) throw std::runtime_error("assertion failed: R.theme");
	};

	std::function<void(const Value&, const Value&, const Value&, Table*)> visit_room =
		[&](const Value& R, const Value& last_R, const Value& via_conn, Table* theme_tab) {
		if (Is(Room_get_env(T(R)), "building") && !R["theme"]) pick_building_theme(R, last_R, via_conn, theme_tab);
		for (const auto& [_, C] : Pairs("scripts/quest.lua:2995", T(R["conns"])))
		{
			const Value R2 = Conn_other_room(C, R);
			if (N(R2["lev_along"]) > N(R["lev_along"])) visit_room(R2, R, C, theme_tab);
		}
	};

	auto choose_building_themes = [&]() {
		Table* building_tab = collect_usable_themes("building", {}, {});
		const double single_room_theme_prob = Int(N(Or(PARAM["float_single_room_theme"], 50)));
		const double limit_wall_group_prob = Int(N(Or(PARAM["float_limit_wall_groups"], 50)));

		if (!Odds(c, single_room_theme_prob))
			visit_room(Get(LEVEL, "start_room"), {}, {}, building_tab);
		else
		{
			const Value the_one_room_theme = ROOM_THEMES->Get(KeyByProbs(c, building_tab));
			Table* the_one_wall_group_tab = c.New();
			if (Odds(c, limit_wall_group_prob))
			{
				double x = Irange(c, 1, 3);
				while (x >= 1)
				{
					const Value wg_pick = KeyByProbs(c, T(Get(LEVEL, "theme")["wall_groups"]));
					the_one_wall_group_tab->Set(wg_pick, 50 / x);
					x = x - 1;
				}
			}
			for (const auto& [_, R] : Pairs("scripts/quest.lua:3031", T(Get(LEVEL, "rooms"))))
			{
				if (Is(Room_get_env(T(R)), "building"))
				{
					T(R)->Set("theme", the_one_room_theme);
					if (!Empty(the_one_wall_group_tab) && !R["is_exit"]) T(R)->Set("forced_wall_groups", the_one_wall_group_tab);
				}
			}
		}
	};

	auto choose_hallway_themes = [&]() {
		for (const auto& [_, R] : Pairs("scripts/quest.lua:3048", T(Get(LEVEL, "rooms"))))
		{
			if (R["is_hallway"])
			{
				Table* tab = collect_usable_themes("hallway", R["hall_group"], {});
				const Value name = KeyByProbs(c, tab);
				T(R)->Set("theme", ROOM_THEMES->Get(name));
				if (!R["theme"]) throw std::runtime_error("assertion failed: R.theme");
			}
		}
	};

	auto choose_other_themes = [&]() {
		Table* outdoor_tab = collect_usable_themes("outdoor", {}, {});
		Table* cave_tab = collect_usable_themes("cave", {}, {});
		for (const auto& [_, Z] : Pairs("scripts/quest.lua:3065", T(Get(LEVEL, "zones"))))
		{
			T(Z)->Set("outdoor_theme", pick_zone_theme(outdoor_tab));
			T(Z)->Set("cave_theme", pick_zone_theme(cave_tab));
			for (const auto& [_2, R] : Pairs("scripts/quest.lua:3070", T(Z["rooms"])))
			{
				if (R["is_cave"]) T(R)->Set("theme", Z["cave_theme"]);
				else if (R["is_outdoor"]) T(R)->Set("theme", Z["outdoor_theme"]);
			}
		}
		if (THEME["outdoor_wall_groups"]) LEVEL->Set("outdoor_wall_group", KeyByProbs(c, T(THEME["outdoor_wall_groups"])));
	};

	auto misc_fabs = [&]() {
		for (const auto& [_, R] : Pairs("scripts/quest.lua:3091", T(Get(LEVEL, "rooms"))))
		{
			// v20: the resolved theme is unused, but resolving it can roll the RNG
			if (R["theme"]["theme_override"]) ob_resolve_theme_keyword(c, R["theme"]["theme_override"]);
			T(R)->Set("fence_group", KeyByProbs(c, T(THEME["fence_groups"])));
			T(R)->Set("beam_group", KeyByProbs(c, T(THEME["beam_groups"])));
		}

		if (PARAM["bool_dynamic_lights"] == Value(1))
		{
			Table* light_group = c.New();
			LEVEL->Set("light_group", light_group);
			Table* tab = c.New();
			Table* LIGHT_GROUPS = T(c.Global("LIGHT_GROUPS"));
			NameUp(LIGHT_GROUPS);
			for (const auto& [_, LG] : Pairs("scripts/quest.lua:3107", LIGHT_GROUPS)) tab->Set(LG["name"], LG["prob"]);
			const Value pick = KeyByProbs(c, tab);
			c.Print("\nLevel light group: " + ToString(pick) + "\n");
			if (Is(pick, "all")) return;
			const Value color_group = LIGHT_GROUPS->Get(pick)["shades"];
			for (const auto& [_, color_set] : Pairs("scripts/quest.lua:3116", T(color_group)))
			{
				const Value c_pick = KeyByProbs(c, T(c.Global("LIGHT_COLORS")[color_set]));
				c.Print("+ light_color: " + ToString(c_pick) + "\n");
				light_group->Set(c_pick, 1);
			}
		}
	};

	auto misc_textures = [&]() {
		for (const auto& [_, Z] : Pairs("scripts/quest.lua:3136", T(Get(LEVEL, "zones"))))
		{
			if (!THEME["fences"]) throw std::runtime_error("assertion failed: THEME.fences");
			T(Z)->Set("fence_mat", KeyByProbs(c, T(THEME["fences"])));
			T(Z)->Set("cage_mat", KeyByProbs(c, T(THEME["cage_mats"])));
			T(Z)->Set("steps_mat", THEME["steps_mat"]);
			T(Z)->Set("post_type", KeyByProbs(c, T(THEME["fence_posts"])));
			T(Z)->Set("scenic_fences", GAME["MATERIALS"][KeyByProbs(c, T(THEME["scenic_fences"]))]);
		}
		for (const auto& [_, R] : Pairs("scripts/quest.lua:3148", T(Get(LEVEL, "rooms"))))
		{
			T(R)->Set("scenic_fences", R["zone"]["scenic_fences"]);
			if (Is(Room_get_env(T(R)), "building")) T(R)->Set("cage_mat", KeyByProbs(c, T(R["theme"]["floors"])));
		}
	};

	auto facade_textures = [&]() {
		if (!THEME["facades"]) throw std::runtime_error("Theme is missing facades table");
		Table* tab = T(Copy(c, THEME["facades"]));
		Table* nature_tab = collect_usable_themes("outdoor", {}, {});
		const Value nature_theme = pick_zone_theme(nature_tab);
		Table* naturals = T(nature_theme["naturals"]);

		for (int pass = 1; pass <= 2; ++pass)
			for (const auto& [_, Z] : Pairs("scripts/quest.lua:3168", T(Get(LEVEL, "zones"))))
			{
				const Value mat = KeyByProbs(c, tab);
				const Value nature_mat = KeyByProbs(c, naturals);
				// less likely to use it again (v20 changes the shared theme data)
				tab->Set(mat, N(tab->Get(mat)) / 20);
				naturals->Set(nature_mat, N(naturals->Get(nature_mat)) / 20);
				if (pass == 1)
				{
					T(Z)->Set("facade_mat", mat);
					T(Z)->Set("nature_facade", nature_mat);
				}
				else
				{
					T(Z)->Set("other_facade", mat);
					T(Z)->Set("other_nature_facade", nature_mat);
				}
			}
	};

	auto pick_alternate_tex = [&](const Value& tab, const Value& prev, int num_try) {
		for (int loop = 1; loop <= num_try; ++loop)
		{
			const Value tex = KeyByProbs(c, T(tab));
			if (tex != prev) return tex;
		}
		return prev;
	};

	auto setup_cave_theme = [&](Table* R) {
		const Value cave_theme = Get(R, "zone")["cave_theme"];
		R->Set("main_tex", KeyByProbs(c, T(cave_theme["walls"])));
		R->Set("walkway_height", Pick(c, c.List({ 160, 176, 192, 224 })));

		const Value floor_tab = cave_theme["floors"];
		Value ceil_tab = cave_theme["ceilings"];
		if (!ceil_tab) ceil_tab = floor_tab;

		R->Set("floor_mat", pick_alternate_tex(floor_tab, Get(R, "main_tex"), 2));

		if (Odds(c, 20)) R->Set("ceil_mat", Get(R, "floor_mat"));
		else if (Odds(c, 60)) R->Set("ceil_mat", Get(R, "main_tex"));
		else R->Set("ceil_mat", KeyByProbs(c, T(ceil_tab)));

		R->Set("alt_floor_mat", pick_alternate_tex(floor_tab, Get(R, "floor_mat"), 9));

		if (Get(R, "floor_mat") != Get(R, "ceil_mat") && Odds(c, 50)) R->Set("alt_ceil_mat", Get(R, "floor_mat"));
		else if (Get(R, "alt_floor_mat") != Get(R, "ceil_mat") && Odds(c, 50)) R->Set("alt_ceil_mat", Get(R, "alt_floor_mat"));
		else R->Set("alt_ceil_mat", pick_alternate_tex(ceil_tab, Get(R, "ceil_mat"), 9));
	};

	auto setup_room_theme = [&](Table* R) {
		if (!Get(R, "theme")) throw std::runtime_error("assertion failed: R.theme");
		const Value theme = Get(R, "theme");
		// v20: the resolved theme name is unused
		if (theme["theme_override"]) ob_resolve_theme_keyword(c, theme["theme_override"]);

		if (Get(R, "is_cave")) setup_cave_theme(R);
		else if (Get(R, "is_park"))
		{
			R->Set("main_tex", Get(R, "zone")["fence_mat"]);
			if (!theme["naturals"]) throw std::runtime_error("assertion failed: R.theme.naturals");
			R->Set("floor_mat", KeyByProbs(c, T(theme["naturals"])));
			R->Set("alt_floor_mat", pick_alternate_tex(theme["naturals"], Get(R, "floor_mat"), 3));
		}
		else if (Get(R, "is_outdoor"))
		{
			if (Odds(c, 50)) R->Set("main_tex", Get(R, "zone")["facade_mat"]);
			else R->Set("main_tex", Get(R, "zone")["other_facade"]);

			if (Get(R, "exit_facade")) R->Set("main_tex", Get(R, "exit_facade"));

			Table* list = c.New();
			Table* natural = c.New();
			R->Set("floor_mat_list", list);
			R->Set("floor_mat_list_natural", natural);
			list->Set(KeyByProbs(c, T(theme["floors"])), 100);
			list->Set(KeyByProbs(c, T(theme["floors"])), 100);
			list->Set(KeyByProbs(c, T(theme["floors"])), 100);
			natural->Set(KeyByProbs(c, T(theme["naturals"])), 100);
			natural->Set(KeyByProbs(c, T(theme["naturals"])), 100);
		}
		else R->Set("main_tex", KeyByProbs(c, T(theme["walls"])));

		if (Get(R, "is_hallway"))
		{
			R->Set("floor_mat", KeyByProbs(c, T(theme["floors"])));
			R->Set("ceil_mat", KeyByProbs(c, T(theme["ceilings"])));
		}

		if (Get(R, "is_natural_park")) R->Set("main_tex", Get(R, "zone")["nature_facade"]);

		// create a skin (for prefabs)
		Table* skin = c.New();
		skin->Set("wall", Get(R, "main_tex"));
		skin->Set("floor", Get(R, "floor_mat"));
		skin->Set("ceil", Get(R, "ceil_mat"));
		R->Set("skin", skin);

		// pillarz (v20: "not is_cave or not is_park" is true unless both)
		if (!Get(R, "is_cave") || !Get(R, "is_park"))
		{
			Table* reqs = c.New();
			reqs->Set("kind", "pillar");
			reqs->Set("where", "point");
			reqs->Set("height", c.Global("EXTREME_H"));
			reqs->Set("size", 128);
			R->Set("pillar_def", Fab_pick(c, LEVEL, reqs));
		}
	};

	auto choose_exit_theme = [&]() {
		Table* exit_room = T(Get(LEVEL, "exit_room"));
		Value env = Room_get_env(exit_room);
		if (Get(exit_room, "is_street")) return;
		if (Get(LEVEL, "is_procedural_gotcha")) return;

		Value next_theme;
		const Value next_level = GAME["levels"][Value(N(Get(LEVEL, "id")) + 1)];
		if (next_level) next_theme = next_level["theme_name"];
		if (next_theme == Get(LEVEL, "theme_name")) return;
		if (!next_theme) return;

		LEVEL->Set("next_theme", next_theme);
		if (Is(env, "park")) env = "outdoor";

		Table* tab = collect_usable_themes(env, {}, next_theme);
		exit_room->Set("theme", ROOM_THEMES->Get(KeyByProbs(c, tab)));
		if (!Get(exit_room, "theme")["theme_override"]) T(Get(exit_room, "theme"))->Set("theme_override", next_theme);

		const Value next = GAME["THEMES"][next_theme];
		Table* f_tab = T(next["facades"]);
		const Value wg_tab = next["outdoor_wall_groups"];
		LEVEL->Set("alt_outdoor_wall_group", wg_tab ? KeyByProbs(c, T(wg_tab)) : Value("none"));
		LEVEL->Set("exit_windows", KeyByProbs(c, T(next["window_groups"])));
		LEVEL->Set("exit_scenic_fence_mat", GAME["MATERIALS"][KeyByProbs(c, T(next["scenic_fences"]))]);
		LEVEL->Set("exit_fence", KeyByProbs(c, T(next["fence_groups"])));

		if (Get(exit_room, "is_outdoor") && !Get(exit_room, "is_park"))
		{
			exit_room->Set("exit_facade", KeyByProbs(c, f_tab));
			f_tab->Set(Get(exit_room, "exit_facade"), N(f_tab->Get(Get(exit_room, "exit_facade"))) / 10);
			exit_room->Set("alt_exit_facade", KeyByProbs(c, f_tab));
			f_tab->Set(Get(exit_room, "exit_facade"), N(f_tab->Get(Get(exit_room, "exit_facade"))) / 10);
		}
	};

	choose_building_themes();
	choose_hallway_themes();
	choose_other_themes();

	misc_fabs();

	if (PARAM["bool_foreshadowing_exit"] && PARAM["bool_foreshadowing_exit"] == Value(1)) choose_exit_theme();

	misc_textures();
	facade_textures();
	// room_textures
	for (const auto& [_, R] : Pairs("scripts/quest.lua:3380", T(Get(LEVEL, "rooms")))) setup_room_theme(T(R));

	// dump_themes (debug output; its traversals remain)
	for (const auto& [_, Z] : Pairs("scripts/quest.lua:3389", T(Get(LEVEL, "zones"))))
		for (const auto& entry : Pairs("scripts/quest.lua:3394", T(Z["rooms"]))) (void)entry;
}
}
