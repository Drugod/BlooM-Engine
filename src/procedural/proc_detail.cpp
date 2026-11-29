// SPDX-License-Identifier: GPL-3.0-or-later
// Obsidian's Autodetail_plain_walls and Room_make_windows informed the use
// of uninterrupted wall runs and explicit sight lines. The rules below
// operate on BlooM's own occupancy and navigation constraints.
#include "proc_detail.h"
#include "proc_rng.h"

#include <algorithm>
#include <stdexcept>

namespace BloomProc
{
namespace
{
using Cell = DetailCell;
using Edge = DetailEdge;
using Grid = std::map<Cell,int>;
constexpr std::array<Cell,4> Directions{{{1,0},{0,1},{-1,0},{0,-1}}};

Cell Move(Cell p, Cell d, int distance = 1)
{
    return {p.first+d.first*distance,p.second+d.second*distance};
}

Edge Boundary(Cell p, Cell d)
{
    const Cell corner{p.first+(d.first > 0),p.second+(d.second > 0)};
    return {corner,Move(corner,{std::abs(d.second),std::abs(d.first)})};
}

int Owner(const Grid& cells, Cell point)
{
    const auto it = cells.find(point);
    return it == cells.end() ? -1 : it->second;
}

bool Near(Cell a, Cell b, int range)
{
    return std::max(std::abs(a.first-b.first),std::abs(a.second-b.second)) <= range;
}

struct Rule
{
    DetailKind kind;
    int floor, ceiling, light, length;
    const char* trim;
};

constexpr Rule Inside[] = {
    {DetailKind::Frame,0,-32,12,2,DetailWalls[1]},
    {DetailKind::Beam,0,-24,-16,3,DetailWalls[0]},
    {DetailKind::SteppedCeiling,0,-16,-10,2,DetailWalls[2]},
    {DetailKind::Platform,16,0,8,2,DetailWalls[3]},
    {DetailKind::Molding,8,-8,-6,2,DetailWalls[1]},
};

struct WallSite { Cell cell, outward; };
}

void ValidateDetailOptions(const DetailOptions& o)
{
    auto percent = [](int v) { return v >= 0 && v <= 100; };
    if (o.profile < 0 || o.profile > 3 || !percent(o.frequency) || !percent(o.lighting) ||
        !percent(o.outdoors) || !percent(o.density) || o.sectors < 1 || o.sectors > 1024 ||
        o.vertices < 4 || o.vertices > 32768 || o.lines < 4 || o.lines > 32768)
        throw std::runtime_error("Invalid architectural detail configuration.");
}

ArchitectureDetails ApplyArchitectureDetails(Map& map, const std::vector<std::set<Cell>>& rooms,
    int exitRoom, const std::vector<std::pair<int,int>>& routes, Grid& occupied,
    std::set<Edge>& openings, Cell spawn, Edge exit, const DetailOptions& o, uint64_t seed)
{
    ArchitectureDetails result;
    if (!o.profile) return result;
    result.courtyardRooms.resize(rooms.size());
    auto count = [&](DetailKind kind) { ++result.counts[size_t(kind)]; };
    uint64_t rng = seed ^ 0x144F03EA2177B91CULL;
    auto draw = [&](int bound) { return int(NextProceduralRandom(rng) % unsigned(bound)); };
    std::set<Cell> protectedCells{spawn};
    for (const auto& [p,id] : occupied)
        for (const auto d : Directions)
        {
            const auto edge = Boundary(p,d);
            if (edge == exit || openings.contains(edge)) protectedCells.insert(p);
        }
    auto reserved = [&](Cell p)
    {
        for (int dx = -1; dx <= 1; ++dx)
            for (int dy = -1; dy <= 1; ++dy)
                if (protectedCells.contains(Move(p,{dx,dy}))) return true;
        return false;
    };
    // Conservative accounting over emitted grid edges and their endpoints.
    std::set<Edge> edges;
    std::set<Cell> vertices;
    for (auto [cell,id] : occupied)
        for (const auto d : Directions)
            if (Owner(occupied,Move(cell,d)) != id)
            {
                const auto edge = Boundary(cell,d);
                edges.insert(edge);
                vertices.insert(edge.first);
                vertices.insert(edge.second);
            }
    int lineBudget = o.lines-int(edges.size()), vertexBudget = o.vertices-int(vertices.size());
    int sectorBudget = o.sectors-int(map.sectors.size());
    auto budget = [&](int cells, int sectors)
    {
        if (lineBudget < 4*cells || vertexBudget < 4*cells || sectorBudget < sectors) return false;
        lineBudget -= 4*cells;
        vertexBudget -= 4*cells;
        sectorBudget -= sectors;
        return true;
    };
    auto lighting = [&](int light, int delta) { return std::clamp(light + delta*o.lighting/100,0,255); };
    std::vector<int> degrees(rooms.size());
    for (auto [a,b] : routes) { ++degrees[a]; ++degrees[b]; }

    for (int id = 0; id < int(rooms.size()); ++id)
    {
        const auto& room = rooms[id];
        const bool anchor = id == 0 || id == exitRoom;
        auto& base = map.sectors[id];
        const bool outside = !anchor && room.size() >= 65 &&
            draw(100) < (8 + 10*o.profile)*o.outdoors/100 &&
            std::none_of(routes.begin(),routes.end(),[&](auto link)
            {
                return (link.first == id && result.courtyardRooms[link.second]) ||
                    (link.second == id && result.courtyardRooms[link.first]);
            });
        if (outside)
        {
            result.courtyardRooms[id] = true;
            base.ceiling += 64 + 16*(id%5);
            base.ceilingTexture = "F_SKY1";
            base.floorTexture = "FLAT5_4";
            base.light = lighting(base.light,64);
            result.trim.emplace(id,DetailWalls[2]);
            count(DetailKind::Courtyard);
        }
        else base.light = lighting(base.light, anchor ? 16 : degrees[id] >= 3 ? 4 : -16);

        auto clearCore = [&](Cell cell)
        {
            if (reserved(cell)) return false;
            for (int dx = -1; dx <= 1; ++dx)
                for (int dy = -1; dy <= 1; ++dy)
                    if (Owner(occupied,Move(cell,{dx,dy})) != id) return false;
            return true;
        };
        auto addSector = [&](const Rule& rule, const std::vector<Cell>& patch)
        {
            const bool window = rule.kind == DetailKind::Window;
            auto sector = map.sectors[id];
            sector.floor += rule.floor;
            sector.ceiling += rule.ceiling;
            if (sector.ceiling-sector.floor < (window ? 32 : 64) || !budget(int(patch.size()),1)) return false;
            sector.light = lighting(sector.light,rule.light);
            if (rule.floor > 0) sector.floorTexture = "FLOOR4_8";
            const int newId = int(map.sectors.size());
            map.sectors.push_back(std::move(sector));
            result.trim.emplace(newId,rule.trim);
            for (auto cell : patch) occupied.insert_or_assign(cell,newId);
            if (window) result.sealed.insert(newId);
            else result.passages.emplace(id,newId);
            for (auto cell : patch)
                for (const auto d : Directions)
                    if (Owner(occupied,Move(cell,d)) == id)
                    {
                        auto edge = Boundary(cell,d);
                        if (window) result.windows.insert(edge);
                        else openings.insert(edge);
                    }
            if (!outside && window && o.outdoors > 0 && draw(100) < o.outdoors/2)
                map.sectors[newId].ceilingTexture = "F_SKY1";
            count(rule.kind);
            return true;
        };
        const int intensity = (25 + 22*o.profile)*o.frequency/100;
        int remaining = (1 + 2*o.profile)*o.density/100;
        auto roll = [&] { return remaining > 0 && draw(100) < intensity; };
        if (!anchor && !outside && roll())
        {
            // Use repeatable pairs on a shared structural axis. Both sides
            // of each column retain a full cell of clearance.
            for (Cell p : room)
            {
                const auto other = Move(p,{1,0},3);
                if (clearCore(p) && clearCore(other) && budget(2,0))
                {
                    for (auto cell : {p,other})
                    {
                        occupied.erase(cell);
                        result.solidFacing.emplace(cell,DetailWalls[0]);
                        count(DetailKind::Column);
                    }
                    --remaining;
                    break;
                }
            }
        }

        const auto firstRule = size_t(draw(int(std::size(Inside))));
        for (size_t i = 0; i < std::size(Inside) && roll(); ++i)
        {
            Rule rule = Inside[(firstRule+i)%std::size(Inside)];
            if (outside)
            {
                rule = {DetailKind::ExteriorPlatform,16,0,0,3,DetailWalls[3]};
            }
            const Cell direction = Directions[draw(2)];
            for (Cell p : room)
            {
                std::vector<Cell> patch;
                for (int j = 0; j < rule.length; ++j) patch.push_back(Move(p,direction,j));
                if (std::all_of(patch.begin(),patch.end(),clearCore) && addSector(rule,patch))
                {
                    --remaining;
                    break;
                }
            }
            if (outside) break;
        }

        std::vector<WallSite> walls;
        for (Cell p : room)
            for (const auto d : Directions)
                if (Owner(occupied,Move(p,d)) < 0) walls.push_back({p,d});
        if (walls.empty()) continue;
        const size_t firstWall = size_t(draw(int(walls.size())));
        for (size_t i = 0; i < walls.size() && remaining > 0 && intensity > 0; ++i)
        {
            const auto [p,d] = walls[(firstWall+i)%walls.size()];
            const Cell side{-d.second,d.first};
            const Cell outer = Move(p,d), back = Move(p,d,-1);
            bool straight = !reserved(p) && !reserved(outer) && !result.solidFacing.contains(outer);
            for (int j = -1; j <= 1; ++j)
            {
                const auto wall = Move(p,side,j);
                straight &= Owner(occupied,wall) == id && Owner(occupied,Move(back,side,j)) == id &&
                    Owner(occupied,Move(outer,side,j)) < 0 && Owner(occupied,Move(Move(outer,d),side,j)) < 0;
            }
            if (!straight || draw(100) >= intensity) continue;
            if (!outside && draw(4) == 0)
            {
                if (!budget(1,0)) continue;
                occupied.erase(p);
                result.solidFacing.emplace(p,DetailWalls[1]);
                count(DetailKind::Pilaster);
            }
            else
            {
                constexpr Rule recesses[] = {
                    {DetailKind::Niche,8,-24,32,1,DetailWalls[1]},
                    {DetailKind::Alcove,0,-16,-20,2,DetailWalls[2]},
                    {DetailKind::Window,40,-24,28,1,DetailWalls[1]},
                };
                // Initializers are kept in wall-role order. An alcove extends
                // away from the wall, leaving the original route intact.
                const auto rule = recesses[draw(3)];
                std::vector<Cell> patch{outer};
                if (rule.kind == DetailKind::Alcove)
                {
                    const auto end = Move(outer,d);
                    bool clear = !reserved(end) && !result.solidFacing.contains(end);
                    for (int j = -1; j <= 1; ++j)
                        clear &= Owner(occupied,Move(Move(end,d),side,j)) < 0;
                    if (!clear) continue;
                    patch.push_back(end);
                }
                if (!addSector(rule,patch)) continue;
            }
            protectedCells.insert(p);
            --remaining;
        }
    }

    // Adjacent room volumes can share a visual opening where they already
    // meet. Narrow, blocked windows are never inserted into the route graph.
    const int sightChance = o.profile*o.frequency*o.density/500;
    for (auto [cell,id] : occupied)
    {
        if (id >= int(rooms.size()) || reserved(cell) || draw(100) >= sightChance) continue;
        for (const auto d : Directions)
        {
            const auto neighbor = Move(cell,d);
            const int other = Owner(occupied,neighbor);
            if (other <= id || other >= int(rooms.size()) || reserved(neighbor)) continue;
            const auto& a = map.sectors[id];
            const auto& b = map.sectors[other];
            if (std::abs(a.floor-b.floor) > 24 ||
                std::min(a.ceiling,b.ceiling)-std::max(a.floor,b.floor) < 48) continue;
            if (result.windows.insert(Boundary(cell,d)).second)
            {
                protectedCells.insert(cell);
                protectedCells.insert(neighbor);
                count(DetailKind::Window);
            }
            break;
        }
    }
    return result;
}
}
