// SPDX-License-Identifier: GPL-3.0-or-later
// Textures of a procedural game: graphics that Obsidian v20 writes into its
// output WAD (data sections of games/doom/data and the generated logos) and
// the generated skies. They are applied over the loaded textures while the
// procedural game runs and restored when it ends, so that a classic game in
// the same session keeps the IWAD and mod textures.
#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace BloomProc
{
struct OverlayLump
{
	char section = 0; // 'P' patch, 'F' flat
	std::string name;
	std::vector<uint8_t> data;
};

// The lumps between P(P)_START/P(P)_END and F(F)_START/F(F)_END of a WAD.
std::vector<OverlayLump> WadSectionLumps(const std::vector<uint8_t>& wad);

struct OverlayCounts
{
	int replaced = 0, added = 0;
};

// A flat replaces or adds the flat of its name. A patch replaces each wall
// texture that the loaded TEXTURE1/TEXTURE2 make of that patch alone (as the
// patch in a PWAD would), or becomes a wall texture of its own name.
OverlayCounts ApplyTextureOverlay(const std::vector<OverlayLump>& lumps);
// Puts back every texture that ApplyTextureOverlay replaced.
void RestoreTextureOverlay();
bool TextureOverlayActive();

// A generated sky (Doom patch) as the wall texture name; false on failure.
bool RegisterGeneratedSky(const std::string& name, const std::vector<uint8_t>& patch);
}
