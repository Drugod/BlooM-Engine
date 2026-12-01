// SPDX-License-Identifier: GPL-3.0-or-later
// Port of the episode and level preparation of Obsidian v20 (cdb1b64d):
// level.lua Level_make_all / Level_make_level up to Level_build_it, the
// get_levels hooks of the Doom II / Boom profile (games/doom/levels.lua,
// modules/music_swap.lua, modules/sky_generator.lua), naming.lua and
// title_gen.lua. Copyright (C) 2006-2017 Andrew Apted, 2018-2022 the
// Obsidian team. GPL-2.0-or-later, used under the GPLv3 option.
#pragma once

#include "v20_util.h"

#include <string>

namespace BloomProc::Obsidian::V20
{
// naming.lua
void Naming_init(Context& c);
Value Naming_grab_one(Context& c, const std::string& theme);

// obsidian.lua
void ob_invoke_hook(Context& c, std::string name);
// Calls a module hook function (by its v20 source location) of the profile;
// NotPorted for other hooks.
void CallModuleHook(Context& c, const Value& func, const Value& mod, const Value& arg);

// level.lua: episode planning (v20_episode.cpp)
std::pair<double, double> Level_determine_map_size(Context& c, Table* LEV);
void Episode_determine_map_sizes(Context& c);
void Episode_pick_names(Context& c);
void Episode_decide_specials(Context& c);
void Episode_plan_monsters(Context& c);
void Episode_plan_weapons(Context& c);
void Episode_plan_items(Context& c);
void Episode_plan_game(Context& c);

// level.lua: themes, styles and the level driver (v20_prepare.cpp)
void Level_choose_themes(Context& c);
void Level_do_styles(Context& c, Table* LEVEL);
Table* Seed_init(Context& c, Table* LEVEL);
void Fab_update_skip_prob(Context& c);
void Level_make_level(Context& c, Table* LEV);
void Level_make_all(Context& c);
// UZBloom episode extension: the seed of the random stream of level k
uint64_t EpisodeLevelSeed(uint64_t seed, int level);

// ob_build_setup random parts (v20_factory.cpp): the Oblige v2 level plans
// of DOOM.factory_setup and the prefab probabilities of Fab_load_all_definitions
void Factory_plan_levels(Context& c);
void Fab_calc_all_probs(Context& c);

// title_gen.lua (v20_title.cpp)
void Title_generate(Context& c);
}
