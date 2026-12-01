// SPDX-License-Identifier: GPL-3.0-or-later
// Doom map output of Obsidian v20 (source_files/obsidian_main/g_doom.h/.cc):
// the Add* functions used by csg_doom, storing the classic binary map lumps in
// memory instead of a WAD file. Copyright (C) 2006-2017 Andrew Apted,
// 2018-2022 the OBSIDIAN Team. GPL-2.0-or-later, used under the GPLv3 option.
#pragma once

#include "csg_compat.h"

#include <array>
#include <string>
#include <vector>

namespace BloomProc::Obsidian::V20::Csg
{
// csg_bsp.cc / csg_shade.cc / csg_doom.cc
void CSG_BSP(double grid, bool is_clip_hull);
void CSG_BSP_Free();
void CSG_Shade();
void CSG_DOOM_Write();

extern int ef_solid_type;
extern int ef_liquid_type;
extern int ef_thing_mode;

namespace Doom
{
enum subformat_e
{
	SUBFMT_Hexen = 1,
	SUBFMT_Strife = 2,
};
extern int sub_format;
extern int dm_offset_map;

enum lineflag_e
{
	MLF_BlockAll = 0x0001,
	MLF_TwoSided = 0x0004,
	MLF_UpperUnpeg = 0x0008,
	MLF_LowerUnpeg = 0x0010,
	MLF_SoundBlock = 0x0040,
	MLF_DontDraw = 0x0080,
};

enum thingflag_e
{
	MTF_Easy = 1,
	MTF_Medium = 2,
	MTF_Hard = 4,
	MTF_Ambush = 8,
	MTF_NotSP = 16,
	MTF_NotDM = 32,
	MTF_NotCOOP = 64,
	MTF_Friend = 128,
	MTF_Reserved = 256,
	MTF_Dormant = 512,
};
constexpr unsigned int MTF_EDGE_EXFLOOR_MASK = 0x3C00;
constexpr unsigned int MTF_EDGE_EXFLOOR_SHIFT = 10;

#pragma pack(push, 1)
struct raw_vertex_t
{
	int16_t x, y;
};
struct raw_linedef_t
{
	uint16_t start, end, flags, type, tag, sidedef1, sidedef2;
};
struct raw_sidedef_t
{
	int16_t x_offset, y_offset;
	std::array<char, 8> upper_tex, lower_tex, mid_tex;
	uint16_t sector;
};
struct raw_sector_t
{
	int16_t floor_h, ceil_h;
	std::array<char, 8> floor_tex, ceil_tex;
	uint16_t light, special;
	int16_t tag;
};
struct raw_thing_t
{
	int16_t x, y, angle;
	uint16_t type, options;
};
#pragma pack(pop)

// The level being written (classic binary format, as for the Boom port).
struct MapOutput
{
	std::vector<raw_vertex_t> vertexes;
	std::vector<raw_sector_t> sectors;
	std::vector<raw_sidedef_t> sidedefs;
	std::vector<raw_linedef_t> linedefs;
	std::vector<raw_thing_t> things;
	std::string header; // FraggleScript and other header text
};
MapOutput& Output();
// Maps written by gui.end_level, in order: (level name, lumps).
std::vector<std::pair<std::string, MapOutput>>& FinishedLevels();

void BeginLevel();
void HeaderPrintf(const char* str, ...);
void AddVertex(int x, int y);
void AddSector(int f_h, std::string f_tex, int c_h, std::string c_tex, int light, int special, int tag);
void AddSidedef(int sector, std::string l_tex, std::string m_tex, std::string u_tex, int x_offset, int y_offset);
void AddLinedef(int vert1, int vert2, int side1, int side2, int type, int flags, int tag, const byte* args);
void AddThing(int x, int y, int h, int type, int angle, int options, int tid, byte special, const byte* args);
int NumVertexes();
int NumSectors();
int NumSidedefs();
int NumLinedefs();
int NumThings();
}
}
