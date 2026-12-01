// SPDX-License-Identifier: GPL-3.0-or-later
// C++ port of Obsidian v20 scripts/level.lua. Copyright (C) 2006-2017 Andrew
// Apted, 2018-2022 MsrSgtShooterPerson and the Obsidian team.
// GPL-2.0-or-later, used under the GPLv3 option.
#pragma once

#include "v20_util.h"

#include <stdexcept>
#include <string>

namespace BloomProc::Obsidian::V20
{
// Raised when generation reaches a v20 function that is not ported yet. The
// port never substitutes an approximation for an original system.
struct NotPorted : std::runtime_error
{
	explicit NotPorted(const std::string& what) : std::runtime_error("v20 function not ported: " + what) {}
};

void Level_choose_liquid(Context& c, Table* LEVEL);
void Level_choose_darkness(Context& c, Table* LEVEL);
void Level_choose_misc(Context& c, Table* LEVEL);
void Level_choose_skybox(Context& c, Table* LEVEL);
void Ambient_reset(Context& c);
void Level_init(Context& c, Table* LEVEL);
// level.lua:2533. Stages that are not ported yet raise NotPorted.
void Level_build_it(Context& c, Table* LEVEL, Table* SEEDS);
}
