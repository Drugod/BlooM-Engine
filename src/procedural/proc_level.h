// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "proc_map.h"
#include "proc_detail.h"
#include "proc_progression.h"
#include <optional>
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
    bool obsidian = false;
    bool obsidianGlobal = false;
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

enum class RoomRole
{
    Automatic, Interior, Courtyard, Start, Exit, Distributor, Hub, Landmark, Exploration,
    Objective, Transition, Arena, Rest, Reward, Secret, Shortcut, Count
};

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
    std::vector<std::pair<int,int>> sightlines;
    std::pair<int,int> grid{5,4};
};

struct ProgressionGate
{
    int hub, exit, objective;
};

struct LevelPlan
{
    ProgressionPlan topology;
    SpatialPlan spatial;
    std::optional<ProgressionGate> gate;
    std::optional<QuestPlan> quest;
    std::vector<int> roomSpace; // Minimum footprint in grid cells for staged encounters.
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
    std::map<DetailCell,int> designCells; // Only collected for Director candidates.
    Vertex objectiveApproach{};
    std::vector<ReservedVolume> reserved;
    QuestPlacement quest;
    struct CornerCut { Vertex corner, first, second; };
    std::vector<CornerCut> obsidianCuts;
    int obsidianRules = 0, obsidianAreas = 0, obsidianDiagonals = 0, obsidianSectors = 0, obsidianCaverns = 0;
    int globalSprouts = 0, globalRejected = 0, globalSeeds = 0;
};

void ValidateLevelOptions(const LevelOptions& options);
GeneratedLevel GenerateLevel(const RoomProfile& profile, const LevelOptions& options, uint64_t seed);
LevelPlan CreateLevelPlan(const LevelOptions& options, uint64_t seed);
GeneratedLevel RealizeLevelPlan(const RoomProfile& profile, const LevelOptions& options, uint64_t seed, const LevelPlan& plan);
void ValidateLevelTopology(const GeneratedLevel& level, int minimumWidth);
}
