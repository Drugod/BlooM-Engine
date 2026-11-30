// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "../proc_detail.h"

namespace BloomProc::Obsidian
{
// Rewrites only the interior of the room. The outer two cells remain
// available to the existing portal planner.
bool CarveCavern(std::set<DetailCell>& floor,uint64_t seed);
}
