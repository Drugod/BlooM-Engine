// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "proc_map.h"
#include <utility>

namespace BloomProc
{
struct LevelOptions;
struct DirectorOptions;
struct LevelPlan;
struct GeneratedLevel;

enum class ObjectiveKind { Pickup, Switch };
enum class Mechanism { Door, Barrier };
enum class SecretStyle { Panel, Chamber, Niche, Remote, Passage, Raised, Shortcut, Count };

struct Objective
{
    int room;
    ObjectiveKind kind;
    int token = -1;
    bool optional = false;
    uint32_t prerequisites = 0;
};

struct Threshold
{
    std::pair<int,int> link;
    int requirement = -1; // Objective ID. Multiple thresholds form a conjunction.
    int secretRoom = -1;
    Mechanism kind = Mechanism::Door;
};

struct QuestPlan
{
    std::vector<Objective> objectives;
    std::vector<Threshold> thresholds;
    std::vector<std::pair<int,SecretStyle>> secrets;
    std::vector<std::pair<int,int>> drops; // Ordered high-to-low optional return.
};

struct QuestOptions
{
    int objectives = 4, keys = 2, secrets = 2;
    int dependencies = 55, reuse = 70, shortcuts = 85, optional = 60, nonlinear = 75, foreshadow = 85;
};

struct QuestPlacement
{
    std::vector<int> gates;
    std::vector<Vertex> goals;
    std::vector<std::pair<int,Vertex>> rewards;
    std::vector<int> optionalGates;
    std::vector<int> shortcutGates;
    std::pair<int,int> returnRooms{};
};

struct QuestReport
{
    int mainDistance = 0, optionalDistance = 0, decisions = 0, visible = 0, savings = 0;
    int reused = 0, secrets = 0, candidates = 0, rejected = 0;
    int sightlineRetries = 0;
    uint64_t structure = 0;
    std::string rejection;
};

struct WalkStep
{
    Vertex point;
    int angle = -1; // A nonnegative angle is a native Use interaction.
};

std::vector<WalkStep> PlanProgressionWalk(const GeneratedLevel& level,QuestReport* report = nullptr,
    bool secrets = false,bool probeLock = false);

void ValidateQuestOptions(const LevelOptions&, const QuestOptions&);
LevelPlan PlanQuest(const LevelOptions&, const DirectorOptions&, const QuestOptions&, uint64_t seed);
QuestReport ValidateQuest(const LevelPlan&, const GeneratedLevel&);
GeneratedLevel GenerateQuest(const RoomProfile&, const LevelOptions&, const DirectorOptions&, const QuestOptions&,
    uint64_t seed, QuestReport* report = nullptr);
}
