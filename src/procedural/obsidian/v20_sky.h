// SPDX-License-Identifier: GPL-3.0-or-later
// Procedural sky of Obsidian v20 (cdb1b64d): tx_forge.cc (spectral
// synthesis), tx_skies.cc (clouds, stars, hills) and the gui.fsky_* /
// gui.set_colormap glue of dm_extra.cc and m_lua.cc. They draw with the same
// xoshiro256+ stream as the Lua code, so they are needed for the RNG parity
// as well as for the sky texture.
#pragma once

#include "v20_random.h"

#include <array>
#include <cstdint>
#include <string>
#include <vector>

namespace BloomProc::Obsidian::V20::Sky
{
constexpr int MAX_COLOR_MAPS = 9;		  // m_lua.h
constexpr int MAX_COLORS_PER_MAP = 260; // m_lua.h

struct ColorMapping
{
	std::array<uint8_t, MAX_COLORS_PER_MAP> colors{};
	int size = 0;
};

struct Patch
{
	std::string name;
	int width = 0, height = 0; // patch size (final width x sky height)
	std::vector<uint8_t> pixels; // palette indices, width x height, row major
};

// State of the sky painter (dm_extra.cc statics) and its output patches.
struct State
{
	std::array<ColorMapping, MAX_COLOR_MAPS> color_mappings;
	int sky_W = 0, sky_H = 0, sky_final_W = 0;
	std::vector<uint8_t> sky_pixels;
	std::vector<Patch> patches;
};

// TX_SpectralSynth: fractal height field of width x width in buf (values
// 0..1), drawing from the generator stream.
void SpectralSynth(V20Random& rng, float* buf, int width, double fracdim = 2.4, double powscale = 1.0);

// gui.set_colormap(id, colors)
void SetColormap(State& s, int map_id, const std::vector<int>& colors);
// gui.fsky_create(W, H, bg)
void Create(State& s, int W, int H, int bg);
// gui.fsky_add_clouds / fsky_add_stars / fsky_add_hills (dm_extra.cc
// defaults for absent fields are applied by the caller)
void AddClouds(V20Random& rng, State& s, int map_id, double powscale, double thresh, double fracdim, double squish);
void AddStars(V20Random& rng, State& s, int map_id, double powscale, double thresh);
void AddHills(V20Random& rng, State& s, int map_id, double min_h, double max_h, double powscale, double fracdim);
// gui.fsky_write(patch)
void Write(State& s, const std::string& patch);
// The patch in Doom picture format, as dm_extra.cc fsky_write writes it
// into the WAD (Doom::CreatePatch).
std::vector<uint8_t> DoomPatch(const Patch& patch);
}
