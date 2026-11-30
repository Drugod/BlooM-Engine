// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "../proc_detail.h"
#include <string_view>

namespace BloomProc::Obsidian
{
struct HalfSeed
{
    int area;
    // -1 for a square. Otherwise the corner with the triangle's right angle:
    // SW, SE, NE, NW, in that order.
    int corner;
};
struct Growth
{
    std::map<DetailCell,std::vector<HalfSeed>> seeds;
    std::vector<std::string_view> rules;
};

Growth Grow(uint64_t seed, int steps);
}
