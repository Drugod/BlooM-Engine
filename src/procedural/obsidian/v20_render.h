// SPDX-License-Identifier: GPL-3.0-or-later
// C++ port of Obsidian v20 rendering (scripts/render.lua). Copyright (C)
// 2006-2017 Andrew Apted, 2018-2022 MsrSgtShooterPerson and the Obsidian team.
// GPL-2.0-or-later, used under the GPLv3 option.
#pragma once

#include "v20_room.h"

#include <array>

namespace BloomProc::Obsidian::V20
{
std::array<double, 4> Edge_line_coords(Context& c, const Value& E, const Value& SEEDS);
void Render_add_exit_sign(Context& c, const Value& E, const Value& z, const Value& SEEDS, Table* LEVEL);
void Render_chunk(Context& c, Table* LEVEL, const Value& chunk, const Value& SEEDS);
void Render_all_chunks(Context& c, Table* LEVEL, const Value& SEEDS);
Table* Cave_brush(Context& c, const Value& area, double x, double y);
void Render_edge(Context& c, Table* LEVEL, Value E, const Value& SEEDS);
void Render_junction(Context& c, Table* LEVEL, const Value& A, const Value& S, int dir, const Value& SEEDS);
void Render_corner(Context& c, Table* LEVEL, double cx, double cy);
void Render_sink_part(Context& c, Table* LEVEL, const Value& A, const Value& S, const std::string& where, const Value& sink);
void Render_void_area(Context& c, Table* LEVEL, const Value& A);
void Render_floor(Context& c, Table* LEVEL, const Value& A);
void Render_ceiling(Context& c, Table* LEVEL, const Value& A);
void Render_cells(Context& c, Table* LEVEL, const Value& area);
void Render_area(Context& c, Table* LEVEL, const Value& A, const Value& SEEDS);
void Render_depot(Context& c, Table* LEVEL, const Value& depot);
void Render_skybox(Context& c, Table* LEVEL);
void Render_scenic_fabs(Context& c, Table* LEVEL, const Value& SEEDS);
void Render_all_areas(Context& c, Table* LEVEL, const Value& SEEDS);
void Room_spots_do_decor(Context& c, const Value& R, double floor_h);
Table* Room_clip_spot_list(Context& c, const Value& list, double x1, double y1, double x2, double y2, bool strict_mode);
void Room_exclude_monsters(Context& c, const Value& R);
void Render_triggers(Context& c, Table* LEVEL);
void Render_determine_spots(Context& c, Table* LEVEL, const Value& SEEDS);
void Room_add_sun(Context& c);
void Room_add_camera(Context& c);
}
