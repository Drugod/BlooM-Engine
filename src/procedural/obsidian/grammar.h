// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "seed.h"

#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace BloomProc::Obsidian
{
enum class ShapeSymbol
{
	Free, Liquid, Disable, Bridge, Area, Stair, Magic, NewArea, NewRoom,
	Cage, Joiner, Closet, Link, Link2, Hallway, Hall2, Hall3
};

struct ShapeElement
{
	ShapeSymbol symbol;
	int value = 0; // Area, keypad direction, or match-only subtype.
	bool utterlyFree = false;
	bool assignment = false;
};

struct ShapeSeed
{
	ShapeElement bottom;
	std::optional<ShapeElement> top;
	SeedDiagonal diagonal = SeedDiagonal::Square;
};

struct ShapeRewrite { ShapeSeed input, output; };
struct ShapeLink { int x, y, direction; };

struct HallRule
{
	std::string_view name, pass;
	int probability;
	std::optional<int> probabilitySkew, keepShapeProbability;
	std::string_view rows; // Input/output pairs separated by '|'.
	std::span<const ShapeLink> links;
};

struct RootSymmetry
{
	enum class Kind { Mirror, Rotate } kind;
	Vertex first, second;
	int direction = 0, width = 1;
};

struct RootRule
{
	std::string_view name;
	int probability;
	std::string_view rows, auxiliary;
	std::span<const std::string_view> diagonals;
	std::span<const RootSymmetry> symmetries;
	bool fancyCage = false;
};

struct DirectSproutRule
{
	std::string_view name;
	int probability;
	std::string_view rows;
	Vertex from;
	int direction, width;
	std::span<const RootSymmetry> symmetries;
};

struct ShapePattern
{
	int width, height;
	std::vector<ShapeRewrite> rewrites;
	std::array<std::optional<Vertex>, 4> focalPoints; // Link, area 1, area 2, area 3.
	std::array<std::size_t, 3> areaGrowth{};
	const ShapeRewrite& At(int x, int y) const;
};

struct ShapePartInfo
{
	ShapeSymbol kind;
	int x = 0, y = 0; // (0, 0) when info applies to all parts of this kind.
	std::optional<int> fromDirection, destinationDirection, keepShapeProbability;
	std::string shape;
	std::string usage;
	std::optional<int> destinationArea;
};

struct ShapePart
{
	Vertex lower, upper;
	ShapePartInfo info;
	std::optional<int> fromArea;
	bool floorOnly;
};

struct ShapeBounds { Vertex lower, upper; };

struct ShapeTransform
{
	bool transpose, flipX, flipY;
	Vertex origin{};
	Vertex Point(Vertex rulePoint) const;
	int Direction(int direction) const;
	ShapeSeed Seed(ShapeSeed seed) const;
	ShapeBounds Bounds(ShapeBounds source) const;
	ShapePart Part(ShapePart part) const;
};

std::span<const HallRule> HallGrowthRules();
std::span<const RootRule> RootGrowthRules();
std::span<const DirectSproutRule> DirectSproutRules();
ShapePattern PreprocessShape(std::string_view rows, std::span<const std::string_view> diagonals = {});
std::vector<ShapePart> LocateShapeParts(const ShapePattern& pattern, std::span<const ShapePartInfo> metadata);
std::vector<ShapePart> LocateHallParts(const ShapePattern& pattern, const HallRule& rule);
std::array<ShapeTransform, 8> DefaultShapeTransforms();
ShapeBounds GrowthOrigins(const ShapePattern& pattern, ShapeTransform transform,
	ShapeBounds room, int gridWidth, int gridHeight);
}
