// SPDX-License-Identifier: GPL-3.0-or-later
// C++ port of Obsidian v20 coordinate transforms and entity output
// (scripts/brush.lua Trans.*, raw_add_entity). Trans.TRANSFORM lives in the
// global Trans table, as in v20. Copyright (C) 2006-2017 Andrew Apted,
// 2018-2022 MsrSgtShooterPerson and the Obsidian team. GPL-2.0-or-later, used
// under the GPLv3 option.
#pragma once

#include "v20_lua.h"

#include <utility>

namespace BloomProc::Obsidian::V20
{
Value Trans_transform(Context& c);
void Trans_set(Context& c, const Value& T);
void Trans_clear(Context& c);
std::pair<double, double> RotateVec(double x, double y, double angle);
std::pair<double, double> Trans_apply_xy(Context& c, double x, double y);
double Trans_apply_z(Context& c, double z);
Table* Trans_spot_transform(Context& c, double x, double y, const Value& z, const Value& dir);
Value Trans_remap_entity(Context& c, const Value& name);
void Raw_add_entity(Context& c, Table* ent);
void Trans_entity(Context& c, Value name, double x, double y, double z, Value props);
// ROOM_CLASS.add_solid_ent (room.lua:507)
void Room_add_solid_ent(Context& c, const Value& R, const Value& id, double x, double y, double z);
}
