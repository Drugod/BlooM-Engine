// SPDX-License-Identifier: GPL-3.0-or-later
// Port of Obsidian v20 (cdb1b64d): obsidian.lua ob_invoke_hook,
// level.lua Level_choose_themes / Level_do_styles / Level_make_all /
// Level_make_level (up to Level_build_it), games/doom/levels.lua
// DOOM.get_levels / DOOM.themes_alts, modules/music_swap.lua and
// modules/sky_generator.lua. Copyright (C) 2006-2017 Andrew Apted,
// 2018-2022 MsrSgtShooterPerson, Dashodanger and the Obsidian team.
// GPL-2.0-or-later, used under the GPLv3 option.
#include "v20_prepare.h"
#include "v20_generate.h"

#include "v20_level.h"
#include "v20_luastr.h"
#include "v20_obsidian.h"
#include "v20_room.h"
#include "v20_director.h"
#include "v20_seed.h"
#include "csg/csg_main.h"
#include "csg/doom_output.h"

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
Value Or(const Value& v, const Value& fallback) { return v ? v : fallback; }
std::string Format2(const char* format, double n)
{
	char buffer[32];
	std::snprintf(buffer, sizeof(buffer), format, int(n));
	return buffer;
}
void GuiOp(Context& c, std::string name, const Value& arg = {}) { c.guiOps.emplace_back(std::move(name), arg); }
// gui.set_colormap(id, colors)
void SetColormap(Context& c, int id, const Value& colors)
{
	std::vector<int> list;
	for (size_t i = 1; i <= colors.AsTable()->Length(); ++i) list.push_back(int(colors.AsTable()->Get(double(i)).AsNumber()));
	Sky::SetColormap(c.sky, id, list);
}

//------------------------------------------------------------------------
// games/doom/levels.lua
//------------------------------------------------------------------------

// levels.lua:78
void DOOM_themes_alts(Context& c)
{
	const Value port = c.Global("OB_CONFIG")["port"];
	if (Is(port, "limit_removing")) throw NotPorted("DOOM.themes_alts (limit_removing)");
	if (Is(port, "zdoom") || Is(port, "gzdoom")) throw NotPorted("DOOM.themes_alts (zdoom)");
}

// levels.lua:245
void DOOM_get_levels(Context& c, const Value&)
{
	const Value OB_CONFIG = c.Global("OB_CONFIG"), PARAM = c.Global("PARAM");
	Table* GAME = T(c.Global("GAME"));

	const Value length = OB_CONFIG["length"];
	double MAP_NUM = 1;
	// UZBloom episode extension: an episode of any length, planned as "few"
	const bool uzEpisode = c.episodeMaps > 0;
	if (uzEpisode) MAP_NUM = c.episodeMaps;
	else if (Is(length, "few")) MAP_NUM = 4;
	else if (Is(length, "episode"))
		MAP_NUM = 11;
	else if (Is(length, "game"))
		MAP_NUM = 32;

	// create episode info...
	for (int ep_index = 1; ep_index <= 3; ++ep_index)
	{
		const Value ep_info = GAME->Get("EPISODES")["episode" + std::to_string(ep_index)];
		Assert(bool(ep_info));

		Table* EPI = T(Copy(c, ep_info));
		EPI->Set("levels", c.New());
		T(GAME->Get("episodes"))->Insert(EPI);
	}

	// create level info...
	for (double map = 1; map <= MAP_NUM; ++map)
	{
		double ep_index, ep_along;
		double game_along = map / MAP_NUM;

		if (map > 30)
		{
			ep_index = 3;
			ep_along = 0.5;
			game_along = 0.5;
		}
		else if (map > 20)
		{
			ep_index = 3;
			ep_along = (map - 20) / 10;
		}
		else if (map > 11)
		{
			ep_index = 2;
			ep_along = (map - 11) / 9;
		}
		else
		{
			ep_index = 1;
			ep_along = map / 11;
		}

		if (Is(length, "single"))
		{
			game_along = 0.57;
			ep_along = 0.75;
		}
		else if (Is(length, "few"))
			ep_along = game_along;

		Assert(ep_along <= 1.0);
		Assert(game_along <= 1.0);

		const Value EPI = T(GAME->Get("episodes"))->Get(ep_index);
		Assert(bool(EPI));

		Table* LEV = c.New();
		LEV->Set("episode", EPI);
		LEV->Set("name", Format2("MAP%02d", map));
		LEV->Set("patch", Format2("CWILV%02d", map - 1));
		LEV->Set("ep_along", ep_along);
		LEV->Set("game_along", game_along);

		T(EPI["levels"])->Insert(LEV);
		T(GAME->Get("levels"))->Insert(LEV);

		LEV->Set("secret_exit", GAME->Get("SECRET_EXITS")[LEV->Get("name")]);

		// secret levels
		if (!uzEpisode && (map == 31 || map == 32))
		{
			LEV->Set("is_secret", Value::Boolean(true));
			if (Is(OB_CONFIG["game"], "tnt") && (Is(OB_CONFIG["theme"], "original") || Is(OB_CONFIG["theme"], "mostly_original")))
				LEV->Set("theme_name", "egypt");
		}

		if (!uzEpisode && map == 23)
		{
			Table* style_list = c.New();
			Table* barrels = c.New();
			barrels->Set("heaps", 100);
			style_list->Set("barrels", barrels);
			LEV->Set("style_list", style_list);
		}

		// Not called "The Chasm" for nothing, right?
		if (!uzEpisode && map == 24)
		{
			Table* style_list = c.New();
			Table* steepness = c.New();
			steepness->Set("heaps", 100);
			style_list->Set("steepness", steepness);
			LEV->Set("style_list", style_list);
		}

		// the 'dist_to_end' value is used for Boss monster decisions
		// (an UZBloom episode sets it below from the end of the episode)
		if (uzEpisode) {}
		else if (map >= 26 && map <= 29)
			LEV->Set("dist_to_end", 30 - map);
		else if (map == 11 || map == 20)
			LEV->Set("dist_to_end", 1);
		else if (map == 16 || map == 23)
			LEV->Set("dist_to_end", 2);

		// prebuilt levels
		// (an UZBloom episode is fully procedural)
		if (!uzEpisode && PARAM["bool_prebuilt_levels"] == Value(1)) LEV->Set("prebuilt", GAME->Get("PREBUILT_LEVELS")[LEV->Get("name")]);

		if (LEV->Get("prebuilt")) LEV->Set("name_class", Or(LEV->Get("prebuilt")["name_class"], "BOSS"));

		// procedural gotcha management code
		if (!LEV->Get("prebuilt"))
		{
			const Value gf = PARAM["gotcha_frequency"];
			if (gf) throw NotPorted("DOOM.get_levels: gotcha_frequency " + ToString(gf));
		}

		Table* special_mode = c.New();

		if (PARAM["float_streets_mode"] && Odds(c, N(PARAM["float_streets_mode"]))) AddUnique(special_mode, "streets");
		if (PARAM["float_linear_mode"] && Odds(c, N(PARAM["float_linear_mode"]))) AddUnique(special_mode, "linear");
		if (PARAM["float_nature_mode"] && Odds(c, N(PARAM["float_nature_mode"]))) AddUnique(special_mode, "nature");

		if (!Empty(special_mode) && !LEV->Get("prebuilt"))
		{
			const Value selected_mode = Pick(c, special_mode);
			LEV->Set("has_streets", Value::Boolean(Is(selected_mode, "streets")));
			LEV->Set("is_linear", Value::Boolean(Is(selected_mode, "linear")));
			LEV->Set("is_nature", Value::Boolean(!Is(selected_mode, "streets") && !Is(selected_mode, "linear")));
		}
		else
		{
			LEV->Set("has_streets", Value::Boolean(false));
			LEV->Set("is_linear", Value::Boolean(false));
			LEV->Set("is_nature", Value::Boolean(false));
		}

		if (MAP_NUM == 1 || LuaMod(map, 10) == 3) LEV->Set("demo_lump", Format2("DEMO%d", ep_index));
	}

	// UZBloom episode: the last three levels lead to the boss, as in EPISODE
	if (uzEpisode)
	{
		Table* levels = T(GAME->Get("levels"));
		const double n = double(levels->Length());
		for (double d = 1; d <= 3 && d <= n; ++d) T(levels->Get(n - d + 1))->Set("dist_to_end", d);
	}
	// handle "dist_to_end" for FEW and EPISODE lengths
	else if (!Is(length, "single") && !Is(length, "game"))
	{
		Table* levels = T(GAME->Get("levels"));
		const double n = double(levels->Length());
		T(levels->Get(n))->Set("dist_to_end", 1);
		if (Is(length, "episode"))
		{
			T(levels->Get(n - 1))->Set("dist_to_end", 2);
			T(levels->Get(n - 2))->Set("dist_to_end", 3);
		}
	}

	DOOM_themes_alts(c);
}

//------------------------------------------------------------------------
// modules/music_swap.lua
//------------------------------------------------------------------------

// music_swap.lua:78
void MUSIC_SWAP_get_levels(Context& c, const Value&)
{
	const Value OB_CONFIG = c.Global("OB_CONFIG"), MUSIC_SWAP = c.Global("MUSIC_SWAP");
	std::string text = "[MUSIC]\n";

	Value epi_list = MUSIC_SWAP["doom2_music"];
	if (Is(OB_CONFIG["game"], "doom1") || Is(OB_CONFIG["game"], "ultdoom")) epi_list = MUSIC_SWAP["doom1_music"];

	for (const auto& [_, srcv] : Pairs("modules/music_swap.lua:94", T(epi_list)))
	{
		Table* src = T(srcv);
		Table* dest = T(Copy(c, srcv));

		// this shuffle algorithm ensures first entry is never the same
		const double count = double(dest->Length());
		for (double i = 1; i <= count - 2; ++i)
		{
			const double k = Irange(c, i + 1, double(dest->Length()));
			const Value a = dest->Get(i), b = dest->Get(k);
			dest->Set(i, b);
			dest->Set(k, a);
		}

		for (double i = 1; i <= double(src->Length()); ++i)
			text = text + ToString(src->Get(i)) + " = " + ToString(dest->Get(i)) + "\n";
	}

	T(c.Global("GAME"))->Set("music_mapping", text);
}

//------------------------------------------------------------------------
// modules/sky_generator.lua
//------------------------------------------------------------------------

// sky_generator.lua:419
void SKY_GEN_generate_skies(Context& c, const Value&)
{
	const Value GAME = c.Global("GAME"), PARAM = c.Global("PARAM"), OB_CONFIG = c.Global("OB_CONFIG");
	const Value SKY_GEN = c.Global("SKY_GEN");
	Table* episodes = T(GAME["episodes"]);

	// select episode for the starry starry night
	double starry_ep = Irange(c, 1, double(episodes->Length()));

	// less chance of it being the first episode
	if (starry_ep == 1) starry_ep = Irange(c, 1, double(episodes->Length()));

	// often have no starry sky at all
	if (Odds(c, 30)) starry_ep = -7;

	// copy all theme tables [so we can safely modify them]
	const Value all_themes = DeepCopy(c, SKY_GEN["themes"]);

	c.Print("\nSky generator:\n");

	for (const auto& [index, epiv] : Pairs("modules/sky_generator.lua:441", episodes))
	{
		Table* EPI = T(epiv);
		if (!T(EPI->Get("levels"))->Get(1)) return; // empty game episode?

		Assert(bool(EPI->Get("sky_patch")));

		const double seed = c.RandomInt();

		bool is_starry = (N(index) == starry_ep) || Odds(c, 2);

		const Value force_sky = PARAM["force_sky"];
		if (Is(force_sky, "sky_day"))
			is_starry = false;
		else if (Is(force_sky, "sky_night") || (Is(force_sky, "50") && Odds(c, 50)))
			is_starry = true;

		c.Print("Forced sky: " + force_sky.AsString() + "\n");

		bool is_nebula = is_starry && Odds(c, 60);
		if (Is(PARAM["nebula_color"], "none")) is_nebula = false;

		// only rarely combine stars + nebula + hills
		bool is_hilly = Odds(c, is_nebula ? 25 : 90);

		std::string theme_name = Pick(c, c.List({ "urban", "hell" })).AsString();
		if (Is(OB_CONFIG["theme"], "psycho")) theme_name = "psycho";

		const Value first_theme = T(EPI->Get("levels"))->Get(1)["theme_name"];
		if (Is(first_theme, "tech"))
			theme_name = "urban";
		else if (Is(first_theme, "hell"))
			theme_name = "hell";

		const Value theme = all_themes[Value(theme_name)];
		Assert(bool(theme));

		Value cloud_tab = theme["clouds"];
		Assert(bool(cloud_tab));
		Value hill_tab = theme["hills"];
		Assert(bool(hill_tab));

		Table* nebula_tab = c.New();
		nebula_tab->Set("BLUE_NEBULA", 6);
		nebula_tab->Set("RED_NEBULA", 6);
		nebula_tab->Set("BROWN_NEBULA", 4);
		nebula_tab->Set("GREEN_NEBULA", 3);

		Sky::Create(c.sky, 256, 128, 0);

		// Clouds
		if (!is_starry || is_nebula)
		{
			Value name;
			if (is_nebula)
			{
				name = KeyByProbs(c, nebula_tab);
				// don't use same one again
				nebula_tab->Set(name, N(nebula_tab->Get(name)) / 1000);
				if (!Is(PARAM["nebula_color"], "default")) name = PARAM["nebula_color"];
			}
			else
			{
				name = KeyByProbs(c, T(cloud_tab));
				T(cloud_tab)->Set(name, N(T(cloud_tab)->Get(name)) / 1000);
				if (!Is(PARAM["cloud_color"], "default")) name = PARAM["cloud_color"];
			}

			const Value colormap = SKY_GEN["colormaps"][name];
			if (!colormap) throw std::runtime_error("SKY_GEN: unknown colormap: " + ToString(name));

			c.Print("Sky theme: " + theme_name + "\n");
			c.Print("  " + NumberText(N(index)) + " = " + ToString(name) + "\n");

			SetColormap(c, 1, colormap);
			// { seed=seed, colmap=1, squish=2.0 } with the dm_extra.cc defaults
			Sky::AddClouds(c.random, c.sky, 1, 1.2, 0.0, 2.4, 2.0);

			EPI->Set("dark_prob", 10);
			T(PARAM["episode_sky_color"])->Set(index, name);
		}

		// Stars
		if (is_starry)
		{
			const Value name = "STARS";
			const Value colormap = SKY_GEN["colormaps"][name];
			if (!colormap) throw std::runtime_error("SKY_GEN: unknown colormap: STARS");

			c.Print("  " + NumberText(N(index)) + " = STARS\n");

			SetColormap(c, 1, colormap);
			// { seed=seed, colmap=1 } with the dm_extra.cc defaults
			Sky::AddStars(c.random, c.sky, 1, 3.0, 0.25);

			if (theme["dark_hills"] && Odds(c, 90)) hill_tab = theme["dark_hills"];

			EPI->Set("dark_prob", 100); // always, for flyingdeath
		}

		// Hills
		if (Is(PARAM["force_hills"], "hs_none"))
			is_hilly = false;
		else if (Is(PARAM["force_hills"], "hs_always"))
			is_hilly = true;

		if (is_hilly)
		{
			Value name = KeyByProbs(c, T(hill_tab));
			T(hill_tab)->Set(name, N(T(hill_tab)->Get(name)) / 1000);

			if (!Is(PARAM["terrain_color"], "default")) name = PARAM["terrain_color"];

			const Value colormap = SKY_GEN["colormaps"][name];
			if (!colormap) throw std::runtime_error("SKY_GEN: unknown colormap: " + ToString(name));

			c.Print("    + " + ToString(name) + "\n");

			Table* info = c.New();
			info->Set("seed", seed + 1);
			info->Set("colmap", 2);

			info->Set("max_h", Pick(c, c.List({ 0.6, 0.65, 0.7, 0.8 })));
			info->Set("min_h", Pick(c, c.List({ -0.2, -0.1 })));
			info->Set("frac_dim", Pick(c, c.List({ 1.4, 1.65, 1.8, 1.9 })));

			const Value hp = PARAM["force_hill_params"];
			if (Is(hp, "hp_hilly"))
				info->Set("max_h", Pick(c, c.List({ 0.5, 0.55, 0.6, 0.65 })));
			else if (Is(hp, "hp_mountainous"))
				info->Set("max_h", Pick(c, c.List({ .7, 0.75, 0.8, 0.85 })));
			else if (Is(hp, "hp_cavernous"))
			{
				info->Set("max_h", Pick(c, c.List({ 0.9, 1, 1.1, 1.2, 1.3 })));
				info->Set("min_h", Pick(c, c.List({ 0, 0.1, 0.2, 0.3, 0.4, 0.5 })));
			}

			// sometimes make more pointy mountains
			if (Odds(c, 50))
			{
				info->Set("power", 3.1);
				info->Set("max_h", N(info->Get("max_h")) + 0.1);
				info->Set("min_h", N(info->Get("min_h")) + 0.3);
			}

			EPI->Set("has_mountains", Value::Boolean(true));

			SetColormap(c, 2, colormap);
			// v20 passes 'frac_dim', which fsky_add_hills does not read (fracdim)
			Sky::AddHills(c.random, c.sky, 2, N(Or(info->Get("min_h"), -0.20)), N(Or(info->Get("max_h"), 0.75)), N(Or(info->Get("power"), 0.8)),
						  N(Or(info->Get("fracdim"), 1.8)));
		}

		Sky::Write(c.sky, EPI->Get("sky_patch").AsString());
		if (EPI->Get("sky_patch2")) Sky::Write(c.sky, EPI->Get("sky_patch2").AsString());
		if (EPI->Get("sky_patch3")) Sky::Write(c.sky, EPI->Get("sky_patch3").AsString());
		if (EPI->Get("sky_patch4")) Sky::Write(c.sky, EPI->Get("sky_patch4").AsString());
	}

	c.Print("\n");
}

//------------------------------------------------------------------------
// obsidian.lua hooks
//------------------------------------------------------------------------

//------------------------------------------------------------------------
// games/doom/resources.lua, ports/boom.lua (end of level and of the build)
//------------------------------------------------------------------------

// resources.lua:177 (DOOM.end_level -> DOOM.make_level_gfx). The hook is
// declared as DOOM.end_level(LEVEL) but ob_invoke_hook_with_table calls it
// as func(mod, LEVEL): its LEVEL is the game module, which has neither
// patch nor description, so v20 writes no CWILVxx name patch.
void DOOM_end_level(Context& c, const Value& LEVEL, const Value&)
{
	Table* GAME = T(c.Global("GAME"));
	// decide color set
	if (!GAME->Get("level_gfx_colors"))
	{
		Table* probs = c.New();
		probs->Set("gold", 12);
		probs->Set("silver", 3);
		probs->Set("bronze", 8);
		probs->Set("iron", 10);
		const Value kind = KeyByProbs(c, probs);
		const Value colors = c.Global("DOOM")["LEVEL_GFX_COLORS"][kind];
		Assert(bool(colors));
		GAME->Set("level_gfx_colors", colors);
	}

	SetColormap(c, 1, GAME->Get("level_gfx_colors"));

	if (LEVEL["patch"] && LEVEL["description"])
		c.gfxLumps.push_back(Gfx::NameGfx(c.sky, LEVEL["patch"].AsString(), LEVEL["description"].AsString(), 1));
}

// resources.lua:217
void DOOM_all_done(Context& c, const Value&, const Value&)
{
	const Value DOOM = c.Global("DOOM"), OB_CONFIG = c.Global("OB_CONFIG");
	const Value LGC = DOOM["LEVEL_GFX_COLORS"];

	// DOOM.make_cool_gfx
	Table* GREEN = c.List({ 0, 7, 127, 126, 125, 124, 123, 122, 120, 118, 116, 113 });
	Table* BRONZE_2 = c.List({ 0, 2, 191, 189, 187, 235, 233, 223, 221, 219, 216, 213, 210 });
	Table* RED = c.List({ 0, 2, 188, 185, 184, 183, 182, 181, 180, 179, 178, 177, 176, 175, 174, 173, 172 });
	Table* colmaps = c.List({ BRONZE_2, GREEN, RED, LGC["gold"], LGC["silver"], LGC["iron"] });
	Shuffle(c, colmaps);
	SetColormap(c, 1, colmaps->Get(1));
	SetColormap(c, 2, colmaps->Get(2));
	SetColormap(c, 3, colmaps->Get(3));
	SetColormap(c, 4, LGC["iron"]);
	SetColormap(c, 5, LGC["black"]);
	auto logo = [&](const char* lump, const char* kind, const char* image, int W, int H, int map_id) {
		c.gfxLumps.push_back(Gfx::LogoGfx(c.sky, lump, kind, image, W, H, map_id));
	};
	// patches (CEMENT1 .. CEMENT4)
	logo("WALL52_1", "p", "PILL", 128, 128, 1);
	logo("WALL53_1", "p", "BOLT", 128, 128, 2);
	logo("WALL55_1", "p", "RELIEF", 128, 128, 3);
	logo("WALL52_2", "p", "CARVE", 128, 128, 5); // O_BLACK
	// flats
	logo("O_PILL", "f", "PILL", 64, 64, 1);
	logo("O_BOLT", "f", "BOLT", 64, 64, 2);
	logo("O_RELIEF", "f", "RELIEF", 64, 64, 3);
	logo("O_CARVE", "f", "CARVE", 64, 64, 4);
	logo("O_BLACK", "f", "CARVE", 64, 64, 5);

	// DOOM.make_episode_gfx (Doom II episodes have no name_patch)
	SetColormap(c, 2, LGC["red"]);
	for (const auto& [_, EPI] : Pairs("games/doom/resources.lua:204", T(c.Global("GAME")["episodes"])))
		if (EPI["name_patch"] && EPI["description"])
			c.gfxLumps.push_back(Gfx::NameGfx(c.sky, EPI["name_patch"].AsString(), EPI["description"].AsString(), 2));

	for (const char* wad : { "doom_falls.wad", "lift_flat.wad", "metal_step.wad", "vine_dude.wad", "logos.wad", "invisible_wall.wad" })
		GuiOp(c, "wad_merge_sections", Value(std::string("games/doom/data/") + wad));
	if (Is(OB_CONFIG["game"], "doom1") || Is(OB_CONFIG["game"], "ultdoom")) GuiOp(c, "wad_merge_sections", "games/doom/data/short_bars.wad");
	GuiOp(c, "wad_insert_file", "data/endoom/ENDOOM.bin");
	if (Is(OB_CONFIG["length"], "game")) GuiOp(c, "wad_merge_sections", "games/doom/data/freedoom_face.wad");
}

// boom.lua:134 (BOOM.all_done -> BOOM.create_dehacked)
void BOOM_all_done(Context& c, const Value&, const Value&)
{
	const Value GAME = c.Global("GAME"), PARAM = c.Global("PARAM");
	std::string data = "#\n# BEX LUMP created by Obsidian\n#\n\n";
	bool strings_marker = false;

	auto add_string = [&](const std::string& id, const std::string& text) {
		if (!strings_marker)
		{
			data += "[STRINGS]\n";
			strings_marker = true;
		}
		data += id + " = " + LuaStr::Gsub(text, "\n", "\\n") + "\n";
	};

	// level names
	for (const auto& [_, L] : Pairs("ports/boom.lua:76", T(GAME["levels"])))
	{
		const Value prefix = PARAM["bex_map_prefix"];
		if (L["description"] && prefix)
		{
			const std::string name = L["name"].AsString();
			std::string id;
			if (LuaStr::Sub(name, 1, 1) == "E")
				id = prefix.AsString() + name;
			else
			{
				long long pos = 4;
				if (LuaStr::Sub(name, pos, pos) == "0") pos = pos + 1;
				id = prefix.AsString() + LuaStr::Sub(name, pos);
			}
			add_string(id, name + ": " + L["description"].AsString());
		}
	}

	// episode texts
	for (const auto& [_, EPI] : Pairs("ports/boom.lua:104", T(GAME["episodes"])))
	{
		if (EPI["mid_text"] && EPI["bex_mid_name"]) add_string(EPI["bex_mid_name"].AsString(), EPI["mid_text"].AsString());
		if (EPI["end_text"] && EPI["bex_end_name"]) add_string(EPI["bex_end_name"].AsString(), EPI["end_text"].AsString());
	}

	if (GAME["secret_text"] && PARAM["bex_secret_name"]) add_string(PARAM["bex_secret_name"].AsString(), GAME["secret_text"].AsString());
	if (GAME["secret2_text"] && PARAM["bex_secret2_name"]) add_string(PARAM["bex_secret2_name"].AsString(), GAME["secret2_text"].AsString());

	data += "\n";
	// music replacement
	if (GAME["music_mapping"])
	{
		data += GAME["music_mapping"].AsString();
		data += "\n";
	}
	GuiOp(c, "wad_add_text_lump", c.List({ "DEHACKED", data }));
}

using HookFunction = void (*)(Context&, const Value&, const Value&);

void Hook_DOOM_get_levels(Context& c, const Value& mod, const Value&) { DOOM_get_levels(c, mod); }
void Hook_MUSIC_SWAP_get_levels(Context& c, const Value& mod, const Value&) { MUSIC_SWAP_get_levels(c, mod); }
void Hook_SKY_GEN_generate_skies(Context& c, const Value& mod, const Value&) { SKY_GEN_generate_skies(c, mod); }

// Hook functions of the Doom II / Boom profile, by their source location
// (the "$f" text of the data dump).
HookFunction LookupHook(const Value& func)
{
	const std::string& where = func.AsString();
	if (where == "games/doom/levels.lua:245") return Hook_DOOM_get_levels;
	if (where == "modules/music_swap.lua:78") return Hook_MUSIC_SWAP_get_levels;
	if (where == "modules/sky_generator.lua:419") return Hook_SKY_GEN_generate_skies;
	if (where == "games/doom/resources.lua:212") return DOOM_end_level;
	if (where == "games/doom/resources.lua:217") return DOOM_all_done;
	if (where == "ports/boom.lua:134") return BOOM_all_done;
	throw NotPorted("module hook function " + where);
}

bool ob_check_ui_module(const Value& def)
{
	const Value name = def["name"];
	return name.IsString() && LuaStr::Match(name.AsString(), "^ui").has_value();
}
}

void CallModuleHook(Context& c, const Value& func, const Value& mod, const Value& arg) { LookupHook(func)(c, mod, arg); }

// obsidian.lua:2004
void ob_invoke_hook(Context& c, std::string name)
{
	// two passes, for example: setup and setup2,
	for (int pass = 1; pass <= 2; ++pass)
	{
		if (!LuaStr::Match(name, "^pre_setup"))
		{
			for (const auto& [_, mod] : Pairs("scripts/obsidian.lua:2008", T(c.Global("GAME")["modules"])))
			{
				const Value func = mod["hooks"] ? mod["hooks"][Value(name)] : Value{};
				if (func) LookupHook(func)(c, mod, Value{});
			}
		}
		for (const auto& [_, mod] : Pairs("scripts/obsidian.lua:2016", T(c.Global("OB_MODULES"))))
		{
			if (ob_check_ui_module(mod))
			{
				const Value func = mod["hooks"] ? mod["hooks"][Value(name)] : Value{};
				if (func) LookupHook(func)(c, mod, Value{});
			}
		}
		name = name + "2";
	}
}

//------------------------------------------------------------------------
// level.lua
//------------------------------------------------------------------------

// level.lua:1876
void Level_choose_themes(Context& c)
{
	const Value GAME = c.Global("GAME"), OB_CONFIG = c.Global("OB_CONFIG"), OB_THEMES = c.Global("OB_THEMES");
	Table* theme_tab = c.New();

	bool do_mostly = false;
	bool do_less = false;

	auto collect_mixed_themes = [&]() {
		for (const auto& [name, info] : Pairs("scripts/level.lua:1883", T(OB_THEMES)))
			if (info["shown"] && info["mixed_prob"]) theme_tab->Set(name, info["mixed_prob"]);

		if (Empty(theme_tab)) throw std::runtime_error("Game is missing usable themes.");
	};

	auto set_a_theme = [&](Table* LEV, Value name) {
		Assert(bool(name));

		// don't overwrite theme of special levels
		if (LEV->Get("theme_name")) name = LEV->Get("theme_name");

		// special handling for Psychedelic theme
		if (Is(name, "psycho"))
		{
			LEV->Set("psychedelic", Value::Boolean(true));
			if (!LEV->Get("name_class") && LuaMod(N(LEV->Get("id")), 2) == 1) LEV->Set("name_class", "PSYCHO");
			// pick a real theme to use
			name = KeyByProbs(c, theme_tab);
		}

		const Value info = OB_THEMES[name];
		if (!info) throw std::runtime_error("Internal error : unknown OB_THEME: " + ToString(name));

		LEV->Set("theme_name", name);
		LEV->Set("theme", GAME["THEMES"][name]);
		if (!LEV->Get("theme")) throw std::runtime_error("Unknown theme : " + ToString(name));

		// this is optional (may be nil)
		LEV->Set("name_class", Or(LEV->Get("name_class"), info["name_class"]));

		c.Print("Theme for level " + ToString(LEV->Get("name")) + " = " + ToString(LEV->Get("theme_name")) + "\n");
	};

	auto decide_mixins = [&](Table* EPI, const Value& main_theme, Table* mixins, std::string_view mode) {
		Table* new_tab = T(Copy(c, theme_tab));
		new_tab->Set(main_theme, Value{});
		if (Empty(new_tab)) return;

		Table* levels = T(EPI->Get("levels"));
		if (mode == "mostly")
		{
			double pos = N(Pick(c, c.List({ 3, 4, 4, 5, 5, 6 })));
			while (pos <= double(levels->Length()))
			{
				const Value LEV = levels->Get(pos);
				mixins->Set(LEV["name"], KeyByProbs(c, new_tab));
				pos = pos + N(Pick(c, c.List({ 3, 4, 4, 5, 5 })));
			}
		}
		else if (mode == "less")
		{
			double pos = 1;
			double countdown = Irange(c, 0, 3);
			Value prev_theme = KeyByProbs(c, new_tab);
			new_tab->Set(prev_theme, N(new_tab->Get(prev_theme)) / 10);

			while (pos <= double(levels->Length()))
			{
				const Value LEV = levels->Get(pos);
				if (countdown > 0)
				{
					mixins->Set(LEV["name"], prev_theme);
					countdown = countdown - 1;
				}
				else if (countdown <= 0)
				{
					mixins->Set(LEV["name"], main_theme);
					countdown = N(Pick(c, c.List({ 2, 3, 3, 4, 4, 5 })));
					prev_theme = KeyByProbs(c, new_tab);
					new_tab->Set(prev_theme, N(new_tab->Get(prev_theme)) / 10);
				}
				pos = pos + 1;
			}
		}
	};

	auto grow_episode_list = [&](Table* list) {
		if (list->Length() == 1)
		{
			list->Insert(list->Get(1));
			list->Insert(list->Get(1));
		}
		if (list->Length() == 2)
		{
			const double dist = N(Sel(c, 70, 0, 1));
			list->Insert(list->Get(1 + dist));
			list->Insert(list->Get(2 - dist));
		}
		Assert(list->Length() >= 3);

		// concatenate a shuffled copy of the list, doubling its size
		Table* shuffled = T(Copy(c, list));
		Shuffle(c, shuffled);
		Append(list, shuffled);
	};

	auto create_episode_list = [&](double want_num) -> Table* {
		Table* list = c.New();
		Table* tab = T(Copy(c, theme_tab));
		Size(theme_tab); // local total = table.size(theme_tab)

		while (!Empty(tab))
		{
			const Value name = KeyByProbs(c, tab);
			tab->Set(name, Value{});
			list->Insert(name);
		}

		Tostr(c, list); // gui.debugf argument

		// grow list until it is large enough
		while (double(list->Length()) < want_num) grow_episode_list(list);

		Tostr(c, list); // gui.debugf argument
		return list;
	};

	auto set_an_episode = [&](Table* EPI, const Value& name) {
		Table* mixins = c.New();
		if (do_mostly) decide_mixins(EPI, name, mixins, "mostly");
		if (do_less) decide_mixins(EPI, name, mixins, "less");

		for (const auto& [_, LEV] : Pairs("scripts/level.lua:2042", T(EPI->Get("levels")))) set_a_theme(T(LEV), Or(mixins->Get(LEV["name"]), name));
	};

	auto set_single_theme = [&](const Value& theme_name) {
		for (const auto& [_, episode] : Pairs("scripts/level.lua:2049", T(GAME["episodes"]))) set_an_episode(T(episode), theme_name);
	};

	auto set_jumbled_themes = [&]() {
		Value last_theme;
		for (const auto& [_, LEV] : Pairs("scripts/level.lua:2058", T(GAME["levels"])))
		{
			Table* tab = T(Copy(c, theme_tab));
			// prefer a different theme than the last one
			if (last_theme) tab->Set(last_theme, N(tab->Get(last_theme)) / 10);
			last_theme = KeyByProbs(c, tab);
			set_a_theme(T(LEV), last_theme);
		}
	};

	auto set_original_themes = [&]() {
		for (const auto& [_, EPI] : Pairs("scripts/level.lua:2074", T(GAME["episodes"])))
		{
			if (!EPI["theme"]) throw std::runtime_error("Broken episode def : missing 'theme' field");
			set_an_episode(T(EPI), EPI["theme"]);
		}
	};

	auto set_episodic_themes = [&]() {
		const double num_eps = double(T(GAME["episodes"])->Length());
		Table* episode_list = create_episode_list(num_eps);
		for (const auto& [_, EPI] : Pairs("scripts/level.lua:2089", T(GAME["episodes"]))) set_an_episode(T(EPI), episode_list->Get(EPI["id"]));
	};

	auto set_bit_mixed_themes = [&]() {
		Table* BIT_MIXED_PROBS = c.List({ 0, 30, 60, 40 });
		Table* levels = T(GAME["levels"]);
		const double num_levels = double(levels->Length());
		Table* episode_list = create_episode_list(num_levels);

		double pos = 1;
		while (pos <= num_levels)
		{
			const Value name = episode_list->Remove(1);
			Assert(bool(name));
			const Value info = OB_THEMES[name];

			double length = double(IndexByProbs(c, BIT_MIXED_PROBS));
			if (info["bit_limited"]) length = 1;

			for (double i = 1; i <= length; ++i)
			{
				set_a_theme(T(levels->Get(pos)), name);
				pos = pos + 1;
				if (pos > num_levels) break;
			}
		}
	};

	// Level_choose_themes
	c.Print("\n");

	// need to do this first
	collect_mixed_themes();

	Value theme = OB_CONFIG["theme"];

	// extract the part after the "mostly_" or "less_" prefix
	const auto mostly_theme = LuaStr::Match(theme.AsString(), "mostly_(%w+)");
	if (mostly_theme)
	{
		do_mostly = true;
		theme = (*mostly_theme)[0].text;
	}

	if (Is(OB_CONFIG["mixin_type"], "mostly"))
		do_mostly = true;
	else if (Is(OB_CONFIG["mixin_type"], "less"))
		do_less = true;

	if (Is(theme, "original"))
	{
		set_original_themes();
		return;
	}
	if (Is(theme, "epi"))
	{
		set_episodic_themes();
		return;
	}
	if (Is(theme, "bit_mixed"))
	{
		set_bit_mixed_themes();
		return;
	}
	if (Is(theme, "jumble"))
	{
		set_jumbled_themes();
		return;
	}

	// the user has specified the main theme
	set_single_theme(theme);
}

// seed.lua:557
Table* Seed_init(Context& c, Table* LEVEL)
{
	const double SEED_W = N(c.Global("SEED_W")), SEED_H = N(c.Global("SEED_H")), SEED_SIZE = N(c.Global("SEED_SIZE"));
	// table.array_2D(SEED_W, SEED_H)
	Table* SEEDS = c.New();
	SEEDS->Set("w", SEED_W);
	SEEDS->Set("h", SEED_H);
	for (double x = 1; x <= SEED_W; ++x) SEEDS->Set(x, c.New());

	// offset the map in DOOM for flat alignment
	c.SetGlobal("BASE_X", 32);
	c.SetGlobal("BASE_Y", 32);

	const double BASE_X = 32 - Int(SEED_W / 2) * SEED_SIZE;
	const double BASE_Y = 32 - Int(SEED_H / 2) * SEED_SIZE;
	c.SetGlobal("BASE_X", BASE_X);
	c.SetGlobal("BASE_Y", BASE_Y);

	for (double sx = 1; sx <= SEED_W; ++sx)
		for (double sy = 1; sy <= SEED_H; ++sy)
		{
			const double x1 = BASE_X + (sx - 1) * SEED_SIZE;
			const double y1 = BASE_Y + (sy - 1) * SEED_SIZE;
			T(SEEDS->Get(sx))->Set(sy, Seed_create(c, sx, sy, x1, y1));
		}

	// init depot locations [ for teleport-in monsters ]
	LEVEL->Set("depot_locs", c.New());

	const double depot_x = BASE_X;
	const double depot_y = BASE_Y + SEED_H * SEED_SIZE;

	for (double row = 0; row <= 2; ++row)
		for (double col = 0; col <= Int(SEED_W / 3) - 1; ++col)
		{
			Table* loc = c.New();
			loc->Set("x", depot_x + col * 3 * SEED_SIZE);
			loc->Set("y", depot_y + row * 6 * SEED_SIZE + 64);
			T(LEVEL->Get("depot_locs"))->Insert(loc);
		}
	return SEEDS;
}

// level.lua:2186
void Level_do_styles(Context& c, Table* LEVEL)
{
	const Value GAME = c.Global("GAME"), OB_CONFIG = c.Global("OB_CONFIG"), PARAM = c.Global("PARAM");
	const Value GLOBAL_STYLE_LIST = c.Global("GLOBAL_STYLE_LIST"), THEME = c.Global("THEME");

	Table* style_tab = T(Copy(c, GLOBAL_STYLE_LIST));

	// game, level and theme specific style_lists
	if (GAME["STYLE_LIST"]) Merge(c, style_tab, T(GAME["STYLE_LIST"]));
	if (LEVEL->Get("style_list")) Merge(c, style_tab, T(LEVEL->Get("style_list")));
	if (THEME["style_list"]) Merge(c, style_tab, T(THEME["style_list"]));

	// decide the values
	Table* STYLE = c.New();
	c.SetGlobal("STYLE", STYLE);

	for (const auto& [name, prob_tab] : Pairs("scripts/level.lua:2207", style_tab)) STYLE->Set(name, KeyByProbs(c, T(prob_tab)));

	// apply user settings
	for (const auto& [name, _] : Pairs("scripts/level.lua:2212", T(GLOBAL_STYLE_LIST)))
		if (OB_CONFIG[name] && !Is(OB_CONFIG[name], "mixed")) STYLE->Set(name, OB_CONFIG[name]);

	if (LEVEL->Get("psychedelic"))
	{
		// brush.lua:520 Mat_prepare_trip: build the psychedelic mapping
		Table* m_before = c.New();
		Table* m_after = c.New();
		for (const auto& [m, def] : Pairs("scripts/brush.lua:526", T(GAME["MATERIALS"])))
		{
			const std::string name = m.IsString() ? m.AsString() : std::string();
			if (!def["sane"] && !def["rail_h"] && !(LuaStr::Sub(name, 1, 1) == "_") && !(LuaStr::Sub(name, 1, 2) == "SW") &&
				!(LuaStr::Sub(name, 1, 3) == "BUT"))
			{
				m_before->Insert(m);
				m_after->Insert(m);
			}
		}
		Shuffle(c, m_after);
		Table* psycho_map = c.New();
		LEVEL->Set("psycho_map", psycho_map);
		for (double i = 1; i <= double(m_before->Length()); ++i) psycho_map->Set(m_before->Get(i), m_after->Get(i));
	}

	if (LEVEL->Get("is_procedural_gotcha")) throw NotPorted("Level_do_styles: procedural gotcha");
}

// prefab.lua:306
void Fab_update_skip_prob(Context& c)
{
	for (const auto& [name, defv] : Pairs("scripts/prefab.lua:307", T(c.Global("PREFABS"))))
	{
		Table* def = T(defv);
		if (Index(def, "skip_prob"))
		{
			if (Odds(c, N(Index(def, "skip_prob"))))
				def->Set("use_prob", 0);
			else
				def->Set("use_prob", Index(def, "prob"));
		}

		if (Index(def, "prob_skew") && !(Index(def, "use_prob") == Value(0)))
		{
			const double prob_skew = N(Index(def, "prob_skew"));
			const double half_skew = (1.0 + prob_skew) / 2.0;
			const double final_skew = N(Pick(c, c.List({ 1 / prob_skew, 1 / half_skew, 1.0, half_skew, prob_skew })));
			def->Set("use_prob", N(Index(def, "prob")) * final_skew);
		}
	}
}

// level.lua:2586, up to Level_build_it
void Level_make_level(Context& c, Table* LEV)
{
	const Value GAME = c.Global("GAME"), OB_CONFIG = c.Global("OB_CONFIG");
	Assert(LEV != nullptr);
	Assert(bool(LEV->Get("name")));

	const Value index = LEV->Get("id");
	const double total = double(T(GAME["levels"])->Length());

	// debugging aid : ability to build only a particular level
	if (OB_CONFIG["only"]) throw NotPorted("Level_make_level: OB_CONFIG.only");

	// must create the description before the copy (else games/modules won't see it)
	if (!LEV->Get("description") && LEV->Get("name_class")) LEV->Set("description", Naming_grab_one(c, LEV->Get("name_class").AsString()));

	if (LEV->Get("is_procedural_gotcha")) LEV->Set("description", Naming_grab_one(c, "BOSS"));

	if (LEV->Get("description")) c.Print("Level " + ToString(LEV->Get("id")) + " title: " + ToString(LEV->Get("description")));

	// copy level info, so that all new information added into the LEVEL
	// object by the generator can be garbage collected once this level is
	// finished.
	Table* LEVEL = T(Copy(c, LEV));
	Table* SEEDS = Seed_init(c, LEVEL);

	GuiOp(c, "at_level", c.List({ LEVEL->Get("name"), index, total }));

	c.Print("\n\n~~~~~~| " + ToString(LEVEL->Get("name")) + " |~~~~~~\n");

	LEVEL->Set("ids", c.New());

	const Value theme = LEVEL->Get("theme");
	Assert(bool(theme));
	Table* THEME = T(Copy(c, theme));
	c.SetGlobal("THEME", THEME);

	if (GAME["THEMES"]["DEFAULTS"]) MergeMissing(THEME, T(GAME["THEMES"]["DEFAULTS"]));

	// use a pre-built level ?
	if (LEVEL->Get("prebuilt"))
	{
		ob_invoke_hook_with_table(c, "begin_level", LEVEL);

		// level.lua:2563 Level_handle_prebuilt: randomly pick one
		Table* probs = c.New();
		for (const auto& [index, info] : Pairs("scripts/level.lua:2567", T(LEVEL->Get("prebuilt")))) probs->Set(index, Or(info["prob"], 50));
		const Value info = LEVEL->Get("prebuilt")[double(IndexByProbs(c, probs))];
		Assert(bool(info));
		Assert(bool(info["file"]));
		Assert(bool(info["map"]));
		if (Is(GAME["format"], "doom"))
		{
			// gui.wad_transfer_map(file, map, name): the map is copied from the WAD
			GuiOp(c, "wad_transfer_map", c.List({ info["file"], info["map"], LEVEL->Get("name") }));
			Csg::Doom::MapOutput none;
			Csg::Doom::FinishedLevels().emplace_back(LEVEL->Get("name").AsString(), none);
		}

		LEVEL->Set("SEEDS", Copy(c, SEEDS));
		ob_invoke_hook_with_table(c, "end_level", LEVEL);
		// v20: these loops clear LEVEL[value] and SEEDS[value]
		for (const auto& [_, k] : Pairs("scripts/level.lua:2655", LEVEL)) LEVEL->Set(k, Value{});
		for (const auto& [_, k] : Pairs("scripts/level.lua:2658", SEEDS)) SEEDS->Set(k, Value{});
		return;
	}

	LEVEL->Set("secondary_importants", c.New());

	Csg::CSG_begin_level(); // gui.begin_level()
	GuiOp(c, "property", c.List({ "level_name", LEVEL->Get("name") }));

	Level_do_styles(c, LEVEL);

	// skip_probs for fabs are now evaluated on a per-level basis.
	Fab_update_skip_prob(c);

	ob_invoke_hook_with_table(c, "begin_level", LEVEL);

	Tostr(c, c.Global("STYLE"), 1); // gui.printf argument

	const Value error_mat = GAME["MATERIALS"]["_ERROR"];
	Assert(bool(error_mat));

	GuiOp(c, "property", c.List({ "error_tex", error_mat["t"] }));
	GuiOp(c, "property", c.List({ "error_flat", Or(error_mat["f"], error_mat["t"]) }));

	if (LEVEL->Get("description") && !Is(OB_CONFIG["batch"], "yes")) GuiOp(c, "property", c.List({ "description", LEVEL->Get("description") }));

	LEVEL->Set("PREFABS", Copy(c, c.Global("PREFABS")));

	// verification: the locals of Level_build_it are the dump roots
	c.SetGlobal("LEVEL", LEVEL);
	c.SetGlobal("SEEDS", SEEDS);
	c.Reached("function Level_build_it(LEVEL, SEEDS)");

	Level_build_it(c, LEVEL, SEEDS);

	LEVEL->Set("SEEDS", Copy(c, SEEDS));
	ob_invoke_hook_with_table(c, "end_level", LEVEL);

	// gui.end_level(): the CSG backend writes the Doom map of this level
	c.Stage(StageGeometry);
	Csg::dummy_wall_tex = error_mat["t"].AsString();
	Csg::dummy_plane_tex = Or(error_mat["f"], error_mat["t"]).AsString();
	Csg::Doom::BeginLevel();
	Csg::CSG_DOOM_Write();
	Csg::Doom::FinishedLevels().emplace_back(LEVEL->Get("name").AsString(), Csg::Doom::Output());
	if (c.director) Director_verify(c, LEVEL, Csg::Doom::FinishedLevels().back().second);
	Csg::CSG_end_level();

	// v20: these loops clear LEVEL[value] and SEEDS[value]
	for (const auto& [_, k] : Pairs("scripts/level.lua:2715", LEVEL)) LEVEL->Set(k, Value{});
	for (const auto& [_, k] : Pairs("scripts/level.lua:2718", SEEDS)) SEEDS->Set(k, Value{});
	c.SetGlobal("LEVEL", Value{});
	c.SetGlobal("SEEDS", Value{});
}

// level.lua:2732, up to the first Level_make_level
// UZBloom: the random stream of level k of an episode (SplitMix64 of the
// campaign seed and the level number)
uint64_t EpisodeLevelSeed(uint64_t seed, int level)
{
	uint64_t z = seed + 0x9E3779B97F4A7C15ull * uint64_t(level + 1);
	z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ull;
	z = (z ^ (z >> 27)) * 0x94D049BB133111EBull;
	return z ^ (z >> 31);
}

void Level_make_all(Context& c)
{
	Table* GAME = T(c.Global("GAME"));
	const Value OB_CONFIG = c.Global("OB_CONFIG"), PARAM = c.Global("PARAM");
	GAME->Set("levels", c.New());
	GAME->Set("episodes", c.New());

	// semi-supported games warning
	{
		Table* t = c.New();
		Table* games = c.New();
		games->Set("nukem", 1);
		games->Set("quake", 1);
		t->Set("game", games);
		if (ob_match_game(c, t))
			if (!PARAM["bool_experimental_games"] || PARAM["bool_experimental_games"] == Value(0))
				throw std::runtime_error("Warning: The game that you have selected is in an experimental state.");
	}

	// limit-removing engine warning
	if (Is(OB_CONFIG["port"], "limit_removing"))
	{
		Table* t = c.New();
		t->Set("game", "doomish");
		if (ob_match_game(c, t))
			if (!PARAM["bool_suppress_nolimit_warning"] || PARAM["bool_suppress_nolimit_warning"] == Value(0))
				throw std::runtime_error("Warning: Limit-Removing uses a very basic set of prefabs.");
	}

	ob_invoke_hook(c, "get_levels");
	c.Reached("ob_invoke_hook(\"get_levels\")");

	if (T(GAME->Get("levels"))->Length() == 0) throw std::runtime_error("Level list is empty!");

	IndexUp(T(GAME->Get("levels")));
	IndexUp(T(GAME->Get("episodes")));

	Level_choose_themes(c);
	c.Reached("Level_choose_themes()");

	ob_invoke_hook(c, "get_levels_after_themes");
	c.Reached("ob_invoke_hook(\"get_levels_after_themes\")");

	for (const auto& [k, v] : Pairs("scripts/level.lua:2763", T(GAME->Get("PICKUPS"))))
		if (!v["name"]) T(v)->Set("name", k);

	for (const auto& [k, v] : Pairs("scripts/level.lua:2767", T(GAME->Get("NICE_ITEMS"))))
		if (!v["name"]) T(v)->Set("name", k);

	Episode_plan_game(c);
	c.Reached("Episode_plan_game()");

	if (PARAM["title_screen_source"]) throw NotPorted("Level_make_all: title_screen_source");

	if (PARAM["bool_sub_titles"] && PARAM["bool_sub_titles"] == Value(1)) GAME->Set("sub_title", Value{});

	Title_generate(c);
	c.Reached("Title_generate()");

	for (const auto& [_, EPI] : Pairs("scripts/level.lua:2835", T(GAME->Get("episodes"))))
	{
		c.SetGlobal("EPISODE", EPI);
		T(EPI)->Set("seen_weapons", c.New());

		for (const auto& [__, LEV] : Pairs("scripts/level.lua:2840", T(EPI["levels"])))
		{
			// UZBloom episode: only the requested level is built, from a random
			// stream of its own, so that each map can be generated on demand
			if (c.buildLevel > 0)
			{
				if (!(LEV["id"].IsNumber() && LEV["id"].AsNumber() == c.buildLevel)) continue;
				// UZBloom Advanced: attempt k > 0 of a rejected map uses another
				// stream (attempt 0 is the stream of v20's episode extension)
				c.random.Reseed(EpisodeLevelSeed(c.seed, c.buildLevel) ^ (c.attempt > 0 ? EpisodeLevelSeed(0xA77E3B7ull, c.attempt) : 0));
			}
			T(LEV)->Set("allowances", c.New());

			if (PARAM["float_historical_oblige_v2"]) throw NotPorted("Level_make_all: historical Oblige v2 levels");

			GuiOp(c, "minimap_enable");
			Level_make_level(c, T(LEV));
		}
	}

	ob_invoke_hook(c, "all_done");

	// ScriptMan_init(): ZScript, DECORATE, GLDEFS, MAPINFO and other lumps of
	// the ZDoom-family and EDGE ports; nothing is drawn from the generator
	GuiOp(c, "ScriptMan_init");
}
}
