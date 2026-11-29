// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "proc_map.h"
#include <map>
#include <set>
#include <utility>

namespace BloomProc
{
using DetailCell = std::pair<int,int>;
using DetailEdge = std::pair<DetailCell,DetailCell>;

struct DetailOptions
{
    int profile = 0; // None, light, moderate, intense.
    int frequency = 100, lighting = 100, outdoors = 100, density = 100;
    int sectors = 512, vertices = 16000, lines = 16000;
};

enum class DetailKind
{
    Column, Pilaster, Niche, Frame, Window, Beam, SteppedCeiling, Platform, Molding, Alcove,
    Courtyard, ExteriorPlatform, Count
};
using DetailCounts = std::array<int,static_cast<size_t>(DetailKind::Count)>;

// Doom II adapter palette. Every entry is checked against the loaded resources.
inline constexpr std::array DetailWalls{"METAL", "SUPPORT3", "STONE2", "STEP1", "BROWN1"};
inline constexpr std::array DetailFlats{"FLOOR4_8", "FLAT5_4", "F_SKY1"};
inline constexpr char DetailSky[] = "SKY1";

struct ArchitectureDetails
{
    DetailCounts counts{};
    std::set<DetailEdge> windows;
    std::set<int> sealed;
    std::set<std::pair<int,int>> passages;
    std::map<DetailCell,const char*> solidFacing;
    std::map<int,const char*> trim;
    std::vector<bool> courtyardRooms;
};

void ValidateDetailOptions(const DetailOptions& options);
ArchitectureDetails ApplyArchitectureDetails(Map& map, const std::vector<std::set<DetailCell>>& rooms,
    int exitRoom, const std::vector<std::pair<int,int>>& routes, std::map<DetailCell,int>& occupied,
    std::set<DetailEdge>& openings, DetailCell spawn, DetailEdge exit, const DetailOptions& options, uint64_t seed);
}
