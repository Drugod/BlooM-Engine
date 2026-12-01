// SPDX-License-Identifier: GPL-3.0-or-later
// C++ port of Obsidian v20 scripts/quest.lua and related monster setup.
// Copyright (C) 2006-2017 Andrew Apted, 2018-2022 MsrSgtShooterPerson and the
// Obsidian team. GPL-2.0-or-later, used under the GPLv3 option.
#pragma once

#include "v20_level.h"
#include "v20_lua.h"

namespace BloomProc::Obsidian::V20
{
double Room_total_conns(Table* R, bool ignore_secrets);
Value Room_hallway_other_conn(Table* H, const Value& C1);
Value Room_secret_entry_conn(Table* R, const Value& skip_room);
Value Conn_other_room(const Value& C, const Value& R);
Value Conn_other_area(const Value& C, const Value& A);

void Monster_init(Context& c, Table* LEVEL);
void Monster_prepare(Context& c, Table* LEVEL);

Table* Quest_new(Context& c, Table* LEVEL);
Table* QuestNode_new(Context& c, Table* LEVEL);
Table* Zone_new(Context& c, Table* LEVEL);
Table* Goal_new(Context& c, Table* LEVEL, const Value& kind);
double Quest_size_of_room_set(Table* rooms);
void Quest_make_room_secret(Table* R);
void Quest_create_initial_quest(Context& c, Table* LEVEL);
bool Room_is_unused_leaf(Table* R);
double Room_usable_chunks(Table* R);
void Quest_eval_divide_at_conn(Context& c, const Value& C, const Value& goal, Table* info);
void Quest_perform_division(Context& c, Table* LEVEL, Table* info);
bool Quest_scan_all_conns(Context& c, Table* LEVEL, Table* new_goals, const Value& do_quest);
void Quest_add_major_quests(Context& c, Table* LEVEL);
bool Room_has_teleporter(Table* R);
void Quest_calc_exit_dists(Table* LEVEL);
void Quest_start_room(Context& c, Table* LEVEL);
void Quest_order_by_visit(Context& c, Table* LEVEL);
void Quest_find_backtracks(Context& c, Table* LEVEL);
void Area_spread_zones(Context& c, Table* LEVEL);
void Quest_create_zones(Context& c, Table* LEVEL);
void Quest_big_secrets(Context& c, Table* LEVEL);
Value ob_resolve_theme_keyword(Context& c, const Value& T_);
void Quest_room_themes(Context& c, Table* LEVEL);
void Quest_add_weapons(Context& c, Table* LEVEL);
void Quest_nice_items(Context& c, Table* LEVEL);
void Monster_pacing(Context& c, Table* LEVEL);
void Monster_assign_bosses(Context& c, Table* LEVEL);
void Quest_make_quests(Context& c, Table* LEVEL);
}
