// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "brush.h"

namespace BloomProc::Obsidian
{
struct DoomSectorProfile
{
	std::string_view planeFallback, wallFallback;
	int solidExtraFloorSpecial = 0, liquidExtraFloorSpecial = 0;
};

struct DoomExtraFloor
{
	int top, bottom;
	int lineSpecial, belowSpecial, belowLight, belowTag;
	std::string topTexture, bottomTexture, wallTexture;
};

struct DoomSector
{
	int floor, ceiling;
	std::string floorTexture, ceilingTexture;
	int mark, soundArea, special, tag, light;
	std::optional<int> alternateLight;
	bool cave, floorSpecial;
	std::vector<DoomExtraFloor> extraFloors;
};

// Mirrors MakeSector prior to coalescing. Lighting is the result of CSG_Shade.
std::optional<DoomSector> MakeDoomSector(std::span<const RegionGap> gaps, std::span<const Brush> brushes,
	int shade, DoomSectorProfile profile);
}
