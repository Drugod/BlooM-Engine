// SPDX-License-Identifier: GPL-3.0-or-later
// Native Obsidian v20 generation entry point: the data state at the start of
// Level_make_all, the random parts of ob_build_setup and Level_make_all,
// producing classic Doom map lumps for each level.
#pragma once

#include "v20_data.h"
#include "v20_gfx.h"
#include "v20_sky.h"
#include "csg/doom_output.h"
#include "v20_director.h"

#include <atomic>
#include <cstdint>
#include <functional>
#include <optional>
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
	// UZBloom: reads resources (path relative to resourceRoot) from the engine
	// file system instead of the disk
	std::function<bool(const std::string&, std::vector<uint8_t>&)> loadResource;
	// UZBloom episode extension (not in v20): plan episodeMaps levels with the
	// progression of length "few" and build only level buildLevel (1-based)
	// from a random stream of its own. 0: plain v20 (OB_CONFIG.length).
	int episodeMaps = 0, buildLevel = 0;
	// UZBloom: receives the GenerationStage while the level is built
	std::atomic<int>* progress = nullptr;
	// UZBloom: generation profile. Disabled: Obsidian Classic (v20 as is);
	// enabled: UZBloom Advanced, with the level design director
	DirectorOptions director;
	// UZBloom Advanced: attempt of the level (see GenerateAccepted)
	int attempt = 0;
};

// UZBloom: stages of a generation, in order (GenerateOptions::progress)
enum GenerationStage
{
	StagePlanning = 1, // ob_build_setup, episode and level plans
	StageLayout,	   // Level_init, Area_create_rooms
	StageQuests,	   // Quest_make_quests
	StageRooms,		   // Room_build_all
	StageMonsters,	   // Monster_make_battles
	StageItems,		   // Item_add_pickups
	StageGeometry,	   // CSG backend: the Doom map
	StageDone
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
	// UZBloom Advanced: what the director planned and verified (else empty)
	std::optional<DirectorReport> director;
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
// UZBloom Advanced: Generate and evaluate the level. With budget > 1 a level
// that fails the mandatory checks is built again from the next attempt's
// stream (an experiment of FASE 1.4.5); the game uses one attempt: the first
// map is played, its checks are only reported (decision of 2026-12-02: the
// retries made loading up to a minute long)
// (generation changes the data tables it uses: makeData gives a fresh copy
// for each attempt)
GeneratedGame GenerateAccepted(const std::function<std::unique_ptr<Store>()>& makeData, const GenerateOptions& options, int budget = 1);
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
