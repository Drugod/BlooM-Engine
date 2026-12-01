// SPDX-License-Identifier: GPL-3.0-or-later
// PROCINFO: the procedural configuration lump of UZBloom.
//
// The engine ships one per supported IWAD in uzbloom.pk3
// (filter/<iwad>/procinfo.txt). A mod replaces it as a whole with its own
// PROCINFO, as any later lump replaces an earlier one of the same name.
#pragma once

#include <cstdint>
#include <string>
#include <utility>
#include <vector>

namespace BloomProc
{
using OptionList = std::vector<std::pair<std::string, std::string>>;

struct ProcEpisode
{
	std::string name;	// episode menu text ("$" for a LANGUAGE string)
	std::string key;	// menu shortcut
	int maps = 7;		// procedural maps of the episode (1 to 30)
	std::string prefix;	// map names: prefix + number (PE1M1 ...)
	int levelnum = 0;	// levelnum of the first map (Teleport_NewMap)
	std::string next;	// after the last map: "hub", "end" or a map name
	std::string boss;	// actor class placed as the boss of the last map
	bool intermission = true; // statistics screen between maps
	std::vector<std::string> music; // music per map (cycled); IWAD's when empty
	OptionList config;	// Obsidian OB_CONFIG options of this episode
	OptionList param;	// Obsidian PARAM (module) options of this episode
	std::string profile; // generation profile of this episode; "" inherits
	OptionList director; // level design director options of this episode

	std::string MapName(int map) const { return prefix + std::to_string(map); }
};

struct ProcInfo
{
	bool enabled = false;
	std::string generator = "obsidian-v20";
	bool randomSeed = true;
	uint64_t seed = 0;
	std::string menuProcedural = "Procedural";
	std::string menuNormal = "Classic";
	std::string hub;		// manual map that starts the procedural game
	OptionList config;		// defaults for every episode
	OptionList param;
	// generation profile: "classic" (Obsidian v20 as is) or "advanced"
	// (UZBloom Advanced Level Design Director, FASE 1.4)
	std::string profile = "classic";
	OptionList director;	// director options for every episode
	std::vector<ProcEpisode> episodes;

	// the episode and map (1-based) of a procedural map name; false if none
	bool Locate(const std::string& mapName, int& episode, int& map) const;
	// what follows map of episode: a map name, "" for the end of the game
	std::string NextMap(int episode, int map) const;
	// ZMAPINFO text that defines the procedural maps
	std::string MapInfo(const std::vector<std::string>& iwadMusic) const;
	// options of an episode: defaults, then the episode's own
	OptionList Config(int episode) const;
	OptionList Param(int episode) const;
	std::string Profile(int episode) const;
	OptionList Director(int episode) const;
	// a stable digest of the configuration (savegames, determinism)
	uint64_t Digest() const;
};

// Parses a PROCINFO lump. Throws std::runtime_error with the source name and
// line on a syntax or validation error.
ProcInfo ParseProcInfo(const std::string& text, const std::string& sourceName);
}
