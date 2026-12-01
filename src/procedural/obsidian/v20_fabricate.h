// SPDX-License-Identifier: GPL-3.0-or-later
// C++ port of Obsidian v20 prefab fabrication (scripts/prefab.lua).
// Copyright (C) 2006-2017 Andrew Apted, 2018-2022 MsrSgtShooterPerson and the
// Obsidian team. GPL-2.0-or-later, used under the GPLv3 option.
#pragma once

#include "v20_lua.h"

#include <string>

namespace BloomProc::Obsidian::V20
{
Value Fab_expansion_groups(Context& c, Value list, const std::string& axis_name, double fit_size, double pf_size, const Value& fabinfo);
bool Is_subst(const Value& value);
Value Fab_apply_substitute(Context& c, const Value& value, const Value& SKIN);
void Fab_determine_bbox(Context& c, Table* fab);
Value Fab_load_wad(Context& c, const Value& def);
void Fab_bound_it(Table* fab);
Table* Fab_merge_skins(Context& c, const Value& room, Table* list);
void Fab_collect_fields(Context& c, Table* fab);
void Fab_substitutions(Context& c, Table* fab, const Value& SKIN);
void Fab_replacements(Context& c, Table* LEVEL, Table* fab);
void Fab_transform_XY(Context& c, Table* fab, Table* T);
void Fab_transform_Z(Context& c, Table* fab, Table* T);
void Fab_render(Context& c, Table* fab);
void Fab_solid_entities(Context& c, Table* fab, const Value& room);
void Fab_process_spots(Context& c, Table* fab, const Value& room);
// room can be nil; skins is a list of skin tables.
void Fabricate(Context& c, Table* LEVEL, const Value& room, const Value& def, const Value& T, const Value& skins);
}
