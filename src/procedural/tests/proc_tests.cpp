// SPDX-License-Identifier: GPL-3.0-or-later
#include "../proc_map.h"
#include "../proc_provider.h"
#include "../proc_grammar.h"
#include <array>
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
int main(int argc, char** argv)
{
    using namespace BloomProc;
    try
    {
        const RoomProfile p = {512, 512, 128, "STARTAN3", "FLOOR0_1", "CEIL1_1", "SW1BRCOM", "BPR001", "MAP02"};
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
