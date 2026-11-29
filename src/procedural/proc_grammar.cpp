// SPDX-License-Identifier: GPL-3.0-or-later
// ROOT_L1 data adapted from Obsidian scripts/shapes.lua at
// f4c93451e10fd3ab13395dfb8e7b0416c1cd6633 (GPL-2.0-or-later).
// Copyright (C) 2015-2017 Andrew Apted
// Copyright (C) 2018-2022 MsrSgtShooterPerson
// Native grid matching and contour extraction implemented in BlooM Engine.
#include "proc_grammar.h"
#include "proc_rng.h"

#include <array>
#include <map>
#include <stdexcept>
#include <utility>

namespace BloomProc
{
namespace
{
constexpr int GridSize = 5;
constexpr int CellSize = 128;
enum class Cell { Blank, Room, Reserved };
using Point = std::pair<int, int>;
using Grid = std::array<std::array<Cell, GridSize>, GridSize>;

// ROOT_L1 matches an entirely unused window. Rows below run south to north.
constexpr std::array RootRows = {"###..", "#RRRR", "#RRRR", ".RR##", ".RR#."};

void PlaceRoot(Grid& grid)
{
    for (const auto& row : grid)
        for (auto cell : row)
            if (cell != Cell::Blank)
                throw std::runtime_error("ROOT_L1 overlaps an occupied or reserved cell.");

    for (int y = 0; y < GridSize; ++y)
        for (int x = 0; x < GridSize; ++x)
            if (const char symbol = RootRows[y][x]; symbol != '.')
                grid[y][x] = symbol == 'R' ? Cell::Room : Cell::Reserved;
}

bool IsRoom(const Grid& grid, int x, int y)
{
    return x >= 0 && y >= 0 && x < GridSize && y < GridSize && grid[y][x] == Cell::Room;
}

Point Rotate(Point point, int turns)
{
    for (int i = 0; i < turns; ++i)
        point = {GridSize * CellSize - point.second, point.first};
    return point;
}

std::map<Point, Point> Boundary(const Grid& grid)
{
    std::map<Point, Point> edges;
    auto add = [&](Point from, Point to)
    {
        if (!edges.emplace(from, to).second)
            throw std::runtime_error("Ambiguous junction in procedural contour.");
    };
    for (int y = 0; y < GridSize; ++y)
    {
        for (int x = 0; x < GridSize; ++x)
        {
            if (!IsRoom(grid, x, y)) continue;
            // The union of rooms cancels shared edges. Each boundary edge has room on the right.
            if (!IsRoom(grid, x - 1, y)) add({x, y}, {x, y + 1});
            if (!IsRoom(grid, x, y + 1)) add({x, y + 1}, {x + 1, y + 1});
            if (!IsRoom(grid, x + 1, y)) add({x + 1, y + 1}, {x + 1, y});
            if (!IsRoom(grid, x, y - 1)) add({x + 1, y}, {x, y});
        }
    }
    return edges;
}
}

Map GenerateGrammarRoom(const RoomProfile& profile, uint64_t seed)
{
    Grid grid{};
    PlaceRoot(grid);
    auto edges = Boundary(grid);
    if (edges.empty()) throw std::runtime_error("ROOT_L1 produced no contour.");

    const int turns = int(NextProceduralRandom(seed) % 4);
    Map map;
    map.sectors.push_back({0, profile.height, 176 + int(NextProceduralRandom(seed) % 5) * 8,
        profile.floor, profile.ceiling});

    // Follow a continuous column of room cells north from the spawn to its exit edge.
    constexpr int spawnX = 1, spawnY = 2;
    if (!IsRoom(grid, spawnX, spawnY)) throw std::runtime_error("ROOT_L1 spawn cell is closed.");
    int exitY = spawnY + 1;
    while (IsRoom(grid, spawnX, exitY)) ++exitY;
    const Point exitEdge{spawnX, exitY};
    const auto [px, py] = Rotate({spawnX * CellSize + CellSize / 2, spawnY * CellSize + CellSize / 2}, turns);
    map.things.push_back({px, py, (90 + 90 * turns) % 360, 1});

    const Point start = edges.begin()->first;
    Point current = start;
    do
    {
        const auto entry = edges.find(current);
        if (entry == edges.end()) throw std::runtime_error("Open procedural contour.");
        const auto [x, y] = Rotate({current.first * CellSize, current.second * CellSize}, turns);
        const bool exit = current == exitEdge && entry->second == Point{spawnX + 1, exitY};
        const auto index = int(map.vertices.size());
        map.vertices.push_back({x, y});
        map.sides.push_back({0, exit ? profile.exitSwitch : profile.wall});
        map.lines.push_back({index, index + 1, index, exit ? 243 : 0, exit});
        current = entry->second;
        edges.erase(entry);
    } while (current != start);
    if (!edges.empty()) throw std::runtime_error("Procedural contour has holes or disconnected rooms.");
    map.lines.back().v2 = 0;
    ValidateRoom(map);
    return map;
}
}
