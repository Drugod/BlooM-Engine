// SPDX-License-Identifier: GPL-3.0-or-later
#include "proc_map.h"
#include "proc_rng.h"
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
    // Clockwise: the sector is on the right (front) of every linedef.
    m.vertices = {{0, 0}, {0, p.depth}, {p.width, p.depth}, {p.width, 0}};
    m.sectors.push_back({0, p.height, 176 + int(NextProceduralRandom(seed) % 5) * 8, p.floor, p.ceiling});
    for (int i = 0; i < 4; ++i)
    {
        m.lines.push_back({i, (i + 1) % 4, i, i == 1 ? 243 : 0, i == 1});
        m.sides.push_back({0, i == 1 ? p.exitSwitch : p.wall});
    }
    m.things.push_back({p.width / 2, p.depth / 2, 90, 1});
    ValidateRoom(m);
    return m;
}

void ValidateRoom(const Map& m)
{
    // Validate a single, simple orthogonal boundary with one sector and one spawn.
    Require(m.vertices.size() >= 4 && m.vertices.size() <= 256 && m.lines.size() == m.vertices.size() &&
        m.sides.size() == m.vertices.size() && m.sectors.size() == 1 && m.things.size() == 1,
        "Expected a single bounded room.");
    const int count = int(m.vertices.size());
    const auto& sector = m.sectors[0];
    Require(sector.floor >= -4096 && sector.ceiling <= 4096 && int64_t(sector.ceiling) - sector.floor >= 64,
        "Invalid sector headroom.");
    Require(sector.light >= 0 && sector.light <= 255, "Invalid sector light level.");
    Require(Identifier(sector.floorTexture) && Identifier(sector.ceilingTexture), "Invalid flat name.");
    for (const auto& v : m.vertices)
        Require(v.x >= -4096 && v.x <= 4096 && v.y >= -4096 && v.y <= 4096, "Vertex outside bounds.");
    const auto& spawn = m.things[0];
    Require(spawn.type == 1 && spawn.angle >= 0 && spawn.angle < 360 &&
        spawn.x >= -4096 && spawn.x <= 4096 && spawn.y >= -4096 && spawn.y <= 4096,
        "Invalid player start.");
    int exits = 0;
    int64_t signedArea = 0;
    bool inside = false;
    for (int i = 0; i < count; ++i)
    {
        const auto& l = m.lines[i];
        Require(l.v1 == i && l.v2 == (i + 1) % count && l.front == i && l.back == -1 && l.blocking,
            "Broken room boundary or sidedef index.");
        Require(m.sides[i].sector == 0 && Identifier(m.sides[i].middle), "Invalid sidedef.");
        const auto& a = m.vertices[l.v1];
        const auto& b = m.vertices[l.v2];
        const auto& c = m.vertices[(i + 2) % count];
        Require((a.x == b.x) != (a.y == b.y), "Room walls must be nonzero and orthogonal.");
        Require((b.x - a.x) * (c.x - b.x) + (b.y - a.y) * (c.y - b.y) >= 0, "Room boundary doubles back.");
        signedArea += int64_t(a.x) * b.y - int64_t(a.y) * b.x;
        if (a.x == b.x && a.x > spawn.x && (a.y > spawn.y) != (b.y > spawn.y)) inside = !inside;
        const int minX = std::min(a.x, b.x), maxX = std::max(a.x, b.x);
        const int minY = std::min(a.y, b.y), maxY = std::max(a.y, b.y);
        const int dx = spawn.x - std::clamp(spawn.x, minX, maxX);
        const int dy = spawn.y - std::clamp(spawn.y, minY, maxY);
        Require(dx * dx + dy * dy >= 32 * 32, "Player start lacks wall clearance.");
        for (int j = i + 2; j < count && !(i == 0 && j == count - 1); ++j)
        {
            const auto& d = m.vertices[j];
            const auto& e = m.vertices[(j + 1) % count];
            // Bounding boxes intersect exactly when these orthogonal segments intersect.
            Require(maxX < std::min(d.x, e.x) || minX > std::max(d.x, e.x) ||
                maxY < std::min(d.y, e.y) || minY > std::max(d.y, e.y), "Room walls overlap or cross.");
        }
        Require((l.special == 0 && !l.playerUse) || (l.special == 243 && l.playerUse), "Unsupported line special.");
        if (l.special == 243) ++exits;
    }
    Require(inside && signedArea < 0, "Expected an interior player start and clockwise boundary.");
    Require(exits == 1, "Room requires exactly one usable exit.");
}

void ValidateLevelMap(const Map& m)
{
    Require(m.sectors.size() >= 2 && m.sectors.size() <= 512 && m.things.size() == 1 &&
        !m.vertices.empty() && m.vertices.size() <= 30000 && m.lines.size() <= 30000 &&
        m.sides.size() <= 60000, "Multisector map exceeds format bounds.");
    std::set<std::pair<int,int>> coordinates, edges;
    std::set<int> tags;
    for (const auto& v : m.vertices)
        Require(v.x >= -24000 && v.x <= 24000 && v.y >= -24000 && v.y <= 24000 &&
            coordinates.emplace(v.x, v.y).second, "Invalid or duplicate vertex.");
    for (const auto& s : m.sectors)
        Require(int64_t(s.ceiling) - s.floor >= 64 && s.floor >= -4096 && s.ceiling <= 4096 &&
            s.light >= 0 && s.light <= 255 && Identifier(s.floorTexture) && Identifier(s.ceilingTexture) &&
            (s.tag == 0 || (s.tag > 0 && s.tag <= 32767 && tags.insert(s.tag).second)),
            "Invalid or uneven sector.");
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
        Require((a.x == b.x) != (a.y == b.y), "Degenerate or nonorthogonal linedef.");
        const int front = side(l.front, l.v1, l.v2, !l.blocking || l.visual);
        if (l.back >= 0)
        {
            const int back = side(l.back, l.v2, l.v1, !l.blocking || l.visual);
            Require(back != front, "Linedef joins a sector to itself.");
            if (l.visual)
                Require(l.blocking && l.special == 0 &&
                    std::min(m.sectors[front].ceiling,m.sectors[back].ceiling) -
                    std::max(m.sectors[front].floor,m.sectors[back].floor) >= 32,
                    "Invalid visual opening.");
        }
        else Require(l.back == -1 && l.blocking && !l.visual, "Open exterior wall.");
        const bool lift = l.special == 206 && l.playerUse && l.useBack && l.repeat &&
            l.back >= 0 && !l.blocking && tags.contains(l.args[0]) && l.args[1] > 0 && l.args[2] > 0 && l.args[3] == 0;
        Require((l.special == 0 && !l.playerUse && !l.repeat && !l.useBack) ||
            (l.special == 243 && l.playerUse && l.back == -1 && !l.repeat && !l.useBack) || lift,
            "Invalid multisector special.");
        exits += l.special == 243;
    }
    for (const auto& item : balance) Require(item.second == 0, "Unclosed sector boundary.");
    Require(exits == 1 && std::all_of(used.begin(), used.end(), [](bool v) { return v; }),
        "Expected one exit and no orphan sidedefs.");
    const auto& spawn = m.things.front();
    Require(spawn.type == 1 && spawn.angle >= 0 && spawn.angle < 360 &&
        coordinates.size() >= 4 && spawn.x >= -24000 && spawn.x <= 24000 &&
        spawn.y >= -24000 && spawn.y <= 24000, "Invalid player start.");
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

std::string WriteUDMF(const Map& m, uint64_t seed)
{
    if (m.sectors.size() == 1) ValidateRoom(m);
    else ValidateLevelMap(m);
    std::ostringstream out;
    out.imbue(std::locale::classic());
    out << "// BlooM room v1; SplitMix64 v1; seed " << seed << "\nnamespace = \"ZDoom\";\n";
    for (const auto& v : m.vertices) out << "vertex { x = " << v.x << "; y = " << v.y << "; }\n";
    for (const auto& s : m.sectors)
    {
        out << "sector { heightfloor = " << s.floor << "; heightceiling = " << s.ceiling
            << "; texturefloor = \"" << s.floorTexture << "\"; textureceiling = \"" << s.ceilingTexture
            << "\"; lightlevel = " << s.light << "; ";
        if (s.tag) out << "id = " << s.tag << "; ";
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
        if (l.repeat) out << "repeatspecial = true; ";
        for (size_t i = 0; i < l.args.size(); ++i)
            if (l.args[i]) out << "arg" << i << " = " << l.args[i] << "; ";
        out << "}\n";
    }
    for (const auto& t : m.things)
        out << "thing { x = " << t.x << "; y = " << t.y << "; angle = " << t.angle << "; type = " << t.type
            << "; skill1 = true; skill2 = true; skill3 = true; skill4 = true; skill5 = true; single = true; }\n";
    return out.str();
}

std::vector<uint8_t> WriteWAD(const Map& m, const RoomProfile& p, uint64_t seed)
{
    Require(Identifier(p.mapName) && Identifier(p.nextMap) && p.mapName != p.nextMap, "Invalid map identity or exit destination.");
    Require(m.sky.empty() || Identifier(m.sky), "Invalid sky texture name.");
    const auto sky = m.sky.empty() ? std::string{} : " sky1 = \"" + m.sky + "\"\n";
    const std::vector<std::string> names = {p.mapName, "TEXTMAP", "ENDMAP", "MAPINFO"};
    const std::vector<std::string> data = {"", WriteUDMF(m, seed), "",
        "map " + p.mapName + " \"BlooM Engine - Procedural Room\"\n{\n next = \"" + p.nextMap + "\"\n" + sky + "}\n"};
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
