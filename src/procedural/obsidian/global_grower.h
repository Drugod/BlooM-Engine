// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "../proc_level.h"

namespace BloomProc::Obsidian
{
struct GlobalPort { int plane, start; };
struct GlobalRoute
{
    GlobalPort entry{}, exit{};
    std::set<DetailCell> seeds;
    int bends = 0;
};
struct GlobalGrowth
{
    std::vector<DetailCell> origins;
    std::optional<GlobalPort> startPort;
    int startWidth = 0;
    int sprouts = 0, rejected = 0, seedCount = 0;
};

GlobalGrowth GrowGlobal(std::vector<std::set<DetailCell>>& footprints,const LevelPlan&,const LevelOptions&,uint64_t seed);
void GrowTopology(LevelPlan&,const LevelOptions&,uint64_t seed);
bool GrowHallway(const std::map<DetailCell,int>& occupied,const std::set<DetailCell>& from,
    const std::set<DetailCell>& to,bool horizontal,int width,int entryReserve,int exitReserve,uint64_t seed,GlobalRoute& route);
}
