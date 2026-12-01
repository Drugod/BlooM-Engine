// SPDX-License-Identifier: GPL-3.0-or-later
// Port of Obsidian v20 (cdb1b64d) scripts/level.lua:2533, Level_build_it.
// Copyright (C) 2006-2017 Andrew Apted, 2018-2022 MsrSgtShooterPerson and the
// Obsidian team. GPL-2.0-or-later, used under the GPLv3 option.
#include "v20_grower.h"
#include "v20_level.h"
#include "v20_quest.h"
#include "v20_room.h"
#include "v20_battle.h"

namespace BloomProc::Obsidian::V20
{
void Level_build_it(Context& c, Table* LEVEL, Table* SEEDS)
{
	Level_init(c, LEVEL);
	c.Reached("Level_init(LEVEL)");

	Area_create_rooms(c, LEVEL, SEEDS);
	c.Reached("Area_create_rooms(LEVEL, SEEDS)");

	Quest_make_quests(c, LEVEL);
	c.Reached("Quest_make_quests(LEVEL)");

	Room_build_all(c, LEVEL, SEEDS);
	c.Reached("Room_build_all(LEVEL, SEEDS)");

	Monster_make_battles(c, LEVEL, SEEDS);
	c.Reached("Monster_make_battles(LEVEL, SEEDS)");

	Item_add_pickups(c, LEVEL);
	c.Reached("Item_add_pickups(LEVEL)");
}
}
