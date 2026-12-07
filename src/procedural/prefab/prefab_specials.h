// SPDX-License-Identifier: GPL-3.0-or-later
// The action specials a prefab may use (FASE 1.5): which arguments refer to
// sector tags, line ids or thing ids (renumbered when prefabs are joined),
// and what each one does for the progression check of the final map.
#pragma once

#include <cstdint>

namespace BloomProc::Prefab
{
// Script: an ACS script number (the name in arg0str); Poly: a polyobject number (FASE 1.6, part 2)
enum class Ref : uint8_t { None, Tag, Line, Tid, Script, Poly };

enum class Effect : uint8_t
{
	None,	  // no effect on movement (lights, scrollers, 3D floors...)
	Door,	  // opens the tagged sectors (tag 0: the sector behind the line)
	Move,	  // moves floors or ceilings of the tagged sectors (lifts, stairs...)
	Teleport, // moves the player to a thing (TID) or a tagged sector
	Exit,	  // ends the level
	Script,	  // runs an ACS script of the piece: may move any tagged sector of the piece (FASE 1.6, part 2)
};

enum class Support : uint8_t { Yes, Polyobject, Acs, Portal, Unknown };

struct SpecialInfo
{
	int number = 0;
	Effect effect = Effect::None;
	Support support = Support::Unknown;
	Ref args[5] = {Ref::None, Ref::None, Ref::None, Ref::None, Ref::None};
	int lockArg = -1;	// argument with a lock number
	int tidArg = -1;	// teleport: destination TID
	int tagArg = -1;	// teleport: destination sector tag
	int heightArg = -1; // absolute height (adjusted when a prefab moves up or down)
	int heightNeg = -1; // argument that makes heightArg negative
	int heightScale = 1;
	int mapArg = -1;	// ACS: the argument with the map of the script (0: this map)
	int pointArg = -1;	// Polyobj_MoveTo: x in this argument and y in the next, in map units (moved with the piece)
};

// The information of a special; Support::Unknown for numbers not in the table
// (special 0 is "no special").
const SpecialInfo& FindSpecial(int number);
const char* SupportName(Support support);
}
