// SPDX-License-Identifier: GPL-3.0-or-later
#include "proc_map.h"
#include <charconv>
#include <limits>
#include <locale>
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
// SplitMix64, prototype version 1. Unsigned overflow is intentional and specified.
uint64_t Next(uint64_t& state)
{
    uint64_t z = (state += UINT64_C(0x9e3779b97f4a7c15));
    z = (z ^ (z >> 30)) * UINT64_C(0xbf58476d1ce4e5b9);
    z = (z ^ (z >> 27)) * UINT64_C(0x94d049bb133111eb);
    return z ^ (z >> 31);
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
    m.sectors.push_back({0, p.height, 176 + int(Next(seed) % 5) * 8, p.floor, p.ceiling});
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
    // Deliberately restricted to the convex single-sector prototype, not a general map validator.
    Require(m.vertices.size() == 4 && m.lines.size() == 4 && m.sides.size() == 4 &&
        m.sectors.size() == 1 && m.things.size() == 1, "Expected a four-sided single-sector room.");
    const auto& sector = m.sectors[0];
    Require(sector.floor >= -4096 && sector.ceiling <= 4096 && sector.ceiling - sector.floor >= 64,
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
    for (int i = 0; i < 4; ++i)
    {
        const auto& l = m.lines[i];
        Require(l.v1 == i && l.v2 == (i + 1) % 4 && l.front == i, "Broken room boundary or sidedef index.");
        Require(m.sides[i].sector == 0 && Identifier(m.sides[i].middle), "Invalid sidedef.");
        const auto& a = m.vertices[l.v1];
        const auto& b = m.vertices[l.v2];
        const auto& c = m.vertices[(i + 2) % 4];
        const int64_t dx = b.x - a.x, dy = b.y - a.y;
        Require(dx * (c.y - b.y) - dy * (c.x - b.x) < 0, "Boundary must be strictly convex and clockwise.");
        const int64_t cross = dx * (spawn.y - a.y) - dy * (spawn.x - a.x);
        Require(cross < 0 && cross * cross >= 32 * 32 * (dx * dx + dy * dy), "Player start lacks wall clearance.");
        Require((l.special == 0 && !l.playerUse) || (l.special == 243 && l.playerUse), "Unsupported line special.");
        if (l.special == 243) ++exits;
    }
    Require(exits == 1, "Room requires exactly one usable exit.");
}

std::string WriteUDMF(const Map& m, uint64_t seed)
{
    ValidateRoom(m);
    std::ostringstream out;
    out.imbue(std::locale::classic());
    out << "// BlooM room v1; SplitMix64 v1; seed " << seed << "\nnamespace = \"ZDoom\";\n";
    for (const auto& v : m.vertices) out << "vertex { x = " << v.x << "; y = " << v.y << "; }\n";
    for (const auto& s : m.sectors)
        out << "sector { heightfloor = " << s.floor << "; heightceiling = " << s.ceiling
            << "; texturefloor = \"" << s.floorTexture << "\"; textureceiling = \"" << s.ceilingTexture
            << "\"; lightlevel = " << s.light << "; }\n";
    for (const auto& s : m.sides)
        out << "sidedef { sector = " << s.sector << "; texturemiddle = \"" << s.middle << "\"; }\n";
    for (const auto& l : m.lines)
        out << "linedef { v1 = " << l.v1 << "; v2 = " << l.v2 << "; sidefront = " << l.front
            << "; blocking = true; special = " << l.special << "; playeruse = " << (l.playerUse ? "true" : "false") << "; }\n";
    for (const auto& t : m.things)
        out << "thing { x = " << t.x << "; y = " << t.y << "; angle = " << t.angle << "; type = " << t.type
            << "; skill1 = true; skill2 = true; skill3 = true; skill4 = true; skill5 = true; single = true; }\n";
    return out.str();
}

std::vector<uint8_t> WriteWAD(const Map& m, const RoomProfile& p, uint64_t seed)
{
    Require(Identifier(p.mapName) && Identifier(p.nextMap) && p.mapName != p.nextMap, "Invalid map identity or exit destination.");
    const std::vector<std::string> names = {p.mapName, "TEXTMAP", "ENDMAP", "MAPINFO"};
    const std::vector<std::string> data = {"", WriteUDMF(m, seed), "",
        "map " + p.mapName + " \"BlooM Engine - Procedural Room\"\n{\n next = \"" + p.nextMap + "\"\n}\n"};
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
