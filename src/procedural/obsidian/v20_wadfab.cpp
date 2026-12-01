// SPDX-License-Identifier: GPL-3.0-or-later
// Port of Obsidian v20 (cdb1b64d) source_files/obsidian_main/dm_prefab.cc.
// Copyright (C) 2021-2022 The OBSIDIAN Team, 2012-2017 Andrew Apted.
// GPL-2.0-or-later, used under the GPLv3 option.
#include "v20_wadfab.h"

#include "ajpoly/aj_poly.h"

#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <stdexcept>
#include <vector>

// AJ-Polygonator callbacks
void Appl_FatalError(const char* str, ...)
{
	char message[1024];
	va_list args;
	va_start(args, str);
	std::vsnprintf(message, sizeof(message), str, args);
	va_end(args);
	throw std::runtime_error(std::string("AJ-Polygonator Failure:\n") + message);
}

void Appl_Printf(const char*, ...) {}

namespace BloomProc::Obsidian::V20
{
using namespace Lua;

namespace
{

double calc_along_dist(const ajpoly::edge_c* E)
{
	const ajpoly::linedef_c* LD = E->linedef;
	const double ref_x = (E->side == 1) ? LD->start->x : LD->end->x;
	const double ref_y = (E->side == 1) ? LD->start->y : LD->end->y;
	const double dx = ref_x - E->end->x;
	const double dy = ref_y - E->end->y;
	return std::hypot(dx, dy);
}

int calc_thing_z(int x, int y)
{
	for (int p = 0; p < ajpoly::num_polygons; p++)
	{
		const ajpoly::polygon_c* poly = ajpoly::Polygon(p);
		if (!poly->sector || poly->sector->index < 0 || poly->sector->index == VOID_SECTOR_IDX) continue;
		if (poly->ContainsPoint(x, y)) return poly->sector->floor_h;
	}
	return 0;
}
}

void Wadfab_free()
{
	ajpoly::CloseMap();
	ajpoly::FreeMap();
	ajpoly::FreeWAD();
}

void Wadfab_load(Context& c, const std::string& filename, const std::string& map)
{
	if (c.loadResource)
	{
		// UZBloom: the prefab WAD comes from the engine file system (uzbloom.pk3)
		std::vector<uint8_t> bytes;
		if (!c.loadResource(filename, bytes)) throw std::runtime_error("wadfab_load: no such file: " + filename);
		if (!ajpoly::LoadWADMemory(filename.c_str(), bytes.data(), bytes.size())) throw std::runtime_error(std::string("wadfab_load: ") + ajpoly::GetError());
		if (!ajpoly::OpenMap(map.c_str())) throw std::runtime_error(std::string("wadfab_load: ") + ajpoly::GetError());
		if (!ajpoly::Polygonate(true)) throw std::runtime_error(std::string("wadfab_load: ") + ajpoly::GetError());
		return;
	}
	const std::string path = c.resourceRoot.empty() ? filename : c.resourceRoot + "/" + filename;
	if (std::FILE* f = std::fopen(path.c_str(), "rb")) std::fclose(f);
	else throw std::runtime_error("wadfab_load: no such file: " + filename);
	if (!ajpoly::LoadWAD(path.c_str())) throw std::runtime_error(std::string("wadfab_load: ") + ajpoly::GetError());
	if (!ajpoly::OpenMap(map.c_str())) throw std::runtime_error(std::string("wadfab_load: ") + ajpoly::GetError());
	if (!ajpoly::Polygonate(true)) throw std::runtime_error(std::string("wadfab_load: ") + ajpoly::GetError());
}

Value Wadfab_get_thing(Context& c, int index)
{
	if (index < 0 || index >= ajpoly::num_things) return {};
	const ajpoly::thing_c* TH = ajpoly::Thing(index);
	Table* t = c.New();
	t->Set("x", TH->x);
	t->Set("y", TH->y);
	t->Set("z", calc_thing_z(TH->x, TH->y));
	t->Set("angle", TH->angle);
	t->Set("id", TH->type);
	t->Set("flags", TH->options);
	return t;
}

Value Wadfab_get_sector(Context& c, int index)
{
	if (index < 0 || index >= ajpoly::num_sectors) return {};
	const ajpoly::sector_c* SEC = ajpoly::Sector(index);
	Table* t = c.New();
	t->Set("floor_h", SEC->floor_h);
	t->Set("ceil_h", SEC->ceil_h);
	t->Set("special", SEC->special);
	t->Set("light", SEC->light);
	if (SEC->num_floors == 0) t->Set("tag", SEC->tag);
	t->Set("floor_tex", std::string(SEC->floor_tex.data()));
	t->Set("ceil_tex", std::string(SEC->ceil_tex.data()));
	return t;
}

Value Wadfab_get_side(Context& c, int index)
{
	if (index < 0 || index >= ajpoly::num_sidedefs) return {};
	const ajpoly::sidedef_c* SD = ajpoly::Sidedef(index);
	Table* t = c.New();
	t->Set("x_offset", SD->x_offset);
	t->Set("y_offset", SD->y_offset);
	if (SD->sector) t->Set("sector", SD->sector->index);
	t->Set("upper_tex", std::string(SD->upper_tex.data()));
	t->Set("lower_tex", std::string(SD->lower_tex.data()));
	t->Set("mid_tex", std::string(SD->mid_tex.data()));
	t->Set("sidedef_index", index);
	return t;
}

Value Wadfab_get_line(Context& c, int index)
{
	if (index < 0 || index >= ajpoly::num_linedefs) return {};
	const ajpoly::linedef_c* LD = ajpoly::Linedef(index);
	Table* t = c.New();
	t->Set("x1", LD->start->x);
	t->Set("y1", LD->start->y);
	t->Set("x2", LD->end->x);
	t->Set("y2", LD->end->y);
	if (LD->right) t->Set("right", LD->right->index);
	if (LD->left) t->Set("left", LD->left->index);
	t->Set("special", LD->special);
	t->Set("flags", LD->flags);
	t->Set("tag", LD->tag);
	return t;
}

std::pair<Value, Value> Wadfab_get_polygon(Context& c, int index)
{
	if (index < 0 || index >= ajpoly::num_polygons) return {};
	const ajpoly::polygon_c* poly = ajpoly::Polygon(index);
	int sect_id = poly->sector ? poly->sector->index : -1;
	if (sect_id == VOID_SECTOR_IDX) sect_id = -1;

	std::vector<ajpoly::edge_c*> edges;
	for (ajpoly::edge_c* E = poly->edge_list; E; E = E->next) edges.push_back(E);
	const int edge_num = int(edges.size());

	Table* coords = c.New();
	for (int tab_index = 1; tab_index <= edge_num; tab_index++)
	{
		// polygon edges are clockwise, OBLIGE wants anti-clockwise
		const ajpoly::edge_c* E = edges[size_t(edge_num - tab_index)];
		Table* C = c.New();
		C->Set("x", double(E->end->x));
		C->Set("y", double(E->end->y));
		if (E->linedef)
		{
			C->Set("line", E->linedef->index);
			C->Set("along", calc_along_dist(E));
			const ajpoly::sidedef_c* SD = (E->side == 0) ? E->linedef->left : E->linedef->right;
			if (SD) C->Set("side", SD->index);
		}
		coords->Set(double(tab_index), C);
	}
	return { Value(sect_id), Value(coords) };
}

Value Wadfab_get_3d_floor(Context& c, int poly_idx, int floor_idx)
{
	if (poly_idx < 0 || poly_idx >= ajpoly::num_polygons) return {};
	const ajpoly::polygon_c* poly = ajpoly::Polygon(poly_idx);
	if (!poly->sector || poly->sector->num_floors <= 0) return {};
	const ajpoly::linedef_c* LD = poly->sector->getExtraFloor(floor_idx);
	if (!LD) return {};
	const ajpoly::sector_c* SEC = LD->right->sector;
	if (!SEC) return {};
	Table* t = c.New();
	t->Set("bottom_h", SEC->floor_h);
	t->Set("bottom_tex", std::string(SEC->floor_tex.data()));
	t->Set("top_h", SEC->ceil_h);
	t->Set("top_tex", std::string(SEC->ceil_tex.data()));
	t->Set("side_tex", std::string(LD->right->mid_tex.data()));
	t->Set("x_offset", LD->right->x_offset);
	t->Set("y_offset", LD->right->y_offset);
	t->Set("special", SEC->special);
	t->Set("light", SEC->light);
	if (LD->special == 405) t->Set("liquid", 1);
	return t;
}
}
