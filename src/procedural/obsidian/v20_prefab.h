// SPDX-License-Identifier: GPL-3.0-or-later
// C++ port of Obsidian v20 scripts/prefab.lua. Copyright (C) 2006-2017 Andrew
// Apted, 2018-2022 MsrSgtShooterPerson and the Obsidian team.
// GPL-2.0-or-later, used under the GPLv3 option.
#pragma once

#include "v20_lua.h"

namespace BloomProc::Obsidian::V20
{
Table* Fab_find_matches(Context& c, Table* LEVEL, Table* reqs, Table* match_state);
Value Fab_pick(Context& c, Table* LEVEL, Table* reqs, bool allow_none = false);
}
