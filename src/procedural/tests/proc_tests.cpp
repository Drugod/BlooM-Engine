// SPDX-License-Identifier: GPL-3.0-or-later
#include "../proc_map.h"
#include "../proc_provider.h"
#include "../proc_grammar.h"
#include "../proc_shapes.h"
#include <algorithm>
#include <array>
#include <chrono>
#include <iostream>
#include <fstream>
#include <stdexcept>

static void Check(bool ok, const char* message)
{
    if (!ok) throw std::runtime_error(message);
}
template<class F> static void Reject(F fn)
{
    bool rejected = false;
    try { fn(); } catch (const std::runtime_error&) { rejected = true; }
    Check(rejected, "Invalid input accepted");
}
static BloomProc::Footprint Canonical(const BloomProc::Footprint& footprint)
{
    using namespace BloomProc;
    Footprint best;
    for (int transform = 0; transform < 8; ++transform)
    {
        Footprint candidate;
        int minX = 100, minY = 100;
        for (auto [x, y] : footprint)
        {
            if (transform & 1) x = -x;
            if (transform & 2) y = -y;
            if (transform & 4) std::swap(x, y);
            candidate.emplace(x, y);
            minX = std::min(minX, x);
            minY = std::min(minY, y);
        }
        Footprint normalized;
        for (auto [x, y] : candidate) normalized.emplace(x - minX, y - minY);
        if (best.empty() || normalized < best) best = std::move(normalized);
    }
    return best;
}

static void TestMultisector(const BloomProc::RoomProfile& profile)
{
    using namespace BloomProc;
    for (int rooms : {5, 10, 20})
    {
        LevelOptions options;
        options.rooms = rooms;
        bool branches = false, loops = false, bends = false, straight = false, direct = false;
        int highestLines = 0, highestSectors = 0, highestAttempts = 0;
        const auto start = std::chrono::steady_clock::now();
        for (uint64_t seed = 0; seed < 256; ++seed)
        {
            options.corridorWidth = 2 + int(seed % 2);
            options.roomSize = 1 + int(seed % 3);
            options.separation = int(seed % 17);
            options.branchChance = int(seed % 101);
            options.loopChance = int((seed * 37) % 101);
            const auto level = GenerateLevel(profile, options, seed);
            Check(level.topology.rooms == rooms && level.attempts >= 1 && level.attempts <= 12,
                "Wrong number of rooms or placement attempts.");
            std::vector<int> degrees(rooms);
            for (auto [a,b] : level.topology.links) { ++degrees[a]; ++degrees[b]; }
            branches |= *std::max_element(degrees.begin(), degrees.end()) >= 3;
            loops |= int(level.topology.links.size()) >= rooms;
            if (options.loopChance == 0)
                Check(int(level.topology.links.size()) == rooms - 1, "Zero loop chance produced a cycle.");
            if (options.branchChance == 0 && options.loopChance == 0)
                Check(*std::max_element(degrees.begin(), degrees.end()) == 2, "Linear profile branched.");
            const int directCount = int(std::count(level.corridors.begin(), level.corridors.end(), -1));
            direct |= directCount > 0;
            bends |= level.bends > 0;
            straight |= int(level.corridors.size()) > level.bends + directCount;
            highestLines = std::max(highestLines, int(level.map.lines.size()));
            highestSectors = std::max(highestSectors, int(level.map.sectors.size()));
            highestAttempts = std::max(highestAttempts, level.attempts);
            if (seed % 32 == 0)
            {
                MapProvider provider;
                const auto bytes = provider.Prepare(profile, seed, RoomLayout::Multisector, options);
                Check(*bytes == WriteWAD(level.map, profile, seed), "Different bytes for the same level recipe.");
                auto invalid = level;
                invalid.topology.links.pop_back();
                invalid.corridors.pop_back();
                Reject([&] { ValidateLevelTopology(invalid, options.corridorWidth * 48); });
                Reject([&] { ValidateLevelTopology(level, 10000); });
            }
        }
        Check(branches && loops && bends && straight && direct, "Missing topology or corridor coverage.");
        const auto ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count();
        std::cout << "Multisector: " << rooms << " rooms, 256 seeds, " << ms / 256
            << " ms/seed, max sectors " << highestSectors << ", max linedefs " << highestLines
            << ", max attempts " << highestAttempts << '\n';
    }
}

static void TestVertical(const BloomProc::RoomProfile& profile)
{
    using namespace BloomProc;
    for (int rooms : {5, 10, 20})
    for (int intensity : {1, 2})
    {
        LevelOptions options;
        options.rooms = rooms;
        options.verticality = intensity;
        int stairs = 0, lifts = 0, maxSectors = 0;
        int64_t verticesBefore = 0, verticesAfter = 0, linesBefore = 0, linesAfter = 0;
        const auto start = std::chrono::steady_clock::now();
        for (uint64_t seed = 0; seed < 256; ++seed)
        {
            options.corridorWidth = 2 + int(seed % 2);
            options.stepHeight = 12 + 4 * int(seed % 4);
            options.maxRise = 32 + 16 * int(seed % 5);
            options.treadCells = 1 + int(seed % 2);
            options.liftCells = 1 + int((seed / 2) % 2);
            options.clearance = 64 + 16 * int(seed % 5);
            const auto level = GenerateLevel(profile, options, seed);
            Check(level.transitions.size() == level.topology.links.size() &&
                level.map.sectors[0].floor == 0 && level.stairs + level.lifts > 0, "Missing vertical geometry.");
            for (auto [a,b] : level.topology.links)
                Check(std::abs(level.map.sectors[a].floor-level.map.sectors[b].floor) <= options.maxRise,
                    "Vertical difference exceeded configured limit.");
            for (const auto& t : level.transitions)
                if (t.lift < 0)
                    for (size_t i = 1; i < t.chain.size(); ++i)
                        Check(std::abs(level.map.sectors[t.chain[i]].floor-level.map.sectors[t.chain[i-1]].floor)
                            <= options.stepHeight, "Riser exceeded configured limit.");
            Check(int(level.map.lines.size()) < level.originalLines &&
                int(level.map.vertices.size()) < level.originalVertices, "No safe collinear reduction.");
            stairs += level.stairs;
            lifts += level.lifts;
            verticesBefore += level.originalVertices;
            verticesAfter += level.map.vertices.size();
            linesBefore += level.originalLines;
            linesAfter += level.map.lines.size();
            maxSectors = std::max(maxSectors,int(level.map.sectors.size()));
            if (seed % 64 == 0)
            {
                const auto artifact = WriteWAD(level.map, profile, seed);
                MapProvider provider;
                Check(*provider.Prepare(profile,seed,RoomLayout::Multisector,options) == artifact,
                    "Vertical level is not reproducible.");
                auto blocked = level;
                auto portal = std::find_if(blocked.map.lines.begin(),blocked.map.lines.end(),
                    [](const Linedef& line) { return !line.blocking && line.special == 0; });
                Check(portal != blocked.map.lines.end(), "Expected a walkable portal.");
                portal->blocking = true;
                blocked.map.sides[portal->front].middle = profile.wall;
                blocked.map.sides[portal->back].middle = profile.wall;
                Reject([&] { ValidateLevelTopology(blocked,options.corridorWidth*48); });
            }
        }
        Check(stairs > 0 && lifts > 0, "Vertical profile lacks stairs or lifts.");
        const auto ms = std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-start).count();
        std::cout << "Vertical: " << rooms << " rooms, profile " << intensity << ", 256 seeds, " << ms/256
            << " ms/seed, max sectors " << maxSectors << ", stairs " << stairs << ", lifts " << lifts
            << ", vertices " << verticesBefore << " -> " << verticesAfter
            << ", linedefs " << linesBefore << " -> " << linesAfter << '\n';
    }
}

static bool PrintProbe(const BloomProc::RoomProfile& profile, bool lift)
{
    using namespace BloomProc;
    LevelOptions options;
    options.verticality = 2;
    options.stairWeight = lift ? 0 : 100;
    options.liftWeight = lift ? 100 : 0;
    for (uint64_t seed = 12345; seed < 12400; ++seed)
    {
        const auto level = GenerateLevel(profile,options,seed);
        auto portal = [&](int from, int to, int& x, int& y)
        {
            int lo = 24001, hi = -24001;
            for (const auto& l : level.map.lines)
            {
                if (l.blocking || l.back < 0) continue;
                const int a = level.map.sides[l.front].sector, b = level.map.sides[l.back].sector;
                if (!((a == from && b == to) || (a == to && b == from))) continue;
                const auto& p = level.map.vertices[l.v1];
                const auto& q = level.map.vertices[l.v2];
                if (p.y != q.y) return false;
                // Front is right of v1→v2; verify travel is north on this portal.
                if ((p.x < q.x) != (a == from)) return false;
                lo = std::min(lo,std::min(p.x,q.x));
                hi = std::max(hi,std::max(p.x,q.x));
                y = p.y;
            }
            x = (lo+hi)/2;
            return hi-lo >= 96;
        };
        for (const auto& t : level.transitions)
        {
            const auto& c = t.chain;
            if (c.size() < 5 || (t.lift >= 0) != lift) continue;
            const int south = c[1], north = c[c.size()-2];
            const int southZ = level.map.sectors[south].floor, northZ = level.map.sectors[north].floor;
            if (southZ >= northZ) continue; // Both tests begin at the low south end.
            int x1 = 0, y1 = 0, x2 = 0, y2 = 0;
            if (portal(south,c[2],x1,y1) && portal(c[c.size()-3],north,x2,y2)
                && x1 == x2 && y2 > y1)
            {
                std::cout << seed << ' ' << x1 << ' ' << y1-24 << ' ' << y2+24 << ' '
                    << southZ << ' ' << northZ << ' ' << t.lift << '\n';
                return true;
            }
        }
    }
    return false;
}

static void TestArchitecture(const BloomProc::RoomProfile& profile)
{
    using namespace BloomProc;
    std::array<int, size_t(ShapeFamily::Count)> families{};
    std::set<Footprint> footprints;
    bool variedProportions = false;
    MapProvider provider;
    for (uint64_t seed = 0; seed < 256; ++seed)
    {
        const auto room = GenerateArchitecturalRoom(profile, seed);
        ++families.at(size_t(room.family));
        footprints.insert(Canonical(room.footprint));
        Check(room.connections.size() + 1 == room.map.lines.size(), "Boundary connection count mismatch");
        for (const auto& connection : room.connections)
        {
            const auto& wall = room.map.lines.at(connection.line);
            const auto& a = room.map.vertices.at(wall.v1);
            const auto& b = room.map.vertices.at(wall.v2);
            Check(connection.width >= 96 && wall.special == 0 &&
                connection.center.x * 2 == a.x + b.x && connection.center.y * 2 == a.y + b.y &&
                connection.outward.x * (a.y - b.y) + connection.outward.y * (b.x - a.x) == connection.width,
                "Invalid connection geometry");
        }
        const auto& player = room.map.things.front();
        int ahead = 4097;
        bool exitFirst = false;
        int cellX = 0, cellY = 0;
        for (const auto& wall : room.map.lines)
        {
            const auto& a = room.map.vertices[wall.v1];
            const auto& b = room.map.vertices[wall.v2];
            if (a.x != b.x) cellX = std::abs(b.x - a.x);
            if (a.y != b.y) cellY = std::abs(b.y - a.y);
            if (a.y == b.y && a.y > player.y && a.y < ahead &&
                std::min(a.x, b.x) < player.x && player.x < std::max(a.x, b.x))
            {
                ahead = a.y;
                exitFirst = wall.playerUse && wall.special == 243;
            }
        }
        Check(player.angle == 90 && exitFirst, "First wall ahead of the start is not the exit");
        variedProportions |= cellX != cellY;
        const auto bytes = WriteWAD(room.map, profile, seed);
        provider.Reset();
        const auto handle = provider.Prepare(profile, seed, RoomLayout::Architectural);
        Check(*handle == bytes && provider.Find(profile.mapName) == handle, "Provider changed generated bytes");
    }
    for (auto count : families) Check(count > 0, "Unrepresented architectural family");
    Check(variedProportions && footprints.size() >= 80, "Insufficient shape variety after normalization");

    Footprint footprint{{0,0}, {1,0}, {2,0}, {0,1}, {1,1}, {2,1}, {0,2}, {1,2}, {2,2}};
    const auto original = footprint;
    for (const CellEdit edit : {CellEdit{{1,1}, false, true}, CellEdit{{1,1}, true, false},
            CellEdit{{3,3}, false, true}, CellEdit{{7,7}, false, true}})
    {
        Check(!RewriteFootprint(footprint, std::span(&edit, 1)) && footprint == original,
            "Rejected rewrite modified the footprint");
    }
    const std::array valid{CellEdit{{0,0}, true, false}, CellEdit{{3,1}, false, true}};
    Check(RewriteFootprint(footprint, valid) && !footprint.contains({0,0}) && footprint.contains({3,1}),
        "Valid composition was rejected");
    std::cout << "Architectural grammar: 256 seeds, " << footprints.size() << " normalized footprints, seven families\n";
}

int main(int argc, char** argv)
{
    using namespace BloomProc;
    try
    {
        const RoomProfile p = {512, 512, 128, "STARTAN3", "FLOOR0_1", "CEIL1_1", "SW1BRCOM", "BPR001", "MAP02"};
        if (argc == 3 && std::string_view(argv[1]) == "--exits")
        {
            LevelOptions options;
            options.rooms = int(ParseSeed(argv[2]));
            for (uint64_t seed : {12345, 12346})
            {
                const auto exit = GenerateLevel(p, options, seed).exitApproach;
                std::cout << exit.x << ' ' << exit.y << '\n';
            }
            return 0;
        }
        if (argc == 4 && std::string_view(argv[1]) == "--vertical-exits")
        {
            LevelOptions options;
            options.rooms = int(ParseSeed(argv[2]));
            options.verticality = int(ParseSeed(argv[3]));
            for (uint64_t seed : {12345, 12346})
            {
                const auto exit = GenerateLevel(p,options,seed).exitApproach;
                std::cout << exit.x << ' ' << exit.y << '\n';
            }
            return 0;
        }
        if (argc == 3 && std::string_view(argv[1]) == "--probe")
            return PrintProbe(p,std::string_view(argv[2]) == "lift") ? 0 : 1;
        TestArchitecture(p);
        TestMultisector(p);
        TestVertical(p);
        auto m = GenerateRoom(p, 12345);
        const auto a = WriteWAD(m, p, 12345);
        Check(a == WriteWAD(GenerateRoom(p, 12345), p, 12345), "Non-deterministic artifact");
        Check(a != WriteWAD(GenerateRoom(p, 12346), p, 12346), "Seed not recorded");
        MapProvider provider;
        auto first = provider.Prepare(p, 12345);
        for (int i = 0; i < 32; ++i)
        {
            Check(provider.Find("bpr001") == first, "Lookup replaced the artifact");
            Check(!provider.Find("BPR002") && !provider.Find("MAP01"), "Lookup published an absent map");
        }
        auto next = p;
        next.mapName = MapProvider::Second;
        auto second = provider.Prepare(next, 12346);
        Check(second != first && provider.Find(MapProvider::Second) == second, "Map identity collision");
        std::weak_ptr<const WadBytes> lifetime = first;
        provider.Reset();
        Check(!provider.Find(p.mapName) && !provider.Find(next.mapName), "Session was not cleared");
        Check(!lifetime.expired() && *first == a, "Outstanding reader lost access after reset");
        first.reset();
        Check(lifetime.expired(), "Artifact retained after final reader release");
        Check(*provider.Prepare(p, 12345) == a, "Fresh session changed the map bytes");
        std::array<bool, 4> rotations{};
        for (uint64_t seed = 0; seed < 64; ++seed)
        {
            const auto grammar = GenerateGrammarRoom(p, seed);
            int area = 0;
            bool hasInwardCorner = false;
            for (const auto& wall : grammar.lines)
            {
                const auto& v = grammar.vertices[wall.v1];
                const auto& w = grammar.vertices[wall.v2];
                const auto& x = grammar.vertices[(wall.v2 + 1) % grammar.vertices.size()];
                area += v.x * w.y - v.y * w.x;
                hasInwardCorner |= (w.x - v.x) * (x.y - w.y) - (w.y - v.y) * (x.x - w.x) > 0;
            }
            Check(area == -2 * 12 * 128 * 128 && hasInwardCorner, "ROOT_L1 lost its concave footprint");
            rotations.at(grammar.things[0].angle / 90) = true;
            provider.Reset();
            const auto artifact = provider.Prepare(p, seed, RoomLayout::RootGrammar);
            Check(*artifact == WriteWAD(grammar, p, seed), "Provider changed the grammar output");
            Check(provider.Find("BPR001") == artifact, "Grammar artifact was not published");
            provider.Reset();
            Check(*provider.Prepare(p, seed, RoomLayout::RootGrammar) == *artifact, "Grammar is not reproducible");
        }
        for (bool tested : rotations) Check(tested, "Missing quarter-turn coverage");
        auto crossing = GenerateRoom(p, 0);
        crossing.vertices = {{0, 0}, {0, 512}, {512, 512}, {512, 128},
            {-128, 128}, {-128, 384}, {384, 384}, {384, 0}};
        crossing.lines.clear();
        crossing.sides.resize(crossing.vertices.size(), {0, p.wall});
        for (int i = 0; i < int(crossing.vertices.size()); ++i)
            crossing.lines.push_back({i, (i + 1) % int(crossing.vertices.size()), i, i == 1 ? 243 : 0, i == 1});
        Reject([&] { ValidateRoom(crossing); });
        if (argc == 2)
        {
            std::ofstream output(argv[1], std::ios::binary);
            output.write(reinterpret_cast<const char*>(a.data()), std::streamsize(a.size()));
            output.close();
            Check(bool(output), "Cannot export test artifact");
        }
        Check(ParseSeed("18446744073709551615") == UINT64_MAX, "Maximum seed rejected");
        for (const auto* value : {"", "-1", "+1", "123x", "18446744073709551616", " 1"})
            Reject([&] { ParseSeed(value); });
        m.lines[0].v2 = 99; Reject([&] { ValidateRoom(m); });
        m = GenerateRoom(p, 0); m.vertices[1] = m.vertices[0]; Reject([&] { ValidateRoom(m); });
        m = GenerateRoom(p, 0); m.things[0].x = 0; Reject([&] { ValidateRoom(m); });
        m = GenerateRoom(p, 0); m.sectors[0].ceiling = 32; Reject([&] { ValidateRoom(m); });
        m = GenerateRoom(p, 0); m.lines[1].special = 0; Reject([&] { ValidateRoom(m); });
        m = GenerateRoom(p, 0); m.sides[0].middle = "BAD\"NAME"; Reject([&] { ValidateRoom(m); });
        auto invalid = p; invalid.width = 0; Reject([&] { GenerateRoom(invalid, 0); });
        std::cout << "PASS: deterministic WAD, seed boundaries, invalid references, degenerate geometry, spawn clearance, headroom, exit, names, dimensions\n";
        return 0;
    }
    catch (const std::exception& e) { std::cerr << e.what() << '\n'; return 1; }
}
