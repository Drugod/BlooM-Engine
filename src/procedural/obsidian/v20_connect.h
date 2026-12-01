// SPDX-License-Identifier: GPL-3.0-or-later
// C++ port of Obsidian v20 scripts/connect.lua. Copyright (C) 2006-2017 Andrew
// Apted, 2018-2022 MsrSgtShooterPerson and the Obsidian team.
// GPL-2.0-or-later, used under the GPLv3 option.
#pragma once

#include "v20_lua.h"

#include <tuple>
#include <utility>

namespace BloomProc::Obsidian::V20
{
std::pair<Table*, Table*> Edge_new_pair(Context& c, const Value& kind1, const Value& kind2, Table* S, int dir, double long_, Table* LEVEL, const Value& SEEDS);
void Edge_mark_walk(Context& c, Table* E, const Value& SEEDS);
std::pair<Table*, Table*> Chunk_create_edge_pair(Context& c, Table* chunk, Table* LEVEL, const Value& kind1, int side, const Value& SEEDS);
Table* Conn_new(Context& c, Table* LEVEL, const Value& kind, const Value& R1, const Value& R2);
Table* Lock_new(Context& c, Table* LEVEL, const Value& kind, const Value& conn);
void Connect_directly(Context& c, const Value& P, Table* LEVEL, const Value& SEEDS);
void Connect_teleporter_rooms(Context& c, const Value& P, Table* LEVEL);
void Connect_finalize(Context& c, Table* LEVEL, const Value& SEEDS);
}
