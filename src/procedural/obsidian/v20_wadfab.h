// SPDX-License-Identifier: GPL-3.0-or-later
// C++ port of the Obsidian v20 wad-fab API (source_files/obsidian_main/
// dm_prefab.cc), built on the AJ-Polygonator copied in ajpoly/. The results
// are the same tables the Lua code received. Copyright (C) 2021-2022 The
// OBSIDIAN Team, 2012-2017 Andrew Apted. GPL-2.0-or-later, used under the
// GPLv3 option.
#pragma once

#include "v20_lua.h"

#include <string>
#include <utility>

namespace BloomProc::Obsidian::V20
{
// gui.wadfab_load(filename, map): filename is relative to c.resourceRoot.
void Wadfab_load(Context& c, const std::string& filename, const std::string& map);
void Wadfab_free();
Value Wadfab_get_thing(Context& c, int index);
// sector index (-1 for void) and coords, or a nil sector past the end.
std::pair<Value, Value> Wadfab_get_polygon(Context& c, int index);
Value Wadfab_get_sector(Context& c, int index);
Value Wadfab_get_side(Context& c, int index);
Value Wadfab_get_line(Context& c, int index);
Value Wadfab_get_3d_floor(Context& c, int poly_idx, int floor_idx);
}
