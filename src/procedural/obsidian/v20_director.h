// SPDX-License-Identifier: GPL-3.0-or-later
// UZBloom Advanced Level Design Director (FASE 1.4, not part of Obsidian v20).
//
// The director works on top of the v20 pipeline without replacing it: the
// Grower, Quest, Room and Render stages keep building the architecture, and
// the director adds design decisions at fixed points:
//
//   Director_begin_level    before Level_build_it: level pattern
//   Director_after_quests   after Quest_make_quests: plans circular routes
//                           (extra connections between rooms whose areas
//                           touch) respecting the lock progression
//   Director_after_heights  after Room_set_sky_heights: resolves each planned
//                           connection with the real floor and ceiling
//                           heights (two-way loop, keyed loop, one-way drop,
//                           window or nothing)
//   Director_verify         after the CSG backend: checks the routes on the
//                           Doom map (sectors, steps, headroom, doors)
//
// With the classic profile Context::director is null and nothing changes:
// v20 parity is unaffected.
#pragma once

#include "csg/doom_output.h"

#include <cstdint>
#include <string>
#include <vector>

namespace BloomProc::Obsidian::V20
{
struct Context;
struct Table;

// Recipe of the advanced profile; part of a procedural save's identity
// (a different recipe builds a different map from the same seed).
constexpr int DirectorRecipe = 1;

struct DirectorOptions
{
	bool enabled = false;
	// 0..1 intensities
	double circularity = 0.6; // how many loops to plan for the level
	double shortcuts = 0.5;	  // preference for returns to early rooms
	double vertical = 0.5;	  // preference for returns from another height
	double anticipation = 0.5; // unrealisable loops become windows
	// forces a pattern by name (main_loop, hub, figure_eight, nested,
	// spiral, parallel, vertical_return); empty: chosen from the seed
	std::string pattern;
};

// A planned circular connection and what became of it
struct DirectorCycle
{
	std::string r1, r2;		  // room names (R1: earlier along the level)
	int treeDistance = 0;	  // rooms on the original route between them
	std::string relation;	  // same_locks, one_lock, other_locks
	std::string result;		  // loop, keyed, drop, window, wall
	double h1 = 0, h2 = 0;	  // floor heights at the connection
	double x = 0, y = 0;	  // mid point of the connecting edge
	int dir = 0;			  // edge direction from the R1 side
	bool verified = false;	  // checked on the Doom map
	std::string evidence;	  // what the check found
};

struct DirectorReport
{
	std::string level;
	std::string pattern;
	int rooms = 0, eligibleRooms = 0, candidatePairs = 0, planned = 0;
	int loops = 0, keyed = 0, drops = 0, windows = 0, walls = 0;
	int verifiedLoops = 0, verifiedDrops = 0, verifyFailures = 0;
	// longest original route closed into a loop (rooms)
	int longestLoop = 0;
	// sectors reachable from the player start on the Doom map, and total
	int reachableSectors = 0, sectors = 0;
	bool exitReachable = false;
	std::vector<DirectorCycle> cycles;
	std::string Text() const;
};

struct DirectorState
{
	DirectorOptions options;
	uint64_t seed = 0;
	uint64_t rng = 0;
	DirectorReport current;
	std::vector<DirectorReport> reports;
	// connections planned for the current level (CONN tables)
	std::vector<Table*> planned;
	Table* hub = nullptr;
	uint64_t Next();
	double Unit() { return double(Next() >> 11) * (1.0 / 9007199254740992.0); }
};

void Director_begin_level(Context& c, Table* LEVEL);
void Director_after_quests(Context& c, Table* LEVEL, Table* SEEDS);
void Director_after_heights(Context& c, Table* LEVEL, Table* SEEDS);
void Director_verify(Context& c, Table* LEVEL, const Csg::Doom::MapOutput& map);
}
