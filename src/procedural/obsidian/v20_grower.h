// SPDX-License-Identifier: GPL-3.0-or-later
// C++ port of Obsidian v20 scripts/grower.lua and the room creation driver of
// scripts/area.lua. Copyright (C) 2015-2017 Andrew Apted, 2018-2022
// MsrSgtShooterPerson and the Obsidian team. GPL-2.0-or-later, used under the
// GPLv3 option.
#pragma once

#include "v20_level.h"

#include <string>
#include <utility>

namespace BloomProc::Obsidian::V20
{
void Grower_setup_caves(Context& c, Table* LEVEL);
Table* Grower_new_prelim_conn(Context& c, Table* LEVEL, Table* R1, Table* R2, const Value& kind);
void Grower_kill_prelim_conn(Context& c, Table* LEVEL, Table* PC);
Table* Grower_add_room(Context& c, Table* LEVEL, const Value& parent_R, Table* info, Table* trunk, const Value& rule);
void Grower_kill_room(Context& c, const Value& SEEDS, Table* LEVEL, Table* R);
void Grower_grammatical_pass(Context& c, const Value& SEEDS, Table* LEVEL, Table* R, const std::string& pass,
	double apply_num, double stop_prob, const Value& parent_rule, bool is_create, bool is_emergency);
void Grower_grammatical_room(Context& c, const Value& SEEDS, Table* LEVEL, Table* R, std::string pass, bool is_emergency = false);
void Grower_clean_up_links(Context& c, const Value& SEEDS, Table* LEVEL, Table* R, bool do_all);
void Grower_prune_hallway(Context& c, const Value& SEEDS, Table* LEVEL, Table* R);
void Grower_grow_room(Context& c, const Value& SEEDS, Table* LEVEL, Table* R);
void Grower_sprout_room(Context& c, const Value& SEEDS, Table* LEVEL, Table* R);
void Grower_make_street(Context& c, Table* R, const Value& SEEDS, Table* LEVEL);
Table* Grower_create_and_grow_room(Context& c, const Value& SEEDS, Table* LEVEL, Table* trunk, const Value& mode, Table* info);
Table* Grower_add_a_trunk(Context& c, Table* LEVEL);
void Grower_kill_a_trunk(Table* LEVEL, Table* TR);
void Grower_begin_trunks(Context& c, Table* LEVEL, const Value& SEEDS);
void Grower_add_teleporter_trunk(Context& c, const Value& SEEDS, Table* LEVEL, Table* parent_R, bool is_emergency);
void Grower_calc_rule_probs(Context& c, Table* LEVEL);
std::pair<double, double> Grower_determine_coverage(Context& c, const Value& SEEDS, Table* LEVEL);
void Grower_split_liquids(Context& c, const Value& SEEDS, Table* LEVEL);
void Grower_grow_all_rooms(Context& c, const Value& SEEDS, Table* LEVEL);
void Grower_cave_stats(Table* LEVEL);
void Grower_decorate_rooms(Context& c, const Value& SEEDS, Table* LEVEL);
void Grower_expand_parks(Context& c, const Value& SEEDS, Table* LEVEL);
void Grower_decide_extents(Context& c, Table* LEVEL);
void Grower_create_rooms(Context& c, Table* LEVEL, Table* SEEDS);
void Area_create_rooms(Context& c, Table* LEVEL, Table* SEEDS);
}
