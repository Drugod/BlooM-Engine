// SPDX-License-Identifier: GPL-3.0-or-later
// Prefabs of UZBloom (FASE 1.5, PREFAB_SPEC.md): UDMF maps marked with the
// things 32740-32742 and the user_* fields; the validator; and the copy of a
// prefab into a map with a rotation, a translation, a height offset and new
// tags, line ids and thing ids.
#pragma once

#include "prefab_acs.h"
#include "prefab_geom.h"
#include "prefab_udmf.h"

#include <functional>
#include <map>
#include <memory>
#include <string>
#include <vector>

namespace BloomProc::Prefab
{
constexpr int InfoThing = 32740, SlotThing = 32741, SpotThing = 32742;
constexpr int SpecVersion = 1;

struct Diagnostic
{
	std::string code;
	bool error = true;
	std::string prefab;
	std::string message;
};

// What a thing type is, for the things of the prefabs and the populations.
enum ThingClass : int { Decoration = 0, Monster = 1, Pickup = 2, Key = 4, PlayerStart = 8 };
using ClassifyThing = std::function<int(int type)>;
// Doom and Doom II editor numbers, for tools that run without the engine.
int DoomThingClass(int type);

struct Connector
{
	int line = -1;	  // the piece at the middle of the connector (its sector, heights and wall)
	std::vector<int> lines; // every piece, from a to b: marked lines in a straight row are one connector
	bool door = false;
	Vec2 a, b; // the line, v1 to v2, with the room on its right
	Vec2 n;	   // outward unit normal
	bool axis = false; // aligned with the axes (matches far more pieces)
	double len = 0;
	int sector = -1;
	double floor = 0, ceil = 0;
	std::string wall; // the wall texture of the line
	// connector groups (2026-12-04): connectors that reach one another (both ways) are one group. A piece may have
	// several; the player gets in by one group, and the assembler joins the others to the map by a portal or closes
	// them.
	int group = 0;
	bool exit = false; // the exit special is reached from this connector
};

struct Slot
{
	Vec2 p;
	int angle = 0;
	std::string place = "floor", zone;
	double size = 32;
};

struct Spot
{
	Vec2 p;
	int angle = 0;
	std::string kind;
	int count = 1;
};

struct Prefab
{
	std::string id, source, map;
	UdmfDoc doc; // without the marker things
	std::string kind, zone = "neutral", role = "any";
	std::vector<std::string> targets; // decor: zones where it may go ("any")
	double weight = 1;
	int minLevel = 1, maxLevel = 99;
	bool keepThings = false, noRotate = false;
	double size = 0;
	Vec2 anchor; // the info thing
	std::vector<Connector> conns;
	std::vector<Slot> slots;
	std::vector<Spot> spots;
	bool hasExit = false, geometry = false;
	bool startable = false; // a place for the player start next to the connectors
	Vec2 startPoint;
	int groups = 1;		// connector groups (Connector::group)
	int startGroup = 0; // the group the player start reaches and is reached from
	bool valid = false;	 // no errors
	bool usable = false; // valid and of a kind the assembler of this version uses
	double minX = 0, minY = 0, maxX = 0, maxY = 0;
	std::vector<std::pair<Vec2, Vec2>> segments; // every line but those of control sectors, for overlap tests
	std::vector<std::pair<Vec2, Vec2>> outline;	 // one-sided lines of the same: inside/outside tests
	// control sectors (3D floors, transfers...): closed sectors apart from the
	// room whose position does not matter; the assembler moves them out of the way
	std::vector<int> controlSectors;
	std::vector<int> controlVertices;
	std::vector<Diagnostic> diags;
	uint64_t hash = 0;
	// its ACS scripts (FASE 1.6, part 2): the BEHAVIOR lump after its TEXTMAP and the scripts in it
	std::shared_ptr<const std::vector<uint8_t>> behavior;
	AcsObject acs;
	bool HasScripts() const { return behavior && acs.ok; }

	int AxisConnectors() const
	{
		int n = 0;
		for (const auto& c : conns) n += c.axis;
		return n;
	}
	bool IsRoom() const { return kind == "room" || kind == "section"; }
	bool IsLink() const { return kind == "hallway" || kind == "junction"; }
	bool IsDecor() const { return kind == "decor"; }
	// a skybox: a closed scene with a SkyViewpoint, placed apart from the map
	// with nothing joining it; the sky of the map shows it
	bool IsSkybox() const { return kind == "skybox"; }
};

constexpr int SkyViewpointThing = 9080;

struct PrefabEnv
{
	ClassifyThing classify = DoomThingClass;
	bool crouch = true; // the player may crouch (the default of the engine; PROCINFO crouch = 0 forbids it)
	double jump = 32;	// the highest ledge climbed by jumping (PROCINFO jump; 0: no jumping)
};

// behavior: the BEHAVIOR lump of the map, when it has one (FASE 1.6, part 2)
Prefab MakePrefab(const std::string& source, const std::string& map, const std::string& textmap, const PrefabEnv& env,
	const std::vector<uint8_t>* behavior = nullptr);
// every UDMF map of a WAD
std::vector<Prefab> LoadPrefabWad(const std::vector<uint8_t>& wad, const std::string& source, const PrefabEnv& env);

// A placement: quarter turns counterclockwise, then a translation; dz is added
// to every height.
struct Xform
{
	int rot = 0;
	double dx = 0, dy = 0, dz = 0;
	Vec2 Apply(Vec2 p) const;
	Vec2 Turn(Vec2 v) const; // rotation only
};

// the new numbers of the assembled map (from AssembledIdBase since FASE 1.6, part 2: never one of a piece with
// scripts), and the copies of pieces with scripts
struct IdAllocator
{
	int tag = AssembledIdBase, line = AssembledIdBase, tid = AssembledIdBase, poly = AssembledPolyBase, script = AcsScriptBase;
	int acsCopy = 0;
};

struct InstanceInfo
{
	size_t vertex = 0, line = 0, side = 0, sector = 0, thing = 0; // first index in the map
	size_t lines = 0, sectors = 0;
	// a piece with scripts: its copy, with the numbers of the piece and those of the copy (FASE 1.6, part 2)
	std::shared_ptr<AcsCopy> acs;
};

// Appends the prefab, transformed and with new ids, to out. Things that
// filter() rejects are left out.
InstanceInfo Instance(const Prefab& p, const Xform& xf, IdAllocator& ids, UdmfDoc& out, const std::function<bool(const Block&)>& filter = {});

// The wall a one-sided line continues: the one-sided line before it (ending at
// its v1), walking past the lines skip() names, or else the one after it. line
// is that wall (-1: none) and offsetx the texture offset that makes the line
// continue its texture.
struct WallSource
{
	int line = -1;
	double offsetx = 0;
};
WallSource FindWallSource(const UdmfDoc& doc, int line, const std::function<bool(int)>& skip);
// Gives each line of lines (one-sided walls left by connectors: unused, or the
// rest of a connector beside a joint) the texture of the wall next to it, with
// the offsets and pegging that continue it. Lines without such a wall keep theirs.
void MatchWalls(UdmfDoc& doc, const std::vector<int>& lines);

std::string Join(const std::vector<std::string>& v, const char* sep = ", ");
}
