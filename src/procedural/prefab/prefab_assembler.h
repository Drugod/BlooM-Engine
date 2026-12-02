// SPDX-License-Identifier: GPL-3.0-or-later
// The prefab assembler of UZBloom (FASE 1.5): builds a level from the prefabs
// of the loaded resources. Rooms, hallways and junctions are joined by their
// connectors through 16-unit joints (passages or doors, some of them locked);
// the exit room, keys, monsters and items are placed; material zones grow in
// clusters; decoration slots and wall overlays follow the zone of each room
// and a field of invasion intensity. The final map is checked: geometry and
// progression from the start to the exit with the keys.
#pragma once

#include "prefab.h"

#include <cstdint>
#include <map>
#include <string>
#include <utility>
#include <vector>

namespace BloomProc::Prefab
{
// Bumped when a change makes other maps from the same seed and prefabs.
constexpr int AssemblerRecipe = 1;

struct Catalog
{
	std::vector<Prefab> prefabs;
	uint64_t digest = 0; // of the prefabs in order (savegames, determinism)
	int usable = 0;
	std::vector<Diagnostic> Errors() const;
};
Catalog MakeCatalog(std::vector<Prefab> prefabs);

struct WeightedType
{
	int type = 0;
	double weight = 1;
	int minLevel = 1;
};

struct KeyDef
{
	int type = 0;	   // thing type of the key
	int lock = 0;	   // lock number of its doors
	std::string track; // side texture of its doors
};

struct AssembleOptions
{
	uint64_t seed = 1;
	int level = 1;	 // map of the episode, 1-based
	int roomsMin = 0, roomsMax = 0; // 0: from the level
	std::vector<std::pair<std::string, double>> zones; // empty: the zones of the prefabs as they come
	double zoneCluster = 0.75;	 // chance that a room keeps the zone of the room it grows from
	double hallways = 0.3;		 // chance of a hallway or junction after a room
	double doors = 0.3;			 // chance of a door in a joint
	bool corridors = true;		 // generated hallways where no prefab fits
	bool crouch = true;			 // the player may crouch: gaps of 28 units are ways (PROCINFO crouch = 0: 56)
	int maxKeys = 3;
	std::vector<KeyDef> keys;
	std::string door, doorTrack; // textures of the doors (none: open joints)
	std::vector<WeightedType> monsters, items;
	double monsterDensity = 1, itemDensity = 1;
	std::map<std::string, std::vector<std::string>> overlays; // zone -> transparent textures
	double overlayDensity = 0.35;
	int overlayMax = 600;
	double decorDensity = 0.6;
	bool autoSlots = true;
	double invasion = 0.5, invasionCell = 768;
	std::string exitWall, exitSwitch, exitFloor, exitCeiling; // the exit closet when no prefab has an exit
	int attempts = 16;
	ClassifyThing classify = DoomThingClass;
};

// Reads the generator options of a PROCINFO episode (config "key" = value).
// Keys it does not know are returned in unknown (the engine uses "sky" and
// "title"); throws std::runtime_error on a bad value.
AssembleOptions ParseAssembleOptions(const std::vector<std::pair<std::string, std::string>>& config, std::vector<std::string>* unknown = nullptr);

struct AssembleStats
{
	int rooms = 0, links = 0, joints = 0, doors = 0, locks = 0, keys = 0, monsters = 0, items = 0;
	int decorActors = 0, decorIslands = 0, overlays = 0, lines = 0, sectors = 0, things = 0;
	bool exitCloset = false;
	int backtracks = 0; // rooms taken away to make room for the exit
	int unlocked = 0;	// locks dropped because their key found no place
	int corridors = 0;	// generated hallways
	int controlBlocks = 0; // prefabs whose control sectors were moved below the map
	std::map<std::string, int> zones;
};

struct AssembleResult
{
	UdmfDoc doc;
	bool ok = false;
	int attempt = 0;
	std::vector<std::string> failures; // one per rejected attempt
	AssembleStats stats;
	std::string report;
	double ms = 0;
};

AssembleResult Assemble(const Catalog& catalog, const AssembleOptions& options);
// A PWAD with the map: marker, TEXTMAP, ENDMAP.
std::vector<uint8_t> AssembledWad(const UdmfDoc& doc, const std::string& mapName);
}
