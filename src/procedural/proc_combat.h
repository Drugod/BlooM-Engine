// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "proc_map.h"
#include <map>

namespace BloomProc
{
struct LevelPlan;
struct GeneratedLevel;
struct LevelOptions;
struct DirectorOptions;
struct QuestOptions;
struct QuestReport;

enum EnemyRole : unsigned
{
    Melee=1, Ranged=2, Hitscan=4, Projectile=8, Flying=16, Fast=32,
    Durable=64, Pressure=128, Support=256, Special=512
};

struct EnemyProfile
{
    int type, radius, height, health, speed, reach, damage, threat;
    unsigned roles;
};

enum class SupplyKind { Weapon, Ammo, Health, Armor, Special };
struct SupplyProfile
{
    int type;
    SupplyKind kind;
    int ammoFamily, amount, effectiveDamage = 0;
};

struct CombatCatalog
{
    std::vector<EnemyProfile> enemies;
    std::vector<SupplyProfile> supplies;
    int activation = 130;
    int patrolPoint = 0, patrolSpecial = 0;
};

enum class EncounterKind
{
    Front, Patrol, Ambush, Crossfire, Vertical, Arena, Guard, Reveal, Objective, Return, Count
};

struct CombatOptions
{
    int intensity = 1; // Low, normal, high.
    int reserveAmmo = 0, reserveHealth = 100;
    uint64_t populationSeed = 0;
};

struct Encounter
{
    int room, order, pressure, approaches;
    EncounterKind kind;
    bool optional, elevated, delayed;
};

struct CombatPlan
{
    std::vector<Encounter> encounters;
    std::vector<int> roomSpace;
};

struct CombatReport
{
    std::array<int, size_t(EncounterKind::Count)> families{};
    std::array<int, 3> threat{}, ammoEstimate{}, ammoGranted{};
    std::array<int, 3> healthEstimate{};
    std::map<int,int> enemies, supplies;
    std::array<int,10> roles{};
    std::vector<int> intensityCurve;
    int encounters = 0, optional = 0, rewards = 0, optionalRewards = 0, delayed = 0;
    int patrols = 0, peakNeighborThreat = 0;
    int rejectedPositions = 0, candidates = 0, rejectedCandidates = 0;
    double planMs = 0, populateMs = 0;
    std::string rejection;
};

CombatPlan PlanCombat(const LevelPlan&, const LevelOptions&);
GeneratedLevel GenerateCombat(const RoomProfile&, const LevelOptions&, const DirectorOptions&,
    const QuestOptions&, const CombatCatalog&, const CombatOptions&, uint64_t seed,
    QuestReport* questReport = nullptr, CombatReport* combatReport = nullptr);
}
