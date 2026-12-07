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
// 2 (2026-12-02): jumping in the navigation model (option jump) and skyboxes
// 3 (2026-12-03): marked walls in a straight row are one connector
// 4 (2026-12-03): doors only where the author marked them; open joins open, door joins door; locks on doors
// 5 (2026-12-03): exact widths; unused connectors take the texture of the wall next to them
// 6 (2026-12-04): bare one-sided walls of sky sectors show the sky (Line_Horizon)
// 7 (2026-12-04): connector groups; the groups the player does not get in by are joined by portals or closed
// 8 (2026-12-05): an unused connector keeps its own wall texture; a player start is the start spot of a room without one
// 9 (2026-12-05): a cut-off group is joined first to a free connector of its own piece, and by a portal aligned to the floors when the floors differ;
//   every cut-off group is tried after each piece; a closed group the player can get into without a way to the exit rejects the map (a trap);
//   marked walls in a row are one connector only when their floors are at most 24 apart
// 10 (2026-12-05): a piece with several groups of connectors goes only where every group is joined by a portal to
//   its own piece (no portals to other rooms; asked by the user, safer); the start room too
// 11 (2026-12-07): ids of the assembled map from 10000 (polyobjects from 1000); copies of pieces with ACS scripts
// 12 (2026-12-07): a joint, a hallway or an exit closet needs the passage height (28, or 56 without crouching), not 72,
//   as PREFAB_SPEC says (LowConnector is a warning); a hallway from a connector under 72 is 128 high
constexpr int AssemblerRecipe = 12;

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

// A random event (FASE 1.6): a named ACS script of a library the mod loads (LOADACS), run when the player first
// enters a room through its entry. The script gets (spot tid, room tag, level): the tid of a few map spots spread over
// the room (where to spawn monsters, the origin of a quake...) and a tag every sector of the room carries (lights...).
struct EventDef
{
	std::string script;
	double weight = 1;
	int minLevel = 1;
};

struct AssembleOptions
{
	uint64_t seed = 1;
	int level = 1;	 // map of the episode, 1-based
	int roomsMin = 0, roomsMax = 0; // 0: from the level
	std::vector<std::pair<std::string, double>> zones; // empty: the zones of the prefabs as they come
	double zoneCluster = 0.75;	 // chance that a room keeps the zone of the room it grows from
	double hallways = 0.3;		 // chance of a hallway or junction after a room
	double doors = 0.3;			 // no longer used (recipe 4): a joint is a door where the author marked one
	bool corridors = true;		 // generated hallways where no prefab fits
	std::vector<EventDef> events; // PROCINFO events: "script:weight[:minlevel],..." (empty: no events)
	double eventChance = 0.3;	  // chance that a room (not the start) gets an event
	int eventSpots = 4;			  // map spots for the event in its room
	std::vector<double> exactWidths; // PROCINFO exactwidths: a connector of one of these widths (within 2 units) joins only one as wide
	int maxRepeat = 0;			 // times one prefab may appear in a map (PROCINFO repeat; 0: no limit). With few prefabs
								 // the map is smaller rather than repeated
	bool crouch = true;			 // the player may crouch: gaps of 28 units are ways (PROCINFO crouch = 0: 56)
	double jump = 32;			 // the highest ledge climbed by jumping (PROCINFO jump; 0: steps of 24 only)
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
	double skybox = 1; // chance that a map gets one of the skybox prefabs (when the catalog has any)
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
	int horizons = 0;	   // bare one-sided walls of sky sectors turned into Line_Horizon
	int portals = 0;	   // groups of connectors joined by a portal (Line_SetPortal, both ways); since recipe 10 always within the piece
	int heightPortals = 0; // of them, between floors at different heights (teleport portals aligned to the floors)
	int ownPortals = 0;	   // of them, to a connector of the same piece
	int closedGroups = 0;  // groups of connectors left closed (no pair for a portal): that part of the piece is not reached (0 since recipe 10)
	std::string skybox;	   // the skybox prefab placed (empty: none)
	std::vector<std::string> pieces; // the prefabs placed, in order (not the generated hallways and closets)
	std::vector<std::string> events; // the events placed (script names)
	std::map<std::string, int> zones;
};

// How one prefab fared (2026-12-06, asked by the user, for the pieces that are seldom placed): picked by the
// assembler, placed and kept, taken back because its groups of connectors could not all be joined by portals, and of
// those, the times some portal had no room behind (the other pieces were in the way of its small sector).
struct PieceTries
{
	int picked = 0, placed = 0, groupsBack = 0, noRoomBehind = 0;
};

struct AssembleResult
{
	UdmfDoc doc;
	bool ok = false;
	int attempt = 0;
	std::vector<std::string> failures; // one per rejected attempt
	AssembleStats stats;
	std::map<std::string, PieceTries> tries; // by the map name of the prefab, over every attempt
	// the copies of pieces with scripts, in the order of the map (FASE 1.6, part 2): the engine loads each BEHAVIOR
	// as a module of its own and translates the numbers of the piece into those of the copy while its scripts run
	std::vector<std::shared_ptr<const AcsCopy>> acs;
	std::string report;
	double ms = 0;
};

AssembleResult Assemble(const Catalog& catalog, const AssembleOptions& options);
// A PWAD with the map: marker, TEXTMAP, ENDMAP.
std::vector<uint8_t> AssembledWad(const UdmfDoc& doc, const std::string& mapName);
}
