// SPDX-License-Identifier: GPL-3.0-or-later
// C++ port of Obsidian v20 scripts/seed.lua (SEED_CLASS, Seed_*, CHUNK_CLASS),
// the AREA_CLASS and ROOM_CLASS basics of area.lua and room.lua. Copyright (C)
// 2015-2017 Andrew Apted, 2018-2022 MsrSgtShooterPerson and the Obsidian team.
// GPL-2.0-or-later, used under the GPLv3 option.
#pragma once

#include "v20_lua.h"

#include <array>
#include <utility>

namespace BloomProc::Obsidian::V20
{
// --- seed.lua ---
void Seed_split(Context& c, Table* S, double diagonal);
void Seed_join_halves(Table* S);
Value Seed_raw_neighbor(Context& c, Table* S, int dir, double dist, const Value& SEEDS);
Value Seed_neighbor(Context& c, Table* S, int dir, const Value& nodir, const Value& SEEDS);
bool Seed_same_room(Context& c, Table* S, int dir, const Value& SEEDS);
void Seed_calc_mid_point(Table* S);
std::pair<double, double> Seed_left_corner_coord(Table* S, int dir);
std::pair<double, double> Seed_right_corner_coord(Table* S, int dir);
std::pair<double, double> Seed_edge_mid_coord(Table* S, int dir);
std::array<double, 4> Seed_line_coords(Table* S, int dir);
Table* Seed_create(Context& c, double sx, double sy, double x1, double y1);
bool Seed_valid(Context& c, double x, double y);
void Seed_squarify(Context& c, Table* LEVEL, const Value& SEEDS);
Value Seed_from_coord(Context& c, double x, double y, const Value& SEEDS);
std::pair<double, double> Seed_from_loc(Context& c, int loc);
bool Seed_inside_sprout_box(Table* LEVEL, double sx, double sy);
bool Seed_inside_boundary(Table* LEVEL, double sx, double sy);
Value Seed_alloc_depot(Context& c, Table* LEVEL, const Value& room);

// --- CHUNK_CLASS (seed.lua:1248) ---
Table* Chunk_new(Context& c, const Value& SEEDS, Table* LEVEL, const Value& kind, double sx1, double sy1, double sx2, double sy2);
void Chunk_kill_it(Table* CK, const Value& SEEDS);
bool Chunk_is_slave(Table* chunk);
bool Chunk_is_must_walk(Table* chunk, const Value& SEEDS);
bool Chunk_is_open_to_sky(Context& c, Table* chunk, Table* R, const Value& SEEDS);
bool Chunk_is_open_to_room(Context& c, Table* chunk, Table* R, const Value& SEEDS);
void Chunk_flip(Table* chunk);

// --- AREA_CLASS (area.lua:225) ---
Table* Area_new(Context& c, Table* LEVEL, const Value& mode);
void Area_kill_it(Context& c, Table* A, Table* LEVEL, bool remove_from_room, const Value& SEEDS);
std::array<double, 4> Area_calc_seed_bbox(Table* A);
std::array<double, 4> Area_calc_real_bbox(Table* A, const Value& SEEDS);
void Area_remove_dead_seeds(Table* A);
void Area_calc_volume(Table* A);

// --- ROOM_CLASS (room.lua:120) ---
Table* Room_new(Context& c, Table* LEVEL);
void Room_add_area(Table* R, Table* A);
Value Room_get_env(Table* R);
double Room_rough_size(Table* R);
double Room_num_floors(Table* R);
void Room_kill_it(Context& c, Table* R, Table* LEVEL, const Value& SEEDS);
void Room_try_collect_seed(Table* R, const Value& S);
void Room_collect_seeds(Context& c, Table* R, const Value& SEEDS);
void Room_set_kind(Context& c, Table* R, bool is_hallway, bool is_outdoor, bool is_cave, Table* LEVEL);
bool Room_choose_kind(Context& c, Table* R, const Value& last_R, Table* LEVEL);
void Room_choose_size(Context& c, Table* LEVEL, Table* R, bool not_big = false);
double Room_prelim_conn_num(Table* R, Table* LEVEL);
double Room_calc_walk_vol(Table* R);

// --- area.lua 374, 440-567 ---
Value Area_get_height(Table* A);
Table* Chunk_base_reqs(Context& c, Table* chunk, const Value& dir);
Table* Symmetry_new(Context& c, const Value& kind);
bool Symmetry_on_axis(Table* sym, double x, double y);
Value Symmetry_transform(Context& c, Table* sym, Table* S, const Value& SEEDS);
int Symmetry_conv_dir(Table* sym, int dir);
}
