// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <optional>
#include <span>
#include <vector>

namespace BloomProc::Obsidian
{
enum class FitMode { Stretch, Start, End, Frame, Bands };

class AxisFit
{
public:
	AxisFit() = default;
	AxisFit(double source, double target, FitMode mode = FitMode::Stretch,
		std::span<const double> bands = {});
	double Apply(double coordinate) const;

private:
	struct Group { double low, high, mappedLow, mappedHigh, mappedSize; };
	std::vector<Group> groups;
};

struct Point2 { double x, y; };

struct PrefabTransform
{
	AxisFit xFit, yFit, zFit;
	std::optional<double> mirrorX, mirrorY;
	double xScale = 1, yScale = 1, zScale = 1;
	double rotation = 0;
	double xOffset = 0, yOffset = 0, zOffset = 0;

	Point2 ApplyXY(Point2 point) const;
	double ApplyZ(double z) const;
};
}
