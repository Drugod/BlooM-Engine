// SPDX-License-Identifier: GPL-3.0-or-later
// Port of Obsidian v20 (cdb1b64d) scripts/render.lua:3804-4040
// (Render_triggers) and 4043-4296 (Render_determine_spots), room.lua:539-656
// (spots_do_decor, clip_spot_list, clip_spots, exclude_monsters) and
// 4192-4232 (Room_add_sun, Room_add_camera). Copyright (C) 2006-2017 Andrew
// Apted, 2018-2022 MsrSgtShooterPerson and the Obsidian team.
// GPL-2.0-or-later, used under the GPLv3 option.
#include "v20_area.h"
#include "v20_brush.h"
#include "v20_geom.h"
#include "v20_grid.h"
#include "v20_render.h"
#include "v20_room.h"
#include "v20_seed.h"
#include "v20_trans.h"
#include "csg/csg_spots.h"

#include <algorithm>
#include <cmath>

namespace BloomProc::Obsidian::V20
{
using namespace Lua;

namespace
{
const Value& Need(const Value& v, const char* what = "assertion failed!")
{
	if (!v) throw std::runtime_error(what);
	return v;
}
bool Ne(const Value& a, const Value& b) { return !(a == b); }

constexpr int SPOT_CLEAR = 0;
constexpr int SPOT_LOW_CEIL = 1;
constexpr int SPOT_LEDGE = 3;

// luaL_checkinteger on x64 LuaJIT: C cast (truncation)
int CheckInteger(double v) { return int(int64_t(v)); }

Value Action_lookup(Context& c, const Value& action)
{
	Need(action);
	const Value info = c.Global("GAME")["ACTIONS"][action];
	if (!info) throw std::runtime_error("Unknown action: " + ToString(action));
	return info["id"];
}
}

// room.lua:539
void Room_spots_do_decor(Context& c, const Value& R, double floor_h)
{
	const Value PARAM = c.Global("PARAM");
	const double low_h = N(PARAM["spot_low_h"]), high_h = N(PARAM["spot_high_h"]);
	for (const auto& [_, ent] : Pairs("scripts/room.lua:543", T(R["solid_ents"])))
	{
		const double z1 = N(ent["z"]);
		const double z2 = N(ent["z"]) + N(ent["h"]);
		if (z1 >= floor_h + high_h) continue;
		if (z2 <= floor_h) continue;
		int content = SPOT_LEDGE;
		if (z1 >= floor_h + low_h) content = SPOT_LOW_CEIL;
		const double r = N(ent["r"]);
		Csg::SPOT_fill_box(CheckInteger(N(ent["x"]) - r), CheckInteger(N(ent["y"]) - r), CheckInteger(N(ent["x"]) + r),
			CheckInteger(N(ent["y"]) + r), content);
	}
}

// room.lua:582
Table* Room_clip_spot_list(Context& c, const Value& list, double x1, double y1, double x2, double y2, bool strict_mode)
{
	Table* new_list = c.New();
	for (const auto& [_, spot] : Pairs("scripts/room.lua:584", T(list)))
	{
		Table* sp = T(spot);
		const double sx1 = N(spot["x1"]), sy1 = N(spot["y1"]), sx2 = N(spot["x2"]), sy2 = N(spot["y2"]);
		if (sx2 <= x1 || sx1 >= x2 || sy2 <= y1 || sy1 >= y2)
		{
		}
		else if (strict_mode)
			continue;
		else
		{
			const double w1 = x1 - sx1, w2 = sx2 - x2, h1 = y1 - sy1, h2 = sy2 - y2;
			if (std::max({ w1, w2, h1, h2 }) < 8) continue;
			if (w1 >= std::max({ w2, h1, h2 })) sp->Set("x2", sx1 + w1);
			else if (w2 >= std::max({ w1, h1, h2 })) sp->Set("x1", sx2 - w2);
			else if (h1 >= std::max({ w1, w2, h2 })) sp->Set("y2", sy1 + h1);
			else sp->Set("y1", sy2 - h2);
			if (!(N(sp->Get("x2")) > N(sp->Get("x1")))) throw std::runtime_error("assertion failed: spot.x2 > spot.x1");
			if (!(N(sp->Get("y2")) > N(sp->Get("y1")))) throw std::runtime_error("assertion failed: spot.y2 > spot.y1");
		}
		new_list->Insert(spot);
	}
	return new_list;
}

// room.lua:647
void Room_exclude_monsters(Context& c, const Value& R)
{
	for (const auto& [_, box] : Pairs("scripts/room.lua:648", T(R["exclusions"])))
		if (Is(box["kind"], "keep_empty"))
		{
			double x1 = N(box["x1"]), y1 = N(box["y1"]), x2 = N(box["x2"]), y2 = N(box["y2"]);
			if (!(x1 < x2)) throw std::runtime_error("assertion failed: x1 < x2");
			if (!(y1 < y2)) throw std::runtime_error("assertion failed: y1 < y2");
			x1 -= 4;
			y1 -= 4;
			x2 += 4;
			y2 += 4;
			T(R)->Set("mon_spots", Room_clip_spot_list(c, R["mon_spots"], x1, y1, x2, y2, false));
		}
}

// render.lua:3804
void Render_triggers(Context& c, Table* LEVEL)
{
	if (Is(c.Global("OB_CONFIG")["game"], "hexen")) throw NotPorted("Render_triggers (hexen)");
	const double SEED_SIZE = N(c.Global("SEED_SIZE"));

	auto setup_coord = [&](Table* C, const Value& trig) {
		C->Set("special", Action_lookup(c, trig["action"]));
		C->Set("tag", Need(trig["tag"]));
	};
	auto handle_brush = [&](Table* brush) {
		brushlib::set_kind(c, brush, "trigger");
		Trans_brush(c, brush);
	};
	auto corner_xy = [](int side_dir, double x1, double y1, double x2, double y2, Table* C) {
		if (side_dir == 2)
		{
			C->Set("x", x1);
			C->Set("y", y1);
		}
		if (side_dir == 4)
		{
			C->Set("x", x1);
			C->Set("y", y2);
		}
		if (side_dir == 6)
		{
			C->Set("x", x2);
			C->Set("y", y1);
		}
		if (side_dir == 8)
		{
			C->Set("x", x2);
			C->Set("y", y2);
		}
		if (!C->Get("x")) throw std::runtime_error("assertion failed: C.x");
	};

	auto do_spot_trigger = [&](const Value& trig) {
		const Value chunk = Need(trig["spot"]);
		Table* brush;
		if (chunk["trig_radius"])
		{
			const double r = N(chunk["trig_radius"]);
			brush = brushlib::quad(c, N(chunk["mx"]) - r, N(chunk["my"]) - r, N(chunk["mx"]) + r, N(chunk["my"]) + r);
		}
		else
		{
			const double w = N(chunk["sw"]) * 24, h = N(chunk["sh"]) * 24;
			brush = brushlib::quad(c, N(chunk["x1"]) + w, N(chunk["y1"]) + h, N(chunk["x2"]) - w, N(chunk["y2"]) - h);
		}
		for (size_t i = 1; i <= brush->Length(); ++i) setup_coord(T(brush->Get(double(i))), trig);
		handle_brush(brush);
	};

	auto do_diagonal_trigger = [&](const Value& trig) {
		const Value E = Need(trig["edge"]);
		const double x1 = N(E["S"]["x1"]) + 16, y1 = N(E["S"]["y1"]) + 16, x2 = N(E["S"]["x2"]) - 16, y2 = N(E["S"]["y2"]) - 16;
		Table* brush = c.New();
		int side_dir = Geom::Right45(int(N(E["dir"])));
		for (int side_num = 1; side_num <= 4; ++side_num)
		{
			Table* C = c.New();
			corner_xy(side_dir, x1, y1, x2, y2, C);
			if (side_num >= 3) setup_coord(C, trig); // v20 also prints "RENDER STAGE" to stdout
			brush->Insert(C);
			side_dir = Geom::Left(side_dir);
		}
		handle_brush(brush);
	};

	auto do_edge_trigger = [&](const Value& trig, const Value& E) {
		if (Geom::IsCorner(int(N(E["dir"]))))
		{
			do_diagonal_trigger(trig);
			return;
		}
		const double out_dist = N(Or(trig["out_dist"], 64));
		double x1 = N(E["S"]["x1"]), y1 = N(E["S"]["y1"]), x2 = N(E["S"]["x2"]), y2 = N(E["S"]["y2"]);
		const double l_add = (N(E["long"]) - 1) * SEED_SIZE - 16;
		const int dir = int(N(E["dir"]));
		if (dir == 8)
		{
			x1 = x1 + 16;
			x2 = x2 + l_add;
			y1 = y2 - out_dist;
		}
		if (dir == 4)
		{
			y1 = y1 + 16;
			y2 = y2 + l_add;
			x2 = x1 + out_dist;
		}
		if (dir == 2)
		{
			x1 = x1 - l_add;
			x2 = x2 - 16;
			y2 = y1 + out_dist;
		}
		if (dir == 6)
		{
			y1 = y1 - l_add;
			y2 = y2 - 16;
			x1 = x2 - out_dist;
		}
		Table* brush = c.New();
		int side_dir = dir;
		for (int side_num = 1; side_num <= 4; ++side_num)
		{
			Table* C = c.New();
			corner_xy(side_dir, x1, y1, x2, y2, C);
			if (side_num >= 2) setup_coord(C, trig);
			brush->Insert(C);
			side_dir = Geom::Left(side_dir);
		}
		handle_brush(brush);
	};

	for (const auto& [_, R] : Pairs("scripts/render.lua:4032", T(Get(LEVEL, "rooms"))))
		for (const auto& [_2, trig] : Pairs("scripts/render.lua:4033", T(R["triggers"])))
		{
			if (Is(trig["kind"], "spot")) do_spot_trigger(trig);
			else if (Is(trig["kind"], "edge"))
			{
				for (const auto& [_3, E] : Pairs("scripts/render.lua:4002", T(trig["edges"]))) do_edge_trigger(trig, E);
			}
			else
				throw std::runtime_error("Unknown trigger kind: " + ToString(trig["kind"]));
		}
}

// render.lua:4043
void Render_determine_spots(Context& c, Table* LEVEL, const Value& SEEDS)
{
	const Value liquid = Get(LEVEL, "liquid");

	auto spots_in_flat_floor = [&](const Value& R, const Value& A) {
		const Value mode = A["mode"];
		const auto [rx1, ry1, rx2, ry2] = Area_calc_real_bbox(T(A), SEEDS);
		double floor_height = N(A["floor_h"]);
		if (A["is_road"]) floor_height = N(A["floor_h"]) + 2;
		Csg::SPOT_begin(rx1 - 48, ry1 - 48, rx2 + 48, ry2 + 48, CheckInteger(floor_height), SPOT_LEDGE);
		for (const auto& [_, brush] : Pairs("scripts/render.lua:4076", T(A["floor_brushes"]))) Csg::SPOT_fill_poly(T(brush), SPOT_CLEAR);
		for (const auto& [_, E] : Pairs("scripts/render.lua:4081", T(A["side_edges"])))
			Csg::SPOT_draw_line(N(E["x1"]), N(E["y1"]), N(E["x2"]), N(E["y2"]), SPOT_LEDGE);
		Room_spots_do_decor(c, R, N(A["floor_h"]));
		Csg::SPOT_apply_brushes();

		Table* item_spots = c.New();
		Table* mon_spots = c.New();
		Csg::SPOT_get_items(c, item_spots);
		Csg::SPOT_get_mons(c, mon_spots);

		if (A["mon_focus"])
			for (const auto& [_, spot] : Pairs("scripts/render.lua:4104", mon_spots)) T(spot)->Set("face", A["mon_focus"]);
		if (Is(mode, "cage") || Is(mode, "trap"))
			for (const auto& [_, spot] : Pairs("scripts/render.lua:4111", mon_spots)) T(spot)->Set("use_factor", 1.0 / std::pow(N(A["svolume"]), 0.64));

		if (Is(mode, "cage"))
		{
			Table* cage = c.New();
			cage->Set("mon_spots", mon_spots);
			T(R["cages"])->Insert(cage);
		}
		else if (Is(mode, "trap"))
		{
			Table* trap = c.New();
			trap->Set("mon_spots", mon_spots);
			T(R["traps"])->Insert(trap);
			Append(T(R["item_spots"]), item_spots);
		}
		else
		{
			Append(T(R["item_spots"]), item_spots);
			Append(T(R["mon_spots"]), mon_spots);
		}
		Csg::SPOT_end();
	};

	auto spots_in_cave_floor = [&](const Value& R, const Value& area, const Value& FL) {
		if (!(FL["cx1"] && FL["cy2"])) throw std::runtime_error("assertion failed: FL.cx1 and FL.cy2");
		const double x1 = N(area["base_x"]) + (N(FL["cx1"]) - 2) * 64;
		const double y1 = N(area["base_y"]) + (N(FL["cy1"]) - 2) * 64;
		const double x2 = N(area["base_x"]) + (N(FL["cx2"]) + 1) * 64;
		const double y2 = N(area["base_y"]) + (N(FL["cy2"]) + 1) * 64;
		Csg::SPOT_begin(x1, y1, x2, y2, CheckInteger(N(FL["floor_h"])), SPOT_LEDGE);
		const double cw = N(area["cw"]), ch = N(area["ch"]);
		Table* blobs = T(area["blobs"]);
		for (double cx = N(FL["cx1"]); cx <= N(FL["cx2"]); ++cx)
			for (double cy = N(FL["cy1"]); cy <= N(FL["cy2"]); ++cy)
			{
				if (cx < 1 || cx > cw || cy < 1 || cy > ch) throw std::runtime_error("assertion failed: cell in range");
				const Value Bv = Grid::Cell(blobs, cx, cy);
				if (!Bv) continue;
				if (Bv == FL || Bv["parent"] == FL) Csg::SPOT_fill_poly(Cave_brush(c, area, cx, cy), SPOT_CLEAR);
			}
		for (double cx = N(FL["cx1"]) - 1; cx <= N(FL["cx2"]) + 1; ++cx)
			for (double cy = N(FL["cy1"]) - 1; cy <= N(FL["cy2"]) + 1; ++cy)
			{
				if (cx < 1 || cx > cw) continue;
				if (cy < 1 || cy > ch) continue;
				const Value Bv = Grid::Cell(blobs, cx, cy);
				if (!Bv) continue;
				if (Ne(Bv, FL)) Csg::SPOT_fill_poly(Cave_brush(c, area, cx, cy), SPOT_LEDGE);
			}
		for (const auto& [_, E] : Pairs("scripts/render.lua:4197", T(area["side_edges"])))
			Csg::SPOT_draw_line(N(E["x1"]), N(E["y1"]), N(E["x2"]), N(E["y2"]), SPOT_LEDGE);
		Room_spots_do_decor(c, R, N(FL["floor_h"]));
		Csg::SPOT_apply_brushes();

		Table* item_spots = c.New();
		Table* mon_spots = c.New();
		Csg::SPOT_get_items(c, item_spots);
		Csg::SPOT_get_mons(c, mon_spots);
		if (liquid && FL["floor_mat"] == liquid["mat"] && liquid["damage"])
		{
			Csg::SPOT_end();
			return;
		}
		if (!FL["no_items"]) Append(T(R["item_spots"]), item_spots);
		if (!FL["no_monsters"]) Append(T(R["mon_spots"]), mon_spots);
		Csg::SPOT_end();
	};

	for (const auto& [_, R] : Pairs("scripts/render.lua:4290", T(Get(LEVEL, "rooms"))))
	{
		for (const auto& [_2, A] : Pairs("scripts/render.lua:4245", T(R["areas"])))
		{
			const Value mode = A["mode"];
			if (Is(mode, "floor") || Is(mode, "cage"))
			{
				if (!A["floor_group"]) spots_in_flat_floor(R, A);
				else if (A["floor_group"]["sink"])
				{
					const Value sink = A["floor_group"]["sink"];
					if (Is(sink["mat"], "_LIQUID") && liquid && !liquid["damage"]) spots_in_flat_floor(R, A);
					else if (!Is(sink["mat"], "_LIQUID")) spots_in_flat_floor(R, A);
				}
				else
					spots_in_flat_floor(R, A);
			}
			else if (Is(mode, "liquid") && liquid && !liquid["damage"] && A["seeds"][1])
				spots_in_flat_floor(R, A);
			else if (Is(mode, "nature"))
				for (const auto& [_3, FL] : Pairs("scripts/render.lua:4238", T(A["walk_floors"]))) spots_in_cave_floor(R, A, FL);
		}
		Room_exclude_monsters(c, R);
		// find_entry_spots: entry_spot_for_conn is empty in v20
	}
}

// room.lua:4192
void Room_add_sun(Context& c)
{
	if (!c.Global("GAME")["ENTITIES"]["sun"]) return;
	const double sun_r = 25000, sun_h = 40000, dim = 4, bright = 40;
	const double pi = 3.14159265358979323846;
	for (int i = 1; i <= 10; ++i)
	{
		const double angle = i * 36 - 18;
		const double x = std::sin(angle * pi / 180.0) * sun_r;
		const double y = std::cos(angle * pi / 180.0) * sun_r;
		Table* props = c.New();
		props->Set("light", i == 2 ? bright : dim);
		Trans_entity(c, "sun", x, y, sun_h, props);
	}
	Table* props = c.New();
	props->Set("light", dim);
	Trans_entity(c, "sun", 0, 0, sun_h, props);
}

// room.lua:4221
void Room_add_camera(Context& c)
{
	if (!c.Global("GAME")["ENTITIES"]["camera"]) return;
}
}
