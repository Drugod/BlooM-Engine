// SPDX-License-Identifier: GPL-3.0-or-later
// Port of the binary-format output of Obsidian v20 (cdb1b64d)
// source_files/obsidian_main/g_doom.cc (BeginLevel, Add*, Num*).
// Copyright (C) 2006-2017 Andrew Apted, 2018-2022 the OBSIDIAN Team.
// GPL-2.0-or-later, used under the GPLv3 option.
#include "doom_output.h"

#include <cstdarg>
#include <cstdio>
#include <cstring>

namespace BloomProc::Obsidian::V20::Csg
{
namespace Doom
{
int sub_format = 0;
int dm_offset_map = 0;

namespace
{
MapOutput output;

// std::copy(tex.data(), tex.data() + 8, ...) in v20; names are at most 8
// characters, shorter ones are copied with their terminator.
std::array<char, 8> Name8(const std::string& tex)
{
	std::array<char, 8> out{};
	std::memcpy(out.data(), tex.c_str(), std::min<size_t>(8, tex.size() + 1));
	return out;
}
}

MapOutput& Output() { return output; }

std::vector<std::pair<std::string, MapOutput>>& FinishedLevels()
{
	static std::vector<std::pair<std::string, MapOutput>> levels;
	return levels;
}

void BeginLevel()
{
	if (sub_format == SUBFMT_Hexen) throw std::runtime_error("CSG: Hexen map format is not ported");
	output = MapOutput{};
}

void HeaderPrintf(const char* str, ...)
{
	char buffer[4096];
	va_list args;
	va_start(args, str);
	std::vsnprintf(buffer, sizeof(buffer), str, args);
	va_end(args);
	output.header += buffer;
}

void AddVertex(int x, int y)
{
	if (dm_offset_map)
	{
		x += 32;
		y += 32;
	}
	output.vertexes.push_back({ int16_t(x), int16_t(y) });
}

void AddSector(int f_h, std::string f_tex, int c_h, std::string c_tex, int light, int special, int tag)
{
	raw_sector_t sec;
	sec.floor_h = int16_t(f_h);
	sec.ceil_h = int16_t(c_h);
	sec.floor_tex = Name8(f_tex);
	sec.ceil_tex = Name8(c_tex);
	sec.light = uint16_t(light);
	sec.special = uint16_t(special);
	sec.tag = int16_t(tag);
	output.sectors.push_back(sec);
}

void AddSidedef(int sector, std::string l_tex, std::string m_tex, std::string u_tex, int x_offset, int y_offset)
{
	raw_sidedef_t side;
	side.sector = uint16_t(int16_t(sector));
	side.lower_tex = Name8(l_tex);
	side.mid_tex = Name8(m_tex);
	side.upper_tex = Name8(u_tex);
	side.x_offset = int16_t(x_offset);
	side.y_offset = int16_t(y_offset);
	output.sidedefs.push_back(side);
}

void AddLinedef(int vert1, int vert2, int side1, int side2, int type, int flags, int tag, const byte*)
{
	raw_linedef_t line;
	line.start = uint16_t(vert1);
	line.end = uint16_t(vert2);
	line.sidedef1 = side1 < 0 ? 0xFFFF : uint16_t(side1);
	line.sidedef2 = side2 < 0 ? 0xFFFF : uint16_t(side2);
	line.type = uint16_t(type);
	line.flags = uint16_t(flags);
	line.tag = uint16_t(tag);
	output.linedefs.push_back(line);
}

void AddThing(int x, int y, int, int type, int angle, int options, int, byte, const byte*)
{
	if (dm_offset_map)
	{
		x += 32;
		y += 32;
	}
	raw_thing_t thing;
	thing.x = int16_t(x);
	thing.y = int16_t(y);
	thing.type = uint16_t(type);
	thing.angle = int16_t(angle);
	thing.options = uint16_t(options);
	output.things.push_back(thing);
}

int NumVertexes() { return int(output.vertexes.size()); }
int NumSectors() { return int(output.sectors.size()); }
int NumSidedefs() { return int(output.sidedefs.size()); }
int NumLinedefs() { return int(output.linedefs.size()); }
int NumThings() { return int(output.things.size()); }
}
}
