// SPDX-License-Identifier: GPL-3.0-or-later
#include "proc_map.h"
#include "proc_rng.h"
#include "obsidian/geometry.h"
#include <algorithm>
#include <charconv>
#include <limits>
#include <locale>
#include <map>
#include <set>
#include <sstream>
#include <stdexcept>

namespace BloomProc
{
namespace
{
void Require(bool ok, const char* message)
{
    if (!ok) throw std::runtime_error(message);
}
bool Identifier(const std::string& name)
{
    if (name.empty() || name.size() > 8) return false;
    for (char c : name)
        if (!((c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_')) return false;
    return true;
}
void U32(std::vector<uint8_t>& out, uint32_t value)
{
    for (int i = 0; i < 4; ++i) out.push_back(uint8_t(value >> (8 * i)));
}

// Sweep horizontal strips. Vertical walls must transition between exactly the
// owners named by their sides, including the void. This also handles holes.
void ValidatePlanarGeometry(const Map& map)
{
    struct Row
    {
        std::vector<int> start, end, horizontal;
    };
    std::map<int,Row> rows;
    std::vector<bool> referenced(map.vertices.size()), area(map.sectors.size());
    const auto& spawn = map.things.front();
    const auto nav = map.navigation;
    std::map<int,int> active;
    auto owners = [&](int id)
    {
        const auto& line = map.lines[id];
        const int front = map.sides[line.front].sector;
        const int back = line.back < 0 ? -1 : map.sides[line.back].sector;
        const auto& a = map.vertices[line.v1];
        const auto& b = map.vertices[line.v2];
        return (a.x == b.x ? a.y < b.y : a.x < b.x) ? std::pair{back,front} : std::pair{front,back};
    };
    int spawnSector = -1;
    std::set<int> footprint;
    int covered = 0;
    for (int i = 0; i < int(map.lines.size()); ++i)
    {
        const auto& line = map.lines[i];
        referenced[line.v1] = referenced[line.v2] = true;
        const auto& a = map.vertices[line.v1];
        const auto& b = map.vertices[line.v2];
        const auto [loX,hiX] = std::minmax(a.x,b.x);
        const auto [loY,hiY] = std::minmax(a.y,b.y);
        if (line.blocking)
            Require(loX >= spawn.x+nav.radius || hiX <= spawn.x-nav.radius ||
                loY >= spawn.y+nav.radius || hiY <= spawn.y-nav.radius, "Player start intersects a wall.");
        if (a.y == b.y) rows[a.y].horizontal.push_back(i);
        else { rows[loY].start.push_back(i); rows[hiY].end.push_back(i); }
    }
    for (auto row = rows.begin(); row != rows.end(); ++row)
    {
        const int y = row->first;
        auto& [start,end,horizontal] = row->second;
        auto xSpan = [&](int id)
        {
            const auto& l = map.lines[id];
            return std::minmax(map.vertices[l.v1].x,map.vertices[l.v2].x);
        };
        auto ownerAt = [&](int twiceX)
        {
            const auto it = active.upper_bound(twiceX/2 - (twiceX < 0 && twiceX%2));
            return it == active.begin() ? -1 : owners(std::prev(it)->second).second;
        };
        std::sort(horizontal.begin(),horizontal.end(),[&](int a,int b) { return xSpan(a) < xSpan(b); });
        int right = -24001;
        for (int id : horizontal)
        {
            const auto [lo,hi] = xSpan(id);
            Require(lo >= right, "Overlapping horizontal linedefs.");
            right = hi;
            const auto cross = active.upper_bound(lo);
            Require(cross == active.end() || cross->first >= hi, "Crossing linedefs or unwelded seam.");
            for (int x : {lo,hi})
                if (const auto at = active.find(x); at != active.end())
                {
                    const auto& vertical = map.lines[at->second];
                    Require(std::max(map.vertices[vertical.v1].y,map.vertices[vertical.v2].y) == y,
                        "Unsplit T-junction.");
                }
            Require(ownerAt(lo+hi) == owners(id).second, "Invalid sector ownership below seam.");
        }
        for (int id : end) active.erase(map.vertices[map.lines[id].v1].x);
        for (int id : start)
            Require(active.emplace(map.vertices[map.lines[id].v1].x,id).second, "Overlapping vertical linedefs.");
        for (int id : horizontal)
        {
            const auto [lo,hi] = xSpan(id);
            const auto cross = active.upper_bound(lo);
            Require(cross == active.end() || cross->first >= hi, "Crossing linedefs or unwelded seam.");
            for (int x : {lo,hi})
                if (const auto at = active.find(x); at != active.end())
                {
                    const auto& vertical = map.lines[at->second];
                    Require(std::min(map.vertices[vertical.v1].y,map.vertices[vertical.v2].y) == y,
                        "Unsplit T-junction.");
                }
            Require(ownerAt(lo+hi) == owners(id).first, "Invalid sector ownership above seam.");
        }
        const auto next = std::next(row);
        if (next == rows.end()) break;
        const int upper = next->first;
        const int overlap = std::min(spawn.y+nav.radius,upper)-std::max(spawn.y-nav.radius,y);
        if (overlap > 0) covered += overlap;
        int owner = -1, left = -24001;
        for (const auto& [x,id] : active)
        {
            const auto [west,east] = owners(id);
            Require(owner == west, "Sector interiors overlap or have an open boundary.");
            if (owner >= 0) area[owner] = true;
            if (overlap > 0 && left < spawn.x+nav.radius && x > spawn.x-nav.radius) footprint.insert(owner);
            if (y <= spawn.y && spawn.y < upper && left <= spawn.x && spawn.x < x) spawnSector = owner;
            left = x;
            owner = east;
        }
        Require(owner == -1, "Sector has an unbounded interior.");
        if (overlap > 0 && left < spawn.x+nav.radius) footprint.insert(-1);
    }
    Require(active.empty() && std::all_of(area.begin(),area.end(),[](bool present) { return present; }) &&
        std::all_of(referenced.begin(),referenced.end(),[](bool present) { return present; }),
        "Empty sector or orphaned vertex.");
    Require(spawnSector >= 0 && covered == 2*nav.radius && !footprint.contains(-1),
        "Player start lies outside the map.");
    const int floor = map.sectors[spawnSector].floor;
    for (int id : footprint)
        Require(!map.sectors[id].closedDoor && !map.sectors[id].raisedBarrier &&
            map.sectors[id].floor <= floor && map.sectors[id].ceiling-floor >= nav.height,
            "Player start lacks vertical clearance.");
}

void ValidatePolicies(const Map& map)
{
    const auto& n = map.navigation;
    const auto& a = map.actions;
    Require(n.radius >= 1 && n.radius <= 96 && n.height >= 1 && n.height <= n.minClearance &&
        n.minClearance <= 4096 && n.maxStep >= 1 && n.maxStep <= 192 &&
        a.playerStart > 0 && a.exit > 0 && a.lift > 0 && a.exit != a.lift &&
        a.openDoor > 0 && a.openDoor != a.exit && a.openDoor != a.lift && a.doorSpeed > 0,
        "Invalid player or action profile.");
}
}

uint64_t ParseSeed(const std::string& text)
{
    uint64_t result = 0;
    const auto parsed = std::from_chars(text.data(), text.data() + text.size(), result);
    Require(!text.empty() && parsed.ec == std::errc() && parsed.ptr == text.data() + text.size(),
        "Seed must be an unsigned decimal 64-bit integer.");
    return result;
}

Map GenerateRoom(const RoomProfile& p, uint64_t seed)
{
    Require(p.width >= 128 && p.width <= 4096 && p.depth >= 128 && p.depth <= 4096 &&
        p.height >= 64 && p.height <= 4096, "Room dimensions outside prototype limits.");
    Map m;
    m.navigation = p.navigation;
    m.actions = p.actions;
    // Clockwise: the sector is on the right (front) of every linedef.
    m.vertices = {{0, 0}, {0, p.depth}, {p.width, p.depth}, {p.width, 0}};
    m.sectors.push_back({0, p.height, 176 + int(NextProceduralRandom(seed) % 5) * 8, p.floor, p.ceiling});
    for (int i = 0; i < 4; ++i)
    {
        m.lines.push_back({i, (i + 1) % 4, i, i == 1 ? p.actions.exit : 0, i == 1});
        m.sides.push_back({0, i == 1 ? p.exitSwitch : p.wall});
    }
    m.things.push_back({p.width / 2, p.depth / 2, 90, p.actions.playerStart});
    ValidateRoom(m);
    return m;
}

void ValidateRoom(const Map& m)
{
    ValidatePolicies(m);
    // Validate a single, simple orthogonal boundary with one sector and one spawn.
    Require(m.vertices.size() >= 4 && m.vertices.size() <= 256 && m.lines.size() == m.vertices.size() &&
        m.sides.size() == m.vertices.size() && m.sectors.size() == 1 && m.things.size() == 1,
        "Expected a single bounded room.");
    const int count = int(m.vertices.size());
    const auto& sector = m.sectors[0];
    Require(sector.floor >= -4096 && sector.ceiling <= 4096 && int64_t(sector.ceiling) - sector.floor >= m.navigation.height,
        "Invalid sector headroom.");
    Require(sector.light >= 0 && sector.light <= 255, "Invalid sector light level.");
    Require(Identifier(sector.floorTexture) && Identifier(sector.ceilingTexture), "Invalid flat name.");
    std::set<std::pair<int,int>> coordinates;
    for (const auto& v : m.vertices)
        Require(v.x >= -4096 && v.x <= 4096 && v.y >= -4096 && v.y <= 4096 &&
            coordinates.emplace(v.x,v.y).second, "Invalid or duplicate room vertex.");
    const auto& spawn = m.things[0];
    Require(spawn.type == m.actions.playerStart && spawn.angle >= 0 && spawn.angle < 360 &&
        spawn.x >= -4096 && spawn.x <= 4096 && spawn.y >= -4096 && spawn.y <= 4096,
        "Invalid player start.");
    int exits = 0;
    for (int i = 0; i < count; ++i)
    {
        const auto& l = m.lines[i];
        Require(l.v1 == i && l.v2 == (i + 1) % count && l.front == i && l.back == -1 && l.blocking,
            "Broken room boundary or sidedef index.");
        Require(m.sides[i].sector == 0 && Identifier(m.sides[i].middle), "Invalid sidedef.");
        const auto& a = m.vertices[l.v1];
        const auto& b = m.vertices[l.v2];
        Require((a.x == b.x) != (a.y == b.y), "Room walls must be nonzero and orthogonal.");
        Require((l.special == 0 && !l.playerUse) || (l.special == m.actions.exit && l.playerUse), "Unsupported line special.");
        if (l.special == m.actions.exit) ++exits;
    }
    Require(exits == 1, "Room requires exactly one usable exit.");
    ValidatePlanarGeometry(m);
}

void ValidateLevelMap(const Map& m)
{
    ValidatePolicies(m);
    Require(m.sectors.size() >= 2 && m.sectors.size() <= GeometryLimits::sectors && !m.things.empty() &&
        m.things.size() <= 1+m.keys.size()+(m.populationActivation ? 512 : 0) &&
        !m.vertices.empty() && m.vertices.size() <= GeometryLimits::vertices && m.lines.size() <= GeometryLimits::lines &&
        m.sides.size() <= 2*GeometryLimits::lines, "Multisector map exceeds format bounds.");
    std::set<std::pair<int,int>> coordinates, edges;
    std::set<int> tags, doorTags, barrierTags, doorActions, barrierActions;
    std::set<int> activationTags, dormantTags;
    std::set<int> patrolPoints, patrolTargets;
    std::vector<int> doorCeilings(m.sectors.size(),4096);
    std::vector<std::set<int>> doorNeighbors(m.sectors.size());
    for (const auto& v : m.vertices)
        Require(v.x >= -24000 && v.x <= 24000 && v.y >= -24000 && v.y <= 24000 &&
            coordinates.emplace(v.x, v.y).second, "Invalid or duplicate vertex.");
    for (const auto& s : m.sectors)
    {
        Require(!(s.closedDoor && s.raisedBarrier),"Sector has incompatible transformations.");
        auto& triggers = s.closedDoor ? doorTags : s.raisedBarrier ? barrierTags : tags;
        Require(int64_t(s.ceiling) - s.floor >= m.navigation.height && s.floor >= -4096 && s.ceiling <= 4096 &&
            s.light >= 0 && s.light <= 255 && Identifier(s.floorTexture) && Identifier(s.ceilingTexture) &&
            (s.tag == 0 ? !s.closedDoor && !s.raisedBarrier : s.tag > 0 && s.tag <= 32767 &&
                (triggers.insert(s.tag).second || s.closedDoor || s.raisedBarrier)),
            "Invalid or uneven sector.");
    }
    for (int tag : doorTags) Require(!tags.contains(tag) && !barrierTags.contains(tag),"Door tag overlaps another action.");
    for (int tag : barrierTags) Require(!tags.contains(tag),"Barrier tag overlaps another action.");
    std::vector<bool> used(m.sides.size());
    std::map<std::pair<int,int>, int> balance;
    int exits = 0;
    auto side = [&](int index, int from, int to, bool open)
    {
        Require(index >= 0 && size_t(index) < m.sides.size() && !used[index], "Invalid sidedef reference.");
        used[index] = true;
        const auto& s = m.sides[index];
        Require(s.sector >= 0 && size_t(s.sector) < m.sectors.size() &&
            (open ? s.middle == "-" : Identifier(s.middle)) &&
            (s.upper.empty() || Identifier(s.upper)) && (s.lower.empty() || Identifier(s.lower)),
            "Invalid sidedef sector or material.");
        ++balance[{s.sector, from}];
        --balance[{s.sector, to}];
        return s.sector;
    };
    for (const auto& l : m.lines)
    {
        Require(l.v1 >= 0 && l.v2 >= 0 && size_t(l.v1) < m.vertices.size() &&
            size_t(l.v2) < m.vertices.size() && edges.emplace(std::minmax(l.v1, l.v2)).second,
            "Invalid or duplicate linedef.");
        const auto& a = m.vertices[l.v1];
        const auto& b = m.vertices[l.v2];
        Require((a.x == b.x) != (a.y == b.y) ||
            (m.diagonalArchitecture && a.x != b.x && a.y != b.y && l.back < 0 && !l.special), "Degenerate or unsupported linedef.");
        const int front = side(l.front, l.v1, l.v2, !l.blocking || l.visual);
        Require(!l.drop || (!l.blocking && l.back >= 0),"Invalid drop boundary.");
        if (l.back >= 0)
        {
            const int back = side(l.back, l.v2, l.v1, !l.blocking || l.visual);
            Require(back != front, "Linedef joins a sector to itself.");
            const auto& aSector = m.sectors[front];
            const auto& bSector = m.sectors[back];
            for (auto [door,neighbor] : {std::pair{front,back},std::pair{back,front}})
                if (m.sectors[door].closedDoor || m.sectors[door].raisedBarrier)
                {
                    const bool barrier = m.sectors[door].raisedBarrier;
                    Require(!m.sectors[neighbor].closedDoor && !m.sectors[neighbor].raisedBarrier && !l.blocking && !l.visual &&
                        !(barrier ? m.sides[l.front].lower : m.sides[l.front].upper).empty() &&
                        !(barrier ? m.sides[l.back].lower : m.sides[l.back].upper).empty() &&
                        (!barrier || m.sectors[door].floor == m.sectors[neighbor].floor),
                        "Invalid door portal or missing door faces.");
                    doorNeighbors[door].insert(neighbor);
                    doorCeilings[door] = std::min(doorCeilings[door],m.sectors[neighbor].ceiling);
                }
            const int opening = std::min(aSector.ceiling,bSector.ceiling)-std::max(aSector.floor,bSector.floor);
            if (l.visual)
                Require(l.blocking && l.special == 0 && opening >= 32,
                    "Invalid visual opening.");
            if (!l.blocking)
                Require(opening >= m.navigation.minClearance &&
                    (l.special == m.actions.lift || (!l.drop && std::abs(aSector.floor-bSector.floor) <= m.navigation.maxStep) ||
                        (l.drop && m.noJump && l.special == 0 && std::abs(aSector.floor-bSector.floor) > m.navigation.maxStep)),
                    "Final navigation clearance or step height is invalid.");
        }
        else Require(l.back == -1 && l.blocking && !l.visual, "Open exterior wall.");
        const bool lift = l.special == m.actions.lift && l.playerUse && l.useBack && l.repeat &&
            l.back >= 0 && !l.blocking && tags.contains(l.args[0]) && l.args[1] > 0 && l.args[2] > 0 && l.args[3] == 0;
        const bool use = l.playerUse && l.args[1] == m.actions.doorSpeed && l.args[2] == 0 && l.args[4] == 0;
        const bool local = l.back >= 0 && l.useBack && l.repeat && !l.blocking &&
            (m.sectors[m.sides[l.front].sector].tag == l.args[0] || m.sectors[m.sides[l.back].sector].tag == l.args[0]);
        const bool remote = l.back == -1 && !l.useBack && !l.repeat;
        const bool locked = l.special == m.actions.lockedDoor && local &&
            std::any_of(m.keys.begin(),m.keys.end(),[&](const KeyMaterial& key) { return l.args[3] == key.lock; });
        const bool door = use && doorTags.contains(l.args[0]) && (locked ||
            (l.special == m.actions.openDoor && l.args[3] == 0 && (local || remote)));
        const bool barrier = use && l.special == m.actions.lowerBarrier && l.args[3] == 0 &&
            barrierTags.contains(l.args[0]) && (local || remote);
        if (door) doorActions.insert(l.args[0]);
        if (barrier) barrierActions.insert(l.args[0]);
        const bool activation = m.populationActivation > 0 && l.special == m.populationActivation &&
            l.playerCross && !l.playerUse && !l.useBack && !l.repeat && !l.blocking && l.back >= 0 &&
            !l.visual && !l.drop && l.args[0] > 0 && l.args[0] <= 32767 &&
            std::all_of(l.args.begin()+1,l.args.end(),[](int arg) { return arg == 0; });
        if (activation) activationTags.insert(l.args[0]);
        Require(l.playerCross == activation && ((l.special == 0 && !l.playerUse && !l.repeat && !l.useBack) ||
            (l.special == m.actions.exit && l.playerUse && l.back == -1 && !l.repeat && !l.useBack) || lift || door || barrier || activation),
            "Invalid multisector special.");
        exits += l.special == m.actions.exit;
    }
    for (const auto& item : balance) Require(item.second == 0, "Unclosed sector boundary.");
    Require(doorTags == doorActions && barrierTags == barrierActions,"Transformation has no usable action.");
    for (size_t i = 0; i < m.sectors.size(); ++i)
        if (m.sectors[i].closedDoor)
            Require(doorNeighbors[i].size() == 2 && m.sectors[i].ceiling == doorCeilings[i]-4,
                "Door travel does not match native neighboring ceilings.");
        else if (m.sectors[i].raisedBarrier)
            Require(doorNeighbors[i].size() == 2,"Barrier has no two landings.");
    Require(exits == 1 && std::all_of(used.begin(), used.end(), [](bool v) { return v; }),
        "Expected one exit and no orphan sidedefs.");
    const auto& spawn = m.things.front();
    Require(spawn.type == m.actions.playerStart && spawn.angle >= 0 && spawn.angle < 360 &&
        coordinates.size() >= 4 && spawn.x >= -24000 && spawn.x <= 24000 &&
        spawn.y >= -24000 && spawn.y <= 24000, "Invalid player start.");
    std::set<int> placed;
    for (size_t i = 1; i < m.things.size(); ++i)
    {
        const auto& thing = m.things[i];
        Require(thing.x >= -24000 && thing.x <= 24000 && thing.y >= -24000 && thing.y <= 24000 &&
            thing.angle >= 0 && thing.angle < 360,"Invalid actor coordinates.");
        if (thing.population)
        {
            const bool node = m.patrolPoint && thing.type == m.patrolPoint;
            Require(m.populationActivation && thing.type > 0 && thing.skills && thing.skills <= 31 &&
                (thing.dormant || node ? thing.tid > 0 && thing.tid <= 32767 : thing.tid == 0),"Invalid population binding.");
            if (thing.dormant) dormantTags.insert(thing.tid);
            if (node)
            {
                Require(!thing.special && thing.args[0] > 0 && patrolPoints.insert(thing.tid).second,"Invalid patrol point.");
                patrolTargets.insert(thing.args[0]);
            }
            else if (thing.special)
            {
                Require(m.patrolSpecial && thing.special == m.patrolSpecial && thing.args[0] == 0 &&
                    thing.args[1] > 0 && !thing.dormant,"Invalid patrol actor.");
                patrolTargets.insert(thing.args[1]);
            }
        }
        else Require(thing.skills == 31 && !thing.tid && !thing.dormant && !thing.ambush &&
            placed.insert(thing.type).second && std::any_of(m.keys.begin(),m.keys.end(),
                [&](const auto& key) { return key.thing == thing.type && key.lock > 0; }),"Invalid key placement.");
    }
    Require(activationTags == dormantTags,"Population activation has no matching dormant group.");
    Require(std::includes(patrolPoints.begin(),patrolPoints.end(),patrolTargets.begin(),patrolTargets.end()),
        "Patrol links do not resolve to generated nodes.");
    if (m.diagonalArchitecture) Obsidian::ValidateDiagonalMap(m);
    else ValidatePlanarGeometry(m);
}

void SimplifyLevelWalls(Map& map)
{
    std::vector<std::vector<int>> incident(map.vertices.size());
    for (int i = 0; i < int(map.lines.size()); ++i)
    {
        incident[map.lines[i].v1].push_back(i);
        incident[map.lines[i].v2].push_back(i);
    }
    auto sideContinues = [&](int first, int second, int length)
    {
        if (first < 0 || second < 0) return first == second;
        const auto& a = map.sides[first];
        const auto& b = map.sides[second];
        return a.sector == b.sector && a.middle == b.middle && a.upper == b.upper &&
            a.lower == b.lower && b.offsetX == a.offsetX + length;
    };
    std::vector<int> next(map.lines.size(), -1), prev(map.lines.size(), -1);
    for (const auto& atVertex : incident)
    {
        if (atVertex.size() != 2) continue;
        int first = atVertex[0], second = atVertex[1];
        if (map.lines[first].v2 != map.lines[second].v1) std::swap(first, second);
        const auto& a = map.lines[first];
        const auto& b = map.lines[second];
        // Keep portals and all action-bearing lines intact, including their endpoints.
        if (a.v2 != b.v1 || !a.blocking || !b.blocking || a.visual || b.visual || a.special || b.special ||
            a.playerUse || b.playerUse || a.repeat || b.repeat || a.useBack || b.useBack ||
            a.args != b.args) continue;
        const auto& p = map.vertices[a.v1];
        const auto& q = map.vertices[a.v2];
        const auto& r = map.vertices[b.v2];
        const int dx = q.x-p.x, dy = q.y-p.y, ex = r.x-q.x, ey = r.y-q.y;
        if (int64_t(dx)*ey != int64_t(dy)*ex || int64_t(dx)*ex + int64_t(dy)*ey <= 0) continue;
        if (!sideContinues(a.front,b.front,std::abs(dx)+std::abs(dy)) ||
            !sideContinues(b.back,a.back,std::abs(ex)+std::abs(ey))) continue;
        next[first] = second;
        prev[second] = first;
    }
    std::vector<Vertex> vertices;
    std::vector<Sidedef> sides;
    std::vector<Linedef> lines;
    std::vector<int> remap(map.vertices.size(),-1);
    auto vertex = [&](int id)
    {
        if (remap[id] == -1)
        {
            remap[id] = int(vertices.size());
            vertices.push_back(map.vertices[id]);
        }
        return remap[id];
    };
    for (int i = 0; i < int(map.lines.size()); ++i)
    {
        if (prev[i] != -1) continue;
        int end = i;
        while (next[end] != -1) end = next[end];
        auto line = map.lines[i];
        line.v1 = vertex(line.v1);
        line.v2 = vertex(map.lines[end].v2);
        line.front = int(sides.size());
        sides.push_back(map.sides[map.lines[i].front]);
        if (line.back >= 0)
        {
            line.back = int(sides.size());
            sides.push_back(map.sides[map.lines[end].back]);
        }
        lines.push_back(line);
    }
    map.vertices = std::move(vertices);
    map.sides = std::move(sides);
    map.lines = std::move(lines);
}

std::string WriteUDMF(const Map& m, uint64_t seed, int version)
{
    if (m.sectors.size() == 1) ValidateRoom(m);
    else ValidateLevelMap(m);
    std::ostringstream out;
    out.imbue(std::locale::classic());
    out << "// BlooM room v" << version << "; SplitMix64 v1; seed " << seed << "\nnamespace = \"ZDoom\";\n";
    for (const auto& v : m.vertices) out << "vertex { x = " << v.x << "; y = " << v.y << "; }\n";
    for (const auto& s : m.sectors)
    {
        out << "sector { heightfloor = " << (s.raisedBarrier ? s.ceiling : s.floor)
            << "; heightceiling = " << (s.closedDoor ? s.floor : s.ceiling)
            << "; texturefloor = \"" << s.floorTexture << "\"; textureceiling = \"" << s.ceilingTexture
            << "\"; lightlevel = " << s.light << "; ";
        if (s.tag) out << "id = " << s.tag << "; ";
        if (s.secret) out << "special = " << m.actions.secretSpecial << "; ";
        out << "}\n";
    }
    for (const auto& s : m.sides)
    {
        out << "sidedef { sector = " << s.sector << "; texturemiddle = \"" << s.middle << "\"; ";
        if (!s.upper.empty()) out << "texturetop = \"" << s.upper << "\"; ";
        if (!s.lower.empty()) out << "texturebottom = \"" << s.lower << "\"; ";
        if (s.offsetX) out << "offsetx = " << s.offsetX << "; ";
        out << "}\n";
    }
    for (const auto& l : m.lines)
    {
        out << "linedef { v1 = " << l.v1 << "; v2 = " << l.v2 << "; sidefront = " << l.front
            << "; ";
        if (l.back >= 0) out << "sideback = " << l.back << "; twosided = true; ";
        out << "blocking = " << (l.blocking ? "true" : "false") << "; special = " << l.special
            << "; playeruse = " << (l.playerUse ? "true" : "false") << "; ";
        if (l.useBack) out << "playeruseback = true; ";
        if (l.playerCross) out << "playercross = true; ";
        if (l.repeat) out << "repeatspecial = true; ";
        for (size_t i = 0; i < l.args.size(); ++i)
            if (l.args[i]) out << "arg" << i << " = " << l.args[i] << "; ";
        out << "}\n";
    }
    for (const auto& t : m.things)
    {
        out << "thing { x = " << t.x << "; y = " << t.y << "; angle = " << t.angle << "; type = " << t.type
            << "; ";
        for (int skill = 0; skill < 5; ++skill)
            if (t.skills & (1u<<skill)) out << "skill" << skill+1 << " = true; ";
        if (t.tid) out << "id = " << t.tid << "; ";
        if (t.dormant) out << "dormant = true; ";
        if (t.ambush) out << "ambush = true; ";
        if (t.special) out << "special = " << t.special << "; ";
        for (size_t i = 0; i < t.args.size(); ++i)
            if (t.args[i]) out << "arg" << i << " = " << t.args[i] << "; ";
        out << "single = true; }\n";
    }
    return out.str();
}

std::vector<uint8_t> WriteWAD(const Map& m, const RoomProfile& p, uint64_t seed)
{
    return WriteWAD(m,DescribeMap(m,p,seed,m.recipeVersion));
}

MapDescriptor DescribeMap(const Map& map, const RoomProfile& profile, uint64_t seed, int version)
{
    MapDescriptor result{profile.mapName,profile.nextMap,map.sky};
    result.seed = seed;
    result.profileId = profile.id;
    result.recipeVersion = version;
    result.noIntermission = version >= 2;
    result.noJump = map.noJump;
    return result;
}

std::vector<uint8_t> WriteWAD(const Map& m, const MapDescriptor& d)
{
    Require(Identifier(d.name) && Identifier(d.destination) && d.name != d.destination, "Invalid map identity or exit destination.");
    Require((d.sky.empty() || Identifier(d.sky)) && d.sky == m.sky && d.noJump == m.noJump,
        "Map descriptor disagrees with the geometry profile.");
    Require((d.recipeVersion == 1 || d.recipeVersion == 2) && d.recipeVersion == m.recipeVersion &&
        !d.title.empty() && d.title.size() <= 80 &&
        d.title.find_first_of("\"\\\r\n") == std::string::npos, "Invalid procedural map metadata.");
    const auto sky = d.sky.empty() ? std::string{} : " sky1 = \"" + d.sky + "\"\n";
    const std::vector<std::string> names = {d.name, "TEXTMAP", "ENDMAP", "MAPINFO"};
    const std::vector<std::string> data = {"", WriteUDMF(m, d.seed,d.recipeVersion), "",
        "map " + d.name + " \"" + d.title + "\"\n{\n next = \"" + d.destination + "\"\n" + sky +
        (d.noIntermission ? " nointermission\n" : "") + (d.noJump ? " nojump\n nocrouch\n" : "") + "}\n"};
    uint64_t end = 12;
    for (const auto& lump : data) end += lump.size();
    Require(end + names.size() * 16 < uint64_t(std::numeric_limits<int32_t>::max()), "WAD exceeds format limits.");
    std::vector<uint8_t> out = {'P', 'W', 'A', 'D'};
    U32(out, uint32_t(names.size()));
    U32(out, uint32_t(end));
    for (const auto& lump : data) out.insert(out.end(), lump.begin(), lump.end());
    uint32_t offset = 12;
    for (size_t i = 0; i < names.size(); ++i)
    {
        U32(out, offset);
        U32(out, uint32_t(data[i].size()));
        for (size_t j = 0; j < 8; ++j) out.push_back(j < names[i].size() ? uint8_t(names[i][j]) : 0);
        offset += uint32_t(data[i].size());
    }
    return out;
}
}
