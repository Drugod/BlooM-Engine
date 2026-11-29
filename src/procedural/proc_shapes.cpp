// SPDX-License-Identifier: GPL-3.0-or-later
// The boundary growth rule is adapted from Obsidian's GROW_2/GROW_3:
// scripts/shapes.lua at f4c93451e10fd3ab13395dfb8e7b0416c1cd6633 (GPL-2.0-or-later).
// Copyright (C) 2015-2017 Andrew Apted
// Copyright (C) 2018-2022 MsrSgtShooterPerson
// Parametric rewrite, composition, validation and UDMF mapping by BlooM Engine.
#include "proc_shapes.h"
#include "proc_rng.h"

#include <algorithm>
#include <array>
#include <map>
#include <stdexcept>

namespace BloomProc
{
namespace
{
constexpr int GridLimit = 20;
constexpr size_t CellLimit = 200;
constexpr int FamilyWeights[] = {10, 18, 16, 14, 14, 14, 14};
static_assert(std::size(FamilyWeights) == size_t(ShapeFamily::Count));
constexpr int WeightTotal()
{
    int total = 0;
    for (auto weight : FamilyWeights) total += weight;
    return total;
}

bool InBounds(CellPoint point)
{
    return point.first >= -GridLimit && point.first < GridLimit &&
        point.second >= -GridLimit && point.second < GridLimit;
}

std::vector<CellPoint> WalkContour(const Footprint& footprint)
{
    if (footprint.empty() || footprint.size() > CellLimit) return {};
    std::map<CellPoint, CellPoint> edges;
    for (auto [x, y] : footprint)
    {
        if (!InBounds({x, y})) return {};
        const std::array corners = {CellPoint{x,y}, CellPoint{x,y+1}, CellPoint{x+1,y+1}, CellPoint{x+1,y}};
        const std::array neighbors = {CellPoint{x-1,y}, CellPoint{x,y+1}, CellPoint{x+1,y}, CellPoint{x,y-1}};
        for (size_t i = 0; i < corners.size(); ++i)
            if (!footprint.contains(neighbors[i]) && !edges.emplace(corners[i], corners[(i + 1) % 4]).second)
                return {};
    }

    if (edges.empty() || edges.size() > 256) return {};
    std::vector<CellPoint> contour;
    const auto start = edges.begin()->first;
    auto current = start;
    do
    {
        const auto edge = edges.find(current);
        if (edge == edges.end()) return {};
        contour.push_back(current);
        current = edge->second;
        edges.erase(edge);
    } while (current != start);
    // A second loop represents either a hole or a disconnected island.
    return edges.empty() ? contour : std::vector<CellPoint>{};
}

ShapeFamily PickFamily(uint64_t& random)
{
    // A fixed integer draw and table order make selection independent of the standard library RNG.
    int ticket = int(NextProceduralRandom(random) % WeightTotal());
    for (size_t i = 0; i < std::size(FamilyWeights); ++i)
    {
        ticket -= FamilyWeights[i];
        if (ticket < 0) return ShapeFamily(i);
    }
    throw std::logic_error("Invalid shape rule weights.");
}

void Apply(Footprint& footprint, const std::vector<CellEdit>& edits)
{
    if (!RewriteFootprint(footprint, edits)) throw std::runtime_error("Architectural rule cannot be applied.");
}

// Match an occupied strip, then fill a blank strip on its outside. GROW_2 and
// GROW_3 express these same preconditions as paired rows of symbols.
void Grow(Footprint& footprint, CellPoint anchor, CellPoint outward, int width, int depth)
{
    const auto [nx, ny] = outward;
    const CellPoint across{ny != 0 ? 1 : 0, nx != 0 ? 1 : 0};
    std::vector<CellEdit> edits;
    for (int slot = 0; slot < width; ++slot)
    {
        const int x = anchor.first + across.first * slot;
        const int y = anchor.second + across.second * slot;
        edits.push_back({{x, y}, true, true});
        for (int step = 1; step <= depth; ++step)
            edits.push_back({{x + nx * step, y + ny * step}, false, true});
    }
    Apply(footprint, edits);
}

Footprint Compose(ShapeFamily family, uint64_t& random)
{
    const int width = 5 + int(NextProceduralRandom(random) % 5);
    const int height = 3 + int(NextProceduralRandom(random) % 4);
    const int depth = 2 + int(NextProceduralRandom(random) % 3);
    const int wing = 2 + int(NextProceduralRandom(random) % 2);
    Footprint footprint;
    std::vector<CellEdit> root;
    for (int y = 0; y < height; ++y)
        for (int x = 0; x < width - 1; ++x)
            root.push_back({{x, y}, false, true});
    Apply(footprint, root);
    Grow(footprint, {width - 2, 0}, {1, 0}, height, 1);
    const CellPoint north{0, 1};
    switch (family)
    {
    case ShapeFamily::Rectangle:
        break;
    case ShapeFamily::L:
        Grow(footprint, {0, height - 1}, north, wing, depth);
        break;
    case ShapeFamily::T:
        Grow(footprint, {(width - wing) / 2, height - 1}, north, wing, depth);
        break;
    case ShapeFamily::U:
    {
        const int arm = std::min(wing, (width - 1) / 2);
        Grow(footprint, {0, height - 1}, north, arm, depth);
        Grow(footprint, {width - arm, height - 1}, north, arm, depth);
        break;
    }
    case ShapeFamily::Cross:
        for (int dir : {-1, 1})
        {
            Grow(footprint, {(width - wing) / 2, dir > 0 ? height - 1 : 0}, {0, dir}, wing, depth);
            Grow(footprint, {dir > 0 ? width - 1 : 0, 1}, {dir, 0}, height - 2, depth - 1);
        }
        break;
    case ShapeFamily::Stepped:
        for (int step = 1; step <= 3; ++step)
            Grow(footprint, {step, height + step - 2}, north, width - step, 1);
        break;
    case ShapeFamily::Asymmetric:
        Grow(footprint, {0, height - 1}, north, wing, depth + 1);
        Grow(footprint, {width - 1, 0}, {1, 0}, height - 1, depth);
        Apply(footprint, {{{0, 0}, true, false}});
        break;
    case ShapeFamily::Count:
        throw std::logic_error("Invalid shape family.");
    }
    return footprint;
}
}

std::vector<CellPoint> TraceContour(const Footprint& footprint)
{
    auto contour = WalkContour(footprint);
    if (contour.empty()) throw std::runtime_error("Invalid, disconnected or hollow architectural footprint.");
    return contour;
}

bool RewriteFootprint(Footprint& footprint, std::span<const CellEdit> edits)
{
    if (edits.empty() || edits.size() > CellLimit) return false;
    auto candidate = footprint;
    std::set<CellPoint> touched;
    for (const auto& edit : edits)
    {
        if (!InBounds(edit.point) || !touched.insert(edit.point).second ||
            footprint.contains(edit.point) != edit.expectedRoom)
            return false;
        if (edit.makeRoom) candidate.insert(edit.point);
        else candidate.erase(edit.point);
    }
    if (candidate == footprint || WalkContour(candidate).empty()) return false;
    footprint = std::move(candidate);
    return true;
}

Footprint GenerateArchitecturalFootprint(uint64_t& seed, ShapeFamily& family, ShapeFamily preferred)
{
    Footprint footprint;
    family = PickFamily(seed);
    if (preferred != ShapeFamily::Count) family = preferred;
    const auto original = Compose(family, seed);
    const int turns = int(NextProceduralRandom(seed) % 4);
    const bool mirror = (NextProceduralRandom(seed) & 1) != 0;
    for (auto [x, y] : original)
    {
        if (mirror) x = -x - 1;
        for (int i = 0; i < turns; ++i)
        {
            const int nextX = -y - 1;
            y = x;
            x = nextX;
        }
        footprint.emplace(x, y);
    }
    return footprint;
}

ArchitecturalRoom GenerateArchitecturalRoom(const RoomProfile& profile, uint64_t seed)
{
    ArchitecturalRoom result;
    result.footprint = GenerateArchitecturalFootprint(seed,result.family);
    // Independent XY scales vary proportions while each cell remains wider than a player diameter.
    const int cellX = 96 + int(NextProceduralRandom(seed) % 3) * 16;
    const int cellY = 96 + int(NextProceduralRandom(seed) % 3) * 16;
    const auto contour = TraceContour(result.footprint);
    auto& map = result.map;
    map.navigation = profile.navigation;
    map.actions = profile.actions;
    map.sectors.push_back({0, profile.height, 176 + int(NextProceduralRandom(seed) % 5) * 8,
        profile.floor, profile.ceiling});

    // Choose an interior cell and trace a straight traversable path to a north wall.
    const auto [sx, sy] = *std::next(result.footprint.begin(), result.footprint.size() / 2);
    int exitY = sy + 1;
    while (result.footprint.contains({sx, exitY})) ++exitY;
    map.things.push_back({sx * cellX + cellX / 2, sy * cellY + cellY / 2, 90, profile.actions.playerStart});

    const int count = int(contour.size());
    for (int i = 0; i < count; ++i)
    {
        const auto [x, y] = contour[i];
        const auto [nx, ny] = contour[(i + 1) % count];
        const bool exit = x == sx && y == exitY && nx == x + 1 && ny == y;
        map.vertices.push_back({x * cellX, y * cellY});
        map.sides.push_back({0, exit ? profile.exitSwitch : profile.wall});
        map.lines.push_back({i, (i + 1) % count, i, exit ? profile.actions.exit : 0, exit});
        if (!exit)
            result.connections.push_back({{(x + nx) * cellX / 2, (y + ny) * cellY / 2},
                {y - ny, nx - x}, x == nx ? cellY : cellX, i});
    }
    ValidateRoom(map);
    return result;
}
}
