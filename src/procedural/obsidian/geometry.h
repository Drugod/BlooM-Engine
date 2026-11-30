// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "../proc_level.h"

namespace BloomProc::Obsidian
{
void CutExteriorTriangles(GeneratedLevel&,const LevelOptions&);
void ValidateDiagonalMap(const Map&);
}
