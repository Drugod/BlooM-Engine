// SPDX-License-Identifier: GPL-3.0-or-later
#include "proc_director.h"
#include "proc_rng.h"
#include <algorithm>
#include <cstdlib>
#include <functional>
#include <numeric>
#include <queue>
#include <stdexcept>

namespace BloomProc
{
namespace
{
using Point = DetailCell;
using Link = std::pair<int,int>;
constexpr int Unit = 48;
constexpr std::array<Point,4> Directions{{{1,0},{0,1},{-1,0},{0,-1}}};

void Require(bool condition, const char* reason)
{
    if (!condition) throw std::runtime_error(reason);
}

Point Add(Point a, Point b) { return {a.first+b.first,a.second+b.second}; }
Link Pair(int a, int b) { return std::minmax(a,b); }
int Distance(Point a, Point b) { return std::abs(a.first-b.first)+std::abs(a.second-b.second); }

void ValidateOptions(const DirectorOptions& design)
{
    auto valid = [](int value) { return value >= 0 && value <= 100; };
    Require(std::all_of(design.weights.begin(),design.weights.end(),valid) &&
        std::any_of(design.weights.begin(),design.weights.end(),[](int n) { return n > 0; }) &&
        std::all_of(design.preferences.begin(),design.preferences.end(),valid) &&
        valid(design.extraLinkChance) && design.candidates >= 1 && design.candidates <= 8,
        "Invalid Director weights or candidate budget.");
}

bool Inside(Point cell, Point grid)
{
    return cell.first >= 0 && cell.second >= 0 && cell.first < grid.first && cell.second < grid.second;
}

void EmbedSpine(LevelPlan& plan, uint64_t& rng)
{
    const auto grid = plan.spatial.grid;
    auto& slots = plan.spatial.slots;
    const Point hub{grid.first/2,grid.second/2};
    slots = {Add(hub,{-1,0}),hub};
    std::function<bool()> embed = [&]
    {
        const int id = int(slots.size());
        if (id == plan.topology.rooms) return true;
        const size_t rotation = size_t(NextProceduralRandom(rng)%4);
        for (size_t i = 0; i < Directions.size(); ++i)
        {
            // Every spine node is attached to a previously placed node.
            const auto first = std::find_if(plan.topology.links.begin(),plan.topology.links.end(),
                [&](Link link) { return link.second == id; });
            if (first == plan.topology.links.end()) return false;
            const auto cell = Add(slots[first->first],Directions[(rotation+i)%4]);
            if (!Inside(cell,grid) || std::find(slots.begin(),slots.end(),cell) != slots.end()) continue;
            if (std::any_of(plan.topology.links.begin(),plan.topology.links.end(),[&](Link link)
                { return link.second == id && Distance(slots[link.first],cell) != 1; })) continue;
            slots.push_back(cell);
            if (embed()) return true;
            slots.pop_back();
        }
        return false;
    };
    Require(embed(),"Cannot embed the progression spine.");
}

struct Rewrite
{
    DesignPattern pattern;
    int from, to;
    std::vector<Point> slots;
};

std::vector<Rewrite> Rewrites(const LevelPlan& plan, int limit, bool connect)
{
    const auto& slots = plan.spatial.slots;
    const auto& links = plan.topology.links;
    const int n = int(slots.size());
    auto availableSlot = [&](Point p)
    {
        return Inside(p,plan.spatial.grid) && std::find(slots.begin(),slots.end(),p) == slots.end();
    };
    auto expandable = [&](int id)
    {
        return id != 0 && id != plan.gate->hub && id != plan.gate->exit;
    };
    auto linked = [&](int a,int b) { return std::find(links.begin(),links.end(),Pair(a,b)) != links.end(); };
    std::vector<int> degree(slots.size());
    for (auto [a,b] : links) { ++degree[a]; ++degree[b]; }
    std::vector<Rewrite> rules;
    for (int a = 0; a < n; ++a)
    {
        if (!expandable(a)) continue;
        for (auto direction : Directions)
        {
            const auto p = Add(slots[a],direction);
            if (!availableSlot(p)) continue;
            rules.push_back({degree[a] >= 2 ? DesignPattern::Hub : DesignPattern::Branch,a,-1,{p}});
            if (degree[a] >= 2) rules.push_back({DesignPattern::Branch,a,-1,{p}});
            for (int b = a+1; b < n; ++b)
            {
                if (!expandable(b)) continue;
                if (Distance(p,slots[b]) == 1)
                {
                    rules.push_back({DesignPattern::Arena,a,b,{p}});
                    const bool oneIntermediate = std::any_of(links.begin(),links.end(),[&](Link edge)
                    {
                        if (edge.first == a) return linked(edge.second,b);
                        return edge.second == a && linked(edge.first,b);
                    });
                    if (!oneIntermediate) rules.push_back({DesignPattern::Shortcut,a,b,{p}});
                }
                if (n+2 <= limit && linked(a,b))
                {
                    const auto q = Add(slots[b],direction);
                    if (availableSlot(q) && Distance(p,q) == 1)
                        rules.push_back({DesignPattern::Circuit,a,b,{p,q}});
                }
            }
        }
        if (connect)
            for (int b = a+1; b < n; ++b)
                if (expandable(b) && !linked(a,b) && Distance(slots[a],slots[b]) == 1)
                    rules.push_back({DesignPattern::Interconnected,a,b,{}});
    }
    return rules;
}

Point CellAt(Vertex p)
{
    auto cell = [](int x) { return x/Unit - (x < 0 && x%Unit != 0); };
    return {cell(p.x),cell(p.y)};
}

Vertex Center(Point p) { return {p.first*Unit+Unit/2,p.second*Unit+Unit/2}; }

DetailEdge Boundary(Point p, Point q)
{
    const Point corner{std::max(p.first,q.first),std::max(p.second,q.second)};
    return {corner,Add(corner,{std::abs(p.second-q.second),std::abs(p.first-q.first)})};
}
}

RoomDesign DesignFor(RoomRole role)
{
    using S = ShapeFamily;
    switch (role)
    {
    case RoomRole::Start: return {-1,-1,0,4,S::Rectangle};
    case RoomRole::Exit: return {-1,0,16,24,S::Rectangle};
    case RoomRole::Distributor: return {0,1,16,0,S::T};
    case RoomRole::Hub: return {2,2,64,16,S::Cross};
    case RoomRole::Landmark: return {1,1,48,24,S::U};
    case RoomRole::Exploration: return {0,0,16,-16,S::Asymmetric};
    case RoomRole::Objective: return {0,1,32,36,S::L};
    case RoomRole::Transition: return {-1,0,0,-16,S::Rectangle};
    case RoomRole::Arena: return {2,1,48,8,S::Rectangle};
    case RoomRole::Rest: return {-1,-1,0,20,S::Rectangle};
    case RoomRole::Reward: return {-1,0,16,32,S::Stepped};
    case RoomRole::Secret: return {-1,-1,0,-24,S::L};
    case RoomRole::Courtyard: return {1,1,32,16,S::Rectangle};
    case RoomRole::Shortcut: return {-1,0,0,-8,S::L};
    default: return {};
    }
}

LevelPlan PlanDesign(const LevelOptions& options, const DirectorOptions& design, uint64_t seed)
{
    ValidateOptions(design);
    Require(options.rooms >= 6 && options.rooms <= 20,"The Director needs 6 to 20 rooms.");
    auto rng = StageSeed(seed,RandomStage::Planning,124);
    const int size = options.rooms > 14 ? 7 : 6;
    LevelPlan plan;
    plan.spatial.grid = {size,size};
    plan.gate = ProgressionGate{1,3,2};
    auto& topology = plan.topology;
    topology.exitRoom = 3;
    topology.rooms = 6;
    topology.links = {{0,1},{1,2},{1,3},{1,4},{2,5},{4,5}};
    topology.roles = {RoomRole::Start,RoomRole::Hub,RoomRole::Objective,RoomRole::Exit,RoomRole::Exploration,RoomRole::Arena};
    EmbedSpine(plan,rng);
    auto draw = [&](int bound) { return int(NextProceduralRandom(rng)%unsigned(bound)); };
    constexpr std::array optionalRoles{RoomRole::Transition,RoomRole::Rest,RoomRole::Reward,
        RoomRole::Secret,RoomRole::Landmark,RoomRole::Distributor,RoomRole::Courtyard};
    while (topology.rooms < options.rooms)
    {
        const auto rules = Rewrites(plan,options.rooms,draw(100) < design.extraLinkChance);
        std::array<std::vector<const Rewrite*>,size_t(DesignPattern::Count)> groups;
        for (const auto& rule : rules) groups[size_t(rule.pattern)].push_back(&rule);
        int total = 0;
        for (size_t i = 0; i < groups.size(); ++i) if (!groups[i].empty()) total += design.weights[i];
        Require(total > 0,"Pattern constraints prevent further expansion of the design.");
        int choice = draw(total);
        size_t group = 0;
        for (; group < groups.size(); ++group)
        {
            if (groups[group].empty()) continue;
            choice -= design.weights[group];
            if (choice < 0) break;
        }
        const auto& rule = *groups[group][draw(int(groups[group].size()))];
        int from = rule.from;
        for (auto slot : rule.slots)
        {
            const int id = topology.rooms++;
            plan.spatial.slots.push_back(slot);
            topology.links.push_back(Pair(from,id));
            from = id;
            auto role = rule.pattern == DesignPattern::Arena ? RoomRole::Arena :
                rule.pattern == DesignPattern::Shortcut ? RoomRole::Shortcut :
                rule.pattern == DesignPattern::Hub ? RoomRole::Distributor : optionalRoles[draw(int(optionalRoles.size()))];
            if (role == RoomRole::Courtyard && (!options.detail.profile || !options.detail.outdoors))
                role = RoomRole::Landmark;
            topology.roles.push_back(role);
        }
        if (rule.to >= 0) topology.links.push_back(Pair(from,rule.to));
    }
    std::sort(topology.links.begin(),topology.links.end());
    if (design.preferences[size_t(DesignPreference::CrossViews)] && draw(100) < design.extraLinkChance)
    {
        std::vector<Link> views;
        for (int a = 4; a < topology.rooms; ++a)
            for (int b = a+1; b < topology.rooms; ++b)
                if (Distance(plan.spatial.slots[a],plan.spatial.slots[b]) == 1 &&
                    !std::binary_search(topology.links.begin(),topology.links.end(),Link{a,b}))
                    views.emplace_back(a,b);
        if (!views.empty()) plan.spatial.sightlines.push_back(views[draw(int(views.size()))]);
    }
    return plan;
}

DesignReport ValidateDesign(const LevelPlan& plan, const GeneratedLevel& level)
{
    Require(plan.gate.has_value() && level.topology.links == plan.topology.links &&
        level.topology.roles == plan.topology.roles && !level.designCells.empty(),
        "Realized level does not match the intended progression.");
    const auto [hub,exit,objective] = *plan.gate;
    const auto& map = level.map;
    ValidateLevelMap(map);
    const auto& cells = level.designCells;
    const auto& player = map.things.front();
    std::map<DetailEdge,const Linedef*> boundaries;
    std::set<int> hubDoors;
    const Linedef* use = nullptr;
    for (const auto& line : map.lines)
    {
        const auto a = map.vertices[line.v1], b = map.vertices[line.v2];
        DetailCell p{std::min(a.x,b.x)/Unit,std::min(a.y,b.y)/Unit};
        const Point q{std::max(a.x,b.x)/Unit,std::max(a.y,b.y)/Unit};
        const Point step{int(p.first != q.first),int(p.second != q.second)};
        for (; p != q; p = Add(p,step)) boundaries.emplace(DetailEdge{p,Add(p,step)},&line);
        if (line.special == map.actions.openDoor) use = &line;
    }
    auto walk = [&](Point source, bool open)
    {
        std::map<Point,int> reached{{source,0}};
        std::queue<Point> pending;
        pending.push(source);
        while (!pending.empty())
        {
            const Point p = pending.front();
            pending.pop();
            for (auto d : Directions)
            {
                const auto q = Add(p,d);
                const auto at = cells.find(q);
                if (at == cells.end() || reached.contains(q) || (!open && map.sectors[at->second].closedDoor)) continue;
                const auto edge = boundaries.find(Boundary(p,q));
                if (edge != boundaries.end() && edge->second->blocking) continue;
                if (cells.at(p) != at->second && edge == boundaries.end())
                    throw std::runtime_error("Design walk found an unsealed seam.");
                reached.emplace(q,reached.at(p)+1);
                pending.push(q);
            }
        }
        return reached;
    };
    auto gateFor = [&](int target)
    {
        const auto relation = Pair(hub,target);
        const auto it = std::find(level.topology.links.begin(),level.topology.links.end(),relation);
        Require(it != level.topology.links.end(),"Missing planned gate link.");
        const auto& chain = level.transitions.at(size_t(it-level.topology.links.begin())).chain;
        for (int id : chain)
            if (map.sectors[id].closedDoor) return id;
        throw std::runtime_error("Missing closed sector on the planned gate link.");
    };
    const int exitDoor = gateFor(exit), shortcutDoor = gateFor(objective);
    Require(exitDoor != shortcutDoor && use && map.sides[use->front].sector == objective &&
        use->args[0] == map.sectors[exitDoor].tag && use->args[0] == map.sectors[shortcutDoor].tag &&
        std::count_if(map.sectors.begin(),map.sectors.end(),[](const Sector& s) { return s.closedDoor; }) == 2,
        "Objective does not open both planned gates.");
    const auto start = CellAt({player.x,player.y}), atObjective = CellAt(level.objectiveApproach);
    const auto atExit = CellAt(level.exitApproach);
    const auto first = walk(start,false);
    Require(first.contains(atObjective) && !first.contains(atExit) && cells.at(atObjective) == objective &&
        cells.at(atExit) == exit, "Objective is inaccessible or exit can be bypassed.");
    const auto useA = map.vertices[use->v1], useB = map.vertices[use->v2];
    Require(useA.y == useB.y && useA.y == level.objectiveApproach.y+Unit/2 &&
        std::min(useA.x,useB.x) < level.objectiveApproach.x && level.objectiveApproach.x < std::max(useA.x,useB.x),
        "Objective switch is out of use range or obstructed.");
    const auto closed = walk(atObjective,false);
    const auto opened = walk(atObjective,true);
    Require(opened.contains(atExit),"Opening the progression gates did not provide access to the exit.");
    const auto area = [&](int sector)
    {
        return std::count_if(cells.begin(),cells.end(),[&](const auto& cell) { return cell.second == sector; });
    };
    Require(area(hub) > area(0) && map.sectors[hub].ceiling-map.sectors[hub].floor >=
        map.sectors[0].ceiling-map.sectors[0].floor+16,"Hub is too small relative to the introductory space.");
    for (const auto& [cell,id] : cells)
    {
        Require(opened.contains(cell) != level.sealedDetails.contains(id),"An open route traps or isolates playable space.");
        for (const auto& volume : level.reserved)
            Require(cell.first < volume.x1 || cell.first >= volume.x2 || cell.second < volume.y1 ||
                cell.second >= volume.y2,"Design reservation is occupied.");
    }
    for (auto [source,target] : plan.spatial.sightlines)
    {
        bool seen = false;
        for (const auto& [edge,line] : boundaries)
        {
            if (!line->visual) continue;
            const Point side = edge.first.first == edge.second.first ? Point{-1,0} : Point{0,-1};
            for (Point near : {edge.first,Add(edge.first,side)})
            {
                const Point d = near == edge.first ? side : Point{-side.first,-side.second};
                const auto at = cells.find(near), through = cells.find(Add(near,d));
                if (at == cells.end() || at->second != source || !opened.contains(near) || through == cells.end() ||
                    !level.sealedDetails.contains(through->second)) continue;
                const int aisle = through->second;
                auto next = through;
                auto previous = near;
                const int eye = map.sectors[source].floor + 3*map.navigation.height/4;
                if (eye <= map.sectors[aisle].floor || eye >= map.sectors[aisle].ceiling ||
                    eye <= map.sectors[target].floor || eye >= map.sectors[target].ceiling) continue;
                while (next != cells.end() && next->second == aisle)
                {
                    previous = next->first;
                    next = cells.find(Add(previous,d));
                }
                if (next == cells.end() || next->second != target || !opened.contains(next->first)) continue;
                const auto end = boundaries.find(Boundary(previous,next->first));
                seen |= end != boundaries.end() && end->second->visual;
            }
        }
        Require(seen,"Independent sightline is obstructed or unreachable.");
    }
    std::optional<Point> viewpoint;
    for (const auto& [edge,line] : boundaries)
    {
        if (line->back < 0 || line->blocking) continue;
        const int front = map.sides[line->front].sector, back = map.sides[line->back].sector;
        if (Pair(front,back) == Pair(hub,shortcutDoor)) hubDoors.insert(shortcutDoor);
        if (Pair(front,back) != Pair(hub,exitDoor)) continue;
        hubDoors.insert(exitDoor);
        const auto p = edge.first;
        const Point side = edge.second.first == p.first ? Point{-1,0} : Point{0,-1};
        for (Point near : {p,Add(p,side)})
        {
            const auto entry = cells.find(near);
            const Point d = near == p ? Point{-side.first,-side.second} : side;
            const auto far = Add(near,d);
            const auto at = cells.find(far);
            if (entry != cells.end() && entry->second == hub && at != cells.end() && at->second == hub &&
                first.contains(far) && !boundaries.contains(Boundary(near,far)) &&
                map.sectors[hub].floor+map.navigation.height <= map.sectors[hub].ceiling)
                viewpoint = far; // Horizontal ray at eye height, through two clear hub cells to the door face.
        }
    }
    Require(viewpoint && hubDoors.size() == 2 && closed.contains(*viewpoint) && opened.contains(*viewpoint),
        "Exit gate is not visible from a reachable hub position or return access is missing.");
    const int detour = closed.at(*viewpoint), shortcut = opened.at(*viewpoint);
    Require(shortcut < detour,"Shortcut does not reduce the realized walk back to the hub.");
    return {detour*Unit,shortcut*Unit,0,0,Center(*viewpoint),level.objectiveApproach,int(plan.spatial.sightlines.size())};
}

int EvaluateDesign(const LevelPlan& plan, const GeneratedLevel& level, const DesignReport& report,
    const DirectorOptions& design)
{
    const auto& map = level.map;
    const auto [hub,exit,objective] = *plan.gate;
    const auto& w = design.preferences;
    const int views = int(std::count_if(map.lines.begin(),map.lines.end(),[](const Linedef& l) { return l.visual; }));
    const int contrast = std::abs(map.sectors[hub].light-map.sectors[0].light) +
        std::abs(map.sectors[objective].light-map.sectors[hub].light);
    const int volume = (map.sectors[hub].ceiling-map.sectors[hub].floor) -
        (map.sectors[0].ceiling-map.sectors[0].floor);
    const int framed = int(std::count_if(map.lines.begin(),map.lines.end(),[&](const Linedef& l)
    {
        return l.back >= 0 && map.sectors[map.sides[l.front].sector].closedDoor !=
            map.sectors[map.sides[l.back].sector].closedDoor;
    }));
    return w[0]*framed+w[1]*contrast/8+w[2]*level.detailCounts[size_t(DetailKind::Courtyard)]*4+
        w[3]*int(level.reserved.size())*4+w[4]*(report.detour-report.shortcut)/Unit+
        w[5]*std::max(0,volume)/8+w[6]*(std::min(views,12)+8*report.sightlines);
}

GeneratedLevel GenerateDirectedLevel(const RoomProfile& profile, const LevelOptions& input,
    const DirectorOptions& design, uint64_t seed, DesignReport* report)
{
    ValidateOptions(design);
    auto options = input;
    options.recipeVersion = 2;
    ValidateLevelOptions(options);
    GeneratedLevel best;
    DesignReport selected;
    int viable = 0;
    int sightlineRetries = 0;
    std::string reason;
    for (int i = 0; i < design.candidates; ++i)
    {
        const auto candidateSeed = StageSeed(seed,RandomStage::Attempt,192+unsigned(i));
        try
        {
            auto plan = PlanDesign(options,design,candidateSeed);
            auto realize = [&]()
            {
                auto level = RealizeLevelPlan(profile,options,candidateSeed,plan);
                auto report = ValidateDesign(plan,level);
                return std::pair{std::move(level),report};
            };
            std::pair<GeneratedLevel,DesignReport> result;
            try { result = realize(); }
            catch (const std::runtime_error&)
            {
                if (plan.spatial.sightlines.empty()) throw;
                ++sightlineRetries;
                plan.spatial.sightlines.clear();
                result = realize();
            }
            auto& [level,evaluation] = result;
            evaluation.score = EvaluateDesign(plan,level,evaluation,design);
            if (++viable == 1 || evaluation.score > selected.score)
            {
                selected = evaluation;
                best = std::move(level);
            }
        }
        catch (const std::runtime_error& error) { reason = error.what(); }
    }
    if (!viable) throw std::runtime_error("Director rejected all candidates: "+reason);
    selected.candidates = viable;
    selected.sightlineRetries = sightlineRetries;
    selected.rejection = std::move(reason);
    if (report) *report = selected;
    return best;
}
}
