// SPDX-License-Identifier: GPL-3.0-or-later
// The ACS scripts of a prefab (FASE 1.6, part 2, authorized by the project owner on 2026-12-03 and carried out on
// 2026-12-07): the script directory of a compiled BEHAVIOR lump, and what one copy of a piece with scripts needs in
// the engine to run them as if the piece were alone.
//
// Each copy of such a piece is loaded as an ACS module of its own (its own map variables). Its scripts get new
// numbers (AcsScriptBase and up) and new names, and while a script of the copy runs, the engine translates the tags,
// line ids, thing ids, polyobject numbers and script numbers and names of the piece into those of the copy
// (AcsCopy). The assembled map gives every new tag, line id and thing id from AssembledIdBase up, so a number the
// script got from the map (ActivatorTID, a tag of another room) is never taken for one of the piece.
#pragma once

#include <cstdint>
#include <map>
#include <memory>
#include <string>
#include <vector>

namespace BloomProc::Prefab
{
// the numbered scripts of the copies: from here up to AcsScriptLimit (the script directory stores 16 bits)
constexpr int AcsScriptBase = 20000;
constexpr int AcsScriptLimit = 32767;
// the new tags, line ids and thing ids of the assembled map start here; the numbers of a piece with scripts stay
// below it
constexpr int AssembledIdBase = 10000;
// the new polyobject numbers start here (the number is the angle of the polyobject things, 16 bits)
constexpr int AssembledPolyBase = 1000;

// script types of ZDoom (p_acs.h)
constexpr int AcsClosed = 0;
const char* AcsScriptTypeName(int type);

struct AcsScript
{
	int number = 0;	  // a numbered script; 0 for a named one
	std::string name; // a named script
	int type = AcsClosed;
	int args = 0;
};

struct AcsObject
{
	bool ok = false;
	std::string error; // why the lump is not a compiled ACS object
	std::vector<AcsScript> scripts;
	const AcsScript* Find(int number) const;
	const AcsScript* Find(const std::string& name) const; // case-insensitive, as ZDoom names
};

// The script directory of a BEHAVIOR lump (the formats ZDoom reads: ACS0, ACSE and ACSe, also behind the ACS0
// header that ACC 1.60 writes).
AcsObject ReadAcsObject(const std::vector<uint8_t>& bytes);

// One copy of a piece with scripts in an assembled map: its BEHAVIOR and the numbers of the piece (keys) with
// those of the copy (values). Numbers that are not keys are left as they are.
struct AcsCopy
{
	std::string piece; // the map name of the prefab
	int copy = 0;	   // 1, 2... in the order of the map
	std::shared_ptr<const std::vector<uint8_t>> behavior;
	std::map<int, int> tags, lines, tids, polys, scripts;
	std::map<std::string, std::string> names; // script names, in upper case, to the names of the copy
};

std::string AcsUpper(std::string s);
// the name of a named script in copy n of a piece: "NAME@n"
std::string AcsCopyName(const std::string& name, int copy);
}
