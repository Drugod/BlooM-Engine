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
    int recipeVersion = 0; // Automatic: legacy without detail, v2 with detail.
    int workCells = 100000;
};

inline int RecipeVersion(const LevelOptions& options)
{
    return options.recipeVersion ? options.recipeVersion : options.detail.profile ? 2 : 1;
}
struct ProceduralRecipe
{
    uint64_t seed = 0;
    int version = 1;
    uint64_t MapSeed(unsigned ordinal) const;
};

enum class RoomRole { Automatic, Interior, Courtyard };

struct ProgressionPlan
{
    int rooms = 0;
    int exitRoom = 0;
    std::vector<std::pair<int,int>> links;
    // Room IDs are stable indices. An empty vector delegates room roles.
    std::vector<RoomRole> roles;
};

struct ReservedVolume
{
    int x1, y1, x2, y2; // Grid cells, half-open. Reserved through the full vertical span.
};

struct SpatialPlan
{
    std::vector<std::pair<int,int>> slots;
    std::vector<std::pair<int,int>> visualLinks;
    std::vector<ReservedVolume> reserved;
};

struct LevelPlan
{
    ProgressionPlan topology;
    SpatialPlan spatial;
};

struct GeneratedLevel
{
    Map map;
    ProgressionPlan topology;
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
LevelPlan CreateLevelPlan(const LevelOptions& options, uint64_t seed);
GeneratedLevel RealizeLevelPlan(const RoomProfile& profile, const LevelOptions& options, uint64_t seed, const LevelPlan& plan);
void ValidateLevelTopology(const GeneratedLevel& level, int minimumWidth);
}
