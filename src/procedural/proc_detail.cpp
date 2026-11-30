// SPDX-License-Identifier: GPL-3.0-or-later
// Obsidian's Autodetail_plain_walls and Room_make_windows informed the use
// of uninterrupted wall runs and explicit sight lines. The rules below
// operate on BlooM's own occupancy and navigation constraints.
#include "proc_detail.h"
#include "proc_level.h"
#include "proc_rng.h"

#include <algorithm>
#include <cstdlib>
#include <iterator>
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
    const std::string& trim;
};

struct WallSite { Cell cell, outward; };
}

void ValidateDetailOptions(const DetailOptions& o)
{
    auto percent = [](int v) { return v >= 0 && v <= 100; };
    if (o.profile < 0 || o.profile > 3 || !percent(o.frequency) || !percent(o.lighting) ||
        !percent(o.outdoors) || !percent(o.density) || o.sectors < 1 || o.sectors > GeometryLimits::sectors ||
        o.vertices < 4 || o.vertices > GeometryLimits::vertices || o.lines < 4 || o.lines > GeometryLimits::lines)
        throw std::runtime_error("Invalid architectural detail configuration.");
}

ArchitectureDetails ApplyArchitectureDetails(Map& map, const std::vector<std::set<Cell>>& rooms,
    int exitRoom, const std::vector<std::pair<int,int>>& routes, Grid& occupied,
    std::set<Edge>& openings, Cell spawn, Edge exit, std::optional<Edge> objective, const DetailOptions& o, int workCells,
    const RoomProfile::Palette& palette, uint64_t seed, const std::vector<RoomRole>& roles,
    const std::vector<std::pair<int,int>>& visualLinks, const std::set<DetailCell>& questSpots)
{
    ArchitectureDetails result;
    if (!o.profile) return result;
    result.courtyardRooms.resize(rooms.size());
    auto count = [&](DetailKind kind) { ++result.counts[size_t(kind)]; };
    uint64_t rng = seed ^ 0x144F03EA2177B91CULL;
    auto draw = [&](int bound) { return int(NextProceduralRandom(rng) % unsigned(bound)); };
    auto materialRng = StageSeed(seed,RandomStage::Materials);
    const Rule inside[] = {
        {DetailKind::Frame,0,-32,12,2,palette.frame},
        {DetailKind::Beam,0,-24,-16,3,palette.column},
        {DetailKind::SteppedCeiling,0,-16,-10,2,palette.exteriorWall},
        {DetailKind::Platform,16,0,8,2,palette.step},
        {DetailKind::Molding,8,-8,-6,2,palette.frame},
    };
    auto protectedCells = questSpots;
    protectedCells.insert(spawn);
    for (const auto& [p,id] : occupied)
        for (const auto d : Directions)
        {
            const auto edge = Boundary(p,d);
            if (edge == exit || edge == objective || openings.contains(edge)) protectedCells.insert(p);
        }
    auto reserved = [&](Cell p)
    {
        for (int dx = -1; dx <= 1; ++dx)
            for (int dy = -1; dy <= 1; ++dy)
                if (protectedCells.contains(Move(p,{dx,dy}))) return true;
        return false;
    };
    int remainingWork = workCells-int(occupied.size());
    int sectorBudget = o.sectors-int(map.sectors.size());
    auto budget = [&](int cells, int sectors)
    {
        if (remainingWork < cells || sectorBudget < sectors) return false;
        remainingWork -= cells;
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
        const auto role = roles.empty() ? RoomRole::Automatic : roles[id];
        auto outdoorRng = StageSeed(seed,RandomStage::Detail,uint64_t(id));
        const bool outside = !anchor && room.size() >= 65 && (role == RoomRole::Courtyard ||
            (role == RoomRole::Automatic && int(NextProceduralRandom(outdoorRng)%100) < (8 + 10*o.profile)*o.outdoors/100 &&
            std::none_of(routes.begin(),routes.end(),[&](auto link)
            {
                return (link.first == id && result.courtyardRooms[link.second]) ||
                    (link.second == id && result.courtyardRooms[link.first]);
            })));
        if (!outside && role == RoomRole::Courtyard)
            throw std::runtime_error("Requested courtyard does not fit this room or its neighbors.");
        if (outside)
        {
            result.courtyardRooms[id] = true;
            base.ceiling += 64 + 16*(id%5);
            base.ceilingTexture = palette.skyFlat;
            base.floorTexture = palette.exteriorFloor;
            base.light = lighting(base.light,64);
            result.trim.emplace(id,palette.exteriorWall);
            count(DetailKind::Courtyard);
        }
        else base.light = lighting(base.light, anchor ? 16 : degrees[id] >= 3 ? 4 : -16);
        if (role == RoomRole::Arena || role == RoomRole::Rest || role == RoomRole::Transition) continue;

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
            sector.secret = false;
            sector.floor += rule.floor;
            sector.ceiling += rule.ceiling;
            const auto& parent = map.sectors[id];
            const int opening = std::min(sector.ceiling,parent.ceiling)-std::max(sector.floor,parent.floor);
            if (sector.ceiling-sector.floor < map.navigation.height ||
                opening < (window ? 32 : map.navigation.minClearance) ||
                (!window && std::abs(rule.floor) > map.navigation.maxStep) || !budget(int(patch.size()),1)) return false;
            sector.light = lighting(sector.light,rule.light);
            if (rule.floor > 0) sector.floorTexture = palette.platform;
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
            if (!outside && window && o.outdoors > 0 &&
                int(NextProceduralRandom(materialRng)%100) < o.outdoors/2)
                map.sectors[newId].ceilingTexture = palette.skyFlat;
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
                        result.solidFacing.emplace(cell,palette.column);
                        count(DetailKind::Column);
                    }
                    --remaining;
                    break;
                }
            }
        }

        const auto firstRule = size_t(draw(int(std::size(inside))));
        for (size_t i = 0; i < std::size(inside) && roll(); ++i)
        {
            const Rule rule = outside ? Rule{DetailKind::ExteriorPlatform,16,0,0,3,palette.step} :
                inside[(firstRule+i)%std::size(inside)];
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
                result.solidFacing.emplace(p,palette.frame);
                count(DetailKind::Pilaster);
            }
            else
            {
                const Rule recesses[] = {
                    {DetailKind::Niche,8,-24,32,1,palette.frame},
                    {DetailKind::Alcove,0,-16,-20,2,palette.exteriorWall},
                    {DetailKind::Window,40,-24,28,1,palette.frame},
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
    std::set<std::pair<int,int>> outstanding(visualLinks.begin(),visualLinks.end());
    for (auto [cell,id] : occupied)
    {
        if (id >= int(rooms.size()) || reserved(cell)) continue;
        const bool incidental = draw(100) < sightChance;
        if (!incidental && outstanding.empty()) continue;
        for (const auto d : Directions)
        {
            const auto neighbor = Move(cell,d);
            const int other = Owner(occupied,neighbor);
            if (other <= id || other >= int(rooms.size()) || reserved(neighbor)) continue;
            if (!incidental && !outstanding.contains({id,other})) continue;
            const auto& a = map.sectors[id];
            const auto& b = map.sectors[other];
            if (std::abs(a.floor-b.floor) > map.navigation.maxStep ||
                std::min(a.ceiling,b.ceiling)-std::max(a.floor,b.floor) < 48) continue;
            if (result.windows.insert(Boundary(cell,d)).second)
            {
                protectedCells.insert(cell);
                protectedCells.insert(neighbor);
                outstanding.erase({id,other});
                count(DetailKind::Window);
            }
            break;
        }
    }
    if (!outstanding.empty())
        throw std::runtime_error("Requested visual connection has no safe shared wall.");
    return result;
}
}
