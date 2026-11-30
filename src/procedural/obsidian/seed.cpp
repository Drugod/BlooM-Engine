// SPDX-License-Identifier: GPL-3.0-or-later
// Adapted from Obsidian v20 scripts/seed.lua Seed_init, SEED_CLASS.split,
// join_halves, neighbor, calc_mid_point and make_brush.
// Copyright (C) 2008-2017 Andrew Apted
// Copyright (C) 2019-2022 MsrSgtShooterPerson
// The original is GPL-2.0-or-later. This port uses the GPLv3 option.
#include "seed.h"

#include <cmath>
#include <limits>
#include <stdexcept>

namespace BloomProc::Obsidian
{
SeedDiagonal OppositeDiagonal(SeedDiagonal diagonal)
{
	if (diagonal == SeedDiagonal::Square)
		throw std::invalid_argument("Square seed has no complementary triangle");
	return SeedDiagonal(10 - int(diagonal));
}

SeedFootprint MakeSeedFootprint(Vertex lower, Vertex upper, SeedDiagonal diagonal)
{
	if (upper.x <= lower.x || upper.y <= lower.y)
		throw std::invalid_argument("Degenerate seed bounds");
	const SeedEdge sw{lower, 2}, se{{upper.x, lower.y}, 6};
	const SeedEdge ne{upper, 8}, nw{{lower.x, upper.y}, 4};
	switch (diagonal)
	{
	case SeedDiagonal::Square: return {{sw, se, ne, nw}, 4};
	case SeedDiagonal::Southwest: return {{sw, {se.start, 9}, nw, {}}, 3};
	case SeedDiagonal::Southeast: return {{sw, se, {ne.start, 7}, {}}, 3};
	case SeedDiagonal::Northwest: return {{SeedEdge{sw.start, 3}, ne, nw, {}}, 3};
	case SeedDiagonal::Northeast: return {{se, ne, {nw.start, 1}, {}}, 3};
	}
	throw std::invalid_argument("Unknown seed diagonal");
}

ExteriorTriangle EmptySeedTriangle(Vertex lower, Vertex upper, int occupiedCorner)
{
	constexpr std::array corners{SeedDiagonal::Southwest, SeedDiagonal::Southeast,
		SeedDiagonal::Northeast, SeedDiagonal::Northwest};
	const auto filled = corners.at(occupiedCorner);
	const auto empty = MakeSeedFootprint(lower, upper, OppositeDiagonal(filled));
	for (int i = 0; i < empty.count; ++i)
		if (empty.edges[i].direction == int(filled))
			return {empty.edges[(i + 2) % 3].start, empty.edges[(i + 1) % 3].start, empty.edges[i].start};
	throw std::logic_error("Complementary seed is missing the shared diagonal");
}

Vertex SeedCell::Midpoint() const
{
	double x = (double(lower.x) + upper.x) / 2;
	double y = (double(lower.y) + upper.y) / 2;
	switch (diagonal)
	{
	case SeedDiagonal::Southwest: x = (lower.x + x) / 2; y = (lower.y + y) / 2; break;
	case SeedDiagonal::Southeast: x = (upper.x + x) / 2; y = (lower.y + y) / 2; break;
	case SeedDiagonal::Northwest: x = (lower.x + x) / 2; y = (upper.y + y) / 2; break;
	case SeedDiagonal::Northeast: x = (upper.x + x) / 2; y = (upper.y + y) / 2; break;
	case SeedDiagonal::Square: break;
	}
	return {int(std::floor(x)), int(std::floor(y))};
}

SeedGrid::SeedGrid(int gridWidth, int gridHeight) : width(gridWidth), height(gridHeight)
{
	constexpr int seedSize = 128;
	// Keep coordinate arithmetic in signed range.
	constexpr int maxExtent = (std::numeric_limits<int>::max() - 128) / seedSize;
	if (width < 1 || height < 1 || width > maxExtent || height > maxExtent ||
		std::size_t(width) > seeds.max_size() / std::size_t(height))
		throw std::invalid_argument("Invalid seed grid extents");
	const Vertex base{32 - (width / 2) * seedSize, 32 - (height / 2) * seedSize};
	for (int x = 1; x <= width; ++x)
		for (int y = 1; y <= height; ++y)
		{
			const Vertex lower{base.x + (x - 1) * seedSize, base.y + (y - 1) * seedSize};
			seeds.push_back(SeedCell{x, y, lower, {lower.x + seedSize, lower.y + seedSize}});
		}
}

std::optional<SeedId> SeedGrid::At(int x, int y) const
{
	if (x < 1 || x > width || y < 1 || y > height) return std::nullopt;
	return std::size_t(x - 1) * height + y - 1;
}

const SeedCell& SeedGrid::Get(SeedId id) const
{
	if (id >= seeds.size() || !seeds[id]) throw std::out_of_range("Inactive seed");
	return *seeds[id];
}

SeedId SeedGrid::Split(SeedId id, SeedDiagonal diagonal)
{
	const auto& cell = Get(id);
	if (cell.diagonal != SeedDiagonal::Square ||
		(diagonal != SeedDiagonal::Southwest && diagonal != SeedDiagonal::Southeast))
		throw std::invalid_argument("Seed can only split into one lower and one upper triangle");
	const auto top = seeds.size();
	seeds.push_back(SeedCell{cell.x, cell.y, cell.lower, cell.upper,
		OppositeDiagonal(diagonal), std::nullopt, id});
	seeds[id]->diagonal = diagonal;
	seeds[id]->top = top;
	return top;
}

void SeedGrid::Join(SeedId id)
{
	const auto top = Get(id).top;
	if (!top) throw std::invalid_argument("Only the lower half can join a split seed");
	seeds[*top].reset();
	seeds[id]->top.reset();
	seeds[id]->diagonal = SeedDiagonal::Square;
}

SeedNeighbor SeedGrid::Neighbor(SeedId id, int direction) const
{
	const auto& cell = Get(id);
	const int diagonal = int(cell.diagonal);
	if (diagonal && direction == 10 - diagonal)
		return {NeighborStatus::Found, cell.top ? *cell.top : *cell.bottom};

	const bool square = diagonal == 0;
	bool valid = false;
	int dx = 0, dy = 0;
	switch (direction)
	{
	case 2: dy = -1; valid = square || diagonal == 1 || diagonal == 3; break;
	case 4: dx = -1; valid = square || diagonal == 1 || diagonal == 7; break;
	case 6: dx = 1; valid = square || diagonal == 3 || diagonal == 9; break;
	case 8: dy = 1; valid = square || diagonal == 7 || diagonal == 9; break;
	}
	if (!valid) return {NeighborStatus::InvalidDirection};
	const auto address = At(cell.x + dx, cell.y + dy);
	if (!address) return {NeighborStatus::MapEdge};
	const auto& other = Get(*address);
	if (other.top && (direction == 2 ||
		(direction == 4 && other.diagonal == SeedDiagonal::Southwest) ||
		(direction == 6 && other.diagonal == SeedDiagonal::Southeast)))
		return {NeighborStatus::Found, *other.top};
	return {NeighborStatus::Found, *address};
}
}
