// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "../proc_map.h"

#include <array>
#include <cstddef>
#include <deque>
#include <optional>

namespace BloomProc::Obsidian
{
// Keypad direction of the right-angle corner, as in seed.lua.
enum class SeedDiagonal { Square = 0, Southwest = 1, Southeast = 3, Northwest = 7, Northeast = 9 };

struct SeedEdge
{
	Vertex start;
	int direction; // Outward direction, keypad convention.
};

struct SeedFootprint
{
	std::array<SeedEdge, 4> edges;
	int count;
};

SeedFootprint MakeSeedFootprint(Vertex lower, Vertex upper, SeedDiagonal diagonal);
SeedDiagonal OppositeDiagonal(SeedDiagonal diagonal);

struct ExteriorTriangle { Vertex corner, first, second; };
ExteriorTriangle EmptySeedTriangle(Vertex lower, Vertex upper, int occupiedCorner);

using SeedId = std::size_t;

struct SeedCell
{
	int x, y; // Coordinates in the one-based seed grid.
	Vertex lower, upper;
	SeedDiagonal diagonal = SeedDiagonal::Square;
	std::optional<SeedId> top, bottom;
	Vertex Midpoint() const;
};

enum class NeighborStatus { Found, MapEdge, InvalidDirection };
struct SeedNeighbor
{
	NeighborStatus status;
	SeedId id = 0; // Valid when status is Found.
};

class SeedGrid
{
public:
	SeedGrid(int width, int height);
	std::optional<SeedId> At(int x, int y) const;
	const SeedCell& Get(SeedId id) const;
	SeedId Split(SeedId id, SeedDiagonal diagonal);
	void Join(SeedId id);
	SeedNeighbor Neighbor(SeedId id, int direction) const;

private:
	int width, height;
	std::deque<std::optional<SeedCell>> seeds;
};
}
