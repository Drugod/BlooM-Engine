// SPDX-License-Identifier: GPL-3.0-or-later
// Native Obsidian v20 generation entry point: the data state at the start of
// Level_make_all, the random parts of ob_build_setup and Level_make_all,
// producing classic Doom map lumps for each level.
#pragma once

#include "v20_data.h"
#include "v20_gfx.h"
#include "v20_sky.h"
#include "csg/doom_output.h"

#include <cstdint>
#include <string>
#include <utility>
#include <vector>

namespace BloomProc::Obsidian::V20
{
struct GenerateOptions
{
	uint64_t seed = 0;
	// OB_CONFIG overrides (name, value) as in an Obsidian config file
	std::vector<std::pair<std::string, std::string>> config;
	// PARAM overrides (module options such as float_size); numeric text
	// becomes a number, as the module sliders store it
	std::vector<std::pair<std::string, std::string>> param;
	// Obsidian resources (games/doom/fabs/*.wad prefab maps)
	std::string resourceRoot;
	// rasterise TITLEPIC / INTERPIC (needs data/bg, data/masks and
	// data/logo1.tga under resourceRoot)
	bool drawTitles = true;
};

struct GeneratedLevel
{
	std::string name;		 // MAP01 ...
	std::string description; // level title (may be empty)
	Csg::Doom::MapOutput map;
	// a prebuilt level (gui.wad_transfer_map): map lumps copied from this WAD
	std::string prebuiltFile, prebuiltMap;
	// the sky patch of the level's episode (see GeneratedGame::skyPatches)
	std::string skyPatch;
};

struct GeneratedGame
{
	std::vector<GeneratedLevel> levels;
	std::vector<Sky::Patch> skyPatches;
	// generated graphics in output order: plain lumps (TITLEPIC, INTERPIC) and
	// the patch / flat section lumps (logos), besides the sky patches
	std::vector<Gfx::Lump> graphics;
	std::string dehacked;
};

// data: a Store whose roots are the globals at the start of Level_make_all
// (export_obsidian_v20_data.ps1 -Stage build -EntryAt make_all).
GeneratedGame Generate(const Store& data, const GenerateOptions& options);

// The map lumps of a prebuilt level: from the marker mapName in the WAD at
// path up to the next map marker, renamed to newName.
std::vector<uint8_t> TransferMapWad(const std::string& path, const std::string& mapName, const std::string& newName,
									const std::vector<std::pair<std::string, std::string>>& extraLumps = {});

// A PWAD with one classic-format map (empty node lumps: the engine builds
// them) under mapName, followed by any extra lumps.
std::vector<uint8_t> WriteMapWad(const Csg::Doom::MapOutput& map, const std::string& mapName,
								 const std::vector<std::pair<std::string, std::string>>& extraLumps = {});
}
