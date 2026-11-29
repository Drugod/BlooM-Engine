// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "proc_map.h"
#include "proc_detail.h"
#include <utility>

namespace BloomProc
{
struct LevelOptions
{
    int rooms = 10;
    int roomSize = 2;       // 1..3
    int corridorWidth = 2;  // In 48-unit cells, 2..3
    int separation = 8;     // Additional spacing in cells, 0..16
    int branchChance = 45; // Percent
    int loopChance = 35;   // Percent
    int verticality = 0;  // 0 flat, 1 moderate, 2 intense
    int maxRise = 64;
    int clearance = 80;
    int stairWeight = 75, liftWeight = 25;
    int stepHeight = 16;
    int treadCells = 1, liftCells = 2;
    DetailOptions detail;
};

struct LevelTopology
{
    int rooms = 0;
    int exitRoom = 0;
    std::vector<std::pair<int,int>> links;
};

struct GeneratedLevel
{
    Map map;
    LevelTopology topology;
    // Each graph edge is realized by a portal or by two portals and this corridor sector.
    std::vector<int> corridors;
    int bends = 0;
    int attempts = 0;
    Vertex exitApproach{};
    struct Transition
    {
        std::vector<int> chain;
        int lift = -1;
    };
    std::vector<Transition> transitions;
    int stairs = 0, lifts = 0, originalVertices = 0, originalLines = 0;
    DetailCounts detailCounts{};
    std::set<int> sealedDetails;
    std::set<std::pair<int,int>> detailPassages;
};

void ValidateLevelOptions(const LevelOptions& options);
GeneratedLevel GenerateLevel(const RoomProfile& profile, const LevelOptions& options, uint64_t seed);
void ValidateLevelTopology(const GeneratedLevel& level, int minimumWidth);
}
