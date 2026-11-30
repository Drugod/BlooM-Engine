// SPDX-License-Identifier: GPL-3.0-or-later
// Global seed ownership, sprout passes and preliminary connections adapted
// from Obsidian grower.lua, f4c93451e10fd3ab13395dfb8e7b0416c1cd6633.
// Copyright (C) 2015-2017 Andrew Apted
// Copyright (C) 2020-2022 MsrSgtShooterPerson
// Upstream GPL-2.0-or-later, used under its GPLv3 option.
#include "global_grower.h"
#include "../proc_rng.h"
#include <algorithm>
#include <array>
#include <queue>
#include <optional>
#include <stdexcept>
#include <string_view>
#include <tuple>

namespace BloomProc::Obsidian
{
namespace
{
using Point = DetailCell;
using Seeds = std::set<Point>;
using Occupancy = std::map<Point,int>;
struct Box { int x0,y0,x1,y1; };
constexpr std::array<Point,4> Directions{{{1,0},{0,1},{-1,0},{0,-1}}};

Point Add(Point a,Point b) { return {a.first+b.first,a.second+b.second}; }

Box Bounds(const Seeds& floor)
{
    const auto first = *floor.begin();
    Box box{first.first,first.second,first.first+1,first.second+1};
    for (auto [x,y] : floor)
    {
        box.x0 = std::min(box.x0,x); box.x1 = std::max(box.x1,x+1);
        box.y0 = std::min(box.y0,y); box.y1 = std::max(box.y1,y+1);
    }
    return box;
}

Box Translate(Box box,Point offset)
{
    return {box.x0+offset.first,box.y0+offset.second,box.x1+offset.first,box.y1+offset.second};
}

Point Center(Box box) { return {(box.x0+box.x1)/2,(box.y0+box.y1)/2}; }

bool Inside(Box box,Point p)
{
    return p.first >= box.x0 && p.first < box.x1 && p.second >= box.y0 && p.second < box.y1;
}

bool Separated(Box a,Box b,int gap)
{
    return a.x1+gap <= b.x0 || b.x1+gap <= a.x0 || a.y1+gap <= b.y0 || b.y1+gap <= a.y0;
}

int Distance(Point a,Point b) { return std::abs(a.first-b.first)+std::abs(a.second-b.second); }

Point Oriented(bool horizontal,int along,int across)
{
    return horizontal ? Point{along,across} : Point{across,along};
}

std::vector<GlobalPort> Ports(const Seeds& room,bool horizontal,bool positive,int width)
{
    // A focal edge may be on any exposed wall. Restrict this list to the
    // farther half of the room so proposals approach the intended neighbor.
    const auto box = Bounds(room);
    std::vector<GlobalPort> result;
    for (auto cell : room)
    {
        const auto [along,across] = horizontal ? cell : Point{cell.second,cell.first};
        const int middle = horizontal ? (box.x0+box.x1)/2 : (box.y0+box.y1)/2;
        if ((positive && along < middle) || (!positive && along > middle)) continue;
        bool valid = true;
        for (int n = 0; n < width && valid; ++n)
            valid = room.contains(Oriented(horizontal,along,across+n)) &&
                !room.contains(Oriented(horizontal,along+(positive ? 1 : -1),across+n));
        if (valid) result.push_back({along+int(positive),across});
    }
    return result;
}

bool FreeSquare(const Occupancy& occupied,Point point,int width)
{
    for (int x = 0; x < width; ++x)
        for (int y = 0; y < width; ++y)
            if (occupied.contains(Add(point,{x,y}))) return false;
    return true;
}

struct DirectSprout
{
    int probability, x, y, width;
    std::array<std::string_view,4> input, output; // Bottom row first.
};
// SPROUT_DIRECT_1, _2, _3, _4 from scripts/shapes.lua, same commit.
// Copyright (C) 2015-2017 Andrew Apted and 2018-2022 MsrSgtShooterPerson.
constexpr DirectSprout DirectRules[] = {
    {3,1,0,2,{"x11x","....","....",""},{"x11x",".RR.",".RR.",""}},
    {100,1,1,2,{"x11x","x11x","....","...."},{"x11x","x11x",".RR.",".RR."}},
    {400,1,0,3,{"x111x",".....",".....",""},{"x111x",".RRR.",".RRR.",""}},
    {4000,0,0,4,{"1111","....","....",""},{"1111","RRRR","RRRR",""}}
};

struct DirectPlacement { Point offset; GlobalPort port; int width; };

std::optional<DirectPlacement> MatchDirect(const Seeds& parent,const Seeds& child,const Occupancy& occupied,
    Point direction,int minWidth,uint64_t& random)
{
    const bool horizontal = direction.first != 0;
    const int sign = horizontal ? direction.first : direction.second;
    const auto childPorts = Ports(child,horizontal,sign < 0,minWidth);
    std::vector<int> rules;
    for (int i = 0; i < int(std::size(DirectRules)); ++i)
        if (DirectRules[i].width >= minWidth) rules.push_back(i);
    while (!rules.empty())
    {
        int total = 0;
        for (const auto id : rules) total += DirectRules[id].probability;
        int picked = int(NextProceduralRandom(random)%total);
        const auto which = std::find_if(rules.begin(),rules.end(),[&](int id) {
            if (picked < DirectRules[id].probability) return true;
            picked -= DirectRules[id].probability;
            return false;
        });
        const auto& rule = DirectRules[*which];
        rules.erase(which);
        const auto parentPorts = Ports(parent,horizontal,sign > 0,rule.width);
        for (const auto a : parentPorts)
            for (const auto b : childPorts)
            {
                const auto move = Oriented(horizontal,a.plane-b.plane,a.start-b.start);
                const int oldSide = a.plane-int(sign > 0);
                bool matches = true;
                for (int y = 0; y < int(rule.input.size()) && matches; ++y)
                    for (int x = 0; x < int(rule.input[y].size()) && matches; ++x)
                    {
                        const auto cell = Oriented(horizontal,oldSide+(y-rule.y)*sign,a.start+x-rule.x);
                        const auto local = Point{cell.first-move.first,cell.second-move.second};
                        if (rule.input[y][x] == '1') matches = parent.contains(cell);
                        if (rule.input[y][x] == '.') matches = !occupied.contains(cell);
                        if (rule.output[y][x] == 'R') matches &= child.contains(local);
                    }
                if (!matches) continue;
                if (std::any_of(child.begin(),child.end(),[&](Point cell) { return occupied.contains(Add(cell,move)); }))
                    continue;
                return DirectPlacement{move,a,rule.width};
            }
    }
    return std::nullopt;
}

void Square(Seeds& floor,Point point,int width)
{
    for (int x = 0; x < width; ++x)
        for (int y = 0; y < width; ++y)
            floor.insert(Add(point,{x,y}));
}

bool Trace(const Occupancy& occupied,const Seeds& ends,Point start,Point goal,int width,
    bool acrossFirst,Seeds& cells,int& bends)
{
    auto p = start;
    for (int axis : {int(acrossFirst),int(!acrossFirst)})
    {
        while ((axis ? p.second : p.first) != (axis ? goal.second : goal.first))
        {
            auto& n = axis ? p.second : p.first;
            n += n < (axis ? goal.second : goal.first) ? 1 : -1;
            if (!FreeSquare(occupied,p,width)) return false;
            if (p != goal)
                for (int x = 0; x < width; ++x)
                    for (int y = 0; y < width; ++y)
                        if (ends.contains(Add(p,{x,y}))) return false;
            Square(cells,p,width);
        }
    }
    bends = int(start.first != goal.first && start.second != goal.second);
    return true;
}

bool Search(const Occupancy& occupied,const Seeds& ends,Point start,Point goal,int width,bool horizontal,
    Seeds& result,int& bends)
{
    struct Node { int cost, estimate, heading; Point at; };
    auto order = [](const Node& a,const Node& b) {
        return std::tie(a.estimate,a.cost,a.at,a.heading) > std::tie(b.estimate,b.cost,b.at,b.heading);
    };
    using State = std::pair<Point,int>;
    struct Visit { int cost; State parent; };
    std::map<State,Visit> visited;
    std::priority_queue<Node,std::vector<Node>,decltype(order)> frontier(order);
    const int initial = horizontal ? 0 : 1;
    const State source{start,initial};
    const int padding = 18;
    const Box search{std::min(start.first,goal.first)-padding,std::min(start.second,goal.second)-padding,
        std::max(start.first,goal.first)+padding+1,std::max(start.second,goal.second)+padding+1};
    visited.emplace(source,Visit{0,source});
    frontier.push({0,Distance(start,goal)*4,initial,start});
    int budget = 8200;
    while (!frontier.empty() && budget-- > 0)
    {
        const auto current = frontier.top();
        frontier.pop();
        const State state{current.at,current.heading};
        if (visited.at(state).cost != current.cost) continue;
        if (current.at == goal)
        {
            auto last = state;
            while (last != source)
            {
                Square(result,last.first,width);
                const auto previous = visited.at(last).parent;
                bends += previous.second != last.second;
                last = previous;
            }
            return true;
        }
        for (int dir = 0; dir < 4; ++dir)
        {
            if (dir == (current.heading+2)%4) continue;
            const Point p = Add(current.at,Directions[dir]);
            if (!Inside(search,p) || !FreeSquare(occupied,p,width)) continue;
            bool blocked = false;
            if (p != goal)
                for (int x = 0; x < width && !blocked; ++x)
                    for (int y = 0; y < width && !blocked; ++y)
                        blocked = ends.contains(Add(p,{x,y}));
            if (blocked) continue;
            const int cost = current.cost+4+3*int(dir != current.heading);
            const State next{p,dir};
            const auto seen = visited.find(next);
            if (seen != visited.end() && seen->second.cost <= cost) continue;
            visited.insert_or_assign(next,Visit{cost,state});
            frontier.push({cost,cost+4*Distance(p,goal),dir,p});
        }
    }
    return false;
}
}

void GrowTopology(LevelPlan& plan,const LevelOptions& options,uint64_t random)
{
    auto& links = plan.topology.links;
    std::vector<int> degree(plan.topology.rooms);
    for (auto [a,b] : links) { ++degree[a]; ++degree[b]; }
    auto link = [](int a,int b) { return std::pair{std::min(a,b),std::max(a,b)}; };
    auto eligible = [&](int a,int b) {
        const auto key = link(a,b);
        return degree[b] < 4 && Distance(plan.spatial.slots[a],plan.spatial.slots[b]) <= 2 &&
            std::find(links.begin(),links.end(),key) == links.end() &&
            std::find(plan.spatial.sightlines.begin(),plan.spatial.sightlines.end(),key) == plan.spatial.sightlines.end();
    };
    for (int room = 6; room < plan.topology.rooms; ++room)
    {
        if (degree[room] != 1 || int(NextProceduralRandom(random)%100) >= options.branchChance) continue;
        std::vector<int> sites;
        for (int parent = 4; parent < room; ++parent)
            if (eligible(room,parent)) sites.push_back(parent);
        if (sites.empty()) continue;
        const int parent = sites[NextProceduralRandom(random)%sites.size()];
        auto old = std::find_if(links.begin(),links.end(),[&](auto edge) { return edge.first == room || edge.second == room; });
        const int former = old->first == room ? old->second : old->first;
        // Only remove a leaf's sole predecessor. Preserve existing loops and
        // the authored start, hub, objective and exit relationships.
        *old = link(parent,room);
        --degree[former];
        ++degree[parent];
        if (former >= 4 && int(NextProceduralRandom(random)%100) < options.loopChance/2)
        {
            links.push_back(link(former,room));
            ++degree[former];
            ++degree[room];
        }
    }
    std::sort(links.begin(),links.end());
}

GlobalGrowth GrowGlobal(std::vector<Seeds>& footprints,const LevelPlan& plan,const LevelOptions& options,uint64_t random)
{
    const int rooms = int(footprints.size());
    std::vector<Box> boxes;
    for (const auto& footprint : footprints) boxes.push_back(Bounds(footprint));
    std::vector<std::vector<int>> neighbors(rooms);
    for (auto [a,b] : plan.topology.links) { neighbors[a].push_back(b); neighbors[b].push_back(a); }
    GlobalGrowth result;
    result.origins.resize(rooms);
    std::vector<bool> committed(rooms);
    std::vector<Box> placed(rooms);
    Occupancy occupied;
    auto commit = [&](int room,Point offset) {
        placed[room] = Translate(boxes[room],offset);
        result.origins[room] = offset;
        committed[room] = true;
        Seeds translated;
        for (const auto cell : footprints[room])
        {
            const auto p = Add(cell,offset);
            if (!occupied.emplace(p,room).second) throw std::logic_error("Sprout crossed a committed room.");
            translated.insert(p);
        }
        footprints[room].swap(translated);
    };
    const auto root = Center(boxes.front());
    commit(0,{-root.first,-root.second});

    // A frontier entry is a preliminary connection. Resolve room growth
    // against shared ownership before publishing the new room to the frontier.
    for (int count = 1; count < rooms; ++count)
    {
        int child = -1, available = 0;
        for (int room = 1; room < rooms; ++room)
        {
            if (committed[room]) continue;
            const int parents = int(std::count_if(neighbors[room].begin(),neighbors[room].end(),
                [&](int id) { return committed[id]; }));
            if (parents > available) { child = room; available = parents; }
        }
        if (child < 0) throw std::runtime_error("The global Grower has no connected sprout frontier.");
        if (count == 1 && plan.gate && child == plan.gate->hub && options.separation <= 4 &&
            std::find(neighbors[child].begin(),neighbors[child].end(),0) != neighbors[child].end() &&
            (!plan.quest || std::none_of(plan.quest->thresholds.begin(),plan.quest->thresholds.end(),
                [&](const auto& threshold) { return threshold.link == std::pair{0,child}; })))
        {
            const auto a = plan.spatial.slots[0], b = plan.spatial.slots[child];
            const auto direct = MatchDirect(footprints[0],footprints[child],occupied,
                {b.first-a.first,b.second-a.second},options.corridorWidth,random);
            if (direct && std::all_of(plan.spatial.reserved.begin(),plan.spatial.reserved.end(),[&](const auto& volume) {
                return Separated(Translate(boxes[child],direct->offset),{volume.x1,volume.y1,volume.x2,volume.y2},0);
            }))
            {
                commit(child,direct->offset);
                result.startPort = direct->port;
                result.startWidth = direct->width;
                ++result.sprouts;
                continue;
            }
        }
        std::optional<Point> chosen;
        int score = 1000000;
        for (const int parent : neighbors[child])
        {
            if (!committed[parent]) continue;
            const auto a = plan.spatial.slots[parent], b = plan.spatial.slots[child];
            const auto [dx,dy] = Point{b.first-a.first,b.second-a.second};
            const Point hint = std::abs(dx) >= std::abs(dy) ? Point{dx >= 0 ? 1 : -1,0} : Point{0,dy >= 0 ? 1 : -1};
            const auto origin = Center(placed[parent]), center = Center(boxes[child]);
            const int spin = int(NextProceduralRandom(random)%4);
            const int positive = int(NextProceduralRandom(random)%2)*2-1;
            const int extra = int(NextProceduralRandom(random)%5);
            for (int i = 0; i <= 4; ++i)
            {
                const auto dir = i == 0 ? hint : Directions[(i+spin)%4];
                const bool horizontal = dir.first != 0;
                const int roomSpan = horizontal ? boxes[child].x1-boxes[child].x0 : boxes[child].y1-boxes[child].y0;
                const int parentSpan = horizontal ? placed[parent].x1-placed[parent].x0 : placed[parent].y1-placed[parent].y0;
                for (int depth = 0; depth < 5; ++depth)
                    for (int offset = 0; offset < 7; ++offset)
                    {
                        const int longDistance = (roomSpan+parentSpan+1)/2+10+options.separation+extra+depth*7;
                        const int sideDistance = ((offset+1)/2)*((offset%2) ? positive : -positive)*8;
                        const Point target = Add(origin,horizontal ? Point{dir.first*longDistance,sideDistance} :
                            Point{sideDistance,dir.second*longDistance});
                        const Point at{target.first-center.first,target.second-center.second};
                        const auto box = Translate(boxes[child],at);
                        bool fits = box.x0 > -440 && box.y0 > -440 && box.x1 < 440 && box.y1 < 440;
                        for (int existing = 0; existing < rooms && fits; ++existing)
                            if (committed[existing]) fits = Separated(box,placed[existing],5);
                        for (const auto& volume : plan.spatial.reserved)
                            fits &= Separated(box,{volume.x1,volume.y1,volume.x2,volume.y2},0);
                        if (!fits) { ++result.rejected; continue; }
                        int value = depth*18+std::abs(sideDistance)+(dir == hint ? 0 : 110);
                        for (const int connected : neighbors[child])
                        {
                            if (!committed[connected]) continue;
                            const auto p = Center(placed[connected]);
                            const auto logical = plan.spatial.slots[connected];
                            value += Distance(target,p);
                            if ((logical.first < b.first && target.first <= p.first) ||
                                (logical.first > b.first && target.first >= p.first) ||
                                (logical.second < b.second && target.second <= p.second) ||
                                (logical.second > b.second && target.second >= p.second))
                                value += 100;
                        }
                        if (value < score) { score = value; chosen = at; }
                    }
            }
        }
        if (!chosen) throw std::runtime_error("The global Grower exhausted its spatial sprout budget.");
        commit(child,*chosen);
        ++result.sprouts;
    }
    result.seedCount = int(occupied.size());
    return result;
}

bool GrowHallway(const Occupancy& occupied,const Seeds& from,const Seeds& to,bool horizontal,
    int width,int entryReserve,int exitReserve,uint64_t seed,GlobalRoute& result)
{
    const auto starts = Ports(from,horizontal,true,width);
    const auto ends = Ports(to,horizontal,false,width);
    struct Proposal { GlobalPort a,b; int score; };
    std::vector<Proposal> candidates;
    for (auto a : starts)
        for (auto b : ends)
        {
            const int gap = b.plane-a.plane;
            if (gap < entryReserve+exitReserve+2*width) continue;
            const int score = gap+std::abs(a.start-b.start)*2+int(NextProceduralRandom(seed)%9);
            candidates.push_back({a,b,score});
        }
    std::stable_sort(candidates.begin(),candidates.end(),[](const Proposal& a,const Proposal& b) { return a.score < b.score; });
    const int limit = std::min(30,int(candidates.size()));
    for (int attempt = 0; attempt < limit; ++attempt)
    {
        const auto [a,b,score] = candidates[attempt];
        Seeds stubs;
        auto apron = [&](int fromPlane,int toPlane,int across) {
            for (int along = fromPlane; along < toPlane; ++along)
                for (int n = 0; n < width; ++n)
                {
                    const auto p = Oriented(horizontal,along,across+n);
                    if (occupied.contains(p)) return false;
                    stubs.insert(p);
                }
            return true;
        };
        const int base = a.plane+entryReserve, tip = b.plane-exitReserve-width;
        if (!apron(a.plane,base,a.start) || !apron(tip+width,b.plane,b.start)) continue;
        const auto start = Oriented(horizontal,base,a.start), end = Oriented(horizontal,tip,b.start);
        if (!FreeSquare(occupied,start,width) || !FreeSquare(occupied,end,width)) continue;
        Seeds walk;
        int bends = 0;
        bool finished = false;
        // Stamp a straight extension and either orientation of the L
        // connector, then use the same straight/turn moves for a longer run.
        for (bool turn : {false,true})
        {
            walk.clear();
            if (Trace(occupied,stubs,start,end,width,turn,walk,bends)) { finished = true; break; }
        }
        if (!finished && attempt < 7)
        {
            walk.clear();
            bends = 0;
            finished = Search(occupied,stubs,start,end,width,horizontal,walk,bends);
        }
        if (!finished) continue;
        Square(stubs,start,width);
        stubs.merge(walk);
        Square(stubs,end,width);
        result = {a,b,std::move(stubs),bends};
        return true;
    }
    return false;
}
}
