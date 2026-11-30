// SPDX-License-Identifier: GPL-3.0-or-later
// Cellular automaton adapted from GRID_CLASS.generate_cave in scripts/automata.lua.
// Copyright (C) 2009-2017 Andrew Apted
// Upstream GPL-2.0-or-later, used under its GPLv3 option.
// The original credits Jim Babcock for the cellular-automaton rules.
#include "cave.h"
#include "../proc_rng.h"
#include <algorithm>
#include <array>

namespace BloomProc::Obsidian
{
namespace
{
constexpr std::array<DetailCell,4> Neighbors{{{0,1},{1,0},{0,-1},{-1,0}}};

bool Connected(const std::set<DetailCell>& floor)
{
    if (floor.empty()) return false;
    std::vector<DetailCell> pending{*floor.begin()};
    std::set<DetailCell> visited{pending.front()};
    for (size_t i = 0; i < pending.size(); ++i)
        for (auto [dx,dy] : Neighbors)
        {
            DetailCell next{pending[i].first+dx,pending[i].second+dy};
            if (floor.contains(next) && visited.insert(next).second) pending.push_back(next);
        }
    return visited.size() == floor.size();
}
}

bool CarveCavern(std::set<DetailCell>& floor,uint64_t seed)
{
    if (floor.size() < 100) return false;
    int left = floor.begin()->first, right = floor.rbegin()->first;
    auto [bottom,top] = std::minmax_element(floor.begin(),floor.end(),
        [](DetailCell a,DetailCell b) { return a.second < b.second; });
    const int x0 = left-2, y0 = bottom->second-2;
    const int width = right-left+5, height = top->second-bottom->second+5;
    auto slot = [&](int x,int y) { return size_t(x)*height+y; };
    // Untouched cells outside the room contribute zero, as upstream.
    // Keep a two-cell clear rim and ensure rocks cannot interfere with ports.
    std::vector<int8_t> pinned(size_t(width)*height,-1);
    for (auto [x,y] : floor)
    {
        bool interior = true;
        for (int dx = -2; dx <= 2 && interior; ++dx)
            for (int dy = -2; dy <= 2 && interior; ++dy)
                interior = floor.contains({x+dx,y+dy});
        if (interior) pinned[slot(x-x0,y-y0)] = 0;
    }
    constexpr int Attempts = 20;
    for (int attempt = 0; attempt < Attempts; ++attempt)
    {
        std::vector<int8_t> work(pinned.size()), next(pinned.size());
        for (size_t i = 0; i < work.size(); ++i)
            if (!pinned[i]) work[i] = NextProceduralRandom(seed)%100 < 38;
        for (int loop = 1; loop <= 7; ++loop)
        {
            for (int x = 2; x < width-2; ++x)
                for (int y = 2; y < height-2; ++y)
                {
                    const auto index = slot(x,y);
                    if (pinned[index]) { next[index] = 0; continue; }
                    int near = 0;
                    for (int dx = -1; dx <= 1; ++dx)
                        for (int dy = -1; dy <= 1; ++dy)
                            near += work[slot(x+dx,y+dy)];
                    if (near >= 5) { next[index] = 1; continue; }
                    int wide = 0;
                    if (loop < 5)
                        for (int dx = -2; dx <= 2; ++dx)
                            for (int dy = -2; dy <= 2; ++dy)
                                if (dx*dx+dy*dy != 8) wide += work[slot(x+dx,y+dy)];
                    next[index] = loop < 5 && wide <= 2;
                }
            work.swap(next);
        }
        auto trial = floor;
        std::erase_if(trial,[&](DetailCell point) { return work[slot(point.first-x0,point.second-y0)] != 0; });
        if (floor.size()-trial.size() >= 4 && trial.size()*5 >= floor.size()*3 && Connected(trial))
        {
            floor.swap(trial);
            return true;
        }
        // Cave_generate_cave clears more cells after an unusable result.
        for (auto& fixed : pinned)
            if (!fixed && NextProceduralRandom(seed)%100 < 10) fixed = -1;
    }
    return false;
}
}
