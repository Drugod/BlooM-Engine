// SPDX-License-Identifier: GPL-3.0-or-later
// C++ port of Obsidian v20 room building (scripts/room.lua, layout.lua,
// autodetail.lua, render.lua). Copyright (C) 2006-2017 Andrew Apted,
// 2018-2022 MsrSgtShooterPerson and the Obsidian team. GPL-2.0-or-later, used
// under the GPLv3 option.
#pragma once

#include "v20_level.h"
#include "v20_lua.h"

namespace BloomProc::Obsidian::V20
{
bool Area_is_indoor(const Value& A);
void Corner_detect_zone_diffs(Table* LEVEL);
void Area_building_facades(Context& c, Table* LEVEL);
void Room_build_all(Context& c, Table* LEVEL, Table* SEEDS);
void Room_add_exclusion(Context& c, Table* R, const Value& kind, double x1, double y1, double r, const Value& x2, const Value& y2);
void Layout_compute_dists(Context& c, Table* R, const Value& SEEDS);
Value Layout_spot_for_wotsit(Context& c, Table* LEVEL, Table* R, const Value& kind, const Value& SEEDS);
void Layout_place_importants(Context& c, Table* LEVEL, Table* R, int imp_pass, const Value& SEEDS);
void Layout_place_hub_gates(Context& c, Table* LEVEL, const Value& SEEDS);
void Layout_place_all_importants(Context& c, Table* LEVEL, const Value& SEEDS);
void Layout_indoor_lighting(Context& c, Table* LEVEL);
void Autodetail_get_level_svolume(Context& c, Table* LEVEL);
void Layout_add_traps(Context& c, Table* LEVEL);
void Layout_decorate_rooms(Context& c, Table* LEVEL, int pass, const Value& SEEDS);
Value Junction_calc_wall_tex(const Value& A1, const Value& A2);
void Conn_get_lock_reqs(const Value& C, Table* reqs);
void Room_prepare_skies(Context& c, Table* LEVEL);
void Room_reckon_door_tex(Context& c, Table* LEVEL);
void Room_pick_joiner_prefab(Context& c, Table* LEVEL, const Value& C, const Value& chunk);
void Room_pick_edge_prefab(Context& c, Table* LEVEL, const Value& C);
void Room_reckon_doors(Context& c, Table* LEVEL);
void Room_prepare_hallways(Context& c, Table* LEVEL);
bool Area_touches(const Value& A, const Value& N_);
bool Area_has_conn(const Value& A, Table* LEVEL);
Value Area_highest_neighbor(const Value& A);
Value Area_lowest_neighbor(const Value& A);
std::string Area_get_fseed_coord(const Value& A);
void Area_inner_points_for_group(Context& c, Table* LEVEL, const Value& R, const Value& group, const std::string& where, const Value& SEEDS);
void Room_detect_porches(Context& c, Table* LEVEL, const Value& R);
void Room_cleanup_stairs_to_nowhere(Context& c, const Value& R);
void Room_floor_ceil_heights(Context& c, Table* LEVEL, const Value& SEEDS);
double Room_get_highest_ceiling(Context& c, const Value& R);
double Junction_calc_fence_z(Context& c, const Value& A1, const Value& A2);
void Room_set_sky_heights(Context& c, Table* LEVEL);
void Junction_make_empty(Context& c, const Value& junc);
void Junction_make_map_edge(Context& c, const Value& junc);
void Junction_make_wall(Context& c, const Value& junc);
double Junction_calc_beam_z(const Value& A1, const Value& A2);
void Junction_make_fence(Context& c, const Value& junc);
void Junction_make_beams(Context& c, const Value& junc);
void Junction_make_railing(Context& c, Table* LEVEL, const Value& junc);
void Cave_join_scenic_borders(Context& c, const Value& junc);
void Room_make_windows(Context& c, Table* LEVEL, const Value& A1, const Value& A2, const Value& SEEDS);
void Room_border_up(Context& c, Table* LEVEL, const Value& SEEDS);
bool Edge_is_wallish(const Value& E);
void Raw_add_brush(Context& c, Table* brush);
void ob_invoke_hook_with_table(Context& c, const std::string& name, const Value& local_table);
void Autodetail_plain_walls(Context& c, Table* LEVEL);
void Autodetail_report(Context& c, Table* LEVEL);
void Room_add_cage_rails(Context& c, Table* LEVEL);
bool Corner_touches_wall(const Value& corner);
std::string Corner_get_env(const Value& corner);
bool Corner_is_at_area_corner(const Value& corner);
void Layout_handle_corners(Context& c, Table* LEVEL);
void Layout_outdoor_shadows(Context& c, Table* LEVEL, const Value& SEEDS);
void Render_properties_for_area(Context& c, Table* LEVEL, const Value& A);
void Render_set_all_properties(Context& c, Table* LEVEL);
}
