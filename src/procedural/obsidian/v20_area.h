// SPDX-License-Identifier: GPL-3.0-or-later
// C++ port of Obsidian v20 scripts/area.lua (after room growth).
// Copyright (C) 2015-2017 Andrew Apted, 2018-2022 MsrSgtShooterPerson and the
// Obsidian team. GPL-2.0-or-later, used under the GPLv3 option.
#pragma once

#include "v20_lua.h"

namespace BloomProc::Obsidian::V20
{
void Area_divvy_up_borders(Context& c, Table* LEVEL, const Value& SEEDS);
void Area_calc_volumes(Table* LEVEL);
void Area_find_neighbors(Context& c, Table* LEVEL, const Value& SEEDS);
void Area_analyse_areas(Context& c, Table* LEVEL, const Value& SEEDS);
Value Junction_lookup(Context& c, Table* LEVEL, Value A1, Value A2, bool create_it);
void Junction_init(Context& c, Table* LEVEL, const Value& SEEDS);
Table* Corner_lookup(Table* LEVEL, double cx, double cy);
void Corner_init(Context& c, Table* LEVEL);
void Corner_add_edge(Table* E, Table* LEVEL);
Table* Edge_new(Context& c, const Value& kind, Value S, int dir, double long_, Table* LEVEL, const Value& SEEDS);
Table* Edge_new_opposite(Context& c, const Value& kind, Table* S, int dir, double long_, Table* LEVEL, const Value& SEEDS);
Value Chunk_create_edge(Context& c, Table* chunk, Table* LEVEL, const Value& kind, int side, const Value& SEEDS);
void Area_find_inner_points(Context& c, Table* LEVEL, const Value& SEEDS);
void Area_closet_edges(Context& c, Table* LEVEL, const Value& SEEDS);
void Area_locate_chunks(Context& c, Table* LEVEL, const Value& SEEDS);
}
