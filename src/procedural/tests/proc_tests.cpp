// SPDX-License-Identifier: GPL-3.0-or-later
#include "../proc_map.h"
#include "../proc_provider.h"
#include "../proc_grammar.h"
#include "../proc_shapes.h"
#include "../proc_doom_combat.h"
#include "../obsidian/grower.h"
#include <algorithm>
#include <array>
#include <chrono>
#include <iostream>
#include <fstream>
#include <future>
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

static void TestDetails(const BloomProc::RoomProfile& profile)
{
    using namespace BloomProc;
    constexpr int seeds = 512;
    int previousCount = 0;
    for (int detail = 0; detail <= 3; ++detail)
    {
        DetailCounts counts{};
        int sectors = 0, vertices = 0, lines = 0, linesBefore = 0, sharedWindows = 0;
        const auto start = std::chrono::steady_clock::now();
        for (uint64_t seed = 0; seed < seeds; ++seed)
        {
            LevelOptions options;
            options.rooms = std::array{5,10,20}[seed%3];
            options.verticality = int((seed/3)%3);
            options.detail.profile = detail;
            const auto level = GenerateLevel(profile,options,seed);
            const auto& map = level.map;
            for (size_t kind = 0; kind < counts.size(); ++kind) counts[kind] += level.detailCounts[kind];
            sectors += int(map.sectors.size());
            vertices += int(map.vertices.size());
            lines += int(map.lines.size());
            linesBefore += level.originalLines;
            if (detail)
            {
                Check(map.lines.size() <= size_t(options.detail.lines) &&
                    map.vertices.size() <= size_t(options.detail.vertices) &&
                    map.sectors.size() <= size_t(options.detail.sectors), "Detail budget exceeded.");
                const auto windows = std::count_if(map.lines.begin(),map.lines.end(),[&](const Linedef& l)
                {
                    if (!l.visual) return false;
                    Check(l.blocking && l.back >= 0 && l.special == 0, "Unsafe window.");
                    if (!level.sealedDetails.contains(map.sides[l.front].sector) &&
                        !level.sealedDetails.contains(map.sides[l.back].sector)) ++sharedWindows;
                    return true;
                });
                Check(windows == level.detailCounts[size_t(DetailKind::Window)], "Window count differs from geometry.");
            }
            if (seed%37 == 0)
            {
                const auto wad = WriteWAD(map,profile,seed);
                const std::string_view bytes(reinterpret_cast<const char*>(wad.data()),wad.size());
                Check((bytes.find(" sky1 = \"SKY1\"") != std::string_view::npos) == bool(detail),
                    "Exported sky metadata differs from the profile.");
                MapProvider provider;
                Check(*provider.Prepare(profile,seed,RoomLayout::Multisector,options) == wad,
                    "Detailed level is not reproducible.");
                if (!detail) continue;
                auto baseOptions = options;
                baseOptions.recipeVersion = RecipeVersion(options);
                baseOptions.detail.profile = 0;
                const auto base = GenerateLevel(profile,baseOptions,seed);
                Check(level.topology.links == base.topology.links && level.stairs == base.stairs &&
                    level.lifts == base.lifts && level.attempts == base.attempts, "Detail changed the base routes.");
                auto invalid = level;
                auto window = std::find_if(invalid.map.lines.begin(),invalid.map.lines.end(),
                    [](const Linedef& l) { return l.visual; });
                if (window != invalid.map.lines.end())
                {
                    window->blocking = false;
                    Reject([&] { ValidateLevelTopology(invalid,96); });
                }
            }
        }
        int total = 0;
        for (int n : counts) total += n;
        Check(detail ? total > previousCount : total == 0, "Detail density does not increase by profile.");
        if (detail)
            for (int n : counts) Check(n > 0, "Missing detail rule coverage.");
        if (detail) Check(sharedWindows > 0, "Missing windows between rooms.");
        previousCount = total;
        const auto ms = std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-start).count();
        std::cout << "Detail " << detail << ": " << seeds << " seeds, " << ms/seeds << " ms/seed, means sectors/vertices/lines "
            << sectors/seeds << '/' << vertices/seeds << '/' << lines/seeds << " (lines before " << linesBefore/seeds
            << "), rule counts";
        for (int n : counts) std::cout << ' ' << n;
        std::cout << ", inter-room windows " << sharedWindows << '\n';
    }
    LevelOptions limited;
    limited.recipeVersion = 2;
    const auto base = GenerateLevel(profile,limited,14);
    auto stripped = limited;
    stripped.detail.profile = 3;
    stripped.detail.density = stripped.detail.lighting = stripped.detail.outdoors = 0;
    const auto neutral = GenerateLevel(profile,stripped,14);
    Check(neutral.map.sectors.size() == base.map.sectors.size(), "Zero detail density added sectors.");
    Check(std::all_of(neutral.detailCounts.begin(),neutral.detailCounts.end(),[](int n) { return n == 0; }),
        "Disabled detail rules generated features.");
    for (size_t i = 0; i < base.map.sectors.size(); ++i)
        Check(neutral.map.sectors[i].light == base.map.sectors[i].light, "Zero contrast changed lighting.");
    limited.detail.profile = 3;
    limited.detail.sectors = int(base.map.sectors.size());
    const auto capped = GenerateLevel(profile,limited,14);
    Check(capped.detailPassages.empty() && capped.sealedDetails.empty(), "Sector budget accepted extra sectors.");
    limited.detail.lines = limited.detail.vertices = 4;
    Reject([&] { GenerateLevel(profile,limited,14); });
}

static bool PrintProbe(const BloomProc::RoomProfile& profile, bool lift, int detail)
{
    using namespace BloomProc;
    LevelOptions options;
    options.verticality = 2;
    options.detail.profile = detail;
    options.stairWeight = lift ? 0 : 100;
    options.liftWeight = lift ? 100 : 0;
    for (uint64_t seed = 12345; seed < 12400; ++seed)
    {
        const auto level = GenerateLevel(profile,options,ProceduralRecipe{seed,RecipeVersion(options)}.MapSeed(0));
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

static bool PrintDetailProbe(const BloomProc::RoomProfile& profile)
{
    using namespace BloomProc;
    LevelOptions options;
    options.detail.profile = 3;
    for (uint64_t seed = 12345; seed < 12450; ++seed)
    {
        const auto level = GenerateLevel(profile,options,ProceduralRecipe{seed,RecipeVersion(options)}.MapSeed(0));
        const auto& m = level.map;
        const Linedef* window = nullptr;
        const Linedef* outdoor = nullptr;
        const Linedef* platform = nullptr;
        for (const auto& line : m.lines)
        {
            if (line.back < 0) continue;
            const auto front = m.sides[line.front].sector, back = m.sides[line.back].sector;
            const auto& a = m.sectors[front];
            const auto& b = m.sectors[back];
            if (line.visual && a.floor == b.floor) window = &line;
            if (!line.blocking && front < level.topology.rooms && back >= level.topology.rooms &&
                a.ceilingTexture == "F_SKY1" && b.ceilingTexture != "F_SKY1" && a.floor == b.floor)
                outdoor = &line;
            if (!line.blocking && level.detailPassages.contains({front,back}) &&
                b.floor-a.floor == 16 && b.ceilingTexture != "F_SKY1") platform = &line;
        }
        if (!window || !outdoor || !platform) continue;
        std::cout << seed << '\n';
        auto print = [&](const Linedef& l, bool reverse)
        {
            const auto& a = m.vertices[l.v1];
            const auto& b = m.vertices[l.v2];
            const bool horizontal = a.y == b.y;
            const int direction = ((horizontal ? b.x > a.x : a.y > b.y) != reverse) ? 1 : -1;
            const int x = horizontal ? (a.x+b.x)/2 : a.x-direction*24;
            const int y = horizontal ? a.y-direction*24 : (a.y+b.y)/2;
            std::cout << x << ' ' << y << ' ' << (horizontal ? a.y : a.x) << ' ' << direction << ' '
                << (horizontal ? 'Y' : 'X') << '\n';
        };
        print(*window,false);
        print(*outdoor,true); // Start indoors.
        print(*platform,false); // Start on the lower floor.
        return true;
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

static void TestAudit(const BloomProc::RoomProfile& profile)
{
    using namespace BloomProc;
    int accepted = 0;
    auto verify = [&](bool ok, const char* message)
    {
        if (!ok) { std::cerr << "Audit failure: " << message << '\n'; ++accepted; }
    };
    auto rejected = [&](const Map& map, const char* message)
    {
        try { WriteWAD(map,profile,12345); }
        catch (const std::runtime_error&) { return; }
        verify(false,message);
    };
    LevelOptions options;
    options.verticality = 1;
    options.detail.profile = 3;
    options.clearance = 192;
    const auto level = GenerateLevel(profile,options,ProceduralRecipe{12345,2}.MapSeed(0));
    int clearance = 4096;
    for (const auto& l : level.map.lines)
        if (!l.blocking)
        {
            const auto& a = level.map.sectors.at(level.map.sides.at(l.front).sector);
            const auto& b = level.map.sectors.at(level.map.sides.at(l.back).sector);
            clearance = std::min(clearance,std::min(a.ceiling,b.ceiling)-std::max(a.floor,b.floor));
        }
    std::cout << "Audit: minimum portal clearance " << clearance << '\n';
    verify(clearance >= 192,"portal violates requested clearance");
    auto map = level.map;
    map.things[0].x = 23999;
    rejected(map,"spawn outside coverage");
    const auto& wall = *std::find_if(map.lines.begin(),map.lines.end(),
        [](const Linedef& line) { return line.back == -1 && line.blocking; });
    const auto v = map.vertices[wall.v1], w = map.vertices[wall.v2];
    map.things[0].x = (v.x+w.x)/2;
    map.things[0].y = (v.y+w.y)/2;
    rejected(map,"spawn on wall");

    auto fixture = GenerateRoom(profile,12345);
    auto appendBox = [&](int x, int y, int width, int height)
    {
        const int first = int(fixture.vertices.size()), room = int(fixture.sectors.size());
        auto sector = fixture.sectors.front();
        fixture.sectors.push_back(sector);
        fixture.vertices.insert(fixture.vertices.end(),{{x,y},{x,y+height},{x+width,y+height},{x+width,y}});
        for (int i = 0; i < 4; ++i)
        {
            fixture.lines.push_back({first+i,first+(i+1)%4,int(fixture.sides.size())});
            fixture.sides.push_back({room,profile.wall});
        }
    };
    appendBox(128,128,64,64);
    rejected(fixture,"nested sector overlap");
    for (int i = 4; i < 8; ++i) fixture.vertices[i].x += 350;
    rejected(fixture,"crossed sector edges");
    fixture.vertices[4] = {512,128}; fixture.vertices[5] = {512,192};
    fixture.vertices[6] = {576,192}; fixture.vertices[7] = {576,128};
    rejected(fixture,"unwelded seam");
    for (int i = 4; i < 8; ++i) fixture.vertices[i].x += 200;
    fixture.things[0].x = 5;
    rejected(fixture,"insufficient spawn radius");
    fixture.things[0].x = 256;
    fixture.lines.back().front = 500;
    rejected(fixture,"invalid sidedef reference");
    fixture.lines.back().front = 7;
    fixture.lines.back().v2 = fixture.lines.back().v1;
    rejected(fixture,"degenerate boundary");
    auto room = GenerateRoom(profile,12345);
    room.vertices[3] = room.vertices[0];
    rejected(room,"duplicate room vertex");
    Check(accepted == 0,"Audit regressions failed");
}

static void RunProgressionCorpus(const BloomProc::RoomProfile& profile, bool quest, int variant, int count)
{
    using namespace BloomProc;
    Check(variant >= 0 && variant < (quest ? 4 : 5) && count > 0,"Invalid corpus settings.");
    const auto start = std::chrono::steady_clock::now();
    int candidates = 0, rejected = 0, valid = 0, maxV = 0, maxL = 0, maxS = 0, maxAttempts = 0, viewRetries = 0;
    std::map<std::string,int> reasons;
    std::set<uint64_t> structures;
    for (int i = 0; i < count; ++i)
    {
        LevelOptions options;
        QuestOptions progression;
        DirectorOptions director;
        options.rooms = quest ? std::array{8,12,20}[i%3] : std::array{6,10,20,10,20}[variant];
        options.verticality = quest ? i%3 : std::array{0,1,1,0,2}[variant];
        options.detail.profile = quest ? 1+i%2 : std::array{0,1,2,3,3}[variant];
        options.roomSize = 1+i%2;
        if (quest)
        {
            progression.keys = variant;
            progression.objectives = std::array{3,1,4,5}[variant];
            progression.secrets = std::min(std::min(variant+1,3),options.rooms-6);
            progression.dependencies = std::array{0,35,60,100}[variant];
        }
        try
        {
            DesignReport d;
            QuestReport q;
            const auto level = quest ? GenerateQuest(profile,options,director,progression,uint64_t(i),&q) :
                GenerateDirectedLevel(profile,options,director,uint64_t(i),&d);
            candidates += quest ? q.candidates : d.candidates;
            rejected += quest ? q.rejected : director.candidates-d.candidates;
            viewRetries += quest ? q.sightlineRetries : d.sightlineRetries;
            const auto& rejection = quest ? q.rejection : d.rejection;
            if (!rejection.empty()) ++reasons[rejection];
            if (quest) structures.insert(q.structure);
            maxV = std::max(maxV,int(level.map.vertices.size()));
            maxL = std::max(maxL,int(level.map.lines.size()));
            maxS = std::max(maxS,int(level.map.sectors.size()));
            maxAttempts = std::max(maxAttempts,level.attempts);
            if (i%64 == 0)
            {
                const auto second = quest ? GenerateQuest(profile,options,director,progression,uint64_t(i)) :
                    GenerateDirectedLevel(profile,options,director,uint64_t(i));
                Check(WriteWAD(level.map,profile,i) == WriteWAD(second.map,profile,i),"Corpus changed on replay.");
            }
            ++valid;
        }
        catch (const std::exception& error)
        {
            ++reasons[error.what()];
            std::cerr << "Rejected seed " << i << ": " << error.what() << '\n';
        }
    }
    const auto ms = std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-start).count();
    std::cout << (quest ? "Quest" : "Director") << ' ' << variant << ": valid " << valid << '/' << count <<
        ", candidates " << candidates << ", rejected " << rejected << ", max realization attempts " << maxAttempts <<
        ", view retries " << viewRetries << ", structures " << structures.size() <<
        ", max sectors/vertices/lines " << maxS << '/' << maxV << '/' << maxL <<
        ", mean ms " << ms/count << '\n';
    for (const auto& [reason,n] : reasons) std::cout << n << ": " << reason << '\n';
    Check(valid == count,"Corpus rejected complete maps.");
}

static void RunCombatCorpus(const BloomProc::RoomProfile& profile,int variant,int count)
{
    using namespace BloomProc;
    Check(variant >= 0 && variant <= 2 && count > 0,"Invalid combat corpus settings.");
    const auto catalog = DoomCombatCatalog();
    const auto started = std::chrono::steady_clock::now();
    int passed = 0, rejected = 0, positions = 0, delayed = 0, maximumActors = 0;
    std::array<int,size_t(EncounterKind::Count)> families{};
    for (int i = 0; i < count; ++i)
    {
        try
        {
            LevelOptions options;
            options.rooms = std::array{8,12,20}[i%3];
            options.verticality = (i/3)%3;
            options.detail.profile = 1+i%2;
            CombatReport report;
            CombatOptions combat;
            combat.intensity = variant;
            const auto level = GenerateCombat(profile,options,{},{},catalog,combat,i,nullptr,&report);
            if (i%64 == 0)
            {
                const auto again = GenerateCombat(profile,options,{},{},catalog,combat,i);
                Check(WriteWAD(level.map,profile,i) == WriteWAD(again.map,profile,i),"Combat replay changed.");
                ++combat.populationSeed;
                const auto alternate = GenerateCombat(profile,options,{},{},catalog,combat,i);
                Check(alternate.designCells == level.designCells && alternate.map.sectors.size() == level.map.sectors.size(),
                    "Population seed changed architecture.");
            }
            Check(report.threat[0] <= report.threat[1] && report.threat[1] <= report.threat[2] &&
                report.threat[0] > 0 && report.encounters > 0,"Invalid combat tier budgets.");
            ++passed;
            rejected += report.rejectedCandidates;
            positions += report.rejectedPositions;
            delayed += report.delayed;
            maximumActors = std::max(maximumActors,int(level.map.things.size()));
            for (size_t j = 0; j < families.size(); ++j) families[j] += report.families[j];
        }
        catch (const std::exception& error) { std::cerr << "Combat seed " << i << ": " << error.what() << '\n'; }
    }
    std::cout << "Combat " << variant << ": " << passed << '/' << count << ", " << rejected << " rejected candidates, " <<
        positions << " rejected positions, " << delayed << " delayed groups, max things " << maximumActors << ", mean " <<
        std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-started).count()/count << " ms. Families";
    for (int family : families) std::cout << ' ' << family;
    std::cout << '\n';
    Check(passed == count,"Combat corpus rejected complete maps.");
}

static void TestCombat(const BloomProc::RoomProfile& profile)
{
    using namespace BloomProc;
    LevelOptions options;
    options.rooms = 8;
    options.detail.profile = 1;
    options.separation = 0;
    const auto catalog = DoomCombatCatalog();
    CombatReport report;
    const auto seed = ProceduralRecipe{12345,2}.MapSeed(0);
    auto level = GenerateCombat(profile,options,{},{},catalog,{},seed,nullptr,&report);
    Check(report.delayed && report.threat[0] < report.threat[2] && report.ammoGranted[2] >= report.ammoEstimate[2],
        "Missing native combat difficulty, activation or resources.");
    const auto text = WriteUDMF(level.map,seed,2);
    Check(text.find("dormant = true") != std::string::npos && text.find("playercross = true") != std::string::npos,
        "Combat activation is missing from UDMF.");
    for (auto& line : level.map.lines)
        if (line.playerCross) { line.args[0] = 32766; break; }
    Reject([&] { WriteUDMF(level.map,seed,2); });
    std::cout << "Combat: native activation, difficulty tiers, resource budget and missing target rejection.\n";
}

static void RunObsidianCorpus(const BloomProc::RoomProfile& profile,int count,bool global)
{
    using namespace BloomProc;
    const auto started = std::chrono::steady_clock::now();
    int valid = 0, rules = 0, grammarAreas = 0, sectors = 0, diagonals = 0, caverns = 0, rejected = 0;
    int sprouts = 0, rejectedSites = 0, loops = 0, bends = 0, direct = 0;
    std::set<std::vector<std::pair<int,int>>> topologies;
    std::set<std::string_view> used;
    for (int seed = 0; seed < count; ++seed)
    {
        try
        {
            const auto growth = Obsidian::Grow(seed,4);
            used.insert(growth.rules.begin(),growth.rules.end());
            LevelOptions options;
            options.obsidian = true;
            options.obsidianGlobal = global;
            options.rooms = std::array{8,12,20}[seed%3];
            options.verticality = seed%3;
            options.detail.profile = 2;
            options.separation = 2;
            CombatReport report;
            const auto catalog = DoomCombatCatalog();
            auto level = GenerateCombat(profile,options,{},{},catalog,{},seed,nullptr,&report);
            Check(!global || (level.globalSprouts == options.rooms-1 && level.globalSeeds > 0),"Incomplete global sprout frontier.");
            const auto bytes = WriteWAD(level.map,profile,seed);
            Check(!PlanProgressionWalk(level).empty(),"Missing route after diagonal realization.");
            if (seed%16 == 0)
            {
                auto again = GenerateCombat(profile,options,{},{},catalog,{},seed);
                Check(bytes == WriteWAD(again.map,profile,seed),"Obsidian map changed across deterministic replay.");
                CombatOptions population;
                population.populationSeed = 1;
                const auto repopulated = GenerateCombat(profile,options,{},{},catalog,population,seed);
                Check(level.designCells == repopulated.designCells &&
                    level.obsidianDiagonals == repopulated.obsidianDiagonals,
                    "Combat population changed Obsidian architecture.");
            }
            ++valid;
            rules += level.obsidianRules;
            grammarAreas += level.obsidianAreas;
            sectors += level.obsidianSectors;
            diagonals += level.obsidianDiagonals;
            caverns += level.obsidianCaverns;
            rejected += report.rejectedCandidates;
            sprouts += level.globalSprouts;
            rejectedSites += level.globalRejected;
            loops += int(level.topology.links.size())-level.topology.rooms+1;
            bends += level.bends;
            direct += int(std::count(level.corridors.begin(),level.corridors.end(),-1));
            topologies.insert(level.topology.links);
        }
        catch (const std::exception& error) { std::cerr << "Obsidian seed " << seed << ": " << error.what() << '\n'; }
    }
    std::cout << "Obsidian " << valid << '/' << count << ", rules applied " << rules <<
        ", unique growth rules " << used.size() << ", grammar areas " << grammarAreas << ", area sectors " << sectors <<
        ", diagonal walls " << diagonals << ", caverns " << caverns << ", failed candidates " << rejected << '\n';
    std::cout << "Topology: " << topologies.size() << " distinct graphs, " << loops << " independent loops, " <<
        bends << " bent connections, " << direct << " direct connections, " << sprouts << " committed sprouts, " <<
        rejectedSites << " rejected positions; mean " << std::chrono::duration<double,std::milli>
            (std::chrono::steady_clock::now()-started).count()/count << " ms.\n";
    Check(valid == count,"Obsidian native corpus rejected full maps.");
    Check(diagonals > 0 && sectors > 0 && caverns > 0,"Obsidian output lacks diagonal walls, area sectors or caverns.");
    Check(!global || (direct > 0 && loops > 0 && bends > 0),"The global corpus lacks grammar sprouts or alternative connections.");
}

static void TestQuest(const BloomProc::RoomProfile& profile)
{
    using namespace BloomProc;
    LevelOptions options;
    options.rooms = 9;
    options.detail.profile = 1;
    QuestOptions settings;
    for (int keys = 0; keys <= 3; ++keys)
    {
        settings.keys = keys;
        settings.objectives = std::max(3,keys);
        QuestReport report;
        const auto level = GenerateQuest(profile,options,{},settings,12345,&report);
        Check(level.map.things.size() == size_t(keys+1) && level.map.noJump && report.secrets == settings.secrets &&
            report.mainDistance > 0 && report.candidates > 0,"Unexpected progression profile output.");
        const auto wad = WriteWAD(level.map,profile,12345);
        const auto copy = GenerateQuest(profile,options,{},settings,12345);
        Check(wad == WriteWAD(copy.map,profile,12345),"Quest generation is not deterministic.");
    }
    settings.keys = settings.objectives = 1;
    settings.secrets = 0;
    options.rooms = 6;
    options.recipeVersion = 2;
    auto plan = PlanQuest(options,{},settings,125);
    const auto okay = RealizeLevelPlan(profile,options,125,plan);
    ValidateQuest(plan,okay);
    plan.quest->objectives.front().room = plan.topology.exitRoom;
    const auto deadlock = RealizeLevelPlan(profile,options,125,plan);
    Reject([&] { ValidateQuest(plan,deadlock); });
    plan.quest->objectives.front().room = 4;
    std::erase_if(plan.quest->thresholds,[&](const Threshold& gate) {
        return gate.link.first == plan.topology.exitRoom || gate.link.second == plan.topology.exitRoom;
    });
    const auto bypass = RealizeLevelPlan(profile,options,125,plan);
    Reject([&] { ValidateQuest(plan,bypass); });
    std::cout << "Quest: four key profiles, deterministic PWADs, rejected self-lock and early exit.\n";
}

static void TestDirector(const BloomProc::RoomProfile& profile)
{
    using namespace BloomProc;
    LevelOptions options;
    options.detail.profile = 1;
    options.verticality = 1;
    DirectorOptions settings;
    std::set<std::vector<uint8_t>> examples;
    int viewSectors = 0;
    for (int rooms : {6,10,20})
        for (uint64_t seed = 0; seed < 16; ++seed)
        {
            options.rooms = rooms;
            DesignReport report;
            GeneratedLevel level;
            try { level = GenerateDirectedLevel(profile,options,settings,seed,&report); }
            catch (const std::runtime_error& error)
            {
                throw std::runtime_error("Director corpus "+std::to_string(rooms)+" rooms; seed "+
                    std::to_string(seed)+": "+error.what());
            }
            Check(report.detour > report.shortcut && report.candidates >= 1 &&
                report.candidates <= settings.candidates && level.topology.rooms == rooms,
                "Director failed the realized progression.");
            Check(level.topology.roles[1] == RoomRole::Hub && level.topology.roles[2] == RoomRole::Objective &&
                level.topology.roles[5] == RoomRole::Arena && level.map.sectors[1].ceiling > level.map.sectors[0].ceiling,
                "Director failed to realize the room roles.");
            viewSectors += report.sightlines;
            const auto wad = WriteWAD(level.map,profile,12345);
            Check(examples.insert(wad).second,"Director produced identical geometry for distinct corpus entries.");
            if (seed%5 == 0)
                Check(wad == WriteWAD(GenerateDirectedLevel(profile,options,settings,seed).map,profile,12345),
                    "Director output is not deterministic.");
        }
    // A public explicit plan permits validating mutations to geometry and actions.
    options.rooms = 6;
    options.recipeVersion = 2;
    settings.extraLinkChance = 0;
    const auto plan = PlanDesign(options,settings,12345);
    const auto level = RealizeLevelPlan(profile,options,12345,plan);
    const auto report = ValidateDesign(plan,level);
    auto missing = level;
    for (auto& line : missing.map.lines)
        if (line.special == missing.map.actions.openDoor) line.special = 0;
    Reject([&] { ValidateDesign(plan,missing); });
    auto unreserved = level;
    const auto occupied = unreserved.designCells.begin()->first;
    unreserved.reserved.push_back({occupied.first,occupied.second,occupied.first+1,occupied.second+1});
    Reject([&] { ValidateDesign(plan,unreserved); });
    auto wrongPlan = plan;
    wrongPlan.topology.links.pop_back();
    Reject([&] { ValidateDesign(wrongPlan,level); });
    settings.preferences.fill(0);
    Check(EvaluateDesign(plan,level,report,settings) == 0,"Disabled preferences still affect quality.");
    settings.weights.fill(0);
    Reject([&] { PlanDesign(options,settings,12345); });
    Check(viewSectors > 0,"No independent sightline survived the Director corpus.");
    auto unobstructed = options;
    unobstructed.verticality = 0;
    unobstructed.detail.profile = 0;
    DesignReport flat;
    GenerateDirectedLevel(profile,unobstructed,{},12345,&flat);
    Check(flat.shortcut < flat.detour,"Flat Director without detail did not preserve progression.");
    std::cout << "Director: " << examples.size() << " distinct realized levels; locked objective and exit audit; "
        << viewSectors << " candidates with extra sealed views.\n";
}

static void PrintGateProbes(const BloomProc::GeneratedLevel& level)
{
    const auto& map = level.map;
    std::cout << level.objectiveApproach.x << ' ' << level.objectiveApproach.y << '\n';
    std::set<int> printed;
    for (const auto& line : map.lines)
    {
        if (line.back < 0) continue;
        const int a = map.sides[line.front].sector, b = map.sides[line.back].sector;
        const int door = a == 1 && map.sectors[b].closedDoor ? b : b == 1 && map.sectors[a].closedDoor ? a : -1;
        if (door < 0 || !printed.insert(door).second) continue;
        const auto p = map.vertices[line.v1], q = map.vertices[line.v2];
        const bool horizontal = p.y == q.y;
        const int direction = ((horizontal ? p.x < q.x : p.y > q.y) == (a == 1)) ? 1 : -1;
        std::cout << (horizontal ? (p.x+q.x)/2 : p.x-direction*24) << ' '
            << (horizontal ? p.y-direction*24 : (p.y+q.y)/2) << ' ' << (horizontal ? p.y : p.x) << ' '
            << direction << ' ' << (horizontal ? 'Y' : 'X') << '\n';
    }
    Check(printed.size() == 2,"Expected two separate door faces on the hub.");
}

static void TestPublicationAndPlans(const BloomProc::RoomProfile& profile)
{
    using namespace BloomProc;
    LevelOptions options;
    options.detail.profile = 3;
    const ProceduralRecipe recipe{12345,2};
    const auto seed = recipe.MapSeed(0);
    Check(seed != recipe.MapSeed(1) && seed == ProceduralRecipe{12345,2}.MapSeed(0), "Invalid map seed derivation.");
    MapProvider provider;
    Reject([&] { provider.Prepare(profile,seed,RoomLayout::Multisector,options,nullptr,
        [](const Map&,const MapDescriptor&) { throw std::runtime_error("Missing texture"); }); });
    Check(!provider.Find(profile.mapName) && !provider.Describe(profile.mapName), "Rejected map was published.");
    const auto bytes = provider.Prepare(profile,seed,RoomLayout::Multisector,options);
    const auto* descriptor = provider.Describe(profile.mapName);
    Check(descriptor && descriptor->seed == seed && descriptor->sky == profile.palette.sky &&
        descriptor->destination == profile.nextMap && descriptor->noIntermission, "Incomplete published metadata.");
    const std::string_view contents(reinterpret_cast<const char*>(bytes->data()),bytes->size());
    Check(contents.find(" nointermission\n") != std::string_view::npos &&
        contents.find(descriptor->title) != std::string_view::npos, "MAPINFO differs from level descriptor.");
    auto badDescriptor = *descriptor;
    badDescriptor.destination = badDescriptor.name;
    Reject([&] { WriteWAD(GenerateLevel(profile,options,seed).map,badDescriptor); });

    const auto plan = CreateLevelPlan(options,seed);
    Check(WriteWAD(RealizeLevelPlan(profile,options,seed,plan).map,profile,seed) == *bytes,
        "Public plan and automatic plan realization differ.");
    auto interior = plan;
    interior.topology.roles.assign(options.rooms,RoomRole::Interior);
    const auto inside = RealizeLevelPlan(profile,options,seed,interior);
    Check(inside.detailCounts[size_t(DetailKind::Courtyard)] == 0, "Explicit interior role ignored.");
    interior.spatial.reserved.push_back({-500,-500,500,500});
    Reject([&] { RealizeLevelPlan(profile,options,seed,interior); });
    auto restrained = options;
    restrained.workCells = 1;
    Reject([&] { GenerateLevel(profile,restrained,seed); });
    restrained = options;
    restrained.detail.sectors = GeometryLimits::sectors+1;
    Reject([&] { ValidateLevelOptions(restrained); });
    auto impossibleView = plan;
    impossibleView.spatial.visualLinks = {{0,1}};
    auto vertical = options;
    vertical.verticality = 1;
    Reject([&] { RealizeLevelPlan(profile,vertical,seed,impossibleView); });

    auto synthetic = profile;
    synthetic.wall = "WALL";
    synthetic.floor = "FLOOR";
    synthetic.ceiling = "CEILING";
    synthetic.exitSwitch = "EXIT";
    synthetic.palette = {"COLUMN","FRAME","EXTERIOR","STEP","PLATFORM","YARD","SKYFLAT","SKY"};
    synthetic.actions = {7,10,50,32,105};
    synthetic.navigation = {18,60,20,72};
    const auto syntheticMap = GenerateLevel(synthetic,vertical,seed).map;
    Check(syntheticMap.navigation.radius == 18 && syntheticMap.things.front().type == 7 &&
        syntheticMap.sky == "SKY" && std::any_of(syntheticMap.lines.begin(),syntheticMap.lines.end(),
            [](const Linedef& line) { return line.special == 10; }),
        "Core ignored the supplied player, action or material profile.");
    WriteWAD(syntheticMap,synthetic,seed);

    const auto detailed = GenerateLevel(profile,options,seed);
    auto dim = options;
    dim.detail.lighting = 0;
    const auto dimmed = GenerateLevel(profile,dim,seed);
    Check(dimmed.map.lines.size() == detailed.map.lines.size() && dimmed.detailCounts == detailed.detailCounts &&
        dimmed.topology.links == detailed.topology.links, "Lighting changed architectural decisions.");
    for (size_t i = 0; i < detailed.map.lines.size(); ++i)
        Check(detailed.map.lines[i].v1 == dimmed.map.lines[i].v1 && detailed.map.lines[i].v2 == dimmed.map.lines[i].v2,
            "Lighting changed wall placement.");
    dim.detail.density = 0;
    const auto sparse = GenerateLevel(profile,dim,seed);
    Check(sparse.detailCounts[size_t(DetailKind::Courtyard)] > 0 &&
        sparse.detailCounts[size_t(DetailKind::Courtyard)] == detailed.detailCounts[size_t(DetailKind::Courtyard)],
        "Density changed courtyard decisions.");

    namespace fs = std::filesystem;
    const auto directory = fs::temp_directory_path() / ("bloom-proc-audit-" +
        std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    Check(fs::create_directory(directory),"Cannot create export test folder.");
    struct Cleanup
    {
        fs::path directory;
        ~Cleanup() { std::error_code error; fs::remove_all(directory,error); }
    } cleanup{directory};
    const auto target = directory/"export.wad";
    const WadBytes a{1,2,3}, b{4,5,6};
    auto publish = [&](const WadBytes& candidate)
    {
        try { ExportArtifact(target,candidate); return true; }
        catch (const std::runtime_error&) { return false; }
    };
    auto other = std::async(std::launch::async,[&]{ return publish(b); });
    const bool first = publish(a), second = other.get();
    Check(first != second,"Concurrent exports did not select one writer.");
    ExportArtifact(target,first ? a : b);
    Reject([&] { ExportArtifact(target,first ? b : a); });
    {
        std::ofstream file(target,std::ios::binary|std::ios::app);
        const std::array<char,4096> extra{};
        file.write(extra.data(),extra.size());
    }
    Reject([&] { ExportArtifact(target,a); });
    Check(fs::file_size(target) == 4099 && !fs::exists(directory/"export.wad.lock"),
        "Rejected export changed existing bytes or left its lock.");
    const auto longPath = directory/(std::string(220,'a') + ".wad");
    ExportArtifact(longPath,a);
    ExportArtifact(longPath,a);
}

int main(int argc, char** argv)
{
    using namespace BloomProc;
    try
    {
        const RoomProfile p = {512, 512, 128, "STARTAN3", "FLOOR0_1", "CEIL1_1", "SW1BRCOM", "BPR001", "MAP02",
            {"METAL","SUPPORT3","STONE2","STEP1","FLOOR4_8","FLAT5_4","F_SKY1","SKY1","BIGDOOR2","BIGDOOR7"},
            {}, {}, "doom2", {{13,1,"DOORRED"},{5,2,"DOORBLU"},{6,3,"DOORYEL"}}};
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
        const auto command = argc > 1 ? std::string_view(argv[1]) : std::string_view{};
        if ((command == "--obsidian-corpus" || command == "--obsidian-global-corpus") && argc == 3)
        {
            RunObsidianCorpus(p,int(ParseSeed(argv[2])),command == "--obsidian-global-corpus");
            return 0;
        }
        if (command == "--combat-corpus" && argc == 4)
        {
            RunCombatCorpus(p,int(ParseSeed(argv[2])),int(ParseSeed(argv[3])));
            return 0;
        }
        if (command == "--quest-walk" || command == "--director-walk" || command == "--quest-secrets" ||
            command == "--combat-walk" || command == "--combat-secrets" || command == "--obsidian-walk" ||
            command == "--obsidian-global-walk")
        {
            LevelOptions options;
            options.rooms = 8;
            options.detail.profile = 1;
            options.separation = 0;
            options.obsidianGlobal = command == "--obsidian-global-walk";
            options.obsidian = command == "--obsidian-walk" || options.obsidianGlobal;
            QuestOptions quest;
            const uint64_t seed = argc > 2 ? ParseSeed(argv[2]) : 12345;
            for (unsigned ordinal : {0,1})
            {
                const auto effective = ProceduralRecipe{seed,2}.MapSeed(ordinal);
                const auto level = (command == "--combat-walk" || command == "--combat-secrets" || options.obsidian) ?
                    GenerateCombat(p,options,{},quest,DoomCombatCatalog(),{},effective) :
                    command != "--director-walk" ? GenerateQuest(p,options,{},quest,effective) :
                    GenerateDirectedLevel(p,options,{},effective);
                const auto replay = PlanProgressionWalk(level,nullptr,
                    command=="--quest-secrets" || command=="--combat-secrets",command!="--director-walk");
                for (int sector : level.quest.shortcutGates)
                    std::cout << ordinal << " shortcut " << sector << '\n';
                for (int sector : level.quest.gates)
                    if (level.map.sectors[sector].raisedBarrier)
                        std::cout << ordinal << " barrier " << sector << '\n';
                for (size_t i = 0; i < replay.size(); ++i)
                {
                    const auto step = replay[i];
                    if (i > 0 && i+1 < replay.size() && replay[i-1].angle < 0 && step.angle < 0 && replay[i+1].angle < 0)
                    {
                        const auto a = replay[i-1].point, b = step.point, c = replay[i+1].point;
                        if (b.x-a.x == c.x-b.x && b.y-a.y == c.y-b.y) continue;
                    }
                    std::cout << ordinal << ' ' << step.point.x << ' ' << step.point.y << ' ' << step.angle << '\n';
                }
            }
            return 0;
        }
        if ((command == "--quest-corpus" || command == "--director-corpus") && argc == 4)
        {
            RunProgressionCorpus(p,command == "--quest-corpus",int(ParseSeed(argv[2])),int(ParseSeed(argv[3])));
            return 0;
        }
        if (command == "--quest")
        {
            LevelOptions options;
            options.verticality = 1;
            options.detail.profile = 1;
            QuestOptions quest;
            const uint64_t seed = argc > 2 ? ParseSeed(argv[2]) : 12345;
            if (argc > 3) options.rooms = int(ParseSeed(argv[3]));
            if (argc > 4) quest.keys = int(ParseSeed(argv[4]));
            if (argc > 5) quest.objectives = int(ParseSeed(argv[5]));
            if (argc > 6) quest.secrets = int(ParseSeed(argv[6]));
            QuestReport report;
            auto level = GenerateQuest(p,options,{},quest,ProceduralRecipe{seed,2}.MapSeed(0),&report);
            std::cout << "Quest: " << report.mainDistance << ' ' << report.savings << ' ' << report.secrets << ' '
                << report.candidates << ' ' << report.rejected << '\n';
            return 0;
        }
        if (command == "--director-tests") { TestDirector(p); return 0; }
        if (command == "--quest-tests") { TestQuest(p); return 0; }
        if (command == "--director" || command == "--director-probe")
        {
            LevelOptions options;
            options.detail.profile = 1;
            options.verticality = 1;
            if (argc > 3) options.rooms = int(ParseSeed(argv[3]));
            const uint64_t seed = argc > 2 ? ParseSeed(argv[2]) : 12345;
            for (unsigned ordinal : {0,1})
            {
                DesignReport design;
                const auto level = GenerateDirectedLevel(p,options,{},ProceduralRecipe{seed,2}.MapSeed(ordinal),&design);
                if (command == "--director-probe") { PrintGateProbes(level); return 0; }
                std::cout << design.objective.x << ' ' << design.objective.y << ' ' << level.exitApproach.x << ' '
                    << level.exitApproach.y << ' ' << design.detour << ' ' << design.shortcut << '\n';
            }
            return 0;
        }
        if (command == "--audit") { TestAudit(p); return 0; }
        if ((argc == 4 && command == "--vertical-exits") || (argc == 5 && command == "--detail-exits"))
        {
            LevelOptions options;
            options.rooms = int(ParseSeed(argv[2]));
            options.verticality = int(ParseSeed(argv[3]));
            if (argc == 5) options.detail.profile = int(ParseSeed(argv[4]));
            for (unsigned ordinal : {0,1})
            {
                const auto exit = GenerateLevel(p,options,ProceduralRecipe{12345,RecipeVersion(options)}.MapSeed(ordinal)).exitApproach;
                std::cout << exit.x << ' ' << exit.y << '\n';
            }
            return 0;
        }
        if ((argc == 3 || argc == 4) && command == "--probe")
            return PrintProbe(p,std::string_view(argv[2]) == "lift",argc == 4 ? int(ParseSeed(argv[3])) : 0) ? 0 : 1;
        if (command == "--detail-probe")
            return PrintDetailProbe(p) ? 0 : 1;
        TestArchitecture(p);
        TestMultisector(p);
        TestVertical(p);
        TestDetails(p);
        TestAudit(p);
        TestPublicationAndPlans(p);
        TestDirector(p);
        TestQuest(p);
        TestCombat(p);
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
