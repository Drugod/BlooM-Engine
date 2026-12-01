// SPDX-License-Identifier: GPL-3.0-or-later
// UZBloom Advanced Level Design Director (FASE 1.4, not part of Obsidian v20).
//
// The director works on top of the v20 pipeline without replacing it: the
// Grower, Quest, Room and Render stages keep building the architecture, and
// the director adds design decisions at fixed points:
//
//   Director_begin_level    before Level_build_it: level pattern
//   Director_after_grower   after Grower_create_rooms: bridges (floor areas
//                           extended over one or two free seeds so that two
//                           rooms far apart in the room tree touch)
//   Director_after_quests   after Quest_make_quests: plans circular routes
//                           (extra connections between rooms whose areas
//                           touch) respecting the lock progression
//   Director_after_heights  after Room_set_sky_heights: resolves each planned
//                           connection with the real floor and ceiling
//                           heights (two-way loop, keyed loop, one-way drop,
//                           window or nothing)
//   Director_after_borders  after Room_border_up: installs the windows of
//                           the connections that could not be routes
//   Director_verify         after the CSG backend: checks the routes on the
//                           Doom map (sectors, steps, headroom, doors) and
//                           evaluates the level (v20_director_eval.cpp)
//
// Design rules (v20_director_design.cpp, FASE 1.4.2-1.4.4):
//   Director_plan_design     end of Director_after_quests: room roles along
//                            the progression (pacing), landmark rooms,
//                            compression and expansion of ceilings
//   Director_after_lighting  after Layout_indoor_lighting: light contrast
//                            and light on goals, landmarks and tension rooms
//   Director_design_after_heights  end of Director_after_heights: return
//                            encounters (trap closets opened by a later goal
//                            in rooms the player crosses again), secret hints
//   Director_after_decorate  after Layout_decorate_rooms(2): the monument
//                            of each landmark (the largest decor prefab of
//                            v20 that fits the room)
//
// With the classic profile Context::director is null and nothing changes:
// v20 parity is unaffected.
#pragma once

#include "csg/doom_output.h"

#include <cstdint>
#include <map>
#include <string>
#include <vector>

namespace BloomProc::Obsidian::V20
{
struct Context;
struct Table;

// Recipe of the advanced profile; part of a procedural save's identity
// (a different recipe builds a different map from the same seed).
// 1: FASE 1.4.1 (loops); 2: FASE 1.4.2-1.4.4 (design rules)
constexpr int DirectorRecipe = 2;

struct DirectorOptions
{
	bool enabled = false;
	// false: only Director_verify runs (an analysis of the classic profile,
	// whose map stays identical to v20)
	bool plan = true;
	// 0..1 intensities
	double circularity = 0.6; // how many loops to plan for the level
	double shortcuts = 0.5;	  // preference for returns to early rooms
	double vertical = 0.5;	  // preference for returns from another height
	double anticipation = 0.5; // windows (unrealisable loops, views of goals)
	double reuse = 0.5;		   // returns to rooms already visited, arenas
	double landmarks = 0.5;	   // landmark rooms (monument, height, light)
	double spatial_contrast = 0.5; // compression and expansion of ceilings
	double light_contrast = 0.5;   // light alternation, light on goals
	double secrets = 0.5;		   // more secrets, with hints
	double transformations = 0.5;  // encounters on the way back
	double pacing = 0.5;		   // room roles along the progression
	double romero = 1.0;		   // scale of the Romero rules (spatial, light, secrets)
	// forces patterns by name (main_loop, hub, hub_web, figure_eight,
	// nested, spiral, parallel, vertical_return, visible_goal,
	// shortcut_route, perspectives, arena); empty: chosen from the seed
	std::string pattern;
	std::string pattern2; // second pattern combined with the first
};

// A planned circular connection and what became of it
struct DirectorCycle
{
	std::string r1, r2;		  // room names (R1: earlier along the level)
	int treeDistance = 0;	  // rooms on the original route between them
	std::string relation;	  // same_locks, one_lock, shortcut, other_locks
	std::string result;		  // loop, steps, keyed, shortcut, drop, window, wall
	double h1 = 0, h2 = 0;	  // floor heights at the connection
	double x = 0, y = 0;	  // mid point of the connecting edge
	int dir = 0;			  // edge direction from the R1 side
	int width = 1;			  // edge length in seeds
	bool verified = false;	  // checked on the Doom map
	std::string evidence;	  // what the check found
};

// A room as the director designed it and as the map shows it
struct DirectorRoom
{
	std::string name;
	double along = 0;
	std::string role;	  // intro, exploration, tension, combat, rest, arena, climax, transit
	std::string pressure; // v20 monster pressure after the director
	std::string light;	  // v20 light keyword after the director
	std::string height;	  // height_style intent (short, tall) or empty
	bool landmark = false;
	// measured on the Doom map (sector samples of the room)
	int monsters = 0;
	double meanLight = 0, meanHeight = 0, area = 0;
};

struct DirectorCriterion
{
	std::string name;
	double weight = 0, value = 0; // value 0..1
	std::string evidence;
};

// Evaluation on the finished map (both profiles)
struct DirectorEval
{
	// mandatory constraints
	bool geometryValid = false, progression = false, noSoftlock = false, objectives = false;
	std::string geometryEvidence;
	int stages = 0;
	std::string keyOrder;
	int strandedChecked = 0, strandedFailures = 0, strandedRegions = 0;
	// anticipation and orientation
	int goals = 0, goalsAnticipated = 0;
	int locked = 0, lockedSeenFar = 0;
	int monstersSampled = 0, monstersSeenEarly = 0;
	int landmarkRooms = 0, landmarkViews = 0, roomsMeasured = 0;
	int exteriorsChecked = 0, exteriorsVisibleUnreachable = 0;
	// contrast and coherence
	int transitions = 0, lightTransitions = 0, spaceTransitions = 0, goalLight = 0, goalLightOf = 0;
	int twoSided = 0, unjustifiedFloor = 0;
	int secretSectors = 0, secretsReachable = 0;
	// routes
	int routeRooms = 0, routeConns = 0, cyclomatic = 0, multiEntryRooms = 0;
	// pacing
	int pacingRooms = 0, pacingChanges = 0, peaksAtGoals = 0;
	// transformations seen on the map: mechanisms first usable in a later
	// stage that move something next to a region visited earlier
	int transformations = 0;
	int directorEncounters = 0, directorEncountersVerified = 0;
	double quality = 0;
	std::vector<DirectorCriterion> criteria;
	double millis = 0;
	std::string Text() const;
};

struct DirectorReport
{
	std::string level;
	std::string pattern;
	std::string pattern2;
	int patternAttempts = 0;
	bool patternRealized = false, pattern2Realized = false;
	std::string patternEvidence;
	// design rules (1.4.2-1.4.4)
	int roleChanges = 0, lightChanges = 0, heightIntents = 0, monuments = 0;
	int returnEncounters = 0, arenaEncounters = 0, secretHints = 0, rewardRooms = 0;
	int pitGuards = 0, pitRegions = 0; // railings put on dead-end pits
	int landmarkWindows = 0;		   // large windows onto the landmarks
	int wayBackEncounters = 0, transformTarget = 0; // encounters on the way back, target of the intensity
	std::vector<int> encounterTags; // trigger tags of the director's encounters
	std::string secretStyle;
	std::string landmarkNames;
	std::vector<DirectorRoom> roomInfo;
	DirectorEval eval;
	// acceptance (GenerateAccepted): the attempt that was kept, and why the
	// earlier attempts were rejected
	bool accepted = false;
	int attempt = 0;
	std::vector<std::string> rejections;
	int rooms = 0, eligibleRooms = 0, candidatePairs = 0, planned = 0;
	int bridges = 0, bridgeCandidates = 0; // floor extensions after the Grower
	int loops = 0, keyed = 0, shortcuts = 0, drops = 0, windows = 0, walls = 0;
	int stepLoops = 0; // loops over a height difference, with steps
	int verifiedLoops = 0, verifiedDrops = 0, verifyFailures = 0;
	// longest original route closed into a loop (rooms)
	int longestLoop = 0;
	// sectors reachable from the player start on the Doom map, and total
	int reachableSectors = 0, sectors = 0;
	int keys = 0, keysReachable = 0; // key things, and those reachable
	bool exitReachable = false;
	std::vector<DirectorCycle> cycles;
	// why seed sides were not candidates (diagnostics)
	std::map<std::string, int> rejected;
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
	std::vector<Table*> landmarks;
	uint64_t Next();
	double Unit() { return double(Next() >> 11) * (1.0 / 9007199254740992.0); }
};

// the mandatory constraints of a finished level (why: the failed ones)
bool DirectorAccepts(const DirectorReport& rep, std::string& why);

// sets a numeric option (0..1) by its PROCINFO name; false when unknown
bool DirectorSetOption(DirectorOptions& o, const std::string& key, double value);

void Director_begin_level(Context& c, Table* LEVEL);
void Director_after_grower(Context& c, Table* LEVEL, Table* SEEDS);
void Director_after_quests(Context& c, Table* LEVEL, Table* SEEDS);
void Director_after_heights(Context& c, Table* LEVEL, Table* SEEDS);
void Director_after_borders(Context& c, Table* LEVEL, Table* SEEDS);
void Director_verify(Context& c, Table* LEVEL, Csg::Doom::MapOutput& map);

// v20_director_design.cpp
void Director_choose_landmarks(Context& c, Table* LEVEL);
void Director_plan_design(Context& c, Table* LEVEL);
void Director_after_lighting(Context& c, Table* LEVEL);
void Director_design_after_heights(Context& c, Table* LEVEL, Table* SEEDS);
void Director_after_decorate(Context& c, Table* LEVEL, Table* SEEDS);

// v20_director_eval.cpp: the evaluation of the finished map
void Director_evaluate(Context& c, Table* LEVEL, const Csg::Doom::MapOutput& map, DirectorReport& rep);
// railings on the edges of dead-end pits (v20 liquid moats and pits the
// player cannot leave): lines into a region from which neither the start
// nor the exit can be reached become impassable, with a bars texture
int Director_guard_pits(Context& c, Csg::Doom::MapOutput& map, DirectorReport& rep);
}
