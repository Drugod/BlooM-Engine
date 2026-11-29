// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "proc_map.h"
#include <set>
#include <span>
#include <utility>

namespace BloomProc
{
using CellPoint = std::pair<int, int>;
using Footprint = std::set<CellPoint>;

struct CellEdit
{
    CellPoint point;
    bool expectedRoom;
    bool makeRoom;
};

enum class ShapeFamily { Rectangle, L, T, U, Cross, Stepped, Asymmetric, Count };

struct ConnectionPoint
{
    Vertex center;
    Vertex outward;
    int width;
    int line;
};

struct ArchitecturalRoom
{
    Map map;
    Footprint footprint;
    std::vector<ConnectionPoint> connections;
    ShapeFamily family;
};

// Returns the clockwise grid contour of a traversable footprint without holes.
std::vector<CellPoint> TraceContour(const Footprint& footprint);
// Apply the entire rewrite or leave the input intact.
bool RewriteFootprint(Footprint& footprint, std::span<const CellEdit> edits);
Footprint GenerateArchitecturalFootprint(uint64_t& state, ShapeFamily& family, ShapeFamily preferred = ShapeFamily::Count);
ArchitecturalRoom GenerateArchitecturalRoom(const RoomProfile& profile, uint64_t seed);
}
