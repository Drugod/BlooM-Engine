// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "proc_provider.h"
#include <cstdint>
#include <string>
#include <vector>

class FSerializer;
class FString;

namespace BloomProc
{
// --- prototype sessions: -procedural with a layout option (BPR001, BPR002) ---

// Resource WADs the session needs at file system initialisation (the data
// sections Obsidian v20 merges into its output in DOOM.all_done).
std::vector<std::string> SessionResourceFiles();
bool PrepareSession(const char* iwadAutoname);
void ResetSession();
WadHandle FindPreparedMap(const char* name);
const MapDescriptor* PreparedDescriptor(const char* name);
bool PrepareTransition(const char* from, const char* to);
bool RejectUnsupported(const char* operation);
bool Enabled();
const char* StartupMap();

// --- the procedural game of UZBloom (PROCINFO) ---

// Reads the PROCINFO lump (the last one loaded) after the file system is set up.
void LoadProcInfo(const char* iwadAutoname);
// ZMAPINFO text defining the procedural maps (parsed after the other MAPINFOs).
std::string CampaignMapInfo();
// New Game menu: the Procedural / Classic choice and the procedural episodes.
bool ProceduralMenuAvailable();
std::string ProceduralMenuText(bool procedural);
struct NewGameEpisode
{
	std::string name, key, map;
};
std::vector<NewGameEpisode> ProceduralEpisodes();
void SelectNewGameMode(bool procedural);
// -procgame: the start map of the procedural game
bool CampaignAutostart(FString& startmap);
// G_InitNew of a new game: starts or ends the procedural game.
void BeginNewGame(const char* mapname);
// Generates a procedural map before it is opened (new game and savegames).
void EnsureCampaignMap(const char* mapname);
// G_ChangeLevel: records finished episodes and generates the destination.
bool CampaignTransition(const char* from, const char* to);
bool CampaignActive();
WadHandle FindCampaignMap(const char* name);
// A procedural map that the game generates when it is entered.
bool CampaignMapPending(const char* name);
const MapDescriptor* CampaignDescriptor(const char* name);
// savegame globals
void WriteCampaign(FSerializer& arc);
void ReadCampaign(FSerializer& arc);
// Obsidian resources: uzbloom.pk3 (obsidian/...) or -obsidianres
bool LoadObsidianResource(const std::string& path, std::vector<uint8_t>& out);
void ApplyObsidianDataTextures(const std::string& resourceDir);
}
