// SPDX-License-Identifier: GPL-3.0-or-later
// C++ port of Obsidian v20 brush helpers (scripts/brush.lua): ambient light
// stack, Trans extras, materials and brushlib. Copyright (C) 2006-2017 Andrew
// Apted, 2018-2022 MsrSgtShooterPerson and the Obsidian team.
// GPL-2.0-or-later, used under the GPLv3 option.
#pragma once

#include "v20_lua.h"

#include <array>

namespace BloomProc::Obsidian::V20
{
void Ambient_push(Context& c, const Value& value);
void Ambient_pop(Context& c);

Value Trans_apply_slope(Context& c, const Value& slope);
Value Trans_apply_angle(Context& c, const Value& ang);
void Trans_brush(Context& c, Table* coords);
Table* Trans_box_transform(Context& c, double x1, double y1, double x2, double y2, const Value& z, int dir);
Table* Trans_edge_transform(Context& c, const Value& E, const Value& z, double ofs_L, double ofs_R, double deep, double over, bool flip_it);
void Trans_set_fitted_z(Table* T, double z1, double z2);

Value Mat_lookup_tex(Context& c, Table* LEVEL, Value name, Table* missing_mats);
Value Mat_lookup_flat(Context& c, Table* LEVEL, Value name, Table* missing_mats);

namespace brushlib
{
Table* quad(Context& c, double x1, double y1, double x2, double y2, const Value& b = {}, const Value& t = {});
Table* triangle(Context& c, double x1, double y1, double x2, double y2, double x3, double y3, const Value& b = {}, const Value& t = {});
Table* copy(Context& c, Table* brush);
std::array<double, 4> bbox(Table* brush);
void set_kind(Context& c, Table* brush, const Value& kind, Table* props = nullptr);
Value get_bottom_h(Table* brush);
Value get_top_h(Table* brush);
void set_tex(Table* brush, const Value& wall, const Value& flat);
void set_mat(Context& c, Table* LEVEL, Table* brush, Value wall, Value flat);
void set_y_offset(Table* brush, const Value& y_offset);
Table* rail_brush(Context& c, double x1, double y1, double x2, double y2, double z, Table* side_props);
void set_line_flag(Table* brush, const Value& key, const Value& value);
void collect_flags(Context& c, Table* coords);
bool is_quad(Table* brush);
void reverse(Context& c, Table* brush);
}
}
