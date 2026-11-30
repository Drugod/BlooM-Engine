// SPDX-License-Identifier: GPL-3.0-or-later
// Obsidian's quest division and entry-side key placement informed the
// progression cuts. This implementation uses BlooM's own graph and UDMF.
#include "proc_progression.h"
#include "obsidian/global_grower.h"
#include "proc_director.h"
#include "proc_rng.h"
#include <algorithm>
#include <array>
#include <cstdlib>
#include <limits>
#include <queue>
#include <stdexcept>

namespace BloomProc
{
namespace
{
using Link = std::pair<int,int>;
constexpr int Unit = 48;
constexpr std::array<Link,4> Steps{{{1,0},{0,1},{-1,0},{0,-1}}};
Link Pair(int a,int b) { return std::minmax(a,b); }
void Require(bool ok,const char* reason)
{
    if (!ok) throw std::runtime_error(reason);
}
Link Cell(Vertex p)
{
    auto floor = [](int n) { return n/Unit-int(n < 0 && n%Unit); };
    return {floor(p.x),floor(p.y)};
}
Mechanism Mode(const Objective& goal,int id)
{
    return goal.kind == ObjectiveKind::Switch && id%2 == 1 ? Mechanism::Barrier : Mechanism::Door;
}
}

void ValidateQuestOptions(const LevelOptions& options,const QuestOptions& quest)
{
    Require(quest.keys >= 0 && quest.objectives >= quest.keys &&
        quest.objectives >= 1 && quest.objectives <= 6 && quest.secrets >= 0 && quest.secrets <= 3 &&
        options.rooms >= 6+quest.secrets,"Quest requires 1–6 objectives, no more keys than objectives, and enough rooms for secrets.");
    for (int value : {quest.dependencies,quest.reuse,quest.shortcuts,quest.optional,quest.nonlinear,quest.foreshadow})
        Require(value >= 0 && value <= 100,"Quest probabilities must be between 0 and 100.");
}

LevelPlan PlanQuest(const LevelOptions& options,const DirectorOptions& director,const QuestOptions& settings,uint64_t seed)
{
    ValidateQuestOptions(options,settings);
    auto base = options;
    base.rooms -= settings.secrets;
    auto profile = director;
    profile.extraLinkChance = profile.extraLinkChance*settings.nonlinear/100;
    auto plan = PlanDesign(base,profile,seed);
    if (options.obsidianGlobal) Obsidian::GrowTopology(plan,options,StageSeed(seed,RandomStage::Planning,128));
    const auto [hub,exit,goal] = *plan.gate;
    auto& graph = plan.topology;
    auto& quest = plan.quest.emplace();
    auto random = StageSeed(seed,RandomStage::Planning,125);
    auto draw = [&](int n) { return int(NextProceduralRandom(random)%unsigned(n)); };
    const bool chain = draw(100) < settings.dependencies;
    std::array<int,3> ordered{4,5,goal};
    if (!chain && draw(100) < settings.nonlinear)
        std::rotate(ordered.begin(),ordered.begin()+draw(3),ordered.end());
    const int tokenStart = draw(std::max(1,settings.keys));
    for (int id = 0; id < settings.objectives; ++id)
    {
        quest.objectives.push_back({ordered[id%ordered.size()],id < settings.keys ? ObjectiveKind::Pickup : ObjectiveKind::Switch,
            id < settings.keys ? (id+tokenStart)%settings.keys : -1});
        quest.thresholds.push_back({Pair(hub,exit),id,-1,Mode(quest.objectives.back(),id)});
    }
    const auto shortcut = Pair(hub,goal);
    const int stages = chain ? std::min(2,settings.objectives-1) : 0;
    if (chain)
    {
        // Every edge crossing into a later stage gets the same prerequisite,
        // including extra links produced by the Director.
        std::vector<int> rank(graph.rooms);
        for (int i = 1; i <= stages; ++i) rank[ordered[i]] = i;
        for (auto& objective : quest.objectives)
            objective.prerequisites = (uint32_t{1} << rank[objective.room])-1;
        for (auto link : graph.links)
        {
            if (link == Pair(hub,exit) || link == shortcut) continue;
            const auto [low,high] = std::minmax(rank[link.first],rank[link.second]);
            for (int id = low; id < high; ++id)
                quest.thresholds.push_back({link,id,-1,Mode(quest.objectives[id],id)});
        }
    }
    if (draw(100) < settings.shortcuts || chain)
    {
        const int id = settings.objectives-1;
        for (int prerequisite = 0; prerequisite < stages; ++prerequisite)
            if (prerequisite != id)
                quest.thresholds.push_back({shortcut,prerequisite,-1,Mode(quest.objectives[prerequisite],prerequisite)});
        quest.thresholds.push_back({shortcut,id,-1,Mode(quest.objectives[id],id)});
    }
    else
        graph.links.erase(std::find(graph.links.begin(),graph.links.end(),shortcut));
    std::set<int> early{0};
    for (int pass = 0; pass < graph.rooms; ++pass)
        for (auto [a,b] : graph.links)
            if (std::none_of(quest.thresholds.begin(),quest.thresholds.end(),
                [&](const Threshold& gate) { return gate.link == Link{a,b}; }))
            {
                if (early.contains(a)) early.insert(b);
                if (early.contains(b)) early.insert(a);
            }

    auto& slots = plan.spatial.slots;
    auto vacant = [&](Link at)
    {
        return at.first >= 0 && at.second >= 0 && at.first < plan.spatial.grid.first && at.second < plan.spatial.grid.second &&
            std::find(slots.begin(),slots.end(),at) == slots.end();
    };
    const int styleOffset = draw(int(SecretStyle::Count));
    for (int index = 0; index < settings.secrets; ++index)
    {
        const auto style = SecretStyle((styleOffset+index)%int(SecretStyle::Count));
        std::vector<std::pair<int,Link>> sites;
        for (int parent = 0; parent < base.rooms; ++parent)
            if (parent != exit && parent != hub)
                for (auto [dx,dy] : Steps)
                {
                    const Link site{slots[parent].first+dx,slots[parent].second+dy};
                    if (vacant(site)) sites.emplace_back(parent,site);
                }
        Require(!sites.empty(),"No free spatial slot for a secret.");
        const auto [parent,slot] = sites[draw(int(sites.size()))];
        const int room = graph.rooms++;
        slots.push_back(slot);
        graph.roles.push_back(style == SecretStyle::Niche ? RoomRole::Rest :
            style == SecretStyle::Raised ? RoomRole::Landmark :
            style == SecretStyle::Passage || style == SecretStyle::Shortcut ? RoomRole::Shortcut : RoomRole::Secret);
        graph.links.push_back(Pair(parent,room));
        int requirement = -1;
        if (style == SecretStyle::Remote || draw(100) < settings.optional/2)
        {
            requirement = int(quest.objectives.size());
            quest.objectives.push_back({parent,ObjectiveKind::Switch,-1,true});
        }
        const auto mechanism = requirement >= 0 ? Mode(quest.objectives[requirement],requirement) :
            style == SecretStyle::Raised ? Mechanism::Barrier : Mechanism::Door;
        quest.thresholds.push_back({Pair(parent,room),requirement,room,mechanism});
        quest.secrets.emplace_back(room,style);
        // Optional return routes may join two rooms in the same stage.
        if ((style == SecretStyle::Shortcut || style == SecretStyle::Passage || style == SecretStyle::Raised) &&
            draw(100) < settings.reuse)
            for (int other = 4; other < base.rooms; ++other)
                if (other != parent && (!chain || (other != goal && parent != goal && other != 5 && parent != 5)) &&
                    std::abs(slots[other].first-slot.first)+std::abs(slots[other].second-slot.second) == 1)
                {
                    if (style != SecretStyle::Passage && !early.contains(other)) continue;
                    graph.links.push_back(Pair(other,room));
                    if (style == SecretStyle::Passage) quest.thresholds.push_back({Pair(other,room),requirement,room,mechanism});
                    else quest.drops.emplace_back(room,other);
                    break;
                }
    }
    if (draw(100) >= settings.foreshadow) plan.spatial.sightlines.clear();
    std::sort(graph.links.begin(),graph.links.end());
    Require(quest.thresholds.size() <= 24,"Quest requires too many transformation sectors.");
    return plan;
}

std::vector<WalkStep> PlanProgressionWalk(const GeneratedLevel& level,QuestReport* report,bool secrets,bool probeLock)
{
    const auto& map = level.map;
    const auto& cells = level.designCells;
    struct Event { int at, angle, tag, lock; bool exit; };
    struct Node
    {
        Link point;
        int sector;
        std::array<int,4> next{-1,-1,-1,-1};
    };
    std::set<int> optionalTags;
    if (!secrets)
        for (int sector : level.quest.optionalGates) optionalTags.insert(map.sectors.at(sector).tag);
    std::vector<Node> nodes;
    std::map<Link,int> index;
    for (auto [point,sector] : cells)
    {
        index.emplace(point,int(nodes.size()));
        nodes.push_back({point,sector});
    }
    std::set<DetailEdge> walls, drops;
    std::vector<Event> events;
    auto addEvent = [&](Link cell,int angle,const Linedef& line)
    {
        if (auto at = index.find(cell); at != index.end())
            events.push_back({at->second,angle,line.args[0],line.args[3],line.special == map.actions.exit});
    };
    for (const auto& line : map.lines)
    {
        const auto a = map.vertices[line.v1], b = map.vertices[line.v2];
        if (a.x != b.x && a.y != b.y) continue; // The Obsidian adapter removes clipped walk cells.
        Link p{std::min(a.x,b.x)/Unit,std::min(a.y,b.y)/Unit};
        const Link q{std::max(a.x,b.x)/Unit,std::max(a.y,b.y)/Unit};
        const int dx = int(p.first != q.first), dy = int(p.second != q.second);
        const bool horizontal = dx != 0;
        const bool frontPositive = horizontal ? a.x > b.x : a.y < b.y;
        const bool use = line.playerUse && (line.special == map.actions.openDoor || line.special == map.actions.lockedDoor ||
            line.special == map.actions.lowerBarrier || line.special == map.actions.exit) && !optionalTags.contains(line.args[0]);
        for (; p != q; p = {p.first+dx,p.second+dy})
        {
            if (line.blocking) walls.emplace(p,Link{p.first+dx,p.second+dy});
            if (line.drop) drops.emplace(p,Link{p.first+dx,p.second+dy});
            if (!use) continue;
            const Link negative{p.first-dy,p.second-dx};
            const int angle = horizontal ? 90 : 0;
            addEvent(frontPositive ? p : negative,frontPositive ? angle+180 : angle,line);
            if (line.useBack) addEvent(frontPositive ? negative : p,frontPositive ? angle : angle+180,line);
        }
    }
    for (auto& node : nodes)
        for (size_t d = 0; d < Steps.size(); ++d)
        {
            const auto [dx,dy] = Steps[d];
            const Link next{node.point.first+dx,node.point.second+dy};
            const auto n = index.find(next);
            if (n == index.end()) continue;
            const Link edge{std::max(node.point.first,next.first),std::max(node.point.second,next.second)};
            const DetailEdge boundary{edge,{edge.first+std::abs(dy),edge.second+std::abs(dx)}};
            if (walls.contains(boundary) || (drops.contains(boundary) &&
                map.sectors[nodes[n->second].sector].floor > map.sectors[node.sector].floor)) continue;
            node.next[d] = n->second;
        }
    for (auto it = std::next(map.things.begin()); it != map.things.end(); ++it)
    {
        if (it->population) continue;
        const auto binding = std::find_if(map.keys.begin(),map.keys.end(),[&](const KeyMaterial& key) { return key.thing == it->type; });
        Require(binding != map.keys.end(),"Replay found a key without a binding.");
        events.push_back({index.at(Cell({it->x,it->y})),-1,binding->lock,0,false});
    }
    if (secrets)
        for (auto [sector,point] : level.quest.rewards)
            events.push_back({index.at(Cell(point)),-2,sector,0,false});
    const auto& spawn = map.things.front();
    int at = index.at(Cell({spawn.x,spawn.y})), walked = 0;
    std::set<int> opened, keys, found;
    std::vector<WalkStep> replay;
    const auto position = [&](int id)
    {
        const auto [x,y] = nodes[id].point;
        return Vertex{x*Unit+Unit/2,y*Unit+Unit/2};
    };
    auto distances = [&](int start,const std::set<int>& tags,const std::vector<int>& blocked,std::vector<int>* back = nullptr)
    {
        std::vector<int> cost(nodes.size(),-1);
        std::queue<int> pending;
        cost[start] = 0;
        pending.push(start);
        while (!pending.empty())
        {
            const int here = pending.front();
            pending.pop();
            for (int next : nodes[here].next)
            {
                if (next < 0 || cost[next] >= 0) continue;
                const int id = nodes[next].sector;
                const auto& sector = map.sectors[id];
                if ((sector.closedDoor || sector.raisedBarrier) && !tags.contains(sector.tag)) continue;
                if (std::find(blocked.begin(),blocked.end(),id) != blocked.end()) continue;
                cost[next] = cost[here]+1;
                if (back) (*back)[next] = here;
                pending.push(next);
            }
        }
        return cost;
    };
    const std::vector<int> clear;
    for (size_t turn = 0; turn <= map.sectors.size()+map.things.size(); ++turn)
    {
        std::vector<int> back(nodes.size(),-1);
        const auto cost = distances(at,opened,clear,&back);
        const Event* choice = nullptr;
        if (probeLock)
            for (const auto& event : events)
                if (event.lock && cost[event.at] >= 0 && (!choice || cost[event.at] < cost[choice->at]))
                    choice = &event;
        const bool lockedProbe = probeLock && choice;
        probeLock = false;
        if (!lockedProbe)
            for (const auto& event : events)
            {
                if (cost[event.at] < 0 || (event.lock && !keys.contains(event.lock)) ||
                    (event.exit && secrets && found.size() != level.quest.rewards.size()) ||
                    (!event.exit && (event.angle == -2 ? found.contains(event.tag) :
                        event.angle < 0 ? keys.contains(event.tag) : opened.contains(event.tag)))) continue;
                if (!choice || (event.exit != choice->exit ? event.exit : cost[event.at] < cost[choice->at]))
                    choice = &event;
            }
        Require(choice,"No legal walking route to the next progression action.");
        std::vector<int> path;
        for (int step = choice->at; step != at; step = back[step]) path.push_back(step);
        walked += int(path.size())*Unit;
        for (auto it = path.rbegin(); it != path.rend(); ++it) replay.push_back({position(*it),-1});
        at = choice->at;
        if (lockedProbe)
        {
            replay.push_back({position(at),choice->angle+360});
            continue;
        }
        if (choice->angle == -2) found.insert(choice->tag);
        else if (choice->angle < 0) keys.insert(choice->tag);
        else replay.push_back({position(at),choice->angle});
        if (choice->exit)
        {
            if (report)
            {
                report->mainDistance = walked;
                std::set<int> tags;
                for (const auto& sector : map.sectors)
                    if (sector.closedDoor || sector.raisedBarrier) tags.insert(sector.tag);
                const auto all = distances(index.at(Cell({spawn.x,spawn.y})),tags,clear);
                report->optionalDistance = 0;
                for (const auto& [sector,point] : level.quest.rewards)
                    report->optionalDistance += Unit*all.at(index.at(Cell(point)));
                if (!level.quest.shortcutGates.empty())
                {
                    const auto [source,target] = level.quest.returnRooms;
                    auto center = [&](int id)
                    {
                        std::vector<int> choices;
                        for (int i = 0; i < int(nodes.size()); ++i)
                            if (nodes[i].sector == id) choices.push_back(i);
                        Require(!choices.empty(),"Return room has no walking cells.");
                        return choices[choices.size()/2];
                    };
                    const int from = center(source), to = center(target);
                    const int before = distances(from,opened,level.quest.shortcutGates)[to];
                    const int after = distances(from,opened,clear)[to];
                    report->savings = before >= 0 && after >= 0 ? Unit*std::max(0,before-after) : 0;
                    report->reused = int(report->savings > 0);
                }
            }
            return replay;
        }
        if (choice->angle >= 0) opened.insert(choice->tag);
    }
    throw std::runtime_error("Walking route exceeded the action budget.");
}

QuestReport ValidateQuest(const LevelPlan& plan,const GeneratedLevel& level)
{
    Require(plan.quest && plan.gate && level.topology.links == plan.topology.links,"Quest plan differs from realized links.");
    const auto& quest = *plan.quest;
    const auto& map = level.map;
    ValidateLevelMap(map);
    Require(level.quest.gates.size() == quest.thresholds.size() && level.quest.goals.size() == quest.objectives.size(),
        "Quest placement is incomplete.");
    auto owner = [&](Vertex p) { return level.designCells.at(Cell(p)); };
    const int exit = owner(level.exitApproach);
    const int start = owner({map.things.front().x,map.things.front().y});
    Require(exit == plan.topology.exitRoom && start == 0,"Quest starts or ends outside the intended sector.");
    std::vector<int> gates(map.sectors.size(),-1), areas(map.sectors.size());
    std::vector<std::vector<int>> nav(map.sectors.size());
    std::map<int,std::set<int>> uses;
    std::set<int> dropLandings;
    std::map<int,int> remoteGoals;
    for (const auto& [cell,sector] : level.designCells) ++areas.at(sector);
    for (int id = 0; id < int(quest.thresholds.size()); ++id)
    {
        const int at = level.quest.gates[id];
        Require(at >= 0 && at < int(map.sectors.size()) && gates[at] < 0,"Missing or shared quest mechanism.");
        gates[at] = id;
        const auto& gate = quest.thresholds[id];
        const auto link = std::find(plan.topology.links.begin(),plan.topology.links.end(),gate.link);
        Require(link != plan.topology.links.end(),"Quest threshold references an absent route.");
        const auto& chain = level.transitions.at(size_t(link-plan.topology.links.begin())).chain;
        Require(std::find(chain.begin(),chain.end(),at) != chain.end() &&
            (gate.kind == Mechanism::Door ? map.sectors[at].closedDoor : map.sectors[at].raisedBarrier),
            "Quest threshold is on the wrong route or uses the wrong mechanism.");
    }
    int exitActions = 0;
    for (const auto& line : map.lines)
    {
        const int front = map.sides[line.front].sector;
        const int back = line.back < 0 ? -1 : map.sides[line.back].sector;
        if (line.special == map.actions.exit && front == exit) ++exitActions;
        if (!line.blocking && back >= 0)
        {
            if (!line.drop || map.sectors[front].floor > map.sectors[back].floor) nav[front].push_back(back);
            if (!line.drop || map.sectors[back].floor > map.sectors[front].floor) nav[back].push_back(front);
            if (line.drop)
                dropLandings.insert(map.sectors[front].floor > map.sectors[back].floor ? back : front);
        }
        if (line.special != map.actions.openDoor && line.special != map.actions.lockedDoor &&
            line.special != map.actions.lowerBarrier) continue;
        if (back < 0)
        {
            const int goal = line.args[0]-700;
            Require(goal >= 0 && goal < int(quest.objectives.size()) &&
                quest.objectives[goal].kind == ObjectiveKind::Switch && quest.objectives[goal].room == front &&
                remoteGoals.emplace(goal,line.special).second,"Switch does not match a quest objective.");
            const auto point = level.quest.goals[goal];
            const auto a = map.vertices[line.v1], b = map.vertices[line.v2];
            Require(a.y == b.y && a.y == point.y+Unit/2 &&
                std::min(a.x,b.x) < point.x && point.x < std::max(a.x,b.x),"Quest switch is outside use range.");
        }
        else
        {
            const int at = gates[front] >= 0 ? front : back;
            Require(gates[at] >= 0 && line.args[0] == map.sectors[at].tag,"Local trigger targets a different threshold.");
            const auto& threshold = quest.thresholds[gates[at]];
            const int objective = threshold.requirement;
            const int key = objective < 0 ? 0 : map.keys.at(quest.objectives[objective].token).lock;
            const int action = key ? map.actions.lockedDoor :
                threshold.kind == Mechanism::Door ? map.actions.openDoor : map.actions.lowerBarrier;
            Require(line.special == action && line.args[3] == key,"Native lock differs from the intended dependency.");
            uses[at].insert(at == front ? back : front);
        }
    }
    Require(exitActions == 1,"Quest exit action is missing.");
    for (int id = 0; id < int(quest.objectives.size()); ++id)
    {
        const auto& goal = quest.objectives[id];
        const auto point = level.quest.goals[id];
        Require(owner(point) == goal.room,"Quest objective is outside its room.");
        if (goal.kind == ObjectiveKind::Switch)
            Require(remoteGoals.contains(id),"Quest switch was not emitted.");
        else
            Require(std::any_of(map.things.begin()+1,map.things.end(),[&](const auto& thing) {
                return !thing.population && thing.x == point.x && thing.y == point.y && thing.type == map.keys.at(goal.token).thing;
            }),"Quest key was not emitted at its planned position.");
    }
    for (int id = 0; id < int(quest.thresholds.size()); ++id)
    {
        const auto& gate = quest.thresholds[id];
        const int at = level.quest.gates[id], goal = gate.requirement;
        if (goal >= 0 && quest.objectives[goal].kind == ObjectiveKind::Switch)
            Require(map.sectors[at].tag == 700+goal && remoteGoals.at(goal) ==
                (gate.kind == Mechanism::Door ? map.actions.openDoor : map.actions.lowerBarrier),
                "Quest switch does not control its planned mechanism.");
        else Require(uses[at].size() == 2,"Local threshold cannot be opened from both sides.");
    }

    constexpr int Unreachable = std::numeric_limits<int>::max();
    auto distances = [&](int root,uint32_t open)
    {
        std::vector<int> distance(map.sectors.size(),Unreachable);
        std::priority_queue<Link,std::vector<Link>,std::greater<Link>> pending;
        distance[root] = 0;
        pending.emplace(0,root);
        while (!pending.empty())
        {
            const auto [cost,at] = pending.top();
            pending.pop();
            if (cost != distance[at]) continue;
            for (int next : nav[at])
            {
                if (gates[next] >= 0 && !(open & (uint32_t{1} << gates[next]))) continue;
                const int nextCost = cost+Unit*std::max(1,(areas[at]+areas[next])/4);
                if (nextCost >= distance[next]) continue;
                distance[next] = nextCost;
                pending.emplace(nextCost,next);
            }
        }
        return distance;
    };
    Require(dropLandings.size() == quest.drops.size(),"Directed route has no corresponding drop geometry.");
    for (int landing : dropLandings)
        Require(distances(landing,0)[start] != Unreachable,
            "One-way descent cannot return to the start with all transformations closed.");
    struct State { uint32_t goals = 0, gates = 0; };
    auto explore = [&](int withheld,bool optional)
    {
        State state;
        for (;;)
        {
            const auto before = state;
            const auto reached = distances(start,state.gates);
            for (int i = 0; i < int(quest.objectives.size()); ++i)
                if (i != withheld && (optional || !quest.objectives[i].optional) &&
                    (state.goals & quest.objectives[i].prerequisites) == quest.objectives[i].prerequisites &&
                    reached[quest.objectives[i].room] != Unreachable)
                    state.goals |= uint32_t{1} << i;
            for (int i = 0; i < int(quest.thresholds.size()); ++i)
            {
                const auto& gate = quest.thresholds[i];
                const int req = gate.requirement;
                if ((!optional && gate.secretRoom >= 0) || (req >= 0 && !(state.goals & (uint32_t{1} << req)))) continue;
                const int place = level.quest.gates[i];
                if ((req >= 0 && quest.objectives[req].kind == ObjectiveKind::Switch) ||
                    std::any_of(uses[place].begin(),uses[place].end(),[&](int from) { return reached[from] != Unreachable; }))
                    state.gates |= uint32_t{1} << i;
            }
            if (before.goals == state.goals && before.gates == state.gates) return state;
        }
    };
    // Persistent actions, reciprocal doors and drops with a permanent return
    // permit a maximal closure for each set of available objectives.
    // A closure is maximal for each allowed set, so withholding any required
    // token proves that no order of the other actions can produce an early exit.
    const auto main = explore(-1,false), full = explore(-1,true);
    const auto final = distances(start,main.gates), complete = distances(start,full.gates);
    Require(final[exit] != Unreachable,"Quest has a circular dependency, inaccessible key, or blocked exit.");
    QuestReport report;
    report.decisions = int(dropLandings.size());
    report.mainDistance = final[exit];
    for (int id = 0; id < int(quest.objectives.size()); ++id)
    {
        const auto& objective = quest.objectives[id];
        Require(full.goals & (uint32_t{1}<<id),"Quest objective is unreachable.");
        if (objective.optional) { ++report.decisions; continue; }
        const auto withheld = explore(id,true);
        const auto limited = distances(start,withheld.gates);
        Require(limited[exit] == Unreachable,
            "Exit can be reached before all mandatory objectives.");
        for (const auto& later : quest.objectives)
            if (later.prerequisites & (uint32_t{1}<<id))
                Require(limited[later.room] == Unreachable,"Geometry bypasses an objective dependency.");
        report.mainDistance = std::max(report.mainDistance,final[objective.room]+distances(objective.room,main.gates)[exit]);
    }
    for (auto [room,style] : quest.secrets)
    {
        Require(map.sectors[room].secret && complete[room] != Unreachable && final[room] == Unreachable &&
            std::any_of(level.quest.rewards.begin(),level.quest.rewards.end(),[&](const auto& reward) {
                return reward.first == room && owner(reward.second) == room;
            }),"Secret is unreachable, exposed, or missing a reward reservation.");
        report.optionalDistance += complete[room];
        ++report.secrets;
        ++report.decisions;
    }
    Require(size_t(std::count_if(map.sectors.begin(),map.sectors.end(),[](const auto& sector) { return sector.secret; })) ==
        quest.secrets.size(),"Unexpected secret sector.");
    uint32_t withoutShortcut = main.gates;
    for (int i = 0; i < int(quest.thresholds.size()); ++i)
    {
        const auto& edge = quest.thresholds[i].link;
        if (edge == Pair(plan.gate->hub,plan.gate->objective)) withoutShortcut &= ~(uint32_t{1} << i);
        if (std::find(nav[plan.gate->hub].begin(),nav[plan.gate->hub].end(),level.quest.gates[i]) !=
            nav[plan.gate->hub].end()) ++report.visible;
        report.structure = StageSeed(report.structure,RandomStage::Planning,
            uint64_t((edge.first*32+edge.second)*32+quest.thresholds[i].requirement+1));
    }
    for (const auto& objective : quest.objectives)
        report.structure = StageSeed(report.structure,RandomStage::Planning,
            uint64_t(objective.room*16+(objective.token+1)*2+int(objective.kind)));
    const int old = distances(plan.gate->objective,withoutShortcut)[plan.gate->hub];
    const int now = distances(plan.gate->objective,main.gates)[plan.gate->hub];
    if (old != Unreachable && old > now) { report.savings = old-now; report.reused = 1; ++report.decisions; }
    return report;
}

GeneratedLevel GenerateQuest(const RoomProfile& profile,const LevelOptions& input,const DirectorOptions& director,
    const QuestOptions& settings,uint64_t seed,QuestReport* report)
{
    auto options = input;
    options.recipeVersion = 2;
    ValidateQuestOptions(options,settings);
    Require(size_t(settings.keys) <= profile.keys.size(),"Game profile lacks the requested key bindings.");
    const int attempts = std::clamp(director.candidates,1,8);
    GeneratedLevel best;
    QuestReport selected;
    int valid = 0, rejected = 0, sightlineRetries = 0;
    std::string reason;
    int bestScore = std::numeric_limits<int>::min();
    for (int attempt = 0; attempt < attempts; ++attempt)
    {
        const auto candidate = StageSeed(seed,RandomStage::Attempt,125+unsigned(attempt));
        try
        {
            auto plan = PlanQuest(options,director,settings,candidate);
            auto realize = [&] { return RealizeLevelPlan(profile,options,candidate,plan); };
            GeneratedLevel level;
            try { level = realize(); }
            catch (const std::runtime_error&)
            {
                if (plan.spatial.sightlines.empty()) throw;
                ++sightlineRetries;
                plan.spatial.sightlines.clear();
                level = realize();
            }
            auto checked = ValidateQuest(plan,level);
            PlanProgressionWalk(level,&checked);
            ++valid;
            const int score = checked.savings*settings.reuse/100 + checked.decisions*Unit +
                checked.visible*settings.foreshadow - checked.mainDistance/20;
            if (score > bestScore)
            {
                bestScore = score;
                best = std::move(level);
                selected = checked;
            }
        }
        catch (const std::runtime_error& error) { ++rejected; reason = error.what(); }
    }
    if (!valid) throw std::runtime_error("Quest rejected all candidates: "+reason);
    selected.candidates = valid;
    selected.rejected = rejected;
    selected.sightlineRetries = sightlineRetries;
    selected.rejection = std::move(reason);
    if (report) *report = std::move(selected);
    return best;
}
}
