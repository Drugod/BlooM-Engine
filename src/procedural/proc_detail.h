// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "proc_map.h"
#include <map>
#include <optional>
#include <set>
#include <utility>

namespace BloomProc
{
enum class RoomRole;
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

struct ArchitectureDetails
{
    DetailCounts counts{};
    std::set<DetailEdge> windows;
    std::set<int> sealed;
    std::set<std::pair<int,int>> passages;
    std::map<DetailCell,std::string> solidFacing;
    std::map<int,std::string> trim;
    std::vector<bool> courtyardRooms;
};

void ValidateDetailOptions(const DetailOptions& options);
ArchitectureDetails ApplyArchitectureDetails(Map& map, const std::vector<std::set<DetailCell>>& rooms,
    int exitRoom, const std::vector<std::pair<int,int>>& routes, std::map<DetailCell,int>& occupied,
    std::set<DetailEdge>& openings, DetailCell spawn, DetailEdge exit, std::optional<DetailEdge> objective,
    const DetailOptions& options, int workCells,
    const RoomProfile::Palette& palette, uint64_t seed, const std::vector<RoomRole>& roles,
    const std::vector<std::pair<int,int>>& visualLinks, const std::set<DetailCell>& questSpots = {});
}
