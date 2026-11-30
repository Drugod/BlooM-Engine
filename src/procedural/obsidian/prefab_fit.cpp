// SPDX-License-Identifier: GPL-3.0-or-later
// Adapted from Obsidian v20 scripts/prefab.lua (Fab_expansion_groups)
// and scripts/brush.lua (Trans.remap_coord, Trans.apply_xy, Trans.apply_z).
// Copyright (C) 2006-2017 Andrew Apted (brush.lua)
// Copyright (C) 2013-2017 Andrew Apted, 2019-2022 MsrSgtShooterPerson (prefab.lua)
// The original is GPL-2.0-or-later. This port uses the GPLv3 option.
#include "prefab_fit.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>
#include <stdexcept>

namespace BloomProc::Obsidian
{
AxisFit::AxisFit(double source, double target, FitMode mode, std::span<const double> bands)
{
	if (!std::isfinite(source) || !std::isfinite(target) || source <= 0 || target <= 0)
		throw std::invalid_argument("Invalid prefab fit extent");
	const double extra = target - source;
	if (std::abs(extra) < 1) return;

	std::array<double, 4> boundaries{};
	switch (mode)
	{
	case FitMode::Stretch: boundaries = {0, source}; break;
	case FitMode::Start: boundaries = {0, 1}; break;
	case FitMode::End: boundaries = {source - 1, source}; break;
	case FitMode::Frame: boundaries = {0, 1, source - 1, source}; break;
	case FitMode::Bands: break;
	}
	if (mode != FitMode::Bands)
		bands = std::span(boundaries).first(mode == FitMode::Frame ? 4 : 2);
	if (bands.size() < 2 || !std::isfinite(bands.front()))
		throw std::invalid_argument("Missing prefab fit bands");

	double stretch = 0;
	for (size_t i = 1; i < bands.size(); ++i)
	{
		const double width = bands[i] - bands[i - 1];
		if (!std::isfinite(width) || width <= 0)
			throw std::invalid_argument("Unordered prefab fit bands");
		if (i % 2 == 1) stretch += width;
	}
	if (!std::isfinite(stretch))
		throw std::invalid_argument("Prefab fit bands overflow");

	double mapped = bands.front();
	for (size_t i = 1; i < bands.size(); ++i)
	{
		const double width = bands[i] - bands[i - 1];
		const double size = mode == FitMode::Stretch ? target :
			width + (i % 2 == 1 ? extra * width / stretch : 0);
		if (size <= 0 || !std::isfinite(mapped + size))
			throw std::invalid_argument("Prefab fit would collapse or reverse a band");
		groups.push_back({bands[i - 1], bands[i], mapped, mapped + size, size});
		mapped += size;
	}
}

double AxisFit::Apply(double coordinate) const
{
	if (groups.empty()) return coordinate;
	if (coordinate <= groups.front().low)
		return coordinate + (groups.front().mappedLow - groups.front().low);
	if (coordinate >= groups.back().high)
		return coordinate + (groups.back().mappedHigh - groups.back().high);
	const auto group = std::lower_bound(groups.begin(), groups.end(), coordinate,
		[](const Group &group, double point) { return group.high < point; });
	return group->mappedLow + (coordinate - group->low) * group->mappedSize /
		(group->high - group->low);
}

Point2 PrefabTransform::ApplyXY(Point2 point) const
{
	if (mirrorX) point.x = 2 * *mirrorX - point.x;
	if (mirrorY) point.y = 2 * *mirrorY - point.y;
	const double x = xFit.Apply(point.x) * xScale;
	const double y = yFit.Apply(point.y) * yScale;
	const double angle = rotation < 0 ? rotation + 360 : rotation;
	switch (angle == 0 ? 0 : angle == 90 ? 1 : angle == 180 ? 2 : angle == 270 ? 3 : 4)
	{
	case 0: point = {x, y}; break;
	case 1: point = {-y, x}; break;
	case 2: point = {-x, -y}; break;
	case 3: point = {y, -x}; break;
	default:
		const double radians = angle * std::numbers::pi / 180;
		const double cosine = std::cos(radians);
		const double sine = std::sin(radians);
		point = {x * cosine - y * sine, y * cosine + x * sine};
		break;
	}
	return {point.x + xOffset, point.y + yOffset};
}

double PrefabTransform::ApplyZ(double z) const
{
	return zFit.Apply(z) * zScale + zOffset;
}
}
