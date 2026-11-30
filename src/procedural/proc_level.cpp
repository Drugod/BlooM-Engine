// SPDX-License-Identifier: GPL-3.0-or-later
// Native implementation. Obsidian's Grower_sprout_room and Connect_finalize
// informed the separation between planning links and realizing their geometry.
#include "proc_level.h"
#include "proc_rng.h"
#include "proc_shapes.h"
#include "obsidian/grower.h"
#include "obsidian/cave.h"
#include "obsidian/global_grower.h"
#include "obsidian/seed.h"
#include "proc_director.h"

#include <algorithm>
#include <array>
#include <cstdlib>
#include <iterator>
#include <map>
#include <queue>
#include <set>
#include <stdexcept>
#include <tuple>

namespace BloomProc
{
namespace
{
using Point = CellPoint;
using Edge = std::pair<Point, Point>;
constexpr int Unit = 48;
constexpr int Columns = 5, Rows = 4;
constexpr std::array<Point,4> Directions{{{1,0},{0,1},{-1,0},{0,-1}}};

Point Add(Point a, Point b) { return {a.first + b.first, a.second + b.second}; }
Edge EdgeKey(Point a, Point b) { return a < b ? Edge{a,b} : Edge{b,a}; }
std::pair<int,int> LinkKey(int a, int b) { return {std::min(a,b), std::max(a,b)}; }

int Draw(uint64_t& rng, int bound) { return int(NextProceduralRandom(rng) % unsigned(bound)); }
void Require(bool ok, const char* text) { if (!ok) throw std::runtime_error(text); }



LevelPlan MakePlan(const LevelOptions& options, uint64_t& rng)
{
    LevelPlan plan;
    plan.topology.rooms = options.rooms;
    plan.spatial.slots = options.branchChance == 0 ? std::vector<Point>{{0,0}, {1,0}} :
        std::vector<Point>{{2,1}, {3,1}};
    plan.topology.links.emplace_back(0, 1);
    int tip = 1;
    while (int(plan.spatial.slots.size()) < options.rooms)
    {
        if (options.branchChance == 0)
        {
            // A serpentine traversal of the embedding slots guarantees a pure path
            // even when the last room would have no free neighbor in normal growth.
            const int next = int(plan.spatial.slots.size());
            const int row = next / Columns, column = next % Columns;
            plan.topology.links.emplace_back(next - 1, next);
            plan.spatial.slots.emplace_back(row % 2 ? Columns - 1 - column : column, row);
            continue;
        }
        std::vector<std::pair<int,Point>> frontier, fromTip;
        for (int i = 0; i < int(plan.spatial.slots.size()); ++i)
            for (auto direction : Directions)
            {
                const auto [x,y] = Add(plan.spatial.slots[i], direction);
                if (x < 0 || x >= Columns || y < 0 || y >= Rows ||
                    std::find(plan.spatial.slots.begin(), plan.spatial.slots.end(), Point{x,y}) != plan.spatial.slots.end()) continue;
                frontier.push_back({i,{x,y}});
                if (i == tip) fromTip.push_back(frontier.back());
            }
        const bool branch = Draw(rng, 100) < options.branchChance;
        const auto& candidates = !branch && !fromTip.empty() ? fromTip : frontier;
        Require(!candidates.empty(), "No free placement slot.");
        const auto [parent, slot] = candidates[Draw(rng, int(candidates.size()))];
        tip = int(plan.spatial.slots.size());
        plan.topology.links.emplace_back(parent, tip);
        plan.spatial.slots.push_back(slot);
    }
    for (int a = 0; a < options.rooms; ++a)
        for (int b = a + 1; b < options.rooms; ++b)
        {
            const auto [ax,ay] = plan.spatial.slots[a];
            const auto [bx,by] = plan.spatial.slots[b];
            if (std::abs(ax-bx) + std::abs(ay-by) == 1 &&
                std::find(plan.topology.links.begin(), plan.topology.links.end(), std::pair{a,b}) == plan.topology.links.end() &&
                Draw(rng, 100) < options.loopChance)
                plan.topology.links.emplace_back(a, b);
        }
    std::vector<int> distance(options.rooms, -1);
    std::queue<int> queue;
    queue.push(0);
    distance[0] = 0;
    while (!queue.empty())
    {
        const int room = queue.front();
        queue.pop();
        for (auto [a,b] : plan.topology.links)
        {
            const int next = a == room ? b : b == room ? a : -1;
            if (next < 0 || distance[next] >= 0) continue;
            distance[next] = distance[room] + 1;
            if (distance[next] > distance[plan.topology.exitRoom]) plan.topology.exitRoom = next;
            queue.push(next);
        }
    }
    return plan;
}

struct Bounds { int x1, y1, x2, y2; }; // Half-open.

Bounds Extents(const Footprint& points)
{
    const auto [x,y] = *points.begin();
    Bounds bounds{x,y,x+1,y+1};
    for (auto [px,py] : points)
    {
        bounds.x1 = std::min(bounds.x1, px); bounds.x2 = std::max(bounds.x2, px+1);
        bounds.y1 = std::min(bounds.y1, py); bounds.y2 = std::max(bounds.y2, py+1);
    }
    return bounds;
}

Footprint Translate(const Footprint& points, Point delta)
{
    Footprint moved;
    for (auto point : points) moved.insert(Add(point, delta));
    return moved;
}

void Fill(Footprint& cells, Bounds rect)
{
    for (int y = rect.y1; y < rect.y2; ++y)
        for (int x = rect.x1; x < rect.x2; ++x)
            cells.emplace(x,y);
}

// A port occupies consecutive boundary cells on an extreme face. Coordinates
// are in the long/short axes of the link, regardless of cardinal orientation.
struct Port { int plane, start; };
struct RouteStart { Port port{}, end{}; };

std::vector<Port> Ports(const Footprint& room, bool horizontal, bool positive, int width)
{
    const auto bounds = Extents(room);
    const int plane = horizontal ? (positive ? bounds.x2 : bounds.x1) : (positive ? bounds.y2 : bounds.y1);
    const int inside = plane - int(positive);
    const int min = horizontal ? bounds.y1 : bounds.x1;
    const int max = horizontal ? bounds.y2 : bounds.x2;
    std::vector<Port> result;
    for (int start = min; start + width <= max; ++start)
    {
        bool clear = true;
        for (int offset = 0; offset < width; ++offset)
            clear &= room.contains(horizontal ? Point{inside,start+offset} : Point{start+offset,inside});
        if (clear) result.push_back({plane,start});
    }
    return result;
}

void OpenPort(std::set<Edge>& openings, Port port, bool horizontal, int width)
{
    for (int offset = 0; offset < width; ++offset)
    {
        const int cross = port.start + offset;
        openings.insert(horizontal ? EdgeKey({port.plane,cross},{port.plane,cross+1}) :
            EdgeKey({cross,port.plane},{cross+1,port.plane}));
    }
}

using Occupancy = std::map<Point,int>;

bool Route(Occupancy& occupied, std::set<Edge>& openings, const Footprint& from,
    const Footprint& to, bool horizontal, int seam, int width, int sector, uint64_t& rng, bool& bent,
    int reserve, RouteStart& first, bool straightOnly = false, int endReserve = 0)
{
    const auto starts = Ports(from, horizontal, true, width);
    const auto ends = Ports(to, horizontal, false, width);
    if (starts.empty() || ends.empty()) return false;
    const int offsetA = Draw(rng, int(starts.size())), offsetB = Draw(rng, int(ends.size()));
    const bool preferStraight = Draw(rng, 2) == 0;
    if (starts.front().plane == ends.front().plane)
    {
        for (auto a : starts)
            for (auto b : ends)
                if (a.start == b.start)
                {
                    OpenPort(openings, a, horizontal, width);
                    return true;
                }
        return false;
    }
    for (int attempt = 0; attempt < 24; ++attempt)
    {
        const Port a = starts[(offsetA + attempt) % starts.size()];
        Port b = ends[(offsetB + attempt / 2 + attempt) % ends.size()];
        if (straightOnly || (preferStraight && attempt < 6))
            for (auto end : ends) if (end.start == a.start) { b = end; break; }
        if (straightOnly && a.start != b.start) continue;
        if (b.plane - a.plane < width + reserve + endReserve) continue;
        Footprint strip;
        auto band = [&](int long1, int short1, int long2, int short2)
        {
            Fill(strip, horizontal ? Bounds{long1,short1,long2,short2} :
                Bounds{short1,long1,short2,long2});
        };
        const int turn = std::clamp(seam - width / 2 + (attempt % 5) - 2, a.plane + reserve, b.plane - width - endReserve);
        band(a.plane, a.start, turn+width, a.start+width);
        band(turn, std::min(a.start,b.start), turn+width, std::max(a.start,b.start)+width);
        band(turn, b.start, b.plane, b.start+width);
        if (std::any_of(strip.begin(), strip.end(), [&](auto cell) { return occupied.contains(cell); })) continue;
        for (auto cell : strip) occupied.emplace(cell, sector);
        OpenPort(openings, a, horizontal, width);
        OpenPort(openings, b, horizontal, width);
        bent = a.start != b.start;
        first.port = a;
        first.end = b;
        return true;
    }
    return false;
}

std::array<Point,4> Corners(Point cell)
{
    const auto [x,y] = cell;
    return {{{x,y},{x,y+1},{x+1,y+1},{x+1,y}}};
}
constexpr std::array<Point,4> Neighbors{{{-1,0},{0,1},{1,0},{0,-1}}};

std::vector<int> RoomFloors(const ProgressionPlan& topology, const LevelOptions& options)
{
    std::vector<int> floors(topology.rooms);
    if (!options.verticality) return floors;
    std::vector<int> distance(topology.rooms, -1);
    std::queue<int> frontier;
    distance[0] = 0;
    frontier.push(0);
    while (!frontier.empty())
    {
        const int room = frontier.front();
        frontier.pop();
        for (auto [a,b] : topology.links)
        {
            const int next = a == room ? b : b == room ? a : -1;
            if (next < 0 || distance[next] >= 0) continue;
            distance[next] = distance[room] + 1;
            frontier.push(next);
        }
    }
    // Adjacent graph nodes differ by at most one BFS tier, including shortcut edges.
    constexpr std::array tiers{0, 1, 0, -1};
    const int rise = std::min(options.maxRise, options.verticality == 1 ? 48 : 96);
    for (size_t room = 0; room < floors.size(); ++room) floors[room] = tiers[distance[room] % 4] * rise;
    return floors;
}

GeneratedLevel Realize(const RoomProfile& profile, const LevelOptions& options, const LevelPlan& plan, uint64_t& rng)
{
    const bool independent = RecipeVersion(options) == 2;
    auto placement = StageSeed(rng,RandomStage::Placement);
    auto lighting = StageSeed(rng,RandomStage::Lighting);
    auto verticality = StageSeed(rng,RandomStage::Verticality);
    const auto realizationSeed = rng;
    auto& place = independent ? placement : rng;
    auto& light = independent ? lighting : rng;
    auto& vertical = independent ? verticality : rng;
    const auto [columnsCount,rowsCount] = plan.spatial.grid;
    std::vector<int> columns(columnsCount+1), rows(rowsCount+1);
    std::vector<int> widths(columnsCount), heights(rowsCount);
    std::vector<Footprint> rooms;
    std::vector<bool> caverns;
    std::vector<Obsidian::Growth> grown;
    std::vector<DetailCell> scales, origins;
    auto role = [&](size_t id) { return plan.topology.roles.empty() ? RoomRole::Automatic : plan.topology.roles[id]; };
    for (auto [column,row] : plan.spatial.slots)
    {
        auto grammar = independent ? StageSeed(realizationSeed,RandomStage::Grammar,rooms.size()) :
            NextProceduralRandom(rng);
        ShapeFamily family;
        const auto design = DesignFor(role(rooms.size()));
        Footprint footprint;
        if (options.obsidian)
        {
            auto& growth = grown.emplace_back(Obsidian::Grow(grammar,2+int(role(rooms.size()) == RoomRole::Arena)));
            for (const auto& [point,halves] : growth.seeds) footprint.insert(point);
        }
        else footprint = GenerateArchitecturalFootprint(grammar,family,design.shape);
        int scaleX = std::max(options.corridorWidth, options.roomSize + Draw(place, 2)+design.x);
        int scaleY = std::max(options.corridorWidth, options.roomSize + Draw(place, 2)+design.y);
        if (role(rooms.size()) == RoomRole::Courtyard)
            while (int(footprint.size())*scaleX*scaleY < 65)
                ++(scaleX <= scaleY ? scaleX : scaleY);
        if (!plan.roomSpace.empty())
            while (int(footprint.size())*scaleX*scaleY < plan.roomSpace.at(rooms.size()))
                ++(scaleX <= scaleY ? scaleX : scaleY);
        Footprint cells;
        for (auto [x,y] : footprint)
            Fill(cells, {x*scaleX, y*scaleY, (x+1)*scaleX, (y+1)*scaleY});
        caverns.push_back(options.obsidian && role(rooms.size()) == RoomRole::Exploration &&
            Obsidian::CarveCavern(cells,StageSeed(realizationSeed,RandomStage::Detail,rooms.size())));
        const auto b = Extents(cells);
        scales.emplace_back(scaleX,scaleY);
        widths[column] = std::max(widths[column], b.x2-b.x1);
        heights[row] = std::max(heights[row], b.y2-b.y1);
        rooms.push_back(std::move(cells));
    }
    auto bands = [&](auto& positions, const auto& sizes)
    {
        for (size_t i = 0; i < sizes.size(); ++i)
            positions[i+1] = positions[i] + sizes[i] + (plan.gate ? 8 : 12) + options.separation + Draw(place, 13) +
                (options.verticality ? 2 + ((options.maxRise + options.stepHeight - 1) / options.stepHeight) * options.treadCells : 0);
        const int center = positions.back() / 2;
        for (auto& position : positions) position -= center;
    };
    Obsidian::GlobalGrowth global;
    if (options.obsidianGlobal)
    {
        global = Obsidian::GrowGlobal(rooms,plan,options,place);
        origins = std::move(global.origins);
    }
    else
    {
        bands(columns, widths);
        bands(rows, heights);
        for (size_t i = 0; i < rooms.size(); ++i)
        {
            const auto [column,row] = plan.spatial.slots[i];
            const auto b = Extents(rooms[i]);
            const int x = columns[column] + (columns[column+1] - columns[column] - (b.x2-b.x1))/2 + Draw(place, 9)-4;
            const int y = rows[row] + (rows[row+1] - rows[row] - (b.y2-b.y1))/2 + Draw(place, 9)-4;
            origins.emplace_back(x-b.x1,y-b.y1);
            rooms[i] = Translate(rooms[i], origins.back());
        }
    }

    // Let the first adjacent pair share a wall when their matching ports fit
    // within the same row. Other edges are routed through the gaps between slots.
    if (!options.obsidianGlobal && (!options.verticality || plan.gate) && plan.spatial.slots[0].second == plan.spatial.slots[1].second &&
        plan.spatial.slots[1].first == plan.spatial.slots[0].first+1 &&
        std::find(plan.topology.links.begin(),plan.topology.links.end(),std::pair{0,1}) != plan.topology.links.end())
    {
        const int directPlane = columns[plan.spatial.slots[1].first];
        const int directRow = plan.spatial.slots[0].second;
        const auto aPorts = Ports(rooms[0], true, true, options.corridorWidth);
        const auto bPorts = Ports(rooms[1], true, false, options.corridorWidth);
        Require(!aPorts.empty() && !bPorts.empty(), "No valid port on the initial pair.");
        const auto a = aPorts[aPorts.size()/2];
        const auto b = bPorts[bPorts.size()/2];
        const auto bBounds = Extents(rooms[1]);
        const int deltaY = a.start - b.start;
        if (bBounds.y1 + deltaY >= rows[directRow] + 2 && bBounds.y2 + deltaY <= rows[directRow+1] - 2)
        {
            rooms[0] = Translate(rooms[0], {directPlane-a.plane,0});
            rooms[1] = Translate(rooms[1], {directPlane-b.plane,deltaY});
            origins[0].first += directPlane-a.plane;
            origins[1].first += directPlane-b.plane;
            origins[1].second += deltaY;
        }
    }

    Occupancy occupied;
    for (int room = 0; room < options.rooms; ++room)
        for (auto point : rooms[room])
            Require(occupied.emplace(point, room).second, "Room placement overlaps another room.");
    Require(int(occupied.size()) <= options.workCells, "Working cell budget exceeded during room placement.");

    GeneratedLevel level;
    level.globalSprouts = global.sprouts;
    level.globalRejected = global.rejected;
    level.globalSeeds = global.seedCount;
    level.obsidianCaverns = int(std::count(caverns.begin(),caverns.end(),true));
    for (size_t room = 0; room < grown.size(); ++room)
    {
        const auto [w,h] = scales[room];
        const auto [ox,oy] = origins[room];
        std::set<int> areas;
        level.obsidianRules += int(grown[room].rules.size());
        for (const auto& [cell,halves] : grown[room].seeds)
        {
            for (const auto& half : halves) areas.insert(half.area);
            if (halves.size() != 1 || halves.front().corner < 0) continue;
            auto corner = [&](int x, int y) {
                return Vertex{(ox+(cell.first+x)*w)*Unit,(oy+(cell.second+y)*h)*Unit};
            };
            const auto cut = Obsidian::EmptySeedTriangle(corner(0, 0), corner(1, 1), halves.front().corner);
            level.obsidianCuts.push_back({cut.corner, cut.first, cut.second});
        }
        level.obsidianAreas += int(areas.size());
    }
    level.topology = plan.topology;
    auto& map = level.map;
    map.recipeVersion = RecipeVersion(options);
    map.actions = profile.actions;
    if (plan.quest)
    {
        map.keys = profile.keys;
        map.noJump = true;
        level.quest.gates.resize(plan.quest->thresholds.size(),-1);
        level.quest.returnRooms = {plan.gate->objective,plan.gate->hub};
    }
    map.navigation = profile.navigation;
    map.navigation.minClearance = std::max(profile.navigation.minClearance,options.clearance);
    auto floors = RoomFloors(plan.topology, options);
    if (plan.gate)
    {
        const int limit = std::min(24,options.maxRise/2);
        for (auto& floor : floors) floor = std::clamp(floor,-limit,limit);
        for (int id : {0,plan.gate->hub,plan.gate->exit,plan.gate->objective}) floors[id] = 0;
        for (auto [a,b] : plan.spatial.sightlines) floors[a] = floors[b] = 0;
    }
    if (plan.quest)
    {
        for (const auto& threshold : plan.quest->thresholds)
            floors[threshold.link.first] = floors[threshold.link.second] = 0;
        for (auto [a,b] : plan.quest->drops) floors[a] = floors[b] = 0;
    }
    auto addSector = [&](int floor, int ceiling, int tag = 0)
    {
        const int index = int(map.sectors.size());
        map.sectors.push_back({floor,ceiling,160 + 8*Draw(light, 7),profile.floor,profile.ceiling,tag});
        return index;
    };
    const int headroom = std::max(profile.height,map.navigation.minClearance) + (plan.gate ? 4 : 0);
    for (int i = 0; i < options.rooms; ++i)
    {
        const auto design = DesignFor(role(i));
        const int variation = options.verticality ? 16 * Draw(vertical, 4) : 0;
        const int id = addSector(floors[i], floors[i]+std::max(headroom,headroom+design.ceiling+variation));
        map.sectors[id].light = std::clamp(map.sectors[id].light+design.light,0,255);
    }
    std::set<Edge> openings;
    std::map<Edge,int> liftTriggers;
    std::map<Edge,int> questSwitches;
    std::map<int,int> questSectors;
    std::set<Edge> dropEdges;
    auto remote = [&](const Threshold& threshold)
    {
        return threshold.requirement >= 0 && plan.quest->objectives[threshold.requirement].kind == ObjectiveKind::Switch;
    };
    auto questTag = [&](int id)
    {
        const auto& threshold = plan.quest->thresholds[id];
        return remote(threshold) ? 700+threshold.requirement : 800+id;
    };
    int exitDoorSector = -1;
    constexpr int GateTag = 900;
    auto orient = [&](int& from,int& to) {
        const auto a = Extents(rooms[from]), b = Extents(rooms[to]);
        if (options.obsidianGlobal)
        {
            const int x = std::max(a.x1-b.x2,b.x1-a.x2);
            const int y = std::max(a.y1-b.y2,b.y1-a.y2);
            const bool alongX = x >= y;
            if (alongX ? a.x1 > b.x1 : a.y1 > b.y1) std::swap(from,to);
            return alongX;
        }
        const bool horizontal = plan.spatial.slots[from].second == plan.spatial.slots[to].second;
        if (plan.spatial.slots[to] < plan.spatial.slots[from]) std::swap(from,to);
        return horizontal;
    };
    for (auto [from,to] : plan.topology.links)
    {
        auto routing = StageSeed(realizationSeed,RandomStage::Routing,(uint64_t(from)<<32)|uint64_t(to));
        const bool horizontal = orient(from,to);
        const auto slot = plan.spatial.slots[to];
        const auto fromBounds = Extents(rooms[from]), toBounds = Extents(rooms[to]);
        const bool direct = horizontal ? fromBounds.x2 == toBounds.x1 : fromBounds.y2 == toBounds.y1;
        const int delta = floors[to]-floors[from];
        const int steps = (std::abs(delta)+options.stepHeight-1)/options.stepHeight;
        const bool lift = std::abs(delta) > profile.navigation.maxStep &&
            Draw(vertical,options.stairWeight+options.liftWeight) >= options.stairWeight;
        const int depth = delta == 0 ? 0 : lift ? options.liftCells : (steps-1)*options.treadCells;
        const bool gate = !plan.quest && plan.gate && (from == plan.gate->hub || to == plan.gate->hub) &&
            (from == plan.gate->exit || to == plan.gate->exit || from == plan.gate->objective || to == plan.gate->objective);
        Require(!gate || (!direct && !delta), "A progression gate requires a separated level threshold.");
        std::vector<int> thresholds;
        if (plan.quest)
            for (int id = 0; id < int(plan.quest->thresholds.size()); ++id)
                if (plan.quest->thresholds[id].link == LinkKey(from,to)) thresholds.push_back(id);
        const int strips = thresholds.empty() ? 0 : 2*int(thresholds.size())-1;
        const bool fromHub = !plan.gate || to != plan.gate->hub;
        const auto drop = plan.quest ? std::find_if(plan.quest->drops.begin(),plan.quest->drops.end(),
            [&](auto arrow) { return LinkKey(arrow.first,arrow.second) == LinkKey(from,to); }) :
            std::vector<std::pair<int,int>>::const_iterator{};
        const bool dropping = plan.quest && drop != plan.quest->drops.end();
        const int stairCount = dropping ? profile.navigation.maxStep/options.stepHeight+1 : 0;
        const bool dropStarts = dropping && drop->first == from;
        Require(thresholds.empty() || (!direct && !delta),"Progression thresholds need a flat, separate corridor.");
        Require(!dropping || (!direct && !delta && !strips),"Drop needs a separate route with equal landing heights.");
        const int reserve = dropping ? (dropStarts ? stairCount+1 : 0) :
            strips ? (fromHub ? strips : 0) : gate ? 2 : delta != 0 ? depth + 2 : 0;
        const int endReserve = dropping ? (dropStarts ? 0 : stairCount+1) : fromHub ? 0 : strips;
        const int sector = direct ? -1 : int(map.sectors.size());
        bool bent = false;
        RouteStart route;
        if (options.obsidianGlobal)
        {
            if (direct)
            {
                Require(global.startPort && plan.gate && LinkKey(from,to) == LinkKey(0,plan.gate->hub),
                    "Direct connection lacks a committed grammar focal port.");
                OpenPort(openings,{global.startPort->plane,global.startPort->start},horizontal,global.startWidth);
            }
            else
            {
                Obsidian::GlobalRoute hallway;
                Require(Obsidian::GrowHallway(occupied,rooms[from],rooms[to],horizontal,options.corridorWidth,
                    reserve,endReserve,routing,hallway),"Global hallway exhausted its seed proposals.");
                for (const auto cell : hallway.seeds) occupied.emplace(cell,sector);
                route = {{hallway.entry.plane,hallway.entry.start},{hallway.exit.plane,hallway.exit.start}};
                OpenPort(openings,route.port,horizontal,options.corridorWidth);
                OpenPort(openings,route.end,horizontal,options.corridorWidth);
                bent = hallway.bends != 0;
            }
        }
        else Require(Route(occupied, openings, rooms[from], rooms[to], horizontal,
            horizontal ? columns[slot.first] : rows[slot.second], options.corridorWidth, sector, independent ? routing : rng, bent,
            reserve, route,false,endReserve),"Cannot route a connection without overlap.");
        level.corridors.push_back(sector);
        const int ceiling = std::max(floors[from],floors[to]) + headroom+stairCount*options.stepHeight;
        if (!direct) addSector(floors[to],ceiling);
        if (options.verticality || plan.gate)
        {
            GeneratedLevel::Transition transition;
            transition.chain.push_back(from);
            if (dropping)
            {
                const auto port = dropStarts ? route.port : route.end;
                const int direction = dropStarts ? 1 : -1;
                std::vector<int> chain;
                for (int i = 0; i <= stairCount; ++i)
                {
                    const int along = port.plane+i*direction-int(!dropStarts);
                    const int id = addSector(i*options.stepHeight,ceiling);
                    chain.push_back(id);
                    std::set<Edge> opening;
                    OpenPort(opening,{port.plane+(i+1)*direction,port.start},horizontal,options.corridorWidth);
                    openings.insert(opening.begin(),opening.end());
                    if (i == stairCount) dropEdges.insert(opening.begin(),opening.end());
                    for (int across = port.start; across < port.start+options.corridorWidth; ++across)
                        occupied.at(horizontal ? Point{along,across} : Point{across,along}) = id;
                }
                chain.push_back(sector);
                if (!dropStarts) std::reverse(chain.begin(),chain.end());
                transition.chain.insert(transition.chain.end(),chain.begin(),chain.end());
            }
            else if (strips)
            {
                const auto port = fromHub ? route.port : route.end;
                const int direction = fromHub ? 1 : -1;
                std::vector<int> gateChain;
                for (int i = 0; i < strips; ++i)
                {
                    const int at = port.plane+i*direction-int(!fromHub);
                    const int id = i%2 == 0 ? thresholds[i/2] : -1;
                    const bool door = id >= 0 && plan.quest->thresholds[id].kind == Mechanism::Door;
                    const int outside = map.sectors[fromHub ? from : to].ceiling;
                    const int section = addSector(floors[from],door ? std::min(i == 0 ? outside : ceiling,ceiling)-4 : ceiling,
                        id >= 0 ? questTag(id) : 0);
                    if (id >= 0)
                    {
                        map.sectors[section].closedDoor = door;
                        map.sectors[section].raisedBarrier = !door;
                        level.quest.gates[id] = section;
                        if (plan.quest->thresholds[id].secretRoom >= 0) level.quest.optionalGates.push_back(section);
                        if (plan.quest->thresholds[id].link == LinkKey(plan.gate->hub,plan.gate->objective))
                            level.quest.shortcutGates.push_back(section);
                        questSectors.emplace(section,id);
                    }
                    OpenPort(openings,{port.plane+(i+1)*direction,port.start},horizontal,options.corridorWidth);
                    for (int across = port.start; across < port.start+options.corridorWidth; ++across)
                    {
                        auto& owner = occupied.at(horizontal ? Point{at,across} : Point{across,at});
                        Require(owner == sector,"Progression threshold overlaps the route.");
                        owner = section;
                    }
                    gateChain.push_back(section);
                }
                gateChain.push_back(sector);
                if (!fromHub) std::reverse(gateChain.begin(),gateChain.end());
                transition.chain.insert(transition.chain.end(),gateChain.begin(),gateChain.end());
            }
            else if (gate)
            {
                const bool atStart = from == plan.gate->hub;
                const auto port = atStart ? route.port : route.end;
                const int along = port.plane-int(!atStart);
                const int threshold = addSector(floors[from],std::min(ceiling,map.sectors[plan.gate->hub].ceiling)-4,GateTag);
                map.sectors[threshold].closedDoor = true;
                if (from == plan.gate->exit || to == plan.gate->exit) exitDoorSector = threshold;
                OpenPort(openings,{port.plane+(atStart ? 1 : -1),port.start},horizontal,options.corridorWidth);
                for (int across = port.start; across < port.start+options.corridorWidth; ++across)
                {
                    auto& owner = occupied.at(horizontal ? Point{along,across} : Point{across,along});
                    Require(owner == sector,"No space for progression threshold.");
                    owner = threshold;
                }
                transition.chain.push_back(atStart ? threshold : sector);
                transition.chain.push_back(atStart ? sector : threshold);
            }
            else if (delta != 0 && !direct)
            {
                const auto port = route.port;
                auto open = [&](int at, int tag = 0)
                {
                    std::set<Edge> section;
                    OpenPort(section,{port.plane+at,port.start},horizontal,options.corridorWidth);
                    openings.insert(section.begin(),section.end());
                    if (tag) for (auto edge : section) liftTriggers.emplace(edge,tag);
                };
                int cursor = 0;
                auto stripe = [&](int id, int length)
                {
                    for (int along = cursor; along < cursor+length; ++along)
                        for (int across = 0; across < options.corridorWidth; ++across)
                        {
                            const Point cell = horizontal ? Point{port.plane+along,port.start+across} :
                                Point{port.start+across,port.plane+along};
                            auto& owner = occupied.at(cell);
                            Require(owner == sector, "Vertical transition overlaps another sector.");
                            owner = id;
                        }
                    transition.chain.push_back(id);
                    cursor += length;
                };
                const int landing = addSector(floors[from],ceiling);
                // The initial landing can be used from either direction, including after a lift cycle.
                stripe(landing,1);
                if (lift)
                {
                    const int tag = 1000 + int(map.sectors.size());
                    transition.lift = addSector(std::max(floors[from],floors[to]),ceiling,tag);
                    open(cursor,tag);
                    stripe(transition.lift,options.liftCells);
                    open(cursor,tag);
                    ++level.lifts;
                }
                else
                {
                    for (int step = 1; step < steps; ++step)
                    {
                        open(cursor);
                        const int tread = addSector(floors[from] + delta*step/steps,ceiling);
                        stripe(tread,options.treadCells);
                    }
                    open(cursor);
                    ++level.stairs;
                }
            }
            if (!direct && !gate && !strips && !dropping) transition.chain.push_back(sector);
            transition.chain.push_back(to);
            level.transitions.push_back(std::move(transition));
        }
        level.bends += bent;
        Require(int(occupied.size()) <= options.workCells, "Working cell budget exceeded while routing.");
    }

    const auto [sx,sy] = *std::next(rooms.front().begin(), rooms.front().size()/2);
    map.things.push_back({sx*Unit+Unit/2,sy*Unit+Unit/2,90,profile.actions.playerStart});
    Edge exit;
    bool hasExit = false;
    for (auto [x,y] : rooms[level.topology.exitRoom])
        if (!occupied.contains({x,y+1}))
        {
            exit = EdgeKey({x,y+1},{x+1,y+1});
            level.exitApproach = {x*Unit+Unit/2,y*Unit+Unit/2};
            hasExit = true;
            break;
        }
    Require(hasExit, "Exit room has no free north wall.");

    std::optional<Edge> objective;
    if (plan.gate && !plan.quest)
        for (auto [x,y] : rooms[plan.gate->objective])
            if (!occupied.contains({x,y+1}) && rooms[plan.gate->objective].contains({x,y-1}))
            {
                objective = EdgeKey({x,y+1},{x+1,y+1});
                level.objectiveApproach = {x*Unit+Unit/2,y*Unit+Unit/2};
                break;
            }
    Require(!plan.gate || plan.quest || objective.has_value(),"Objective has no usable switch wall.");
    std::set<Point> questSpots;
    if (plan.quest)
    {
        auto position = [](Point point) { return Vertex{point.first*Unit+Unit/2,point.second*Unit+Unit/2}; };
        for (int id = 0; id < int(plan.quest->objectives.size()); ++id)
        {
            const auto& request = plan.quest->objectives[id];
            const auto& room = rooms.at(request.room);
            Point cell{};
            if (request.kind == ObjectiveKind::Switch)
            {
                bool found = false;
                for (auto [x,y] : room)
                {
                    const auto edge = EdgeKey({x,y+1},{x+1,y+1});
                    if (edge == exit || occupied.contains({x,y+1}) || !room.contains({x,y-1}) || questSpots.contains({x,y}))
                        continue;
                    questSwitches.emplace(edge,id);
                    cell = {x,y};
                    found = true;
                    break;
                }
                Require(found,"Quest objective has no usable wall.");
            }
            else
            {
                const auto it = std::find_if(room.begin(),room.end(),[&](Point p) {
                    return !questSpots.contains(p) && std::all_of(Directions.begin(),Directions.end(),
                        [&](Point direction) { return room.contains(Add(p,direction)); });
                });
                Require(it != room.end() && request.token >= 0 && request.token < int(profile.keys.size()),
                    "Quest pickup has no placement or game binding.");
                cell = *it;
                const auto p = position(cell);
                map.things.push_back({p.x,p.y,0,profile.keys[request.token].thing});
            }
            questSpots.insert(cell);
            level.quest.goals.push_back(position(cell));
        }
        for (auto [room,style] : plan.quest->secrets)
        {
            map.sectors[room].secret = true;
            const auto& cells = rooms[room];
            const auto point = *std::next(cells.begin(),cells.size()/2);
            questSpots.insert(point);
            level.quest.rewards.emplace_back(room,position(point));
            if (style == SecretStyle::Raised) map.sectors[room].light = std::min(255,map.sectors[room].light+32);
        }
    }
    std::set<Edge> sightWindows;
    std::set<int> sightSectors;
    for (auto [from,to] : plan.spatial.sightlines)
    {
        const bool horizontal = orient(from,to);
        const auto slot = plan.spatial.slots[to];
        const auto side = Extents(rooms[from]), other = Extents(rooms[to]);
        Require(horizontal ? side.x2 < other.x1 : side.y2 < other.y1, "Sightline needs a separate viewing recess.");
        const int sector = int(map.sectors.size());
        auto random = StageSeed(realizationSeed,RandomStage::Routing,0x10000u+unsigned(from)*32u+unsigned(to));
        bool bent = false;
        RouteStart view;
        const int guide = options.obsidianGlobal ? (horizontal ? side.x2+other.x1 : side.y2+other.y1)/2 :
            horizontal ? columns[slot.first] : rows[slot.second];
        Require(Route(occupied,sightWindows,rooms[from],rooms[to],horizontal,
            guide,2,sector,random,bent,0,view,true),"Requested rooms have no clear sightline.");
        Require(int(occupied.size()) <= options.workCells,"Working cell budget exceeded while routing a sightline.");
        addSector(16,std::min(map.sectors[from].ceiling,map.sectors[to].ceiling));
        sightSectors.insert(sector);
    }
    openings.insert(sightWindows.begin(),sightWindows.end());
    auto detail = ApplyArchitectureDetails(map,rooms,level.topology.exitRoom,level.topology.links,
        occupied,openings,{sx,sy},exit,objective,options.detail,options.workCells,profile.palette,
        independent ? StageSeed(realizationSeed,RandomStage::Detail) : rng,plan.topology.roles,plan.spatial.visualLinks,questSpots);
    for (const auto& edge : sightWindows) openings.erase(edge);
    detail.windows.insert(sightWindows.begin(),sightWindows.end());
    detail.sealed.insert(sightSectors.begin(),sightSectors.end());
    for (size_t room = 1; room < grown.size(); ++room)
    {
        if (int(room) == level.topology.exitRoom) continue;
        const auto [w,h] = scales[room];
        const auto [ox,oy] = origins[room];
        std::map<int,Footprint> areaCells;
        auto parent = [&](Point p) {
            const auto found = occupied.find(p);
            return found != occupied.end() && found->second == int(room) && !questSpots.contains(p);
        };
        for (const auto& [cell,halves] : grown[room].seeds)
        {
            if (halves.size() != 1 || halves[0].corner >= 0 || halves[0].area < 2) continue;
            const int x0 = ox+cell.first*w, y0 = oy+cell.second*h;
            for (int x = x0; x < x0+w; ++x)
                for (int y = y0; y < y0+h; ++y)
                {
                    const Point p{x,y};
                    if (parent(p) && std::all_of(Neighbors.begin(),Neighbors.end(),[&](Point d) {
                        return parent(Add(p,d));
                    })) areaCells[halves[0].area].insert(p);
                }
        }
        for (auto& [area,cells] : areaCells)
        {
            // Keep a parent tile between two grammar areas so their portals
            // preserve the progression graph and access to existing details.
            std::erase_if(cells,[&](Point p) {
                return std::any_of(Neighbors.begin(),Neighbors.end(),[&](Point d) { return !parent(Add(p,d)); });
            });
            if (cells.size() < 4 || int(map.sectors.size()) >= options.detail.sectors) continue;
            auto sector = map.sectors[room];
            if (options.verticality && sector.ceiling-sector.floor >= map.navigation.minClearance+16 &&
                map.navigation.maxStep >= 16) sector.floor += 16;
            sector.light = std::min(255,sector.light+12);
            sector.floorTexture = profile.palette.platform;
            sector.tag = 0;
            sector.secret = false;
            const int id = int(map.sectors.size());
            map.sectors.push_back(std::move(sector));
            for (const auto cell : cells)
            {
                occupied[cell] = id;
                const auto corners = Corners(cell);
                for (size_t d = 0; d < Neighbors.size(); ++d)
                    if (!cells.contains(Add(cell,Neighbors[d]))) openings.insert(EdgeKey(corners[d],corners[(d+1)%4]));
            }
            detail.passages.emplace(int(room),id);
            ++level.obsidianSectors;
        }
    }
    for (const auto& [cell,sector] : occupied)
        for (const auto& volume : plan.spatial.reserved)
            Require(cell.first < volume.x1 || cell.first >= volume.x2 ||
                cell.second < volume.y1 || cell.second >= volume.y2, "Geometry intersects a reserved volume.");
    level.detailCounts = detail.counts;
    level.sealedDetails = detail.sealed;
    level.detailPassages = detail.passages;

    // An independent cell walk proves passability inside sectors and across exactly the chosen portals.
    std::set<Point> reached{{sx,sy}};
    std::queue<Point> pending;
    pending.push({sx,sy});
    while (!pending.empty())
    {
        const auto cell = pending.front();
        pending.pop();
        const auto corners = Corners(cell);
        for (size_t d = 0; d < Neighbors.size(); ++d)
        {
            const auto next = Add(cell, Neighbors[d]);
            const auto other = occupied.find(next);
            if (other == occupied.end() || reached.contains(next)) continue;
            if (other->second != occupied.at(cell) && !openings.contains(EdgeKey(corners[d],corners[(d+1)%4]))) continue;
            reached.insert(next);
            pending.push(next);
        }
    }
    for (auto [cell,id] : occupied)
        Require(reached.contains(cell) != detail.sealed.contains(id), "Unexpected cell accessibility.");

    std::map<Point,int> vertexIds;
    auto vertex = [&](Point p)
    {
        auto [entry,added] = vertexIds.try_emplace(p,int(map.vertices.size()));
        if (added) map.vertices.push_back({p.first*Unit,p.second*Unit});
        return entry->second;
    };
    for (const auto& [cell,sector] : occupied)
    {
        const auto corners = Corners(cell);
        for (size_t d = 0; d < Neighbors.size(); ++d)
        {
            const auto adjacent = Add(cell,Neighbors[d]);
            const auto other = occupied.find(adjacent);
            const int neighbor = other == occupied.end() ? -1 : other->second;
            if (neighbor >= 0 && neighbor <= sector) continue;
            const auto a = corners[d], b = corners[(d+1)%4];
            const auto key = EdgeKey(a,b);
            const bool passable = openings.contains(key);
            const bool visual = detail.windows.contains(key);
            const bool isExit = key == exit;
            const bool isObjective = objective && key == *objective;
            const auto questSwitch = questSwitches.find(key);
            Require(!passable || neighbor >= 0, "Portal faces the void.");
            Linedef line{vertex(a),vertex(b),int(map.sides.size()),isExit ? profile.actions.exit : 0,isExit,-1,!passable};
            line.visual = visual;
            line.drop = dropEdges.contains(key);
            const std::string material = passable || visual ? "-" :
                isExit || isObjective || questSwitch != questSwitches.end() ? profile.exitSwitch :
                detail.solidFacing.contains(adjacent) ? detail.solidFacing.at(adjacent) :
                detail.trim.contains(sector) && neighbor < 0 ? detail.trim.at(sector) :
                sector < int(caverns.size()) && caverns[sector] ? profile.palette.exteriorWall : profile.wall;
            const auto liftTrigger = liftTriggers.find(key);
            if (liftTrigger != liftTriggers.end())
            {
                line.special = profile.actions.lift;
                line.playerUse = line.useBack = line.repeat = true;
                line.args = {liftTrigger->second,profile.actions.liftSpeed,profile.actions.liftWait,0,0};
            }
            if (isObjective)
            {
                line.special = profile.actions.openDoor;
                line.playerUse = true;
                line.args = {GateTag,profile.actions.doorSpeed,0,0,0};
            }
            const auto nativeAction = [&](const Threshold& threshold)
            {
                return threshold.kind == Mechanism::Barrier ? profile.actions.lowerBarrier : profile.actions.openDoor;
            };
            const int changedSector = questSectors.contains(sector) ? sector : questSectors.contains(neighbor) ? neighbor : -1;
            const Threshold* threshold = changedSector < 0 ? nullptr : &plan.quest->thresholds[questSectors.at(changedSector)];
            if (questSwitch != questSwitches.end())
            {
                const int id = questSwitch->second;
                const auto target = std::find_if(plan.quest->thresholds.begin(),plan.quest->thresholds.end(),
                    [&](const Threshold& gate) { return gate.requirement == id; });
                Require(target != plan.quest->thresholds.end(),"Quest switch has no controlled threshold.");
                line.special = nativeAction(*target);
                line.playerUse = true;
                line.args = {700+id,profile.actions.doorSpeed,0,0,0};
            }
            if (threshold && passable && !remote(*threshold))
            {
                const int token = threshold->requirement < 0 ? -1 : plan.quest->objectives.at(threshold->requirement).token;
                Require(token < 0 || (threshold->kind == Mechanism::Door && token < int(profile.keys.size())),
                    "Native key binding is incompatible with the threshold.");
                line.special = token < 0 ? nativeAction(*threshold) : profile.actions.lockedDoor;
                line.playerUse = line.useBack = line.repeat = true;
                line.args = {map.sectors[changedSector].tag,profile.actions.doorSpeed,0,
                    token < 0 ? 0 : profile.keys[token].lock,0};
            }
            const int textureOffset = (b.first-a.first)*a.first*Unit + (b.second-a.second)*a.second*Unit;
            auto makeSide = [&](int id, int offset)
            {
                Sidedef side{id,material};
                if (options.verticality || options.detail.profile || plan.gate)
                {
                    side.offsetX = offset;
                    if (neighbor >= 0)
                    {
                        const int otherId = id == sector ? neighbor : sector;
                        side.upper = side.lower = detail.trim.contains(otherId) ? detail.trim.at(otherId) :
                            options.detail.profile && otherId >= level.topology.rooms &&
                            map.sectors[otherId].floor != map.sectors[id].floor ? profile.palette.step : profile.wall;
                        if (map.sectors[id].closedDoor || map.sectors[otherId].closedDoor)
                            side.upper = id == exitDoorSector || otherId == exitDoorSector ?
                                profile.palette.exitDoor : profile.palette.door;
                        if (threshold)
                        {
                            const int token = threshold->requirement < 0 ? -1 : plan.quest->objectives[threshold->requirement].token;
                            auto& texture = threshold->kind == Mechanism::Barrier ? side.lower : side.upper;
                            if (token >= 0) texture = profile.keys.at(token).trim;
                            else if (threshold->secretRoom >= 0) texture = profile.palette.frame;
                            else if (threshold->link.first == level.topology.exitRoom || threshold->link.second == level.topology.exitRoom)
                                texture = profile.palette.exitDoor;
                            else texture = profile.palette.door;
                        }
                    }
                }
                map.sides.push_back(std::move(side));
            };
            makeSide(sector,textureOffset);
            if (neighbor >= 0)
            {
                line.back = int(map.sides.size());
                makeSide(neighbor,-textureOffset-Unit);
            }
            map.lines.push_back(line);
        }
    }
    level.originalVertices = int(map.vertices.size());
    level.originalLines = int(map.lines.size());
    if (options.verticality || options.detail.profile || plan.gate) SimplifyLevelWalls(map);
    if (options.detail.profile || independent) map.sky = profile.palette.sky;
    Require(int(map.sectors.size()) <= options.detail.sectors && int(map.vertices.size()) <= options.detail.vertices &&
        int(map.lines.size()) <= options.detail.lines, "Map exceeds final geometry budget.");
    ValidateLevelTopology(level, options.corridorWidth * Unit);
    if (plan.gate)
    {
        level.designCells = std::move(occupied);
        level.reserved = plan.spatial.reserved;
        for (int id = 0; id < options.rooms; ++id)
            if (role(id) == RoomRole::Secret)
                for (auto [x,y] : rooms[id])
                    if (!level.designCells.contains({x,y+1}) && !level.designCells.contains({x+1,y+1}))
                    {
                        level.reserved.push_back({x,y+1,x+2,y+2});
                        break;
                    }
    }
    return level;
}
}

void ValidateLevelOptions(const LevelOptions& o)
{
    ValidateDetailOptions(o.detail);
    Require(o.recipeVersion >= 0 && o.recipeVersion <= 2 && (o.recipeVersion != 1 || !o.detail.profile) &&
        o.workCells >= 1 && o.workCells <= 100000, "Invalid procedural recipe or working cell budget.");
    Require(o.rooms >= 5 && o.rooms <= 20 && o.roomSize >= 1 && o.roomSize <= 3 &&
        o.corridorWidth >= 2 && o.corridorWidth <= 3 && o.separation >= 0 && o.separation <= 16 &&
        o.branchChance >= 0 && o.branchChance <= 100 && o.loopChance >= 0 && o.loopChance <= 100 &&
        o.verticality >= 0 && o.verticality <= 2 && o.maxRise >= 16 && o.maxRise <= 96 &&
        o.clearance >= 64 && o.clearance <= 192 && o.stepHeight >= 12 && o.stepHeight <= 24 &&
        o.stairWeight >= 0 && o.stairWeight <= 100 && o.liftWeight >= 0 && o.liftWeight <= 100 &&
        o.stairWeight + o.liftWeight > 0 && o.treadCells >= 1 && o.treadCells <= 2 &&
        o.liftCells >= 1 && o.liftCells <= 2,
        "Invalid procedural level configuration.");
}

void ValidateLevelTopology(const GeneratedLevel& level, int minimumWidth)
{
    ValidateLevelMap(level.map);
    const auto& topology = level.topology;
    const auto& map = level.map;
    Require(topology.rooms >= 2 && topology.rooms <= int(map.sectors.size()) && topology.exitRoom > 0 &&
        topology.exitRoom < topology.rooms && topology.links.size() == level.corridors.size(), "Invalid level graph.");
    std::set<std::pair<int,int>> logical, expected;
    std::set<int> corridorIds;
    std::map<int,std::set<int>> liftNeighbors;
    Require(level.transitions.empty() || level.transitions.size() == topology.links.size(), "Incomplete vertical graph.");
    for (size_t i = 0; i < topology.links.size(); ++i)
    {
        const auto [a,b] = topology.links[i];
        const int c = level.corridors[i];
        Require(a >= 0 && b >= 0 && a < b && b < topology.rooms && logical.emplace(a,b).second,
            "Invalid or duplicate graph edge.");
        if (!level.transitions.empty())
        {
            const auto& t = level.transitions[i];
            Require(t.chain.size() >= 2 && LinkKey(t.chain.front(), t.chain.back()) == std::pair{a,b},
                "Vertical route endpoints differ from the graph.");
            for (size_t j = 0; j < t.chain.size(); ++j)
            {
                const int id = t.chain[j];
                if (j > 0 && j+1 < t.chain.size())
                    Require(id >= topology.rooms && id < int(map.sectors.size()) && corridorIds.insert(id).second,
                        "Invalid or shared vertical transition sector.");
                if (j > 0) expected.insert(LinkKey(t.chain[j-1],id));
                if (id == t.lift && j > 0 && j+1 < t.chain.size())
                    liftNeighbors.emplace(id,std::set<int>{t.chain[j-1],t.chain[j+1]});
            }
            Require(t.lift < 0 || (liftNeighbors.contains(t.lift) && liftNeighbors.at(t.lift).size() == 2),
                "Lift needs two distinct landings.");
        }
        else if (c == -1) expected.emplace(a,b);
        else
        {
            Require(c >= topology.rooms && c < int(map.sectors.size()) && corridorIds.insert(c).second,
                "Unexpected corridor sector.");
            expected.insert(LinkKey(a,c)); expected.insert(LinkKey(b,c));
        }
    }
    for (auto [parent,child] : level.detailPassages)
    {
        Require(parent >= 0 && parent < topology.rooms && child >= topology.rooms && child < int(map.sectors.size()) &&
            corridorIds.insert(child).second && expected.emplace(parent,child).second, "Invalid architectural branch.");
    }
    for (const int id : level.sealedDetails)
        Require(id >= topology.rooms && id < int(map.sectors.size()) && corridorIds.insert(id).second,
            "Invalid ornamental window sector.");
    Require(corridorIds.size() + topology.rooms == map.sectors.size(), "Unexpected sector count.");
    using RunKey = std::tuple<int,int,bool,int>;
    std::map<RunKey,std::vector<std::pair<int,int>>> portalRuns;
    std::set<std::pair<int,int>> actual;
    std::set<int> sealedWithWindow;
    std::map<int,std::set<int>> actualLiftNeighbors, liftCalls;
    for (const auto& line : map.lines)
    {
        const int front = map.sides[line.front].sector;
        if (line.special == map.actions.exit) Require(front == topology.exitRoom, "Exit is outside the planned room.");
        if (line.back < 0) continue;
        const int back = map.sides[line.back].sector;
        const auto key = LinkKey(front,back);
        if (line.visual)
        {
            if (level.sealedDetails.contains(front)) sealedWithWindow.insert(front);
            if (level.sealedDetails.contains(back)) sealedWithWindow.insert(back);
        }
        const int lift = liftNeighbors.contains(front) ? front : liftNeighbors.contains(back) ? back : -1;
        if (lift >= 0) actualLiftNeighbors[lift].insert(lift == front ? back : front);
        if (line.blocking) continue;
        const auto& aSector = map.sectors[front];
        const auto& bSector = map.sectors[back];
        Require(std::min(aSector.ceiling,bSector.ceiling)-std::max(aSector.floor,bSector.floor) >= map.navigation.minClearance,
            "Insufficient standing headroom at a portal.");
        if (lift >= 0)
        {
            Require(line.special == map.actions.lift && line.args[0] == map.sectors[lift].tag &&
                map.sectors[lift].tag > 0, "A lift cannot be called from this landing.");
            liftCalls[lift].insert(lift == front ? back : front);
        }
        else Require((line.drop || std::abs(aSector.floor-bSector.floor) <= map.navigation.maxStep) &&
            (line.special == 0 || ((aSector.closedDoor || bSector.closedDoor || aSector.raisedBarrier || bSector.raisedBarrier) &&
                (line.special == map.actions.openDoor || line.special == map.actions.lockedDoor || line.special == map.actions.lowerBarrier))),
            "Portal would require jumping or a one-way drop.");
        actual.insert(key);
        const auto& a = map.vertices[line.v1];
        const auto& b = map.vertices[line.v2];
        const bool vertical = a.x == b.x;
        const auto [lo,hi] = std::minmax(vertical ? a.y : a.x, vertical ? b.y : b.x);
        portalRuns[{key.first,key.second,vertical,vertical ? a.x : a.y}].emplace_back(lo,hi);
    }
    Require(actualLiftNeighbors == liftNeighbors && liftCalls == liftNeighbors,
        "Lift has an uncontrolled adjacent floor or a missing call.");
    for (const auto& [lift,neighbors] : liftNeighbors)
    {
        const int a = map.sectors[*neighbors.begin()].floor, b = map.sectors[*neighbors.rbegin()].floor;
        Require(a != b && map.sectors[lift].floor == std::max(a,b),
            "Lift travel does not match its landing floors.");
    }
    Require(actual == expected, "Physical portals differ from the connectivity graph.");
    Require(sealedWithWindow == level.sealedDetails, "An ornamental sector has no visual opening.");
    std::set<std::pair<int,int>> wideEnough;
    for (auto& [key,runs] : portalRuns)
    {
        std::sort(runs.begin(), runs.end());
        int start = runs.front().first, end = start;
        for (auto [lo,hi] : runs)
        {
            if (lo != end) start = lo;
            end = hi;
            const auto pair = std::pair{std::get<0>(key),std::get<1>(key)};
            if (end-start >= (level.detailPassages.contains(pair) ? Unit : minimumWidth)) wideEnough.insert(pair);
        }
    }
    Require(wideEnough == expected, "A portal is too narrow.");
    std::set<int> reached{0};
    for (size_t i = 0; i < map.sectors.size(); ++i)
        for (auto [a,b] : actual)
        {
            if (reached.contains(a)) reached.insert(b);
            if (reached.contains(b)) reached.insert(a);
        }
    Require(reached.size() + level.sealedDetails.size() == map.sectors.size(), "Unreachable sector.");
}

static GeneratedLevel GenerateLevelImpl(const RoomProfile& profile, const LevelOptions& options, uint64_t seed,
    const LevelPlan* requested)
{
    ValidateLevelOptions(options);
    Require(profile.navigation.radius > 0 && profile.navigation.radius < Unit/2 &&
        profile.navigation.height > 0 && profile.navigation.height <= profile.navigation.minClearance &&
        options.stepHeight <= profile.navigation.maxStep, "Player profile is incompatible with the spatial grid.");
    auto planning = StageSeed(seed,RandomStage::Planning);
    const bool independent = RecipeVersion(options) == 2;
    const auto plan = requested ? *requested : MakePlan(options,independent ? planning : seed);
    std::string reason;
    for (int attempt = 1; attempt <= 12; ++attempt)
    {
        try
        {
            auto attemptSeed = StageSeed(seed,RandomStage::Attempt,attempt);
            auto level = Realize(profile, options, plan, independent ? attemptSeed : seed);
            level.attempts = attempt;
            return level;
        }
        catch (const std::runtime_error& error) { reason = error.what(); }
    }
    throw std::runtime_error("Multisector generation exhausted 12 placement attempts: " + reason);
}

LevelPlan CreateLevelPlan(const LevelOptions& options, uint64_t seed)
{
    ValidateLevelOptions(options);
    if (RecipeVersion(options) == 2) seed = StageSeed(seed,RandomStage::Planning);
    return MakePlan(options,seed);
}

GeneratedLevel GenerateLevel(const RoomProfile& profile, const LevelOptions& options, uint64_t seed)
{
    return GenerateLevelImpl(profile,options,seed,nullptr);
}

GeneratedLevel RealizeLevelPlan(const RoomProfile& profile, const LevelOptions& options, uint64_t seed, const LevelPlan& plan)
{
    const auto& [rooms,exit,links,roles] = plan.topology;
    const auto& [slots,visual,reserved,sightlines,grid] = plan.spatial;
    Require(RecipeVersion(options) == 2 && rooms == options.rooms && exit > 0 && exit < rooms &&
        int(slots.size()) == rooms && (roles.empty() || int(roles.size()) == rooms) &&
        grid.first >= 2 && grid.first <= 8 && grid.second >= 2 && grid.second <= 8 &&
        std::set<Point>(slots.begin(),slots.end()).size() == slots.size(), "Invalid requested level plan.");
    for (auto [x,y] : slots)
        Require(x >= 0 && x < grid.first && y >= 0 && y < grid.second, "Requested slot outside the spatial grid.");
    if (plan.gate)
    {
        const auto [hub,exitRoom,objective] = *plan.gate;
        Require(hub > 0 && hub < rooms && exitRoom == exit && objective > 0 && objective < rooms &&
            hub != exit && objective != exit && objective != hub &&
            std::find(links.begin(),links.end(),LinkKey(hub,exit)) != links.end() &&
            (plan.quest || std::find(links.begin(),links.end(),LinkKey(hub,objective)) != links.end()), "Invalid progression gate.");
    }
    if (plan.quest)
    {
        Require(plan.gate && plan.quest->objectives.size() <= 12 && plan.quest->thresholds.size() <= 24,
            "Progression exceeds the supported state budget.");
        for (const auto& goal : plan.quest->objectives)
            Require(goal.room >= 0 && goal.room < rooms &&
                (goal.prerequisites >> plan.quest->objectives.size()) == 0 &&
                (goal.kind == ObjectiveKind::Switch ? goal.token == -1 : goal.token >= 0 && goal.token < int(profile.keys.size())),
                "Invalid quest objective.");
        for (const auto& threshold : plan.quest->thresholds)
            Require(threshold.requirement >= -1 && threshold.requirement < int(plan.quest->objectives.size()) &&
                threshold.secretRoom >= -1 && threshold.secretRoom < rooms &&
                std::find(links.begin(),links.end(),threshold.link) != links.end(),"Invalid quest threshold.");
        for (const auto& [room,style] : plan.quest->secrets)
            Require(room > 0 && room < rooms,"Invalid secret room.");
        for (auto [a,b] : plan.quest->drops)
            Require(a >= 0 && a < rooms && b >= 0 && b < rooms && a != b &&
                std::find(links.begin(),links.end(),LinkKey(a,b)) != links.end(),"Invalid one-way route.");
    }
    for (auto [a,b] : links)
        Require(a >= 0 && a < b && b < rooms && (options.obsidianGlobal || std::abs(slots[a].first-slots[b].first) +
            std::abs(slots[a].second-slots[b].second) == 1), "Invalid requested room connection.");
    for (auto [a,b] : visual)
        Require(options.detail.profile && a >= 0 && a < b && b < rooms, "Invalid requested visual connection.");
    for (auto [a,b] : sightlines)
        Require(plan.gate && a >= 0 && a < b && b < rooms &&
            std::abs(slots[a].first-slots[b].first)+std::abs(slots[a].second-slots[b].second) == 1 &&
            std::find(links.begin(),links.end(),LinkKey(a,b)) == links.end(),"Invalid independent sightline.");
    for (auto role : roles)
        Require(role >= RoomRole::Automatic && role < RoomRole::Count &&
            (role != RoomRole::Courtyard || options.detail.profile), "Invalid requested room role.");
    for (auto [x1,y1,x2,y2] : reserved)
        Require(x1 < x2 && y1 < y2, "Degenerate reserved volume.");
    return GenerateLevelImpl(profile,options,seed,&plan);
}

uint64_t ProceduralRecipe::MapSeed(unsigned ordinal) const
{
    return version == 2 ? StageSeed(seed,RandomStage::Map,ordinal) : seed + ordinal;
}
}
