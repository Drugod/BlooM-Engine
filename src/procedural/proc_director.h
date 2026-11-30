// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "proc_level.h"
#include "proc_shapes.h"

namespace BloomProc
{
enum class DesignPattern { Circuit, Hub, Branch, Interconnected, Shortcut, Arena, Count };
enum class DesignPreference { Thresholds, LightContrast, Outdoors, Secrets, Return, Landmarks, CrossViews, Count };

struct DirectorOptions
{
    std::array<int,size_t(DesignPattern::Count)> weights{20,16,24,12,16,12};
    std::array<int,size_t(DesignPreference::Count)> preferences{3,3,2,1,4,3,2};
    int extraLinkChance = 45;
    int candidates = 3;
};

struct RoomDesign
{
    int x = 0, y = 0, ceiling = 0, light = 0;
    ShapeFamily shape = ShapeFamily::Count;
};
RoomDesign DesignFor(RoomRole role);

struct DesignReport
{
    int detour = 0, shortcut = 0, score = 0, candidates = 0;
    Vertex view{}, objective{};
    int sightlines = 0;
    int sightlineRetries = 0;
    std::string rejection;
};

LevelPlan PlanDesign(const LevelOptions& options, const DirectorOptions& design, uint64_t seed);
DesignReport ValidateDesign(const LevelPlan& plan, const GeneratedLevel& level);
int EvaluateDesign(const LevelPlan& plan, const GeneratedLevel& level, const DesignReport& report,
    const DirectorOptions& design);
GeneratedLevel GenerateDirectedLevel(const RoomProfile& profile, const LevelOptions& options,
    const DirectorOptions& design, uint64_t seed, DesignReport* report = nullptr);
}
