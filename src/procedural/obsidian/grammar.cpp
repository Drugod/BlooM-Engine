// SPDX-License-Identifier: GPL-3.0-or-later
// Port of the shape conversion subset of Grower_preprocess_grammar and the
// eight default HALL growth definitions in Obsidian v20 scripts/shapes.lua.
// Copyright (C) 2015-2017 Andrew Apted (shapes.lua, grower.lua)
// Copyright (C) 2018-2022 MsrSgtShooterPerson (shapes.lua)
// Copyright (C) 2020-2022 MsrSgtShooterPerson (grower.lua)
// The original is GPL-2.0-or-later. This port uses the GPLv3 option.
#include "grammar.h"

#include <algorithm>
#include <limits>
#include <stdexcept>

namespace BloomProc::Obsidian
{
namespace
{
constexpr ShapeLink narrowLeft[] = {{1, 2, 4}};
constexpr ShapeLink narrowT[] = {{1, 2, 4}, {3, 2, 6}};
constexpr ShapeLink narrowCross[] = {{1, 2, 4}, {3, 2, 6}, {2, 3, 8}};
constexpr ShapeLink wideLeft[] = {{2, 2, 4}};
constexpr ShapeLink wideT[] = {{2, 2, 4}, {5, 2, 6}};
constexpr ShapeLink wideCross[] = {{2, 2, 4}, {5, 2, 6}, {3, 4, 8}};

constexpr HallRule hallRules[] = {
	{"HALL_1_GROW_I1", "hall_1", 90, {}, {}, "!|@|@|H|1|1", {}},
	{"HALL_1_GROW_L1", "hall_1", 60, 2, {}, ".#.|.#.|!@#|@H#|.1.|.1.", narrowLeft},
	{"HALL_1_GROW_T1", "hall_1", 60, 2, 90, ".#.|.#.|!@!|@H@|.1.|.1.", narrowT},
	{"HALL_1_GROW_P1", "hall_1", 30, 2, 50, ".!.|.@.|!@!|@H@|.1.|.1.", narrowCross},
	{"HALL_2_GROW_I1", "hall_2", 55, {}, {}, "..|..|..|@@|..|HH|@@|HH|11|11", {}},
	{"HALL_2_GROW_L1", "hall_2", 35, 2, {}, "....|.@HH|..@@|.@HH|xx11|xx11", wideLeft},
	{"HALL_2_GROW_T1", "hall_2", 30, 2, 50, "......|.@HH@.|..@@..|.@HH@.|xx11xx|xx11xx", wideT},
	{"HALL_2_GROW_P1", "hall_2", 10, 2, {}, "xx..xx|xx..xx|xx..xx|xx@@xx|......|.@HH@.|..@@..|.@HH@.|xx11xx|xx11xx", wideCross},
};

using RootKind = RootSymmetry::Kind;
constexpr RootSymmetry threeSym[] = {{RootKind::Mirror, {3, 2}, {}, 8}, {RootKind::Rotate, {2, 2}, {4, 4}}};
constexpr RootSymmetry fourSym[] = {{RootKind::Mirror, {3, 2}, {}, 8, 2}, {RootKind::Rotate, {2, 2}, {5, 5}}};
constexpr RootSymmetry tSym[] = {{RootKind::Mirror, {3, 1}, {}, 8, 2}};
constexpr RootSymmetry liquidSym[] = {{RootKind::Mirror, {3, 1}, {}, 8}, {RootKind::Rotate, {2, 2}, {4, 4}}};
constexpr std::string_view fourDiagonals[] = {".R", "R.", ".R", "R."};
constexpr std::string_view tDiagonals[] = {".R", "R."};
constexpr std::string_view liquidDiagonals[] = {".R", "R.", "R~", "~R", "R~", "~R", ".R", "R."};

constexpr RootRule rootRules[] = {
	{"ROOT_1", 50, "!!!!!|.....|!!!!!|.RRR.|!!!!!|.RRR.|!!!!!|.RRR.|!!!!!|.....", "start_closet3", {}, threeSym},
	{"ROOT_3", 40, "!!!!!!|......|!!!!!!|.RRRR.|!!!!!!|.RRRR.|!!!!!!|.RRRR.|!!!!!!|.RRRR.|!!!!!!|......", "start_closet4", {}, fourSym},
	{"ROOT_4", 20, "!!!!!!|......|!!!!!!|./RR%.|!!!!!!|.RRRR.|!!!!!!|.RRRR.|!!!!!!|.%RR/.|!!!!!!|......", "start_closet2", fourDiagonals, fourSym},
	{"ROOT_L1", 1, "!!!!!|.RR#.|!!!!!|.RR##|!!!!!|#RRRR|!!!!!|#RRRR|!!!!!|###..", "", {}, {}},
	{"ROOT_T2", 25, "!!!!!!|......|!!!!!!|RRRRRR|!!!!!!|RRRRRR|!!!!!!|#%RR/#|!!!!!!|##RR##", "start_closet2", tDiagonals, tSym},
	{"ROOT_LIQUID_1A", 4, "!!!!!|/RRR%|!!!!!|R/~%R|!!!!!|R~~~R|!!!!!|R%~/R|!!!!!|%RRR/", "start_closet3", liquidDiagonals, liquidSym},
	{"ROOT_LIQUID_1B", 1, "!!!!!|/RRR%|!!!!!|R/~%R|!!!!!|R~C~R|!!!!!|R%~/R|!!!!!|%RRR/", "start_closet3", liquidDiagonals, liquidSym, true},
};

constexpr RootSymmetry sproutOne[] = {{RootKind::Mirror, {2, 3}, {}, 8, 2},
	{RootKind::Mirror, {2, 3}, {}, 8, 2}, {RootKind::Rotate, {2, 2}, {4, 4}}};
constexpr RootSymmetry sproutTwo[] = {{RootKind::Mirror, {2, 3}, {}, 8, 2},
	{RootKind::Mirror, {2, 3}, {}, 4, 2}, {RootKind::Rotate, {2, 3}, {3, 4}}};
constexpr RootSymmetry sproutThree[] = {{RootKind::Mirror, {3, 2}, {}, 8},
	{RootKind::Mirror, {3, 2}, {}, 4}, {RootKind::Rotate, {2, 2}, {3, 4}}};
constexpr RootSymmetry sproutFour[] = {{RootKind::Mirror, {2, 2}, {}, 8, 2},
	{RootKind::Rotate, {1, 2}, {4, 3}}};
constexpr DirectSproutRule sproutRules[] = {
	{"SPROUT_DIRECT_1", 3, "....|.RR.|....|.RR.|x11x|x11x", {2, 1}, 8, 2, sproutOne},
	{"SPROUT_DIRECT_2", 100, "....|.RR.|....|.RR.|x11x|x11x|x11x|x11x", {2, 2}, 8, 2, sproutTwo},
	{"SPROUT_DIRECT_3", 400, ".....|.RRR.|.....|.RRR.|x111x|x111x", {2, 1}, 8, 3, sproutThree},
	{"SPROUT_DIRECT_4", 4000, "....|RRRR|....|RRRR|1111|1111", {1, 1}, 8, 4, sproutFour},
};

ShapeElement ParseElement(char symbol)
{
	using enum ShapeSymbol;
	switch (symbol)
	{
	case '.': return {Free};
	case '!': return {Free, 0, true};
	case '~': return {Liquid};
	case '#': return {Disable};
	case '=': return {Bridge, 6};
	case '1': case '2': case '3': return {Area, symbol - '0'};
	case '<': return {Stair, 4};
	case '>': return {Stair, 6};
	case '^': return {Stair, 8};
	case 'v': return {Stair, 2};
	case 'S': return {Stair};
	case 'x': case 'r': case 'f': case 'o': case 'c': return {Magic, symbol};
	case 'A': return {NewArea};
	case 'R': return {NewRoom};
	case 'C': return {Cage};
	case 'J': return {Joiner};
	case 'T': return {Closet};
	case '@': return {Link};
	case 'a': return {Link2};
	case 'H': return {Hallway};
	case 'I': return {Hall2};
	case 'K': return {Hall3};
	}
	throw std::invalid_argument("Unknown shape grammar symbol");
}

ShapeSeed ParseSeed(char symbol, std::span<const std::string_view>& diagonals)
{
	if (symbol != '/' && symbol != '%') return {ParseElement(symbol)};
	if (diagonals.empty() || diagonals.front().size() != 2)
		throw std::invalid_argument("Missing shape diagonal pair");
	const auto left = ParseElement(diagonals.front()[0]);
	const auto right = ParseElement(diagonals.front()[1]);
	diagonals = diagonals.subspan(1);
	if (symbol == '/') return {right, left, SeedDiagonal::Southeast};
	return {left, right, SeedDiagonal::Southwest};
}

void MarkAssignment(ShapeElement& input, ShapeElement& output)
{
	using enum ShapeSymbol;
	if (input.symbol == NewArea || input.symbol == NewRoom || input.symbol == Hallway)
		throw std::invalid_argument("Output-only symbol is used to match a shape");
	if (input.symbol == output.symbol)
	{
		output.assignment = output.symbol == Area && input.value != output.value;
		return;
	}
	if ((output.symbol == Disable && input.symbol != Free) ||
		input.symbol == Stair || input.symbol == Joiner || input.symbol == Closet ||
		input.symbol == Disable || input.symbol == Magic || output.symbol == Magic)
		throw std::invalid_argument("Invalid shape grammar assignment");
	output.assignment = true;
	if (input.symbol == Free && output.symbol != Disable) input.utterlyFree = true;
}
}

const ShapeRewrite& ShapePattern::At(int x, int y) const
{
	if (x < 1 || x > width || y < 1 || y > height)
		throw std::out_of_range("Shape grammar cell");
	return rewrites[std::size_t(y - 1) * width + x - 1];
}

std::span<const HallRule> HallGrowthRules() { return hallRules; }
std::span<const RootRule> RootGrowthRules() { return rootRules; }
std::span<const DirectSproutRule> DirectSproutRules() { return sproutRules; }

ShapePattern PreprocessShape(std::string_view rows, std::span<const std::string_view> diagonals)
{
	std::vector<std::string_view> lines;
	constexpr auto separator = '|';
	for (auto split = rows.find(separator); split != rows.npos; split = rows.find(separator))
	{
		lines.push_back(rows.substr(0, split));
		rows.remove_prefix(split + 1);
	}
	lines.push_back(rows);
	const auto width = lines.front().size();
	if (!width || lines.size() % 2 || width > std::numeric_limits<int>::max() ||
		lines.size() / 2 > std::numeric_limits<int>::max())
		throw std::invalid_argument("Invalid shape grammar dimensions");

	ShapePattern result{int(width), int(lines.size() / 2)};
	for (const auto line : lines)
		if (line.size() != width) throw std::invalid_argument("Mismatched shape grammar row");
	result.rewrites.resize(width * result.height);
	for (int row = 0; row < result.height; ++row)
		for (std::size_t x = 0; x < width; ++x)
		{
			auto input = ParseSeed(lines[std::size_t(row) * 2][x], diagonals);
			auto output = ParseSeed(lines[std::size_t(row) * 2 + 1][x], diagonals);
			if (input.top && output.top && input.diagonal != output.diagonal)
				throw std::invalid_argument("Incompatible shape grammar diagonals");
			if (input.top && !output.top)
			{
				output.top = output.bottom;
				output.diagonal = input.diagonal;
			}
			else if (!input.top && output.top)
			{
				input.top = input.bottom;
				input.diagonal = output.diagonal;
			}
			if (input.top) MarkAssignment(*input.top, *output.top);
			MarkAssignment(input.bottom, output.bottom);
			for (const auto* element : {&output.bottom, output.top ? &*output.top : nullptr})
				if (element && element->assignment && element->symbol == ShapeSymbol::Area)
					++result.areaGrowth[element->value - 1];
			result.rewrites[(result.height - row - 1) * width + x] = {input, output};
		}
	// convert_structure only consumes entries for diagonals present in the rows.
	// Some expanded v20 templates carry additional entries.
	for (int x = 1; x <= result.width; ++x)
		for (int y = 1; y <= result.height; ++y)
		{
			const auto& input = result.At(x, y).input;
			if (input.top) continue; // v20 looks only at the top-level kind.
			const auto& element = input.bottom;
			if (element.symbol != ShapeSymbol::Link && element.symbol != ShapeSymbol::Area) continue;
			auto& focal = result.focalPoints[element.value];
			if (!focal) focal = Vertex{x, y};
		}
	return result;
}

std::vector<ShapePart> LocateShapeParts(const ShapePattern& pattern, std::span<const ShapePartInfo> metadata)
{
	using enum ShapeSymbol;
	std::vector<ShapePart> parts;
	for (const auto kind : {Stair, Joiner, Closet, Hallway, Hall2, Hall3, Link, Link2})
	{
		std::vector<bool> seen(pattern.rewrites.size());
		auto index = [&](int x, int y) { return std::size_t(y - 1) * pattern.width + x - 1; };
		auto belongs = [&](int x, int y)
		{
			if (x > pattern.width || y > pattern.height) return false;
			const auto& output = pattern.At(x, y).output;
			return !output.top && output.bottom.symbol == kind && output.bottom.assignment && !seen[index(x, y)];
		};
		for (int x = 1; x <= pattern.width; ++x)
			for (int y = 1; y <= pattern.height; ++y)
			{
				if (!belongs(x, y)) continue;
				int lastX = x, lastY = y;
				while (lastX < pattern.width && belongs(lastX + 1, y)) ++lastX;
				while (lastY < pattern.height && belongs(x, lastY + 1)) ++lastY;
				for (int xx = x; xx <= lastX; ++xx)
					for (int yy = y; yy <= lastY; ++yy)
					{
						if (!belongs(xx, yy)) throw std::invalid_argument("Shape part is not rectangular");
						seen[index(xx, yy)] = true;
					}

				const auto normalized = kind == Hall2 || kind == Hall3 ? Hallway : kind == Link2 ? Link : kind;
				const ShapePartInfo* selected = nullptr;
				for (const auto& candidate : metadata)
				{
					if (candidate.kind != normalized) continue;
					if (candidate.x == x && candidate.y == y)
					{
						selected = &candidate;
						break;
					}
					if (candidate.x == 0 && candidate.y == 0) selected = &candidate;
				}
				ShapePart part{{x, y}, {lastX, lastY}, selected ? *selected : ShapePartInfo{normalized},
					std::nullopt, normalized == Stair};
				const auto& output = pattern.At(x, y).output.bottom;
				if (output.symbol == Stair && output.value) part.info.fromDirection = 10 - output.value;
				else if (kind == Link) part.info.destinationDirection = part.info.destinationDirection.value_or(8);
				else if (normalized == Hallway) part.info.fromDirection = part.info.fromDirection.value_or(2);
				else if (!part.info.fromDirection)
					throw std::invalid_argument("Shape part lacks an entry direction");

				if (normalized != Hallway && kind != Link)
				{
					const auto direction = *part.info.fromDirection;
					if (direction < 1 || direction > 9 || direction == 5)
						throw std::invalid_argument("Invalid entry direction in shape grammar");
					const int dx = (direction - 1) % 3 - 1, dy = (direction - 1) / 3 - 1;
					for (int xx = x + dx, yy = y + dy; xx >= 1 && yy >= 1 &&
						xx <= pattern.width && yy <= pattern.height; xx += dx, yy += dy)
					{
						const auto& neighbor = pattern.At(xx, yy).output;
						if (!neighbor.top && neighbor.bottom.symbol == kind) continue;
						if (!neighbor.top && neighbor.bottom.symbol == Area) part.fromArea = neighbor.bottom.value;
						break;
					}
					if (part.info.shape.empty()) part.info.shape = kind == Closet ? "U" : "I";
				}
				if (kind == Joiner && !part.info.destinationDirection)
					part.info.destinationDirection = 10 - *part.info.fromDirection;
				parts.push_back(std::move(part));
			}
	}
	return parts;
}

std::vector<ShapePart> LocateHallParts(const ShapePattern& pattern, const HallRule& rule)
{
	std::vector<ShapePartInfo> metadata;
	if (rule.keepShapeProbability)
		metadata.push_back({ShapeSymbol::Hallway, 0, 0, {}, {}, rule.keepShapeProbability});
	for (const auto& link : rule.links)
		metadata.push_back({ShapeSymbol::Link, link.x, link.y, {}, link.direction});
	return LocateShapeParts(pattern, metadata);
}

// Grower_grammatical_pass uses one-based rules and flips before transposition.
Vertex ShapeTransform::Point(Vertex rulePoint) const
{
	int x = rulePoint.x - 1, y = rulePoint.y - 1;
	if (flipX) x = -x;
	if (flipY) y = -y;
	if (transpose) std::swap(x, y);
	return {origin.x + x, origin.y + y};
}

int ShapeTransform::Direction(int direction) const
{
	if (direction < 1 || direction > 9) throw std::invalid_argument("Invalid shape direction");
	int x = (direction - 1) % 3;
	int y = (direction - 1) / 3;
	if (flipX) x = 2 - x;
	if (flipY) y = 2 - y;
	if (transpose) std::swap(x, y);
	return 1 + y * 3 + x;
}

ShapeSeed ShapeTransform::Seed(ShapeSeed seed) const
{
	if (!seed.top) return seed;
	const auto corner = SeedDiagonal(Direction(int(seed.diagonal)));
	if (corner == SeedDiagonal::Northwest || corner == SeedDiagonal::Northeast)
	{
		std::swap(seed.bottom, *seed.top);
		seed.diagonal = OppositeDiagonal(corner);
	}
	else seed.diagonal = corner;
	return seed;
}

ShapeBounds ShapeTransform::Bounds(ShapeBounds source) const
{
	const auto a = Point(source.lower), b = Point(source.upper);
	return {{std::min(a.x, b.x), std::min(a.y, b.y)}, {std::max(a.x, b.x), std::max(a.y, b.y)}};
}

ShapePart ShapeTransform::Part(ShapePart part) const
{
	const auto bounds = Bounds({part.lower, part.upper});
	part.lower = bounds.lower;
	part.upper = bounds.upper;
	if (part.info.fromDirection) part.info.fromDirection = Direction(*part.info.fromDirection);
	if (part.info.destinationDirection)
		part.info.destinationDirection = Direction(*part.info.destinationDirection);
	return part;
}

std::array<ShapeTransform, 8> DefaultShapeTransforms()
{
	return {{{false, false, false}, {false, false, true}, {false, true, false},
		{false, true, true}, {true, false, false}, {true, false, true},
		{true, true, false}, {true, true, true}}};
}

ShapeBounds GrowthOrigins(const ShapePattern& pattern, ShapeTransform transform,
	ShapeBounds room, int gridWidth, int gridHeight)
{
	transform.origin = {};
	const auto delta = transform.Bounds({{1, 1}, {pattern.width, pattern.height}});
	const auto width = transform.transpose ? pattern.height : pattern.width;
	const auto height = transform.transpose ? pattern.width : pattern.height;
	return {{std::max(1, room.lower.x - width) - delta.lower.x,
			 std::max(1, room.lower.y - height) - delta.lower.y},
			{std::min(gridWidth, room.upper.x + width) - delta.upper.x,
			 std::min(gridHeight, room.upper.y + height) - delta.upper.y}};
}
}
