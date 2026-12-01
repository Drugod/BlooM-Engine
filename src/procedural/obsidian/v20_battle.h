// SPDX-License-Identifier: GPL-3.0-or-later
// C++ port of Obsidian v20 battles and pickups (scripts/monster.lua,
// fight.lua, item.lua). Copyright (C) 2006-2017 Andrew Apted, 2018-2022
// MsrSgtShooterPerson and the Obsidian team. GPL-2.0-or-later, used under the
// GPLv3 option.
#pragma once

#include "v20_level.h"
#include "v20_lua.h"

namespace BloomProc::Obsidian::V20
{
void Player_init(Context& c, Table* LEVEL);
void Player_give_weapon(Context& c, Table* LEVEL, const Value& weapon, const Value& only_CL);
void Player_give_map_stuff(Context& c, Table* LEVEL);
void Player_give_stuff(Context& c, const Value& hmodel, const Value& give_list);
void Player_give_room_stuff(Context& c, Table* LEVEL, const Value& R);
double Player_firepower(Context& c, Table* LEVEL);
bool Player_has_weapon(Context& c, Table* LEVEL, const Value& weap_needed);
double Player_max_damage(Context& c, Table* LEVEL);
Table* Player_find_initial_weapons(Context& c, Table* LEVEL);
void Player_weapon_palettes(Context& c, Table* LEVEL);
void Monster_zone_palettes(Context& c, Table* LEVEL);
void Monster_collect_big_spots(Context& c, const Value& R);
void Monster_visibility(Context& c, const Value& R);
void Monster_fill_room(Context& c, Table* LEVEL, const Value& R, const Value& SEEDS);
void Item_simulate_battle(Context& c, Table* LEVEL, const Value& R);
void Monster_show_stats(Context& c, Table* LEVEL);
void Monster_make_battles(Context& c, Table* LEVEL, const Value& SEEDS);
double Monster_dist_between_spots(const Value& A, const Value& B, double z_penalty = 1000);
Table* Monster_split_spots(Context& c, const Value& list, double max_size);
void Item_distribute_stats(Context& c, Table* LEVEL);
void Item_pickups_for_class(Context& c, Table* LEVEL, const Value& CL);
void Item_add_pickups(Context& c, Table* LEVEL);
}
