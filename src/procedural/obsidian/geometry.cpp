// SPDX-License-Identifier: GPL-3.0-or-later
#include "geometry.h"
#include <algorithm>
#include <array>
#include <stdexcept>

namespace BloomProc::Obsidian
{
namespace
{
int64_t Cross(Vertex a,Vertex b,Vertex p)
{
    return int64_t(b.x-a.x)*(p.y-a.y)-int64_t(b.y-a.y)*(p.x-a.x);
}

bool Same(Vertex a,Vertex b) { return a.x == b.x && a.y == b.y; }
bool Diagonal(Vertex a,Vertex b) { return a.x != b.x && a.y != b.y; }

bool InBox(Vertex a,Vertex b,Vertex p)
{
    return p.x >= std::min(a.x,b.x) && p.x <= std::max(a.x,b.x) &&
        p.y >= std::min(a.y,b.y) && p.y <= std::max(a.y,b.y);
}

bool FlatWall(const Linedef& line)
{
    return line.back < 0 && line.special == 0 && line.blocking && !line.visual && !line.drop;
}

bool SharesOverlap(Vertex a,Vertex b,Vertex c,Vertex d)
{
    const auto u = Cross(a,b,c), v = Cross(a,b,d), w = Cross(c,d,a), x = Cross(c,d,b);
    if (u && v && w && x) return (u<0) != (v<0) && (w<0) != (x<0);
    auto interior = [](Vertex start,Vertex end,Vertex p) {
        return InBox(start,end,p) && !Same(start,p) && !Same(end,p);
    };
    return (!u && interior(a,b,c)) || (!v && interior(a,b,d)) ||
        (!w && interior(c,d,a)) || (!x && interior(c,d,b));
}

void RemoveUnused(Map& map)
{
    std::vector<int> vertices(map.vertices.size(),-1), sides(map.sides.size(),-1);
    for (const auto& line : map.lines)
    {
        vertices[line.v1] = vertices[line.v2] = 0;
        sides[line.front] = 0;
        if (line.back >= 0) sides[line.back] = 0;
    }
    auto compact = [](auto& items,auto& indices) {
        int count = 0;
        for (int i = 0; i < int(items.size()); ++i)
            if (indices[i] >= 0)
            {
                indices[i] = count;
                if (count != i) items[count] = std::move(items[i]);
                ++count;
            }
        items.resize(count);
    };
    compact(map.vertices,vertices);
    compact(map.sides,sides);
    for (auto& line : map.lines)
    {
        line.v1 = vertices[line.v1];
        line.v2 = vertices[line.v2];
        line.front = sides[line.front];
        if (line.back >= 0) line.back = sides[line.back];
    }
}
}

void CutExteriorTriangles(GeneratedLevel& level,const LevelOptions& options)
{
    const auto main = PlanProgressionWalk(level);
    const auto secret = PlanProgressionWalk(level,nullptr,true);
    auto& map = level.map;
    for (const auto& cut : level.obsidianCuts)
    {
        const int x0 = std::min({cut.corner.x,cut.first.x,cut.second.x});
        const int y0 = std::min({cut.corner.y,cut.first.y,cut.second.y});
        const int x1 = std::max({cut.corner.x,cut.first.x,cut.second.x});
        const int y1 = std::max({cut.corner.y,cut.first.y,cut.second.y});
        auto protectedPoint = [&](Vertex p, int clearance) {
            if (p.x+clearance < x0 || p.x-clearance > x1 ||
                p.y+clearance < y0 || p.y-clearance > y1) return false;
            const auto side = Cross(cut.first,cut.second,cut.corner);
            const auto value = Cross(cut.first,cut.second,p);
            const auto margin = int64_t(clearance)*
                (std::abs(cut.second.x-cut.first.x)+std::abs(cut.second.y-cut.first.y));
            return (side > 0 ? value : -value) >= -margin;
        };
        auto protectedWalk = [&](const auto& walk) {
            return std::any_of(walk.begin(),walk.end(),[&](const auto& step) {
                // The replay traverses cell centers. One cell of additional
                // radius protects the full segment between consecutive centers.
                return protectedPoint(step.point,map.navigation.radius+48);
            });
        };
        if (protectedWalk(main) || protectedWalk(secret) ||
            std::any_of(map.things.begin(),map.things.end(),[&](const auto& thing) {
                return protectedPoint({thing.x,thing.y},64);
            })) continue;
        int inbound = -1, outbound = -1, incident = 0;
        for (int i = 0; i < int(map.lines.size()); ++i)
        {
            const auto& line = map.lines[i];
            if (Same(map.vertices[line.v2],cut.corner))
            {
                ++incident;
                if (FlatWall(line)) inbound = i;
            }
            if (Same(map.vertices[line.v1],cut.corner))
            {
                ++incident;
                if (FlatWall(line)) outbound = i;
            }
        }
        if (incident != 2 || inbound < 0 || outbound < 0) continue;
        auto& enter = map.lines[inbound];
        auto& leave = map.lines[outbound];
        const auto left = map.vertices[enter.v1], right = map.vertices[leave.v2];
        auto a = cut.first, b = cut.second;
        if (!InBox(left,cut.corner,a)) std::swap(a,b);
        if (!InBox(left,cut.corner,a) || !InBox(cut.corner,right,b) ||
            Cross(left,cut.corner,a) || Cross(cut.corner,right,b) ||
            map.sides[enter.front].sector != map.sides[leave.front].sector) continue;
        bool incompatible = false;
        for (const auto& line : map.lines)
        {
            if (&line == &enter || &line == &leave) continue;
            const auto p = map.vertices[line.v1], q = map.vertices[line.v2];
            if (SharesOverlap(a,b,p,q) || (protectedPoint(p,0) && !Same(p,a) && !Same(p,b)) ||
                (protectedPoint(q,0) && !Same(q,a) && !Same(q,b)))
            { incompatible = true; break; }
        }
        if (incompatible) continue;
        auto vertex = [&](Vertex p) {
            const auto found = std::find_if(map.vertices.begin(),map.vertices.end(),[&](Vertex v) { return Same(v,p); });
            if (found != map.vertices.end()) return int(found-map.vertices.begin());
            map.vertices.push_back(p);
            return int(map.vertices.size())-1;
        };
        enter.v2 = vertex(a);
        leave.v1 = vertex(b);
        auto side = map.sides[enter.front];
        side.offsetX += std::abs(a.x-left.x)+std::abs(a.y-left.y);
        map.sides[leave.front].offsetX += std::abs(b.x-cut.corner.x)+std::abs(b.y-cut.corner.y);
        const Linedef diagonal{enter.v2,leave.v1,int(map.sides.size())};
        map.sides.push_back(std::move(side));
        map.lines.push_back(diagonal);
        std::erase_if(map.lines,[](const auto& line) { return line.v1 == line.v2; });
        RemoveUnused(map);
        std::erase_if(level.designCells,[&](const auto& item) {
            return protectedPoint({item.first.first*48+24,item.first.second*48+24},map.navigation.radius+2);
        });
        ++level.obsidianDiagonals;
    }
    if (level.obsidianDiagonals)
    {
        map.diagonalArchitecture = true;
        if (int(map.lines.size()) > options.detail.lines || int(map.vertices.size()) > options.detail.vertices)
            throw std::runtime_error("Obsidian diagonal architecture exceeds the geometry budget.");
        ValidateLevelMap(map);
    }
}

void ValidateDiagonalMap(const Map& map)
{
    auto require = [](bool valid) {
        if (!valid) throw std::runtime_error("Invalid planar geometry in Obsidian architecture.");
    };
    struct Span { int id; Vertex lo,hi; int west,east; };
    std::vector<Span> spans;
    std::vector<int> rows;
    std::vector<bool> used(map.vertices.size()), seen(map.sectors.size());
    const auto& spawn = map.things.front();
    const int radius = map.navigation.radius;
    int spawnOwner = -1;
    for (int i = 0; i < int(map.lines.size()); ++i)
    {
        const auto& line = map.lines[i];
        const auto a = map.vertices[line.v1], b = map.vertices[line.v2];
        used[line.v1] = used[line.v2] = true;
        if (line.blocking && std::min(a.x,b.x) < spawn.x+radius && std::max(a.x,b.x) > spawn.x-radius &&
            std::min(a.y,b.y) < spawn.y+radius && std::max(a.y,b.y) > spawn.y-radius)
            require(std::abs(Cross(a,b,{spawn.x,spawn.y})) >=
                int64_t(radius)*(std::abs(b.x-a.x)+std::abs(b.y-a.y)));
        rows.push_back(a.y);
        rows.push_back(b.y);
        if (a.y == b.y) continue;
        const auto front = map.sides[line.front].sector;
        const auto back = line.back < 0 ? -1 : map.sides[line.back].sector;
        if (a.y < b.y) spans.push_back({i,a,b,back,front});
        else spans.push_back({i,b,a,front,back});
    }
    for (const auto& d : spans)
    {
        if (!Diagonal(d.lo,d.hi)) continue;
        for (int i = 0; i < int(map.lines.size()); ++i)
        {
            if (i == d.id) continue;
            const auto& line = map.lines[i];
            const auto a = map.vertices[line.v1], b = map.vertices[line.v2];
            if (std::max(a.y,b.y) < d.lo.y || std::min(a.y,b.y) > d.hi.y) continue;
            require(!SharesOverlap(d.lo,d.hi,a,b));
        }
    }
    std::sort(rows.begin(),rows.end());
    rows.erase(std::unique(rows.begin(),rows.end()),rows.end());
    auto crossing = [](const Span& s, int twiceY) {
        const int64_t den = 2*(s.hi.y-s.lo.y);
        return std::pair{int64_t(s.lo.x)*den+int64_t(twiceY-2*s.lo.y)*(s.hi.x-s.lo.x),den};
    };
    std::vector<const Span*> active;
    for (size_t i = 1; i < rows.size(); ++i)
    {
        const int mid = rows[i-1]+rows[i];
        active.clear();
        for (const auto& span : spans)
            if (2*span.lo.y < mid && mid < 2*span.hi.y) active.push_back(&span);
        auto order = [&](const Span* a,const Span* b) {
            const auto [xn,xd] = crossing(*a,mid);
            const auto [yn,yd] = crossing(*b,mid);
            return xn*yd < yn*xd;
        };
        std::sort(active.begin(),active.end(),order);
        int owner = -1;
        for (const auto* span : active)
        {
            require(owner == span->west);
            owner = span->east;
            if (owner >= 0) seen[owner] = true;
        }
        require(owner == -1);
        if (rows[i-1] <= spawn.y && spawn.y < rows[i])
        {
            for (const auto* span : active)
            {
                const auto [num,den] = crossing(*span,2*spawn.y);
                if (num > int64_t(spawn.x)*den) break;
                spawnOwner = span->east;
            }
        }
    }
    require(spawnOwner >= 0 && !map.sectors[spawnOwner].closedDoor && !map.sectors[spawnOwner].raisedBarrier &&
        map.sectors[spawnOwner].ceiling-map.sectors[spawnOwner].floor >= map.navigation.height);
    require(std::all_of(seen.begin(),seen.end(),[](bool value) { return value; }) &&
        std::all_of(used.begin(),used.end(),[](bool value) { return value; }));
}
}
