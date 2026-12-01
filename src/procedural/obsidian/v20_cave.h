// SPDX-License-Identifier: GPL-3.0-or-later
// C++ port of Obsidian v20 caves and parks (scripts/cave.lua, automata.lua).
// Copyright (C) 2006-2017 Andrew Apted, 2018-2022 MsrSgtShooterPerson and the
// Obsidian team. GPL-2.0-or-later, used under the GPLv3 option.
#pragma once

#include "v20_level.h"
#include "v20_lua.h"

namespace BloomProc::Obsidian::V20
{
void Cave_build_a_cave(Context& c, const Value& R, const Value& entry_h, const Value& SEEDS, Table* LEVEL);
Value Cave_find_area_for_room(const Value& R);
void Cave_setup_stuff(Context& c, const Value& area, const Value& SEEDS);
void Cave_collect_walk_rects(Context& c, const Value& R, const Value& area);
void Cave_map_usable_area(const Value& area);
void Cave_clear_walk_rects(const Value& area);
bool Cave_cell_touches_map_edge(Table* LEVEL, const Value& area, double cx, double cy);
bool Cave_cell_touches_room(Context& c, const Value& area, double cx, double cy, const Value& R, const Value& SEEDS);
void Area_pick_facing_rooms(Context& c, Table* LEVEL, const Value& SEEDS);
void Cave_prepare_scenic_vista(Context& c, Table* LEVEL, const Value& area);
void Cave_build_a_scenic_vista(Context& c, Table* LEVEL, const Value& area, const Value& SEEDS);
void Layout_scenic_vistas(Context& c, Table* LEVEL, const Value& SEEDS);
void Cave_build_a_park(Context& c, Table* LEVEL, const Value& R, const Value& entry_h, const Value& SEEDS);
}
