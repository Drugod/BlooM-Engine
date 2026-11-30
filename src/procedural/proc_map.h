// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <array>
#include <cstdint>
#include <string>
#include <vector>

namespace BloomProc
{
struct Vertex { int x, y; };
struct Linedef
{
    int v1, v2, front;
    int special = 0;
    bool playerUse = false;
    int back = -1;
    bool blocking = true;
    bool useBack = false, repeat = false;
    std::array<int, 5> args{};
    bool visual = false;  // Two-sided sight line with an impassable boundary.
    bool drop = false;
    bool playerCross = false;
};
struct Sidedef { int sector; std::string middle, upper, lower; int offsetX = 0; };
struct Sector
{
    int floor, ceiling, light;
    std::string floorTexture, ceilingTexture;
    int tag = 0;
    bool closedDoor = false; // ceiling is the validated height after opening.
    bool raisedBarrier = false; // Serialized with floor at the ceiling until lowered.
    bool secret = false;
};
struct Thing
{
    int x, y, angle, type;
    unsigned skills = 31;
    int tid = 0;
    bool population = false, dormant = false, ambush = false;
    int special = 0;
    std::array<int,5> args{};
};
struct Navigation
{
    int radius = 16, height = 56, maxStep = 24;
    int minClearance = 64;
};
struct MapActions
{
    int playerStart = 1, exit = 243, lift = 206, liftSpeed = 32, liftWait = 105;
    int openDoor = 11, doorSpeed = 32;
    int lockedDoor = 13, lowerBarrier = 21, secretSpecial = 1024;
};
struct KeyMaterial
{
    int thing, lock;
    std::string trim;
};
struct GeometryLimits
{
    static constexpr int sectors = 512, vertices = 30000, lines = 30000;
};
struct Map
{
    std::vector<Vertex> vertices;
    std::vector<Linedef> lines;
    std::vector<Sidedef> sides;
    std::vector<Sector> sectors;
    std::vector<Thing> things;
    std::string sky;
    Navigation navigation;
    MapActions actions;
    int recipeVersion = 1;
    std::vector<KeyMaterial> keys;
    bool noJump = false;
    int populationActivation = 0;
    int patrolPoint = 0, patrolSpecial = 0;
    bool diagonalArchitecture = false;
};
struct MapDescriptor
{
    std::string name, destination, sky;
    std::string title = "BlooM Engine - Procedural Room";
    std::string profileId;
    uint64_t seed = 0;
    int recipeVersion = 1;
    bool noIntermission = false;
    bool noJump = false;
};
// Typed prototype profile; game-specific names belong in the adapter, not the generator.
struct RoomProfile
{
    int width = 512, depth = 512, height = 128;
    std::string wall, floor, ceiling, exitSwitch;
    std::string mapName, nextMap;
    struct Palette
    {
        std::string column, frame, exteriorWall, step, platform, exteriorFloor, skyFlat, sky;
        std::string door, exitDoor;
    } palette;
    Navigation navigation;
    MapActions actions;
    std::string id = "experimental";
    std::vector<KeyMaterial> keys;
};
uint64_t ParseSeed(const std::string& text);
Map GenerateRoom(const RoomProfile& profile, uint64_t seed);
void ValidateRoom(const Map& map);
void ValidateLevelMap(const Map& map);
void SimplifyLevelWalls(Map& map);
std::string WriteUDMF(const Map& map, uint64_t seed, int version = 1);
std::vector<uint8_t> WriteWAD(const Map& map, const RoomProfile& profile, uint64_t seed);
std::vector<uint8_t> WriteWAD(const Map& map, const MapDescriptor& descriptor);
MapDescriptor DescribeMap(const Map& map, const RoomProfile& profile, uint64_t seed, int version);
}
