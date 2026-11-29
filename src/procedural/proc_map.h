// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <cstdint>
#include <string>
#include <vector>

namespace BloomProc
{
struct Vertex { int x, y; };
struct Linedef { int v1, v2, front; int special = 0; bool playerUse = false; };
struct Sidedef { int sector; std::string middle; };
struct Sector { int floor, ceiling, light; std::string floorTexture, ceilingTexture; };
struct Thing { int x, y, angle, type; };
struct Map
{
    std::vector<Vertex> vertices;
    std::vector<Linedef> lines;
    std::vector<Sidedef> sides;
    std::vector<Sector> sectors;
    std::vector<Thing> things;
};
// Typed prototype profile; game-specific names belong in the adapter, not the generator.
struct RoomProfile
{
    int width = 512, depth = 512, height = 128;
    std::string wall, floor, ceiling, exitSwitch;
    std::string mapName, nextMap;
};
uint64_t ParseSeed(const std::string& text);
Map GenerateRoom(const RoomProfile& profile, uint64_t seed);
void ValidateRoom(const Map& map);
std::string WriteUDMF(const Map& map, uint64_t seed);
std::vector<uint8_t> WriteWAD(const Map& map, const RoomProfile& profile, uint64_t seed);
}
