// SPDX-License-Identifier: GPL-3.0-or-later
#include "proc_combat.h"
#include "obsidian/geometry.h"
#include "proc_director.h"
#include "proc_rng.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <limits>
#include <queue>
#include <stdexcept>

namespace BloomProc
{
namespace
{
constexpr int CellSize = 48;
constexpr int AllSkills = 31;
using Clock = std::chrono::steady_clock;

void Require(bool condition, const char* message)
{
    if (!condition) throw std::runtime_error(message);
}

DetailCell Cell(Vertex point)
{
    auto index = [](int coordinate) {
        return (coordinate < 0 ? coordinate-CellSize+1 : coordinate)/CellSize;
    };
    return {index(point.x),index(point.y)};
}

Vertex Center(DetailCell cell)
{
    return {cell.first*CellSize+CellSize/2,cell.second*CellSize+CellSize/2};
}

int SquareDistance(Vertex a, Vertex b)
{
    const int dx = std::min(8192,std::abs(a.x-b.x)), dy = std::min(8192,std::abs(a.y-b.y));
    return dx*dx+dy*dy;
}

int RoomAt(const GeneratedLevel& level, Vertex point)
{
    const auto cell = level.designCells.find(Cell(point));
    return cell == level.designCells.end() ? -1 : cell->second;
}

bool Fits(const GeneratedLevel& level, Vertex point, int sector, int radius, int height)
{
    const auto& space = level.map.sectors[sector];
    if (space.closedDoor || space.raisedBarrier || space.ceiling-space.floor < height) return false;
    const auto [left,bottom] = Cell({point.x-radius,point.y-radius});
    const auto [right,top] = Cell({point.x+radius,point.y+radius});
    for (int x = left; x <= right; ++x)
        for (int y = bottom; y <= top; ++y)
            if (RoomAt(level,Center({x,y})) != sector) return false;
    return true;
}

bool RoomView(const GeneratedLevel& level, int room, Vertex a, Vertex b)
{
    const int count = std::max(std::abs(a.x-b.x),std::abs(a.y-b.y))/12+1;
    for (int step = 1; step < count; ++step)
        if (RoomAt(level,{a.x+(b.x-a.x)*step/count,a.y+(b.y-a.y)*step/count}) != room)
            return false;
    return true;
}

int Facing(Vertex from, Vertex target)
{
    const int dx = target.x-from.x, dy = target.y-from.y;
    if (std::abs(dx) > 2*std::abs(dy)) return dx >= 0 ? 0 : 180;
    if (std::abs(dy) > 2*std::abs(dx)) return dy >= 0 ? 90 : 270;
    return dx >= 0 ? (dy >= 0 ? 45 : 315) : (dy >= 0 ? 135 : 225);
}

unsigned Preference(EncounterKind kind)
{
    switch (kind)
    {
    case EncounterKind::Patrol: return Fast|Melee;
    case EncounterKind::Ambush: return Melee|Hitscan;
    case EncounterKind::Crossfire: return Ranged|Hitscan;
    case EncounterKind::Vertical: return Flying|Projectile;
    case EncounterKind::Arena: return Durable|Pressure|Support;
    case EncounterKind::Guard: return Durable|Ranged;
    case EncounterKind::Reveal: return Fast|Pressure;
    case EncounterKind::Objective: return Hitscan|Projectile;
    case EncounterKind::Return: return Fast|Melee;
    default: return Projectile|Hitscan;
    }
}

int Pressure(const Encounter& encounter, const CombatOptions& settings)
{
    return encounter.pressure*2+settings.intensity+1;
}

const SupplyProfile& Supply(const CombatCatalog& catalog, SupplyKind kind, int family = 0)
{
    const auto found = std::find_if(catalog.supplies.begin(),catalog.supplies.end(),[&](const SupplyProfile& entry) {
        return entry.kind == kind && (!family || family == entry.ammoFamily);
    });
    Require(found != catalog.supplies.end(),"Combat profile lacks a required supply.");
    return *found;
}

struct ActorReservation { Vertex point; int radius; };
struct EncounterCost { int threat = 0, health = 0, damage = 0; };

std::vector<Vertex> CriticalRoute(const GeneratedLevel& level)
{
    auto steps = PlanProgressionWalk(level);
    std::vector<Vertex> route;
    route.reserve(steps.size());
    for (const auto& step : steps) route.push_back(step.point);
    Require(!route.empty(),"Combat requires a verified progression route.");
    return route;
}

bool Clear(const std::vector<ActorReservation>& occupied, Vertex point, int radius)
{
    return std::none_of(occupied.begin(),occupied.end(),[&](const ActorReservation& actor) {
        const int clearance = radius+actor.radius+4;
        return SquareDistance(point,actor.point) < clearance*clearance;
    });
}

bool ClearOfRoute(const std::vector<Vertex>& route, Vertex point, int clearance)
{
    for (size_t i = 0; i < route.size(); ++i)
    {
        Vertex closest = route[i];
        if (i)
        {
            const auto prev = route[i-1], here = route[i];
            if (prev.x == here.x) closest.y = std::clamp(point.y,std::min(prev.y,here.y),std::max(prev.y,here.y));
            if (prev.y == here.y) closest.x = std::clamp(point.x,std::min(prev.x,here.x),std::max(prev.x,here.x));
        }
        if (SquareDistance(point,closest) < clearance*clearance) return false;
    }
    return true;
}

std::vector<int> EntryLines(const GeneratedLevel& level, const Encounter& encounter)
{
    std::vector<int> entries;
    std::vector<int> shortcut;
    if (encounter.kind == EncounterKind::Return)
    {
        const auto [from,to] = level.quest.returnRooms;
        const auto link = std::find(level.topology.links.begin(),level.topology.links.end(),
            std::pair{std::min(from,to),std::max(from,to)});
        if (link == level.topology.links.end() || level.quest.shortcutGates.empty()) return {};
        shortcut = level.transitions[link-level.topology.links.begin()].chain;
    }
    for (int i = 0; i < int(level.map.lines.size()); ++i)
    {
        const auto& line = level.map.lines[i];
        if (line.back < 0 || line.blocking || line.special || line.drop) continue;
        const int front = level.map.sides[line.front].sector, back = level.map.sides[line.back].sector;
        if (front != encounter.room && back != encounter.room) continue;
        const int other = front == encounter.room ? back : front;
        if (encounter.kind == EncounterKind::Return &&
            std::find(shortcut.begin(),shortcut.end(),other) == shortcut.end()) continue;
        entries.push_back(i);
    }
    return entries;
}

void EmitActivation(Map& map, const std::vector<int>& entries, int id)
{
    for (const int entry : entries)
    {
        auto& line = map.lines[entry];
        line.special = map.populationActivation;
        line.playerCross = true;
        line.args[0] = id;
    }
}

CombatReport Populate(GeneratedLevel& level, const CombatPlan& plan, const CombatCatalog& catalog,
    const CombatOptions& settings, uint64_t seed)
{
    const auto start = Clock::now();
    auto& map = level.map;
    map.populationActivation = catalog.activation;
    map.patrolPoint = catalog.patrolPoint;
    map.patrolSpecial = catalog.patrolSpecial;
    const auto route = CriticalRoute(level);
    std::vector<std::vector<Vertex>> spaces(level.topology.rooms);
    for (const auto& [cell,sector] : level.designCells)
        if (sector < level.topology.rooms) spaces[sector].push_back(Center(cell));
    std::vector<ActorReservation> occupied;
    for (const auto& thing : map.things) occupied.push_back({{thing.x,thing.y},map.navigation.radius});
    for (const auto& goal : level.quest.goals) occupied.push_back({goal,map.navigation.radius});
    occupied.push_back({level.exitApproach,map.navigation.radius});

    CombatReport report;
    const auto& weapon = Supply(catalog,SupplyKind::Weapon);
    const auto& ammo = Supply(catalog,SupplyKind::Ammo,weapon.ammoFamily);
    const auto& heal = Supply(catalog,SupplyKind::Health);
    const auto& armor = Supply(catalog,SupplyKind::Armor);
    const auto& bonus = Supply(catalog,SupplyKind::Special);
    Require(ammo.amount > 0 && weapon.effectiveDamage > 0,"Invalid configured combat economy.");
    auto supply = [&](Vertex point,const SupplyProfile& item,bool optional) {
        Require(Clear(occupied,point,12),"Resource overlaps another actor.");
        occupied.push_back({point,12});
        map.things.push_back({point.x,point.y,0,item.type,AllSkills,0,true});
        ++report.supplies[item.type];
        if (optional) ++report.optionalRewards;
    };

    // Place the weapon and emergency ammunition on the route while it is still in the start room.
    std::vector<Vertex> startingPoints;
    for (const auto point : route)
        if (RoomAt(level,point) == 0 && Clear(occupied,point,12) &&
            std::none_of(startingPoints.begin(),startingPoints.end(),[&](Vertex other) {
                return SquareDistance(point,other) < 48*48;
            })) startingPoints.push_back(point);
        else if (RoomAt(level,point) != 0) break;
    for (const auto point : spaces[0])
        if (startingPoints.size() < 4 && Clear(occupied,point,12) &&
            std::none_of(startingPoints.begin(),startingPoints.end(),[&](Vertex other) {
                return SquareDistance(point,other) < 48*48;
            })) startingPoints.push_back(point);
    Require(startingPoints.size() >= 4,"Start room cannot stage the combat equipment.");
    supply(startingPoints[0],weapon,false);
    supply(startingPoints[1],ammo,false);
    supply(startingPoints[2],armor,false);
    supply(startingPoints[3],heal,false);
    const size_t equipmentCount = map.things.size();

    std::array<EncounterCost,3> total{};
    std::vector<int> zoneThreat(level.topology.rooms);
    std::map<int,size_t> visitOrder;
    for (size_t i = 0; i < route.size(); ++i) visitOrder.try_emplace(RoomAt(level,route[i]),i);
    auto encounters = plan.encounters;
    std::stable_partition(encounters.begin(),encounters.end(),[&](const Encounter& encounter) {
        return visitOrder.contains(encounter.room);
    });
    const auto optional = std::find_if(encounters.begin(),encounters.end(),[&](const Encounter& encounter) {
        return !visitOrder.contains(encounter.room);
    });
    std::stable_sort(encounters.begin(),optional,[&](const Encounter& a,const Encounter& b) {
        return visitOrder.at(a.room) < visitOrder.at(b.room);
    });
    int healthGranted = heal.amount;
    for (const auto& encounter : encounters)
    {
        const auto& cells = spaces[encounter.room];
        Require(int(cells.size()) >= 8,"Combat room lost its planned maneuvering space.");
        const bool required = visitOrder.contains(encounter.room);
        const auto entry = required ? visitOrder.at(encounter.room) : route.size();
        const Vertex approach = required ? route[entry] : cells[cells.size()/2];
        const auto entries = EntryLines(level,encounter);
        const int id = 1200+encounter.room;
        const bool delayed = encounter.delayed && !entries.empty();
        auto random = StageSeed(seed,RandomStage::Population,encounter.room);
        std::array<EncounterCost,3> cost{};
        const int pressure = Pressure(encounter,settings);
        std::vector<Vertex> opponents;
        for (int slot = 0; slot < 3; ++slot)
        {
            if (slot == 2 && encounter.pressure < 4 && settings.intensity != 2) break;
            const unsigned skills = slot == 0 ? 31 : slot == 1 ? 28 : 24;
            std::vector<const EnemyProfile*> roster;
            for (const auto& enemy : catalog.enemies)
                if (enemy.threat <= pressure && !(slot == 0 && enemy.threat > pressure*2/3)) roster.push_back(&enemy);
            Require(!roster.empty(),"Empty roster for a combat budget.");
            const auto desired = Preference(encounter.kind);
            const uint64_t order = NextProceduralRandom(random);
            std::stable_sort(roster.begin(),roster.end(),[&](const auto* a,const auto* b) {
                auto rank = [&](const EnemyProfile& actor) {
                    return (actor.roles & desired ? 64u : 0u) +
                        unsigned(StageSeed(order,RandomStage::Population,actor.type)%48);
                };
                return rank(*a) > rank(*b);
            });
            const EnemyProfile* chosen = nullptr;
            Vertex spot{};
            for (const auto* enemy : roster)
            {
                if (cost[2].threat+enemy->threat > pressure*2) continue;
                const auto offset = NextProceduralRandom(random)%cells.size();
                int rank = std::numeric_limits<int>::min();
                for (size_t j = 0; j < cells.size(); ++j)
                {
                    const auto point = cells[(j+offset)%cells.size()];
                    if (!Fits(level,point,encounter.room,enemy->radius+4,enemy->height) ||
                        !Clear(occupied,point,enemy->radius) ||
                        !ClearOfRoute(route,point,enemy->radius+map.navigation.radius+12) ||
                        SquareDistance(point,approach) < 96*96)
                    {
                        ++report.rejectedPositions;
                        continue;
                    }
                    const bool sight = RoomView(level,encounter.room,point,approach);
                    const int distance = SquareDistance(point,approach);
                    const int preferred = encounter.elevated ? 320 : encounter.approaches > 1 ? 240 : 176;
                    const bool spaced = std::all_of(opponents.begin(),opponents.end(),[&](Vertex other) {
                        return SquareDistance(other,point) >= 144*144;
                    });
                    const int score = (spaced ? 160000 : 0) +
                        ((encounter.kind == EncounterKind::Ambush ? !sight : sight) ? 500000 : 0)
                        - std::abs(distance-preferred*preferred);
                    if (score > rank) { spot = point; rank = score; chosen = enemy; }
                }
                if (chosen) break;
            }
            if (!chosen)
            {
                Require(slot > 0,"No legal position for the core combat actor.");
                break;
            }
            map.things.push_back({spot.x,spot.y,Facing(spot,approach),chosen->type,skills,delayed?id:0,true,
                delayed,encounter.kind == EncounterKind::Ambush || encounter.kind == EncounterKind::Patrol});
            if (slot == 0 && encounter.kind == EncounterKind::Patrol && catalog.patrolPoint && catalog.patrolSpecial)
            {
                const auto patrol = std::find_if(cells.begin(),cells.end(),[&](Vertex point) {
                    const int distance = SquareDistance(point,spot);
                    return distance >= 96*96 && distance <= 192*192 &&
                        Fits(level,point,encounter.room,chosen->radius+4,chosen->height) &&
                        RoomView(level,encounter.room,point,spot);
                });
                if (patrol != cells.end())
                {
                    const int node = 2000+encounter.room*2;
                    auto& actor = map.things.back();
                    actor.special = catalog.patrolSpecial;
                    actor.args[1] = node;
                    map.things.push_back({patrol->x,patrol->y,0,catalog.patrolPoint,AllSkills,node,true,false,false,0,{node+1}});
                    map.things.push_back({spot.x,spot.y,0,catalog.patrolPoint,AllSkills,node+1,true,false,false,0,{node}});
                    ++report.patrols;
                }
            }
            occupied.push_back({spot,chosen->radius});
            opponents.push_back(spot);
            ++report.enemies[chosen->type];
            for (size_t bit = 0; bit < report.roles.size(); ++bit)
                if (chosen->roles & (1u<<bit)) ++report.roles[bit];
            for (int tier = slot; tier < 3; ++tier)
            {
                cost[tier].threat += chosen->threat;
                cost[tier].health += chosen->health;
                cost[tier].damage += chosen->damage;
            }
        }
        if (delayed) { EmitActivation(map,entries,id); ++report.delayed; }
        ++report.families[size_t(encounter.kind)];
        ++report.encounters;
        report.optional += !required;
        report.intensityCurve.push_back(cost[1].threat);
        zoneThreat[encounter.room] = cost[2].threat;

        // Refill at previously accessible path points. Do not count conditional rewards,
        // monster drops or a pickup behind the encounter toward the mandatory budget.
        if (required)
        {
            const int shellNeed = (cost[2].health+weapon.effectiveDamage-1)/weapon.effectiveDamage;
            const int desiredAmmo = shellNeed+4;
            int spawnAmmo = settings.reserveAmmo+ammo.amount+weapon.amount;
            spawnAmmo += report.ammoGranted[2]-report.ammoEstimate[2];
            const int expectedDamage = (cost[2].damage+1)/2;
            int reserveHealth = settings.reserveHealth+healthGranted-report.healthEstimate[2];
            for (size_t i = entry; (spawnAmmo < desiredAmmo || reserveHealth < 35+expectedDamage) && i > 0; --i)
            {
                const auto point = route[i-1];
                const int sector = RoomAt(level,point);
                if (sector < 0 || sector >= level.topology.rooms ||
                    !Fits(level,point,sector,12,map.navigation.height) || !Clear(occupied,point,12)) continue;
                if (spawnAmmo < desiredAmmo)
                {
                    supply(point,ammo,false);
                    spawnAmmo += ammo.amount;
                    for (auto& granted : report.ammoGranted) granted += ammo.amount;
                }
                else
                {
                    supply(point,heal,false);
                    healthGranted += heal.amount;
                    reserveHealth += heal.amount;
                }
            }
            Require(spawnAmmo >= desiredAmmo && reserveHealth >= 35+expectedDamage,
                "Required encounter has insufficient accessible ammunition or medical supplies.");
        }
        for (size_t tier = 0; tier < cost.size(); ++tier)
        {
            total[tier].threat += cost[tier].threat;
            total[tier].health += cost[tier].health;
            total[tier].damage += cost[tier].damage;
            if (required)
            {
                report.ammoEstimate[tier] += (cost[tier].health+weapon.effectiveDamage-1)/weapon.effectiveDamage;
                report.healthEstimate[tier] += (cost[tier].damage+1)/2;
            }
        }
        if (!required || encounter.pressure >= 4)
        {
            auto economy = StageSeed(seed,RandomStage::Economy,encounter.room);
            const auto offset = NextProceduralRandom(economy)%cells.size();
            for (size_t i = 0; i < cells.size(); ++i)
            {
                const auto candidate = cells[(i+offset)%cells.size()];
                if (Fits(level,candidate,encounter.room,12,map.navigation.height) &&
                    Clear(occupied,candidate,12) && SquareDistance(approach,candidate) >= 96*96)
                {
                    supply(candidate,encounter.elevated ? armor : heal,!required);
                    ++report.rewards;
                    break;
                }
            }
        }
    }
    for (const auto& [room,point] : level.quest.rewards)
        if (Fits(level,point,room,12,map.navigation.height) && Clear(occupied,point,12))
            supply(point,bonus,true);
    auto adjacent = zoneThreat;
    for (auto [a,b] : level.topology.links)
    {
        adjacent[a] += zoneThreat[b];
        adjacent[b] += zoneThreat[a];
    }
    report.peakNeighborThreat = *std::max_element(adjacent.begin(),adjacent.end());
    for (size_t i = 0; i < total.size(); ++i)
    {
        report.threat[i] = total[i].threat;
        report.ammoGranted[i] += ammo.amount+weapon.amount;
        Require(total[i].threat <= report.encounters*20 && report.ammoEstimate[i] <=
            report.ammoGranted[i]+settings.reserveAmmo,"Combat exceeds the budget for its level or route.");
    }
    Require(map.things.size() > equipmentCount && report.encounters > 0,"Combat generated no opponents.");
    report.populateMs = std::chrono::duration<double,std::milli>(Clock::now()-start).count();
    return report;
}
}

CombatPlan PlanCombat(const LevelPlan& plan, const LevelOptions& options)
{
    const auto& graph = plan.topology;
    Require(plan.quest && plan.gate,"Combat needs a progression plan.");
    std::vector<std::vector<int>> neighbors(graph.rooms);
    for (auto [a,b] : graph.links) { neighbors[a].push_back(b); neighbors[b].push_back(a); }
    std::vector<int> distance(graph.rooms,-1);
    std::queue<int> pending;
    pending.push(0);
    distance[0] = 0;
    while (!pending.empty())
    {
        const int room = pending.front();
        pending.pop();
        for (const int next : neighbors[room])
            if (distance[next] < 0) { distance[next] = distance[room]+1; pending.push(next); }
    }
    CombatPlan combat;
    combat.roomSpace.assign(graph.rooms,0);
    for (int room = 1; room < graph.rooms; ++room)
    {
        const auto role = graph.roles[room];
        const bool secret = std::any_of(plan.quest->secrets.begin(),plan.quest->secrets.end(),
            [&](const auto& entry) { return entry.first == room; });
        if (secret || role == RoomRole::Secret || role == RoomRole::Rest || role == RoomRole::Exit || role == RoomRole::Reward ||
            role == RoomRole::Transition || (role == RoomRole::Distributor && distance[room] < 2))
            continue;
        const bool objective = std::any_of(plan.quest->objectives.begin(),plan.quest->objectives.end(),
            [&](const Objective& item) { return item.room == room; });
        const bool optional = neighbors[room].size() == 1 && !objective;
        const int approach = int(neighbors[room].size());
        EncounterKind kind = EncounterKind::Front;
        if (role == RoomRole::Hub) kind = EncounterKind::Return;
        else if (role == RoomRole::Arena || approach >= 4) kind = EncounterKind::Arena;
        else if (role == RoomRole::Shortcut) kind = EncounterKind::Reveal;
        else if (objective) kind = approach == 1 ? EncounterKind::Guard : EncounterKind::Objective;
        else if (optional) kind = distance[room]%2 ? EncounterKind::Patrol : EncounterKind::Ambush;
        else if (options.verticality && distance[room]%2) kind = EncounterKind::Vertical;
        else if (approach >= 3) kind = EncounterKind::Crossfire;
        else if (distance[room]%2 == 0) kind = EncounterKind::Ambush;
        const int pressure = kind == EncounterKind::Arena ? 5 : objective ? 4 : optional ? 2 : distance[room] < 2 ? 2 : 3;
        const bool delayed = kind == EncounterKind::Reveal || kind == EncounterKind::Return ||
            kind == EncounterKind::Ambush || kind == EncounterKind::Objective;
        combat.encounters.push_back({room,distance[room],pressure,approach,kind,optional,kind == EncounterKind::Vertical,delayed});
        combat.roomSpace[room] = approach >= 3 || objective ? 65 : 48;
    }
    combat.roomSpace[0] = 40;
    std::stable_sort(combat.encounters.begin(),combat.encounters.end(),[](const auto& a,const auto& b) {
        return a.order < b.order;
    });
    return combat;
}

GeneratedLevel GenerateCombat(const RoomProfile& profile, const LevelOptions& input, const DirectorOptions& director,
    const QuestOptions& settings, const CombatCatalog& catalog, const CombatOptions& combat, uint64_t seed,
    QuestReport* questReport, CombatReport* combatReport)
{
    Require(combat.intensity >= 0 && combat.intensity <= 2 && combat.reserveAmmo >= 0 && combat.reserveAmmo <= 100 &&
        combat.reserveHealth >= 1 && combat.reserveHealth <= 200 && catalog.activation > 0,
        "Invalid combat profile or inventory budget.");
    auto options = input;
    options.recipeVersion = 2;
    ValidateQuestOptions(options,settings);
    int rejected = 0;
    std::string rejection;
    LevelPlan plan;
    CombatPlan encounters;
    GeneratedLevel architecture;
    double planMs = 0;
    bool realized = false;
    for (int attempt = 0; attempt < std::clamp(director.candidates+2,3,10); ++attempt)
    {
        const auto candidate = StageSeed(seed,RandomStage::Attempt,190+unsigned(attempt));
        try
        {
            const auto start = Clock::now();
            plan = PlanQuest(options,director,settings,candidate);
            encounters = PlanCombat(plan,options);
            plan.roomSpace = encounters.roomSpace;
            planMs += std::chrono::duration<double,std::milli>(Clock::now()-start).count();
            architecture = RealizeLevelPlan(profile,options,candidate,plan);
            ValidateQuest(plan,architecture);
            if (options.obsidian) Obsidian::CutExteriorTriangles(architecture,options);
            realized = true;
            break;
        }
        catch (const std::runtime_error& error) { ++rejected; rejection = error.what(); }
    }
    if (!realized) throw std::runtime_error("Combat rejected all architectural candidates: "+rejection);
    const auto populationSeed = StageSeed(seed,RandomStage::Population,combat.populationSeed);
    constexpr int PopulationAttempts = 3;
    for (int attempt = 0; attempt < PopulationAttempts; ++attempt)
    {
        try
        {
            auto level = architecture;
            const auto placementSeed = attempt ? StageSeed(populationSeed,RandomStage::Attempt,attempt) : populationSeed;
            auto report = Populate(level,encounters,catalog,combat,placementSeed);
            auto progression = ValidateQuest(plan,level);
            PlanProgressionWalk(level,&progression);
            report.candidates = rejected+1;
            report.rejectedCandidates = rejected;
            report.rejection = rejection;
            report.planMs = planMs;
            if (questReport) *questReport = std::move(progression);
            if (combatReport) *combatReport = std::move(report);
            return level;
        }
        catch (const std::runtime_error& error) { ++rejected; rejection = error.what(); }
    }
    throw std::runtime_error("Combat rejected all placement candidates: "+rejection);
}
}
