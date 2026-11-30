// SPDX-License-Identifier: GPL-3.0-or-later
// Port of Obsidian v20 csg_doom.cc MakeSector, LightInSector and ExtraFloors.
// Copyright (C) 2021-2022 The OBSIDIAN Team
// Copyright (C) 2006-2017 Andrew Apted
// Upstream GPL-2.0-or-later, used under the GPLv3 option.
#include "doom_sector.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <stdexcept>

namespace BloomProc::Obsidian
{
namespace
{
int DoomInteger(double number)
{
	const double rounded = std::round(number);
	if (!std::isfinite(rounded) || rounded > std::numeric_limits<int>::max() ||
		rounded < std::numeric_limits<int>::min())
		throw std::range_error("Doom sector property outside integer format");
	return int(rounded);
}

std::string_view Field(const BrushFace& face, std::string_view name, std::string_view fallback = {})
{
	const auto value = face.fields.find(name);
	return value == face.fields.end() ? fallback : std::string_view(value->second);
}

double Number(const BrushFace& face, std::string_view name, double fallback = 0)
{
	const auto value = Field(face, name);
	return value.empty() ? fallback : std::stod(std::string(value));
}

int Integer(const BrushFace& face, std::string_view name, int fallback = 0)
{
	return DoomInteger(Number(face, name, fallback));
}
}

std::optional<DoomSector> MakeDoomSector(std::span<const RegionGap> gaps, std::span<const Brush> brushes,
	int shade, DoomSectorProfile profile)
{
	if (gaps.empty()) return std::nullopt;
	auto brush = [&](std::size_t id) -> const Brush& {
		if (id >= brushes.size()) throw std::out_of_range("Unknown brush in Doom sector");
		return brushes[id];
	};
	const auto& bottom = brush(gaps.front().floorBrush).top.value();
	const auto& top = brush(gaps.back().ceilingBrush).bottom.value();
	const auto floorDelta = Number(bottom.face, "delta_z");
	const auto ceilingDelta = Number(top.face, "delta_z");
	DoomSector sector{};
	sector.floor = DoomInteger(bottom.height + floorDelta);
	sector.ceiling = DoomInteger(top.height + ceilingDelta);
	if (floorDelta > std::abs(ceilingDelta) + 7 && sector.floor > sector.ceiling)
		sector.floor = sector.ceiling;
	sector.ceiling = std::max(sector.ceiling, sector.floor);
	sector.floorTexture = Field(bottom.face, "tex", profile.planeFallback);
	sector.ceilingTexture = Field(top.face, "tex", profile.planeFallback);
	const auto floorMark = Integer(bottom.face, "mark");
	sector.mark = floorMark ? floorMark : Integer(top.face, "mark");
	sector.soundArea = Integer(bottom.face, "sound_area");
	sector.cave = Integer(bottom.face, "is_cave") > 0;
	const auto floorSpecial = Integer(bottom.face, "special");
	const auto ceilingSpecial = Integer(top.face, "special");
	const auto floorTag = Integer(bottom.face, "tag");
	const auto ceilingTag = Integer(top.face, "tag");
	sector.floorSpecial = floorSpecial || !ceilingSpecial;
	sector.special = sector.floorSpecial ? floorSpecial : ceilingSpecial;
	sector.tag = sector.floorSpecial ? (floorTag > 0 ? floorTag : ceilingTag) :
		(ceilingTag > 0 ? ceilingTag : floorTag);
	sector.light = std::clamp(shade, 0, 255);
	if (sector.special)
	{
		auto delta = Integer(top.face, "fx_delta");
		if (delta == 0) delta = Integer(bottom.face, "fx_delta");
		if (delta > 0) sector.alternateLight = sector.light - delta;
	}

	if (profile.liquidExtraFloorSpecial)
		for (std::size_t i = gaps.size() - 1; i > 0; --i)
		{
			if (!gaps[i].liquidBrush) continue;
			const auto& liquid = brush(*gaps[i].liquidBrush);
			const auto& surface = liquid.top.value();
			const auto height = DoomInteger(surface.height);
			const bool legacy = profile.liquidExtraFloorSpecial == 301;
			const std::string plane(Field(surface.face, "tex", profile.planeFallback));
			sector.extraFloors.push_back({legacy ? height : DoomInteger(double(height) + 128),
				legacy ? sector.floor : height, profile.liquidExtraFloorSpecial,
				Integer(surface.face, "special"), Integer(surface.face, "light", 144),
				Integer(surface.face, "tag"), plane, plane,
				std::string(Field(liquid.edges.at(0).face, "tex", profile.wallFallback))});
			break;
		}

	if (profile.solidExtraFloorSpecial)
		for (std::size_t i = gaps.size() - 1; i > 0; --i)
		{
			const auto& slab = brush(gaps[i].floorBrush);
			const auto& upper = slab.top.value();
			const auto& lower = brush(gaps[i - 1].ceilingBrush).bottom.value();
			const auto& properties = slab.bottom.value().face;
			auto belowSpecial = Integer(properties, "special");
			if (sector.floorSpecial)
			{
				const auto upperSpecial = Integer(upper.face, "special");
				if (profile.solidExtraFloorSpecial == 281) belowSpecial = upperSpecial;
				else
				{
					belowSpecial = sector.special;
					sector.special = upperSpecial;
				}
			}
			sector.extraFloors.push_back({DoomInteger(upper.height), DoomInteger(lower.height),
				profile.solidExtraFloorSpecial, belowSpecial,
				std::max(112, Integer(properties, "light", sector.light - 24)), Integer(properties, "tag"),
				std::string(Field(upper.face, "tex", profile.planeFallback)),
				std::string(Field(lower.face, "tex", profile.planeFallback)),
				std::string(Field(slab.edges.at(0).face, "tex", profile.wallFallback))});
		}
	return sector;
}
}
