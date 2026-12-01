// SPDX-License-Identifier: GPL-3.0-or-later
// Port of Obsidian v20 (cdb1b64d) scripts/render.lua:85-1866 (Render_edge,
// Render_junction, Render_corner, Render_sink_part, Render_void_area,
// Render_floor, Render_ceiling), 2885-3086 (Render_area, Render_depot,
// Render_skybox, Render_all_areas), 3610-3718 (Render_scenic_fabs) and
// 4303-4666 (Render_cells), plus Cave_brush (cave.lua:58), Corner_mark_walls
// and Corner_mark_fences (area.lua:1131-1214) and seed helpers. Copyright (C)
// 2006-2017 Andrew Apted, 2018-2022 MsrSgtShooterPerson and the Obsidian team.
// GPL-2.0-or-later, used under the GPLv3 option.
#include "v20_area.h"
#include "v20_brush.h"
#include "v20_fabricate.h"
#include "v20_geom.h"
#include "v20_grid.h"
#include "v20_prefab.h"
#include "v20_render.h"
#include "v20_room.h"
#include "v20_seed.h"
#include "v20_trans.h"
#include "csg/csg_main.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <optional>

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

Table* XY(Context& c, double x, double y)
{
	Table* t = c.New();
	t->Set("x", x);
	t->Set("y", y);
	return t;
}

Table* Fields(Context& c, std::initializer_list<std::pair<const char*, Value>> fields)
{
	Table* t = c.New();
	for (const auto& [k, v] : fields) t->Set(k, v);
	return t;
}

int DiagDirMap(int dir) { return dir == 1 ? 8 : dir == 9 ? 2 : dir == 3 ? 4 : dir == 7 ? 6 : 0; }

// seed.lua:495
Table* Seed_make_brush(Context& c, const Value& S)
{
	const double x1 = N(S["x1"]), y1 = N(S["y1"]), x2 = N(S["x2"]), y2 = N(S["y2"]);
	Table* brush = c.New();
	auto corner = [&](double x, double y, int d) {
		Table* t = XY(c, x, y);
		t->Set("__dir", d);
		return t;
	};
	brush->Insert(corner(x1, y1, 2));
	brush->Insert(corner(x2, y1, 6));
	brush->Insert(corner(x2, y2, 8));
	brush->Insert(corner(x1, y2, 4));
	const Value d = S["diagonal"];
	if (d == Value(3))
	{
		T(brush->Get(3))->Set("__dir", 7);
		brush->Remove(4);
	}
	else if (d == Value(7))
	{
		T(brush->Get(1))->Set("__dir", 3);
		brush->Remove(2);
	}
	else if (d == Value(1))
	{
		T(brush->Get(2))->Set("__dir", 9);
		brush->Remove(3);
	}
	else if (d == Value(9))
	{
		T(brush->Get(4))->Set("__dir", 1);
		brush->Remove(1);
	}
	else if (d)
		throw std::runtime_error("Invalid diagonal seed!");
	return brush;
}

// seed.lua:1218
Value Edge_wallish_tex(const Value& E)
{
	if (E["wall_mat"]) return E["wall_mat"];
	if (E["other_area"]) return Junction_calc_wall_tex(E["area"], E["other_area"]);
	return "_ERROR";
}

// seed.lua:1234
bool Edge_is_fencish(const Value& E)
{
	if (Is(E["kind"], "fence")) return true;
	if (E["peer"] && Is(E["kind"], "nothing") && Is(E["peer"]["kind"], "fence")) return true;
	return false;
}

std::pair<double, double> LeftMostCorner(const Value& E)
{
	double cx = N(E["S"]["sx"]), cy = N(E["S"]["sy"]);
	const int dir = int(N(E["dir"]));
	if (dir == 2 || dir == 6 || dir == 1 || dir == 3) cx = cx + 1;
	if (dir == 8 || dir == 6 || dir == 9 || dir == 3) cy = cy + 1;
	return { cx, cy };
}

// area.lua:1131
void Corner_mark_walls(Context& c, Table* LEVEL, const Value& E)
{
	auto [cx, cy] = LeftMostCorner(E);
	const Value wall_mat = Edge_wallish_tex(E);
	const int along_dir = Geom::Right(int(N(E["dir"])));
	const auto [dx, dy] = Geom::Delta(along_dir);
	for (int pass = 1; pass <= 2; ++pass)
	{
		Table* corner = Corner_lookup(LEVEL, cx, cy);
		const int dir = pass == 1 ? along_dir : 10 - along_dir;
		Table* walls = T(corner->Get("walls"));
		if (!walls->Get(dir)) walls->Set(dir, c.New());
		T(walls->Get(dir))->Set(pass == 1 ? "R" : "L", wall_mat);
		cx = cx + dx * N(E["long"]);
		cy = cy + dy * N(E["long"]);
	}
}

// area.lua:1170
void Corner_mark_fences(Context& c, Table* LEVEL, const Value& E)
{
	auto [cx, cy] = LeftMostCorner(E);
	Value E2 = E;
	if (Is(E2["kind"], "nothing")) E2 = Need(E2["peer"]);
	if (!Is(E2["kind"], "fence")) throw std::runtime_error("assertion failed: E2.kind == fence");
	const Value fence_mat = Need(E2["fence_mat"]);
	const Value fence_z = Need(E2["fence_top_z"]);
	const int along_dir = Geom::Right(int(N(E["dir"])));
	const auto [dx, dy] = Geom::Delta(along_dir);
	for (int pass = 1; pass <= 2; ++pass)
	{
		Table* corner = Corner_lookup(LEVEL, cx, cy);
		const int dir = pass == 1 ? along_dir : 10 - along_dir;
		Table* fences = T(corner->Get("fences"));
		if (!fences->Get(dir)) fences->Set(dir, c.New());
		Table* f = T(fences->Get(dir));
		if (pass == 1)
		{
			f->Set("R", fence_mat);
			f->Set("R_z", fence_z);
		}
		else
		{
			f->Set("L", fence_mat);
			f->Set("L_z", fence_z);
		}
		cx = cx + dx * N(E["long"]);
		cy = cy + dy * N(E["long"]);
	}
}
}

// cave.lua:58
Table* Cave_brush(Context& c, const Value& area, double x, double y)
{
	const double bx = N(area["base_x"]) + (x - 1) * 64;
	const double by = N(area["base_y"]) + (y - 1) * 64;
	Table* coords = c.New();
	Table* diag_map = T(area["diagonals"]);
	// cave.lua:66 iterates CELL_CORNERS, a plain sequence
	for (const int side : { 1, 3, 9, 7 })
	{
		if (Grid::Cell(diag_map, x, y) == Value(10 - side)) continue;
		const auto [dx, dy] = Geom::Delta(side);
		double fx = bx + (dx < 0 ? 0 : 64);
		double fy = by + (dy < 0 ? 0 : 64);
		const double cx = x + (dx < 0 ? 0 : 1);
		const double cy = y + (dy < 0 ? 0 : 1);
		fx = fx + N(Or(Grid::Cell(T(area["delta_x_map"]), cx, cy), 0));
		fy = fy + N(Or(Grid::Cell(T(area["delta_y_map"]), cx, cy), 0));
		coords->Insert(XY(c, fx, fy));
	}
	return coords;
}

// render.lua:85
void Render_edge(Context& c, Table* LEVEL, Value E, const Value& SEEDS)
{
	Need(E);
	Need(E["kind"]);
	if (Edge_is_wallish(E)) Corner_mark_walls(c, LEVEL, E);
	else if (Edge_is_fencish(E)) Corner_mark_fences(c, LEVEL, E);
	if (Is(E["kind"], "nothing") || Is(E["kind"], "ignore")) return;

	const Value A = Need(E["area"]);
	int dir = int(N(Need(E["dir"])));
	if (Is(A["mode"], "void")) return;

	const Value PARAM = c.Global("PARAM");
	const Value PREFABS = c.Global("PREFABS");
	const double SEED_SIZE = N(c.Global("SEED_SIZE"));
	const double EXTREME_H = N(c.Global("EXTREME_H"));

	auto pick_window_fab = [&]() {
		Table* reqs = Fields(c, { { "kind", "window" } });
		reqs->Set("seed_w", Need(E["long"]));
		reqs->Set("group", Need(E["window_group"]));
		reqs->Set("height", Need(E["window_height"]));
		if (Geom::IsCorner(int(N(E["dir"]))))
		{
			reqs->Set("where", "diagonal");
			reqs->Set("seed_h", reqs->Get("seed_w"));
		}
		else
			reqs->Set("where", "edge");
		return Fab_pick(c, LEVEL, reqs);
	};

	auto pick_wall_prefab = [&]() -> Value {
		auto check_area_state = [](const Value& S1, const Value& S2) {
			if (!S2["area"]) return true;
			if (S1["area"] && S2["area"])
			{
				if (Ne(S1["area"], S2["area"])) return true;
				if (S2["area"]["chunk"]) return true;
			}
			return false;
		};
		auto has_solid_back = [](const Value& S1, const Value& S2) {
			const Value A1 = S1["area"];
			const Value A2 = S2["area"];
			if (!S2) return true;
			if (!A2) return true;
			if (Is(A2["mode"], "void")) return true;
			if (S2["diagonal"]) return false;
			if (A2["chunk"]) return false;
			if (Is(A2["mode"], "scenic")) return false;
			if (Is(A2["mode"], "floor"))
			{
				if (A1["floor_h"] && A2["floor_h"])
					if (N(A1["floor_h"]) <= N(A2["floor_h"]) + 128) return true;
				if (A1["ceil_h"] && A2["floor_h"])
					if (N(A2["ceil_h"]) > N(A1["floor_h"])) return true;
			}
			return false;
		};

		Table* reqs = Fields(c, { { "kind", "wall" } });
		reqs->Set("seed_w", Need(E["long"]));
		reqs->Set("height", std::fabs(N(A["ceil_h"]) - N(A["floor_h"])));
		reqs->Set("on_liquids", E["area"]["mode"]);
		if (N(reqs->Get("height")) <= 2) reqs->Set("height", 2);
		if (A["chunk"] && Is(A["chunk"]["kind"], "stair"))
			reqs->Set("height", N(A["ceil_h"]) - std::max(N(A["chunk"]["dest_area"]["floor_h"]), N(A["chunk"]["from_area"]["floor_h"])));
		if (Geom::IsCorner(dir))
		{
			reqs->Set("where", "diagonal");
			reqs->Set("seed_h", reqs->Get("seed_w"));
		}
		else
			reqs->Set("where", "edge");
		if (A["room"])
		{
			reqs->Set("env", Room_get_env(T(A["room"])));
			if (A["is_porch"] || A["is_porch_neighbor"]) reqs->Set("env", "building");
		}
		if (Is(A["mode"], "scenic"))
		{
			reqs->Set("env", "outdoor");
			reqs->Set("scenic", B(true));
		}
		if (A["floor_group"] && A["floor_group"]["wall_group"]) reqs->Set("group", A["floor_group"]["wall_group"]);
		if (A["is_outdoor"])
		{
			reqs->Set("group", Get(LEVEL, "outdoor_wall_group"));
			if (A["room"] && A["room"]["is_exit"] && Get(LEVEL, "alt_outdoor_wall_group"))
			{
				reqs->Set("group", Get(LEVEL, "alt_outdoor_wall_group"));
				if (Is(reqs->Get("group"), "none")) reqs->Set("group", {});
			}
			if (Is(reqs->Get("group"), "PLAIN") || Odds(c, 10)) reqs->Set("group", {});
		}
		if (A["is_natural_park"] || (A["room"] && A["room"]["is_natural_park"])) reqs->Set("group", "natural_walls");

		const Value S1 = E["S"];
		if (A["room"] && A["room"]["is_park"])
			if (!S1["floor_h"] && (Is(A["room"]["park_type"], "hills") || Is(A["room"]["park_type"], "river")))
				reqs->Set("no_top_fit", B(true));

		if (Is(reqs->Get("where"), "edge"))
		{
			if (S1["depth"] && !Empty(T(S1["depth"]))) reqs->Set("deep", 16);
			// v20: tx, ty, S2 and S3 are globals here
			auto probe = [&](int d, double dist) {
				const auto [tx, ty] = Geom::Nudge(N(S1["mid_x"]), N(S1["mid_y"]), d, dist);
				c.SetGlobal("tx", tx);
				c.SetGlobal("ty", ty);
				return Seed_from_coord(c, tx, ty, SEEDS);
			};
			Value S2 = probe(10 - dir, SEED_SIZE);
			c.SetGlobal("S2", S2);
			if (check_area_state(S1, S2)) reqs->Set("deep", 16);
			S2 = probe(Geom::Left(dir), SEED_SIZE);
			c.SetGlobal("S2", S2);
			if (check_area_state(S1, S2)) reqs->Set("deep", 16);
			S2 = probe(Geom::Right(dir), SEED_SIZE);
			c.SetGlobal("S2", S2);
			if (check_area_state(S1, S2)) reqs->Set("deep", 16);

			if (S1["chunk"])
			{
				const Value chunk = S1["chunk"];
				if (chunk["content"] && !Is(chunk["content"], "MON_TELEPORT"))
				{
					if (chunk["prefab_def"] && chunk["prefab_def"]["size"])
						reqs->Set("deep", Clamp(16, N(chunk["space"]) - (N(chunk["prefab_def"]["size"]) + 32), 9999));
					else
						reqs->Set("deep", 16);
				}
				if (Is(chunk["kind"], "stair") && !A["dead_end"])
				{
					reqs->Set("deep", 16);
					reqs->Set("on_stairs", "yes");
				}
			}

			S2 = probe(dir, SEED_SIZE);
			c.SetGlobal("S2", S2);
			const Value S3 = probe(dir, SEED_SIZE * 2);
			c.SetGlobal("S3", S3);
			if (has_solid_back(S1, S2)) reqs->Set("solid_depth", 1);
			if (has_solid_back(S1, S2) && has_solid_back(S1, S3)) reqs->Set("solid_depth", 2);
		}

		if (A["room"] && A["room"]["theme"]["theme_override"]) reqs->Set("theme_override", A["room"]["theme"]["theme_override"]);

		Value def = Fab_pick(c, LEVEL, reqs, reqs->Get("group").Truthy());
		if (E["plain"])
		{
			if (Is(reqs->Get("where"), "edge")) def = PREFABS["Wall_plain"];
			else if (Is(reqs->Get("where"), "diagonal")) def = PREFABS["Wall_plain_diag"];
		}
		if (!def || def["stop_group"])
		{
			reqs->Set("group", {});
			def = Fab_pick(c, LEVEL, reqs);
		}
		return def;
	};

	auto edge_pick = [&](const char* kind, const char* group_field) {
		Table* reqs = Fields(c, { { "kind", kind } });
		reqs->Set("group", Need(E["area"]["room"][group_field]));
		reqs->Set("seed_w", Need(E["long"]));
		if (Is(Value(kind), "fence") && E["area"] && E["area"]["room"] && E["area"]["room"]["is_exit"] && Get(LEVEL, "exit_fence"))
			reqs->Set("group", Get(LEVEL, "exit_fence"));
		if (Geom::IsCorner(dir))
		{
			reqs->Set("where", "diagonal");
			reqs->Set("seed_h", reqs->Get("seed_w"));
		}
		else
			reqs->Set("where", "edge");
		return Fab_pick(c, LEVEL, reqs);
	};

	auto edge_outer_sky = [&]() {
		if (!(E["long"] == Value(1))) throw std::runtime_error("assertion failed: E.long == 1");
		const Value S = E["S"];
		double x1 = N(S["x1"]), y1 = N(S["y1"]), x2 = N(S["x2"]), y2 = N(S["y2"]);
		if (dir == 2)
		{
			y2 = y1;
			y1 = y1 - 8;
		}
		if (dir == 8)
		{
			y1 = y2;
			y2 = y2 + 8;
		}
		if (dir == 4)
		{
			x2 = x1;
			x1 = x1 - 8;
		}
		if (dir == 6)
		{
			x1 = x2;
			x2 = x2 + 8;
		}
		Table* f_brush = brushlib::quad(c, x1, y1, x2, y2);
		for (size_t i = 1; i <= f_brush->Length(); ++i) T(f_brush->Get(double(i)))->Set("flags", c.Global("DOOM_LINE_FLAGS")["draw_never"]);
		Ambient_push(c, Get(LEVEL, "sky_light"));
		Table* c_brush = brushlib::copy(c, f_brush);
		f_brush->Insert(Fields(c, { { "t", N(A["floor_h"]) - 8192 }, { "reachable", B(false) } }));
		c_brush->Insert(Fields(c, { { "b", N(A["floor_h"]) - 8192 + 16 }, { "delta_z", -8192 - 16 } }));
		brushlib::set_mat(c, LEVEL, f_brush, "_SKY", "_SKY");
		brushlib::set_mat(c, LEVEL, c_brush, "_SKY", "_SKY");
		Trans_brush(c, f_brush);
		Trans_brush(c, c_brush);
		Ambient_pop(c);
	};

	auto set_blocking_line = [&](const Value& edge) {
		Table* side_props = Fields(c, { { "tex", "ZZWOLF10" }, { "blocked", 1 } });
		auto [x1, y1, x2, y2] = Edge_line_coords(c, edge, SEEDS);
		const double z1 = N(Or(E["area"]["ceil_h"], -EXTREME_H));
		const double z2 = N(Or(E["peer"]["area"]["ceil_h"], -EXTREME_H));
		const double z = std::max(z1, z2);
		for (int pass = 1; pass <= 2; ++pass)
		{
			Trans_brush(c, brushlib::rail_brush(c, x1, y1, x2, y2, z, side_props));
			std::swap(x1, x2);
			std::swap(y1, y2);
		}
	};

	auto passable_lines = [&](const Value& def) {
		if (!def["passable"]) return;
		const Value pw = PARAM["passable_windows"];
		if (Is(pw, "not_on_vistas") || !pw)
		{
			if (Is(E["peer"]["area"]["mode"], "scenic") || Is(E["area"]["mode"], "scenic")) set_blocking_line(E);
		}
		else if (Is(pw, "never"))
			set_blocking_line(E);
	};

	auto edge_wall = [&]() {
		Table* skin = c.New();
		skin->Set("wall", Need(E["wall_mat"]));
		if (E["area"]["ceil_mat"]) skin->Set("ceil", E["area"]["ceil_mat"]);
		if (E["area"]["floor_mat"]) skin->Set("floor", E["area"]["floor_mat"]);
		Value def = pick_wall_prefab();
		Table* S = T(E["S"]);
		if (!S->Get("depth")) S->Set("depth", c.New());
		T(S->Get("depth"))->Set(dir, def["deep"]);
		S->Set("wall_depth", 0);
		const Value depth = S->Get("depth");
		const double D_deep = N(Or(depth[2], 0)), L_deep = N(Or(depth[4], 0)), R_deep = N(Or(depth[6], 0)), U_deep = N(Or(depth[8], 0));
		S->Set("wall_depth", U_deep + D_deep);
		S->Set("wall_depth", std::max(N(S->Get("wall_depth")), R_deep + L_deep));

		double z1 = N(A["floor_h"]);
		const double z2 = N(A["ceil_h"]);
		if (A["room"] && A["room"]["is_park"])
		{
			if (S->Get("floor_h")) z1 = N(S->Get("floor_h"));
			skin->Set("floor", S->Get("floor_mat"));
		}
		if (A["chunk"] && Is(A["chunk"]["kind"], "stair"))
			z1 = std::max(N(A["chunk"]["dest_area"]["floor_h"]), N(A["chunk"]["from_area"]["floor_h"]));

		Table* Tt;
		if (Geom::IsCorner(dir))
			Tt = Trans_box_transform(c, N(S->Get("x1")), N(S->Get("y1")), N(S->Get("x2")), N(S->Get("y2")), z1, DiagDirMap(dir));
		else
			Tt = Trans_edge_transform(c, E, z1, 0, 0, N(def["deep"]), 0, false);
		Trans_set_fitted_z(Tt, z1, z2);
		Fabricate(c, LEVEL, A["room"], def, Tt, c.List({ skin }));
	};

	auto straddle_railing = [&]() {
		const Value mat = Mat_lookup_tex(c, LEVEL, Need(E["rail_mat"]), nullptr);
		Need(mat["t"]);
		Table* side_props = Fields(c, { { "tex", mat["t"] }, { "v1", 0 }, { "blocked", E["rail_block"] }, { "tridee_midtex", E["rail_3dmidtex"] } });
		auto [x1, y1, x2, y2] = Edge_line_coords(c, E, SEEDS);
		const double z = N(Need(E["rail_z"]));
		for (int pass = 1; pass <= 2; ++pass)
		{
			Trans_brush(c, brushlib::rail_brush(c, x1, y1, x2, y2, z, side_props));
			std::swap(x1, x2);
			std::swap(y1, y2);
		}
	};

	auto straddle_fence = [&]() {
		Need(E["fence_mat"]);
		Table* skin = Fields(c, { { "wall", E["fence_mat"] } });
		Value def = E["prefab_def"];
		if (!def) def = edge_pick("fence", "fence_group");
		skin->Set("door_tag", E["door_tag"]);
		const double z = N(Need(E["fence_top_z"])) - N(def["fence_h"]);
		if (def["post_offset_h"]) T(E)->Set("post_offset_h", def["post_offset_h"]);
		Table* Tt;
		if (Geom::IsCorner(dir))
		{
			const Value S = E["S"];
			Tt = Trans_box_transform(c, N(S["x1"]), N(S["y1"]), N(S["x2"]), N(S["y2"]), z, DiagDirMap(dir));
		}
		else
			Tt = Trans_edge_transform(c, E, z, 0, 0, N(def["deep"]), N(def["over"]), false);
		Ambient_push(c, std::min(N(E["area"]["lighting"]), N(E["peer"]["area"]["lighting"])));
		passable_lines(def);
		Fabricate(c, LEVEL, A["room"], def, Tt, c.List({ skin }));
		Ambient_pop(c);
	};

	auto straddle_beams = [&]() {
		const Value def = edge_pick("beam", "beam_group");
		const double z = N(Need(E["beam_z"]));
		if (E["area"]["room"] && E["area"]["room"]["beam_density"])
		{
			const Value beam_density = E["area"]["room"]["beam_density"];
			if (!E["count"]) T(E)->Set("count", 1);
			if (E["count"]) T(E)->Set("count", N(E["count"]) + 1);
			if (Is(beam_density, "sparse-even") && LuaMod(N(E["count"]), 2) == 0) return;
			if (Is(beam_density, "sparse-odd") && LuaMod(N(E["count"]), 2) != 0) return;
		}
		Table* Tt;
		if (Geom::IsCorner(dir))
		{
			const Value S = E["S"];
			Tt = Trans_box_transform(c, N(S["x1"]), N(S["y1"]), N(S["x2"]), N(S["y2"]), z, DiagDirMap(dir));
		}
		else
			Tt = Trans_edge_transform(c, E, z, 0, 0, N(def["deep"]), N(def["over"]), false);
		if (def["z_fit"])
		{
			const double min_ceil = std::min(N(E["area"]["ceil_h"]), N(E["peer"]["area"]["ceil_h"]));
			const double max_floor = std::max(N(E["area"]["floor_h"]), N(E["peer"]["area"]["floor_h"]));
			Trans_set_fitted_z(Tt, max_floor, min_ceil);
		}
		Ambient_push(c, std::min(N(E["area"]["lighting"]), N(E["peer"]["area"]["lighting"])));
		// v20: 'skin' is an undefined global here, so { skin } is usually empty
		const Value skin = c.Global("skin");
		Fabricate(c, LEVEL, A["room"], def, Tt, skin ? c.List({ skin }) : c.New());
		Ambient_pop(c);
	};

	auto straddle_door = [&]() {
		Need(E["peer"]);
		Value C, z;
		if (Is(E["kind"], "window")) z = E["window_z"];
		else
		{
			C = Need(E["conn"]);
			z = Or(E["conn"]["door_h"], A["floor_h"]);
		}
		Need(z);
		const bool flip_it = E["flip_it"].Truthy();
		Value inner_mat = Need(E["wall_mat"]);
		Value outer_mat = Need(E["peer"]["wall_mat"]);
		if (E["area"]["room"] && E["area"]["room"]["is_park"]) inner_mat = E["area"]["zone"]["facade_mat"];
		else if (E["peer"]["area"]["room"] && E["peer"]["area"]["room"]["is_park"]) outer_mat = E["peer"]["area"]["zone"]["facade_mat"];
		Value floor1_mat = E["area"]["floor_mat"], floor2_mat = E["peer"]["area"]["floor_mat"];
		Value ceil1_mat = E["area"]["ceil_mat"], ceil2_mat = E["peer"]["area"]["ceil_mat"];
		if (flip_it)
		{
			std::swap(inner_mat, outer_mat);
			std::swap(floor1_mat, floor2_mat);
			std::swap(ceil1_mat, ceil2_mat);
		}
		Table* skin = Fields(c, { { "wall", inner_mat }, { "outer", outer_mat }, { "floor", floor1_mat }, { "floor2", floor2_mat }, { "ceil", ceil1_mat }, { "ceil2", ceil2_mat } });
		skin->Set("door_tag", E["door_tag"]);
		const Value def = Is(E["kind"], "window") ? pick_window_fab() : Need(E["prefab_def"]);
		Table* Tt;
		if (Geom::IsCorner(dir))
		{
			if (flip_it) dir = 10 - dir;
			const Value S = E["S"];
			Tt = Trans_box_transform(c, N(S["x1"]), N(S["y1"]), N(S["x2"]), N(S["y2"]), z, DiagDirMap(dir));
		}
		else
			Tt = Trans_edge_transform(c, E, z, 0, 0, N(def["deep"]), N(def["over"]), flip_it);
		if (def["z_fit"])
		{
			const double min_ceil = std::min(N(E["area"]["ceil_h"]), N(E["peer"]["area"]["ceil_h"]));
			Trans_set_fitted_z(Tt, N(z), min_ceil);
		}
		Ambient_push(c, std::min(N(E["area"]["lighting"]), N(E["peer"]["area"]["lighting"])));
		Fabricate(c, LEVEL, A["room"], def, Tt, c.List({ skin }));
		Ambient_pop(c);
		passable_lines(def);
		if (C && C["leads_to_exit"] && !Geom::IsCorner(dir))
		{
			if (E["area"]["room"]["is_exit"]) E = E["peer"];
			Render_add_exit_sign(c, E, E["area"]["floor_h"], SEEDS, LEVEL);
		}
	};

	// render.lua:808 make_step_brush and :884 edge_steps. v20 never creates a
	// "steps" edge (Junction_make_steps is commented out in area.lua), so
	// this only runs for the UZBloom director's loops; both step modes are
	// "narrow" as in v20 (calc_step_A_mode and calc_step_B_mode return early)
	auto edge_steps = [&]() {
		const Value mat = Need(E["steps_mat"]);
		const double steps_z1 = N(E["steps_z1"]), steps_z2 = N(E["steps_z2"]);
		if (!(steps_z2 > steps_z1)) throw std::runtime_error("assertion failed: steps_z2 > steps_z1");
		const double diff_h = steps_z2 - steps_z1;
		if (!(diff_h > 8)) throw std::runtime_error("assertion failed: diff_h > 8");
		int num_steps = 1;
		while (diff_h / num_steps > 24) ++num_steps;
		double thick = 16.0 * num_steps;
		if (thick > 64) thick = 64;
		const int sdir = int(N(E["dir"]));
		Value S = E["S"];
		for (int k = 0; k < int(N(Or(E["long"], 1))); ++k, S = Seed_neighbor(c, T(S), Geom::Right(sdir), {}, SEEDS))
		for (int i = 1; i <= num_steps; ++i)
		{
			const double z = steps_z1 + i * diff_h / (num_steps + 1);
			const double TK = thick * (num_steps + 1 - i) / num_steps;
			double ax = N(S["x1"]), ay = N(S["y1"]), bx = N(S["x2"]), by = N(S["y2"]);
			if (sdir == 2) { by = ay; std::swap(ax, bx); }
			if (sdir == 8) ay = by;
			if (sdir == 4) bx = ax;
			if (sdir == 6) { ax = bx; std::swap(ay, by); }
			double adx = 0, ady = 0, bdx = 0, bdy = 0;
			if (sdir == 8) { ady = bdy = -1; adx = 0.5; bdx = -0.5; }
			else if (sdir == 2) { ady = bdy = 1; adx = -0.5; bdx = 0.5; }
			else if (sdir == 4) { adx = bdx = 1; ady = 0.5; bdy = -0.5; }
			else if (sdir == 6) { adx = bdx = -1; ady = -0.5; bdy = 0.5; }
			else throw std::runtime_error("bad dir in make_step_brush");
			Table* brush = c.New();
			brush->Insert(Fields(c, { { "x", bx }, { "y", by } }));
			brush->Insert(Fields(c, { { "x", ax }, { "y", ay } }));
			brush->Insert(Fields(c, { { "x", ax + adx * TK }, { "y", ay + ady * TK } }));
			brush->Insert(Fields(c, { { "x", bx + bdx * TK }, { "y", by + bdy * TK } }));
			brush->Insert(Fields(c, { { "t", z } }));
			brushlib::set_mat(c, LEVEL, brush, mat, mat);
			Trans_brush(c, brush);
		}
	};

	const Value kind = E["kind"];
	if (Is(kind, "wall")) edge_wall();
	else if (Is(kind, "sky_edge") && A["floor_h"]) edge_outer_sky();
	else if (Is(kind, "steps")) edge_steps();
	else if (Is(kind, "railing")) straddle_railing();
	else if (Is(kind, "fence")) straddle_fence();
	else if (Is(kind, "doorway") || Is(kind, "window")) straddle_door();
	else if (Is(kind, "beams")) straddle_beams();
	else throw std::runtime_error("Unknown edge kind: " + ToString(kind));
}

// render.lua:1069
void Render_junction(Context& c, Table* LEVEL, const Value& A, const Value& S, int dir, const Value& SEEDS)
{
	const Value Nv = Seed_neighbor(c, T(S), dir, "NODIR", SEEDS);
	if (Is(Nv, "NODIR")) return;
	if (Nv && Ne(Nv["area"], A))
	{
		const auto [x1, y1, x2, y2] = Seed_line_coords(T(S), dir);
		Table* e = c.New();
		e->Set("x1", x1);
		e->Set("y1", y1);
		e->Set("x2", x2);
		e->Set("y2", y2);
		T(A["side_edges"])->Insert(e);
	}
	if (S["edge"][dir] && !Is(S["edge"][dir]["kind"], "ignore")) return;
	if (Nv && Nv["area"] == A) return;
	Value junc;
	if (Nv && Nv["area"]) junc = Junction_lookup(c, LEVEL, A, Nv["area"], false);
	else junc = Junction_lookup(c, LEVEL, A, "map_edge", false);
	if (!junc) return;
	const Value E = junc["A1"] == A ? junc["E1"] : junc["E2"];
	if (!E) return;
	Table* e = T(E);
	e->Set("S", S);
	e->Set("dir", dir);
	e->Set("long", 1);
	e->Set("deep", 16);
	Render_edge(c, LEVEL, E, SEEDS);
}

// render.lua:1119
void Render_corner(Context& c, Table* LEVEL, double cx, double cy)
{
	const Value THEME = c.Global("THEME");
	const Value PREFABS = c.Global("PREFABS");
	const double EXTREME_H = N(c.Global("EXTREME_H"));
	Table* corner = Corner_lookup(LEVEL, cx, cy);
	const Value cv = corner;
	std::array<Value, 10> analysis{};

	auto make_post = [&]() {
		const double mx = N(corner->Get("x")), my = N(corner->Get("y"));
		const Value mat = Or(Or(corner->Get("post_mat"), THEME["post_mat"]), "METAL");
		if (!corner->Get("post_type"))
		{
			Table* brush = brushlib::quad(c, mx - 8, my - 8, mx + 8, my + 8);
			for (size_t i = 1; i <= brush->Length(); ++i)
			{
				T(brush->Get(double(i)))->Set("u1", 0);
				T(brush->Get(double(i)))->Set("v1", 0);
			}
			if (corner->Get("post_top_h")) brush->Insert(Fields(c, { { "t", corner->Get("post_top_h") } }));
			brushlib::set_mat(c, LEVEL, brush, mat, mat);
			Trans_brush(c, brush);
		}
		else
		{
			const Value def = Need(PREFABS[corner->Get("post_type")]);
			double z = N(corner->Get("post_top_h"));
			double offset_h = -EXTREME_H;
			for (const auto& [_, J] : Pairs("scripts/render.lua:1152", T(corner->Get("junctions"))))
				if (J["E1"] && J["E1"]["post_offset_h"])
					offset_h = std::max(offset_h, N(J["E1"]["fence_top_z"]) + N(J["E1"]["post_offset_h"]));
			z = std::max(z, offset_h);
			Table* Tt = Trans_spot_transform(c, mx, my, z, 2);
			Table* skins = Fields(c, { { "wall", mat }, { "floor", mat } });
			Fabricate(c, LEVEL, cv["areas"][1]["room"], def, Tt, c.List({ skins }));
		}
	};

	auto make_pillar = [&]() {
		const double mx = N(corner->Get("x")), my = N(corner->Get("y"));
		const Value def = cv["areas"][1]["room"]["pillar_def"];
		// v20: 'dir' is an undefined global here
		Table* Tt = Trans_spot_transform(c, mx, my, 1024, c.Global("dir"));
		Table* skin = Fields(c, { { "wall", corner->Get("mat") } });
		Fabricate(c, LEVEL, {}, def, Tt, c.List({ skin }));
	};

	auto init_analysis = [&](const char* field) {
		const Value src = corner->Get(field);
		for (const int d : Geom::ALL_DIRS)
			analysis[size_t(d)] = src[d] ? src[d] : Value(c.New());
	};

	auto build_filler = [&](int d, const Value& L_tex, const Value& top_z, bool sharp) {
		const double x = N(corner->Get("x")), y = N(corner->Get("y"));
		Table* brush;
		if (!sharp)
		{
			auto [ax, ay] = Geom::Delta(Geom::Right45(d));
			auto [bx, by] = Geom::Delta(Geom::Left45(d));
			brush = brushlib::triangle(c, x, y, x + ax * 16, y + ay * 16, x + bx * 16, y + by * 16);
		}
		else
		{
			const auto [nx, ny] = Geom::Delta(d);
			const auto [ax, ay] = Geom::Delta(Geom::Left(d));
			brush = c.New();
			brush->Insert(XY(c, x + ax * 16, y + ay * 16));
			brush->Insert(XY(c, x - ax * 16, y - ay * 16));
			brush->Insert(XY(c, x - ax * 8 + nx * 8, y - ay * 8 + ny * 8));
			brush->Insert(XY(c, x + ax * 8 + nx * 8, y + ay * 8 + ny * 8));
		}
		if (top_z)
		{
			brush->Insert(Fields(c, { { "t", top_z } }));
			brushlib::set_y_offset(brush, 0);
		}
		brushlib::set_mat(c, LEVEL, brush, L_tex, L_tex);
		Trans_brush(c, brush);
	};

	auto detect_gap = [&](int d, int num_left, int num_right, bool is_sharp) {
		auto clear = [&](int k) { return !(analysis[size_t(k)]["L"] || analysis[size_t(k)]["R"]); };
		if (!clear(d)) return false;
		int L_dir = d, R_dir = d;
		for (int i = 1; i <= num_left; ++i)
		{
			L_dir = Geom::Left45(L_dir);
			if (!clear(L_dir)) return false;
		}
		for (int i = 1; i <= num_right; ++i)
		{
			R_dir = Geom::Right45(R_dir);
			if (!clear(R_dir)) return false;
		}
		L_dir = Geom::Left45(L_dir);
		R_dir = Geom::Right45(R_dir);
		Value L_tex = analysis[size_t(L_dir)]["R"];
		const Value R_tex = analysis[size_t(R_dir)]["L"];
		if (!(L_tex && R_tex)) return false;
		if (Ne(L_tex, R_tex) && THEME["corner_fill_tex"]) L_tex = THEME["corner_fill_tex"];
		Value L_fence_z = analysis[size_t(L_dir)]["R_z"];
		const Value R_fence_z = analysis[size_t(R_dir)]["L_z"];
		if (L_fence_z || R_fence_z)
		{
			if (!(L_fence_z && R_fence_z)) throw std::runtime_error("assertion failed: L_fence_z and R_fence_z");
			L_fence_z = std::min(N(L_fence_z), N(R_fence_z));
		}
		build_filler(d, L_tex, L_fence_z, is_sharp);
		return true;
	};

	auto polish_walls = [&](bool do_fence) {
		if (do_fence)
		{
			if (Empty(T(corner->Get("fences")))) return;
			if (!Empty(T(corner->Get("walls")))) return;
			init_analysis("fences");
		}
		else
		{
			if (Empty(T(corner->Get("walls")))) return;
			init_analysis("walls");
		}
		for (const int d : Geom::CORNERS)
			if (detect_gap(d, 1, 1, false) || detect_gap(d, 1, 2, false) || detect_gap(d, 2, 1, false) || detect_gap(d, 2, 2, false)) {}
		for (const int d : Geom::SIDES)
			if (detect_gap(d, 2, 2, true) || detect_gap(d, 3, 2, true) || detect_gap(d, 2, 3, true)) {}
	};

	Ambient_push(c, Get(LEVEL, "sky_light"));
	const Value kind = corner->Get("kind");
	if (kind.IsNil() || Is(kind, "nothing"))
	{
		polish_walls(false);
		polish_walls(true);
	}
	else if (Is(kind, "post")) make_post();
	else if (Is(kind, "pillar")) make_pillar();
	else throw std::runtime_error("Unknown corner kind: " + ToString(kind));
	Ambient_pop(c);
}

// render.lua:1404
void Render_sink_part(Context& c, Table* LEVEL, const Value& A, const Value& S, const std::string& where, const Value& sink)
{
	const Value corner_field(where + "_inner");
	const std::string c_style = ToString(Need(Or(A["room"]["corner_style"], "curved")));

	auto check_inner_point = [&](double cx, double cy) {
		Table* corner = Corner_lookup(LEVEL, cx, cy);
		return corner && corner->Get(corner_field).Truthy();
	};
	auto corner_coord = [&](int C) -> std::pair<double, double> {
		double x = N(S["x1"]), y = N(S["y1"]);
		if (C == 3 || C == 9) x = N(S["x2"]);
		if (C == 7 || C == 9) y = N(S["y2"]);
		return { x, y };
	};

	auto room_mat = [&](const Value& m) -> Value {
		if (Is(m, "_FLOOR")) return Need(Or(A["room"]["floor_sink_mat"], "_ERROR"));
		if (Is(m, "_WALL")) return A["room"]["main_tex"];
		if (Is(m, "_CEIL")) return Need(Or(A["room"]["ceil_sink_mat"], "_ERROR"));
		return m;
	};

	auto apply_brush = [&](Table* brush, bool is_trim) {
		double base_dz;
		if (where == "floor")
		{
			brush->Insert(Fields(c, { { "t", N(A["floor_h"]) + 1 } }));
			base_dz = 1;
		}
		else
		{
			brush->Insert(Fields(c, { { "b", N(A["ceil_h"]) - 1 } }));
			base_dz = -1;
		}
		Table* Tc = T(brush->Get(double(brush->Length())));
		if (is_trim)
		{
			if (!sink["trim_mat"]) return;
			Tc->Set("delta_z", N(Or(sink["trim_dz"], 0)) - base_dz);
			Tc->Set("light_add", sink["trim_light"]);
			const Value trim_mat = room_mat(sink["trim_mat"]);
			brushlib::set_mat(c, LEVEL, brush, trim_mat, trim_mat);
			if (where == "ceil") brushlib::set_kind(c, brush, "solid", Fields(c, { { "mover", 1 } }));
		}
		else
		{
			Tc->Set("delta_z", N(Or(sink["dz"], 0)) - base_dz);
			Tc->Set("light_add", sink["light"]);
			Tc->Set("special", sink["special"]);
			const Value sink_mat = room_mat(sink["mat"]);
			brushlib::set_mat(c, LEVEL, brush, sink_mat, sink_mat);
		}
		Trans_brush(c, brush);
	};

	auto do_whole_square = [&]() {
		Table* brush = c.New();
		brush->Insert(XY(c, N(S["x1"]), N(S["y1"])));
		brush->Insert(XY(c, N(S["x2"]), N(S["y1"])));
		brush->Insert(XY(c, N(S["x2"]), N(S["y2"])));
		brush->Insert(XY(c, N(S["x1"]), N(S["y2"])));
		apply_brush(brush, false);
	};

	auto do_whole_triangle = [&](int Ac, int Cc, int Bc) {
		const auto [cx, cy] = corner_coord(Cc);
		const auto [ax, ay] = corner_coord(Ac);
		const auto [bx, by] = corner_coord(Bc);
		Table* brush = c.New();
		brush->Insert(XY(c, ax, ay));
		brush->Insert(XY(c, cx, cy));
		brush->Insert(XY(c, bx, by));
		apply_brush(brush, false);
	};

	// away: 0 = false, 1 = true, 2 = "curve", 3 = "outie"
	auto do_triangle = [&](int Ac, int Cc, int Bc, int away_mode) {
		const int curve_mode = away_mode;
		bool away = away_mode == 1 || away_mode == 3;
		const auto [cx, cy] = corner_coord(Cc);
		const auto [ax, ay] = corner_coord(Ac);
		const auto [bx, by] = corner_coord(Bc);
		double ax2 = (ax + cx) / 2, ay2 = (ay + cy) / 2;
		double bx2 = (bx + cx) / 2, by2 = (by + cy) / 2;
		double k1 = 0.375, k2 = 1 - k1;
		if (away) std::swap(k1, k2);
		double ax3 = ax * k2 + cx * k1, ay3 = ay * k2 + cy * k1;
		double bx3 = bx * k2 + cx * k1, by3 = by * k2 + cy * k1;
		if (c_style == "curved" && (curve_mode == 2 || curve_mode == 3))
		{
			if (Bc + Cc == 10)
			{
				if (curve_mode == 3)
				{
					bx3 = bx * 0.25 + cx * 0.75;
					by3 = by * 0.25 + cy * 0.75;
				}
				else
				{
					bx3 = bx2;
					by3 = by2;
				}
				bx2 = bx * 0.375 + cx * 0.625;
				by2 = by * 0.375 + cy * 0.625;
			}
			else if (Ac + Cc == 10)
			{
				if (curve_mode == 3)
				{
					ax3 = ax * 0.25 + cx * 0.75;
					ay3 = ay * 0.25 + cy * 0.75;
				}
				else
				{
					ax3 = ax2;
					ay3 = ay2;
				}
				ax2 = ax * 0.375 + cx * 0.625;
				ay2 = ay * 0.375 + cy * 0.625;
			}
			else
				throw std::runtime_error("do_triangle problem");
		}
		Table* brush = c.New();
		Table* trim = c.New();
		if (away)
		{
			brush->Insert(XY(c, ax, ay));
			brush->Insert(XY(c, ax2, ay2));
			brush->Insert(XY(c, bx2, by2));
			brush->Insert(XY(c, bx, by));
			trim->Insert(XY(c, ax2, ay2));
			trim->Insert(XY(c, ax3, ay3));
			trim->Insert(XY(c, bx3, by3));
			trim->Insert(XY(c, bx2, by2));
		}
		else
		{
			brush->Insert(XY(c, ax2, ay2));
			brush->Insert(XY(c, cx, cy));
			brush->Insert(XY(c, bx2, by2));
			trim->Insert(XY(c, ax3, ay3));
			trim->Insert(XY(c, ax2, ay2));
			trim->Insert(XY(c, bx2, by2));
			trim->Insert(XY(c, bx3, by3));
		}
		apply_brush(brush, false);
		apply_brush(trim, true);
	};

	const double sx = N(S["sx"]), sy = N(S["sy"]);
	const bool p1 = check_inner_point(sx, sy), p3 = check_inner_point(sx + 1, sy), p7 = check_inner_point(sx, sy + 1),
			   p9 = check_inner_point(sx + 1, sy + 1);

	struct Diag
	{
		int d, a, b, c;
	};
	const Value diagonal = S["diagonal"];
	auto handle_diag = [&](int i1, int i2, int i4, bool q1, bool q2, bool q4) {
		// i1/i2/i4 are the three corners weighted 1/2/4
		const int p_val = (q1 ? 1 : 0) + (q2 ? 2 : 0) + (q4 ? 4 : 0);
		if (p_val == 7) do_whole_triangle(i1, i2, i4);
		if (p_val == 1) do_triangle(i4, i1, i2, 0);
		if (p_val == 2) do_triangle(i1, i2, i4, 0);
		if (p_val == 4) do_triangle(i2, i4, i1, 0);
		if (p_val == 6) do_triangle(i4, i1, i2, 1);
		if (p_val == 5) do_triangle(i1, i2, i4, 1);
		if (p_val == 3) do_triangle(i2, i4, i1, 1);
	};
	if (diagonal == Value(1)) handle_diag(1, 3, 7, p1, p3, p7);
	else if (diagonal == Value(3)) handle_diag(1, 3, 9, p1, p3, p9);
	else if (diagonal == Value(9)) handle_diag(9, 7, 3, p9, p7, p3);
	else if (diagonal == Value(7)) handle_diag(9, 7, 1, p9, p7, p1);
	else
	{
		const int p_val = (p1 ? 1 : 0) + (p3 ? 2 : 0) + (p7 ? 4 : 0) + (p9 ? 8 : 0);
		if (p_val == 0) return;
		if (p_val == 15) do_whole_square();
		if (p_val == 1)
		{
			do_triangle(7, 1, 9, 2);
			do_triangle(9, 1, 3, 2);
		}
		if (p_val == 2)
		{
			do_triangle(1, 3, 7, 2);
			do_triangle(7, 3, 9, 2);
		}
		if (p_val == 4)
		{
			do_triangle(3, 7, 1, 2);
			do_triangle(9, 7, 3, 2);
		}
		if (p_val == 8)
		{
			do_triangle(1, 9, 7, 2);
			do_triangle(3, 9, 1, 2);
		}
		if (p_val == 3)
		{
			do_triangle(7, 1, 9, 0);
			do_triangle(3, 9, 1, 1);
		}
		if (p_val == 12)
		{
			do_triangle(7, 1, 9, 1);
			do_triangle(3, 9, 1, 0);
		}
		if (p_val == 5)
		{
			do_triangle(1, 3, 7, 1);
			do_triangle(9, 7, 3, 0);
		}
		if (p_val == 10)
		{
			do_triangle(1, 3, 7, 0);
			do_triangle(9, 7, 3, 1);
		}
		if (p_val == 6)
		{
			do_triangle(7, 1, 3, 1);
			do_triangle(3, 9, 7, 1);
		}
		if (p_val == 9)
		{
			do_triangle(9, 7, 1, 1);
			do_triangle(1, 3, 9, 1);
		}
		if (c_style == "sharp")
		{
			if (p_val == 14)
			{
				do_triangle(7, 1, 3, 3);
				do_whole_triangle(3, 9, 7);
			}
			if (p_val == 13)
			{
				do_triangle(1, 3, 9, 3);
				do_whole_triangle(7, 1, 9);
			}
			if (p_val == 11)
			{
				do_triangle(9, 7, 1, 3);
				do_whole_triangle(3, 9, 1);
			}
			if (p_val == 7)
			{
				do_triangle(3, 9, 7, 3);
				do_whole_triangle(1, 3, 7);
			}
		}
		else
		{
			if (p_val == 14)
			{
				do_triangle(7, 1, 9, 3);
				do_triangle(9, 1, 3, 3);
			}
			if (p_val == 13)
			{
				do_triangle(1, 3, 7, 3);
				do_triangle(7, 3, 9, 3);
			}
			if (p_val == 11)
			{
				do_triangle(3, 7, 1, 3);
				do_triangle(9, 7, 3, 3);
			}
			if (p_val == 7)
			{
				do_triangle(1, 9, 7, 3);
				do_triangle(3, 9, 1, 3);
			}
		}
	}
}

// render.lua:1744
void Render_void_area(Context& c, Table* LEVEL, const Value& A)
{
	for (const auto& [_, S] : Pairs("scripts/render.lua:1745", T(A["seeds"])))
	{
		Table* w_brush = Seed_make_brush(c, S);
		brushlib::set_mat(c, LEVEL, w_brush, "_DEFAULT", {});
		Trans_brush(c, w_brush);
	}
}

// render.lua:1756
void Render_floor(Context& c, Table* LEVEL, const Value& A)
{
	for (const auto& [_, S] : Pairs("scripts/render.lua:1800", T(A["seeds"])))
	{
		if (S["is_dead"]) throw std::runtime_error("assertion failed: not S.is_dead");
		if (Ne(S["area"], A)) throw std::runtime_error("assertion failed: S.area == A");
		if (S["chunk"] && (Is(S["chunk"]["occupy"], "floor") || Is(S["chunk"]["occupy"], "whole"))) continue;

		Table* f_brush = Seed_make_brush(c, S);
		const Value f_h = Need(Or(S["floor_h"], A["floor_h"]));
		const Value f_mat = Or(S["floor_mat"], A["floor_mat"]);
		const Value f_side = Or(Or(Or(S["floor_side"], S["floor_mat"]), A["floor_side"]), f_mat);
		f_brush->Insert(Fields(c, { { "t", f_h }, { "tag", S["tag"] } }));
		if (A["sector_fx"]) T(f_brush->Get(double(f_brush->Length())))->Set("special", A["sector_fx"]);
		brushlib::set_mat(c, LEVEL, f_brush, f_side, f_mat);
		T(A["floor_brushes"])->Insert(f_brush);
		Trans_brush(c, f_brush);

		if (A["floor_group"] && A["floor_group"]["sink"]) Render_sink_part(c, LEVEL, A, S, "floor", A["floor_group"]["sink"]);
	}
}

// render.lua:1813
void Render_ceiling(Context& c, Table* LEVEL, const Value& A)
{
	for (const auto& [_, S] : Pairs("scripts/render.lua:1854", T(A["seeds"])))
	{
		if (S["is_dead"]) throw std::runtime_error("assertion failed: not S.is_dead");
		if (Ne(S["area"], A)) throw std::runtime_error("assertion failed: S.area == A");
		if (S["chunk"] && (Is(S["chunk"]["occupy"], "ceil") || Is(S["chunk"]["occupy"], "whole"))) continue;

		const Value c_h = Or(S["ceil_h"], A["ceil_h"]);
		if (!c_h) throw NotPorted("Render_ceiling without ceil_h (v20 prints table dumps, then fails)");
		const Value c_mat = Or(S["ceil_mat"], A["ceil_mat"]);
		const Value c_side = Or(Or(Or(S["ceil_side"], S["ceil_mat"]), A["ceil_side"]), c_mat);
		Table* c_brush = Seed_make_brush(c, S);
		c_brush->Insert(Fields(c, { { "b", c_h } }));
		brushlib::set_mat(c, LEVEL, c_brush, c_side, c_mat);
		Trans_brush(c, c_brush);

		if (A["ceil_group"] && A["ceil_group"]["sink"]) Render_sink_part(c, LEVEL, A, S, "ceil", A["ceil_group"]["sink"]);
	}
}

// render.lua:4303
void Render_cells(Context& c, Table* LEVEL, const Value& area)
{
	Table* a = T(area);
	const double cw = N(area["cw"]), ch = N(area["ch"]);
	Table* blobs = T(area["blobs"]);
	Table* delta_x_map = nullptr;
	Table* delta_y_map = nullptr;

	auto grab_cell = [&](double x, double y) -> std::optional<std::string> {
		if (x < 1 || x > cw || y < 1 || y > ch) return std::nullopt;
		const Value Bv = Grid::Cell(blobs, x, y);
		if (Bv.IsNil()) return std::nullopt;
		if (Bv["is_bridge"]) return std::nullopt;
		if (Bv["is_wall"]) return std::string("2-99999-99999");
		Need(Bv["floor_h"]);
		char buffer[64];
		std::snprintf(buffer, sizeof(buffer), "1-%5d-%5d", int(Int(N(Bv["floor_h"]) + 50000)), int(Int(50000 - N(Or(Bv["ceil_h"], 0)))));
		return std::string(buffer);
	};

	auto analyse_corner = [&](double x, double y) {
		const auto Ac = grab_cell(x - 1, y), Bc = grab_cell(x, y), Cc = grab_cell(x - 1, y - 1), Dc = grab_cell(x, y - 1);
		if (!Ac || !Bc || !Cc || !Dc) return;
		std::string max_h = *Ac;
		if (*Bc > max_h) max_h = *Bc;
		if (*Cc > max_h) max_h = *Cc;
		if (*Dc > max_h) max_h = *Dc;
		bool A = *Ac == max_h, Bb = *Bc == max_h, C = *Cc == max_h, D = *Dc == max_h;
		if (A == Bb && A == C && A == D) return;
		double x_mul = 1, y_mul = -1;
		if (!A && Bb)
		{
			std::swap(A, Bb);
			std::swap(C, D);
			x_mul = -1;
		}
		else if (!A && C)
		{
			std::swap(A, C);
			std::swap(Bb, D);
			y_mul = 1;
		}
		else if (!A && D)
		{
			std::swap(A, D);
			std::swap(Bb, C);
			x_mul = -1;
			y_mul = 1;
		}
		if (!A) throw std::runtime_error("assertion failed: A");
		Value prev_xv, prev_yv;
		if (y >= 2) prev_xv = Grid::Cell(delta_x_map, x, y - 1);
		if (x >= 2) prev_yv = Grid::Cell(delta_y_map, x - 1, y);
		const double prev_x = N(Or(prev_xv, 0)) * x_mul;
		const double prev_y = N(Or(prev_yv, 0)) * y_mul;
		if (!Bb && !C && !D)
		{
			if (prev_x == 0 || (prev_x > 0 && Odds(c, 75))) Grid::SetCell(delta_x_map, x, y, -16 * x_mul);
			if (prev_y == 0 || (prev_y > 0 && Odds(c, 75))) Grid::SetCell(delta_y_map, x, y, -16 * y_mul);
		}
		else if (Bb && !C && !D)
		{
			if (prev_y == 0 || (prev_y > 0 && Odds(c, 25))) Grid::SetCell(delta_y_map, x, y, -24 * y_mul);
		}
		else if (C && !Bb && !D)
		{
			if (prev_x == 0 || (prev_x > 0 && Odds(c, 25))) Grid::SetCell(delta_x_map, x, y, -24 * x_mul);
		}
		else if (D && !Bb && !C)
		{
		}
		else
		{
			if (!Bb) y_mul = -y_mul;
			else if (!C) x_mul = -x_mul;
			if (prev_x == 0 || (prev_x < 0 && Odds(c, 90))) Grid::SetCell(delta_x_map, x, y, 12 * x_mul);
			if (prev_y == 0 || (prev_y < 0 && Odds(c, 90))) Grid::SetCell(delta_y_map, x, y, 12 * y_mul);
		}
	};

	auto dist_to_light_level = [](double d) -> double {
		if (d >= 312) return 0;
		if (d >= 208) return 16;
		if (d >= 104) return 32;
		return 48;
	};

	auto calc_lighting_for_cell = [&](double x, double y, const Value& Bv) -> double {
		if (!Bv) return 0;
		if (!Bv["floor_h"]) return 0;
		const double cell_x = N(area["base_x"]) + (x - 1) * 64 + 32;
		const double cell_y = N(area["base_y"]) + (y - 1) * 64 + 32;
		const double cell_z = N(Bv["floor_h"]) + 80;
		double result = 0;
		for (const auto& [_, L] : Pairs("scripts/render.lua:4493", T(area["cave_lights"])))
		{
			const double dx = N(L["x"]) - cell_x, dy = N(L["y"]) - cell_y;
			const double dist = std::sqrt(dx * dx + dy * dy);
			const double val = dist_to_light_level(dist);
			if (val <= result) continue;
			if (!Csg::CSG_TraceRay(N(L["x"]), N(L["y"]), N(L["z"]), cell_x, cell_y, cell_z, "v")) result = val;
		}
		return result;
	};

	auto render_floor = [&](double x, double y, const Value& Bv) {
		Table* f_brush = Cave_brush(c, area, x, y);
		const Value f_h = Bv["floor_h"];
		if (f_h)
		{
			Table* top = Fields(c, { { "t", f_h } });
			if (!Is(area["torch_mode"], "none")) top->Set("is_cave", 1);
			if (Is(area["mode"], "scenic")) top->Set("sound_area", 70000 + N(area["id"]));
			f_brush->Insert(top);
		}
		Value f_mat;
		if (Bv["is_liquid"]) f_mat = "_LIQUID";
		else if (f_h) f_mat = Need(Or(Bv["floor_mat"], "_ERROR"));
		else f_mat = Need(Or(Bv["wall_mat"], "_ERROR"));
		if (Is(f_mat, "_LIQUID") && area["is_outdoor"] && !Get(LEVEL, "is_dark"))
			for (size_t i = 1; i <= f_brush->Length(); ++i)
				if (f_brush->Get(double(i))["t"]) T(f_brush->Get(double(i)))->Set("light_add", 0);
		brushlib::set_mat(c, LEVEL, f_brush, f_mat, f_mat);
		if (Bv["floor_y_offset"]) brushlib::set_y_offset(f_brush, Bv["floor_y_offset"]);
		Trans_brush(c, f_brush);
	};

	auto render_ceiling = [&](double x, double y, const Value& Bv) {
		if (!Bv["ceil_h"]) return;
		Table* c_brush = Cave_brush(c, area, x, y);
		Table* bottom = Fields(c, { { "b", Bv["ceil_h"] } });
		c_brush->Insert(bottom);
		Value c_mat;
		if (Bv["is_sky"])
		{
			c_mat = "_SKY";
			if (!Get(LEVEL, "is_dark")) bottom->Set("light_add", 32);
		}
		else
			c_mat = Or(Bv["ceil_mat"], "_ERROR");
		brushlib::set_mat(c, LEVEL, c_brush, c_mat, c_mat);
		if (Bv["ceil_y_offset"]) brushlib::set_y_offset(c_brush, Bv["ceil_y_offset"]);
		Trans_brush(c, c_brush);
	};

	auto render_all_cells = [&](int pass) {
		for (double cx = 1; cx <= cw; ++cx)
			for (double cy = 1; cy <= ch; ++cy)
			{
				const Value Bv = Grid::Cell(blobs, cx, cy);
				if (!Bv) continue;
				const bool is_solid = Bv["floor_h"].IsNil();
				if (is_solid && pass == 1) render_floor(cx, cy, Bv);
				if (!is_solid && pass == 2)
				{
					Value bump_light;
					if (area["cave_lighting"])
					{
						const double v = calc_lighting_for_cell(cx, cy, Bv);
						if (v > 0) bump_light = v;
					}
					if (bump_light) Ambient_push(c, N(area["lighting"]) + N(bump_light));
					render_floor(cx, cy, Bv);
					render_ceiling(cx, cy, Bv);
					if (bump_light) Ambient_pop(c);
				}
			}
	};

	Trans_clear(c);
	delta_x_map = Grid::Array2D(c, cw + 1, ch + 1);
	delta_y_map = Grid::Array2D(c, cw + 1, ch + 1);
	a->Set("delta_x_map", delta_x_map);
	a->Set("delta_y_map", delta_y_map);
	for (double x = 1; x <= cw + 1; ++x)
		for (double y = 1; y <= ch + 1; ++y) analyse_corner(x, y);
	render_all_cells(1);
	render_all_cells(2);
}

// render.lua:2885
void Render_area(Context& c, Table* LEVEL, const Value& A, const Value& SEEDS)
{
	if (Is(A["mode"], "void"))
	{
		Render_void_area(c, LEVEL, A);
		return;
	}
	Ambient_push(c, A["lighting"]);
	const bool natural = Is(A["mode"], "nature") || Is(A["mode"], "scenic");
	if (natural) Render_cells(c, LEVEL, A);
	else Render_floor(c, LEVEL, A);
	if (!natural || A["external_sky"]) Render_ceiling(c, LEVEL, A);

	if (!(A["chunk"] && Is(A["chunk"]["occupy"], "whole")))
	{
		for (const auto& [_, E] : Pairs("scripts/render.lua:2911", T(A["edges"])))
		{
			if (Ne(E["area"], A)) throw std::runtime_error("assertion failed: E.area == A");
			Render_edge(c, LEVEL, E, SEEDS);
		}
		for (const auto& [_, S] : Pairs("scripts/render.lua:2916", T(A["seeds"])))
			// render.lua:2917 iterates geom.ALL_DIRS, a plain sequence
			for (const int dir : Geom::ALL_DIRS) Render_junction(c, LEVEL, A, S, dir, SEEDS);
	}
	Ambient_pop(c);
}

// render.lua:2998
void Render_depot(Context& c, Table* LEVEL, const Value& depot)
{
	const Value dest_R = Need(depot["room"]);
	const double x1 = N(depot["x1"]), y1 = N(depot["y1"]), z1 = 0;
	const Value def = Need(c.Global("PREFABS")["Depot_raise"]);
	const double SEED_SIZE = N(c.Global("SEED_SIZE"));
	const double x2 = x1 + N(def["seed_w"]) * SEED_SIZE;
	const double y2 = y1 + N(def["seed_h"]) * SEED_SIZE;
	Table* Tt = Trans_box_transform(c, x1, y1, x2, y2, z1, 2);
	Ambient_push(c, 96);
	Fabricate(c, LEVEL, dest_R, def, Tt, depot["skin"] ? c.List({ depot["skin"] }) : c.New());
	Ambient_pop(c);
	const Value cur_trap = Need(dest_R["traps"][double(T(dest_R["traps"])->Length())]);
	if (depot["max_spot_size"])
	{
		const double mss = N(depot["max_spot_size"]);
		for (const auto& [_, spot] : Pairs("scripts/render.lua:3029", T(cur_trap["mon_spots"])))
		{
			if (N(spot["x2"]) > N(spot["x1"]) + mss) T(spot)->Set("x2", N(spot["x1"]) + mss);
			if (N(spot["y2"]) > N(spot["y1"]) + mss) T(spot)->Set("y2", N(spot["y1"]) + mss);
		}
	}
}

// render.lua:3042
void Render_skybox(Context& c, Table* LEVEL)
{
	const Value skybox = Or(Get(LEVEL, "skybox"), Get(LEVEL, "episode")["skybox"]);
	if (!skybox) return;
	const double x = N(c.Global("SEED_W")) * N(c.Global("SEED_SIZE")) - 512;
	const double y = N(c.Global("SEED_H")) * N(c.Global("SEED_SIZE")) + 1024;
	Table* Tt = Trans_spot_transform(c, x, y, 0, 0);
	Fabricate(c, LEVEL, {}, skybox, Tt, c.New());
}

// render.lua:3610
void Render_scenic_fabs(Context& c, Table* LEVEL, const Value& SEEDS)
{
	const double SEED_W = N(c.Global("SEED_W")), SEED_H = N(c.Global("SEED_H")), SEED_SIZE = N(c.Global("SEED_SIZE"));
	auto try_decor_here = [&](const Value& area) {
		Table* reqs = Fields(c, { { "height", N(area["ceil_h"]) - N(area["floor_h"]) }, { "env", "outdoor" }, { "kind", "decor" }, { "where", "point" } });
		Table* skin = Fields(c, { { "floor", area["floor_mat"] }, { "wall", area["zone"]["facade_mat"] }, { "ceil", "_SKY" } });
		const Value pick = Pick(c, T(area["seeds"]));
		const double x = N(pick["sx"]), y = N(pick["sy"]);
		c.SetGlobal("x", x); // v20: globals
		c.SetGlobal("y", y);
		const double cell_size = 2;
		if (x + cell_size > SEED_W) return;
		if (y + cell_size > SEED_H) return;
		reqs->Set("size", cell_size * SEED_SIZE);
		for (double bb_x = 0; bb_x < cell_size; ++bb_x)
			for (double bb_y = 0; bb_y < cell_size; ++bb_y)
			{
				const Value S = SeedAt(SEEDS, x + bb_x, y + bb_y);
				if (!S["area"]) return;
				if (S["area"] && Ne(S["area"], area)) return;
				if (S["depth"] && !Empty(T(S["depth"])))
					for (const auto& [_, dir_depth] : Pairs("scripts/render.lua:3653", T(S["depth"])))
						if (N(dir_depth) > 16) return;
				if (S["diagonal"]) return;
				if (S["occupied"]) return;
				T(S)->Set("occupied", B(true));
			}
		const Value def = Fab_pick(c, LEVEL, reqs, true);
		if (def)
		{
			Table* fab = Fields(c, { { "prefab_def", def }, { "x", N(pick["mid_x"]) + SEED_SIZE / 2 }, { "y", N(pick["mid_y"]) + SEED_SIZE / 2 },
				{ "z1", area["floor_h"] }, { "z2", area["ceil_h"] }, { "prefab_skin", skin } });
			T(Get(LEVEL, "scenic_fabs"))->Insert(fab);
		}
	};

	for (const auto& [_, A] : Pairs("scripts/render.lua:3706", T(Get(LEVEL, "areas"))))
		if (Is(A["border_type"], "fake_room"))
			for (double i = 1; i <= Int(N(A["svolume"]) / 32); ++i) try_decor_here(A);

	for (const auto& [_, info] : Pairs("scripts/render.lua:3692", T(Get(LEVEL, "scenic_fabs"))))
	{
		Table* Tt = Trans_spot_transform(c, N(info["x"]), N(info["y"]), info["z1"], Pick(c, c.List({ 2, 4, 6, 8 })));
		const Value def = info["prefab_def"];
		if (def["z_fit"]) Trans_set_fitted_z(Tt, N(info["z1"]), N(info["z2"]));
		Fabricate(c, LEVEL, {}, def, Tt, c.List({ info["prefab_skin"] }));
	}
}

// render.lua:3055
void Render_all_areas(Context& c, Table* LEVEL, const Value& SEEDS)
{
	for (const auto& [_, A] : Pairs("scripts/render.lua:3056", T(Get(LEVEL, "areas")))) Render_area(c, LEVEL, A, SEEDS);
	const double SEED_W = N(c.Global("SEED_W")), SEED_H = N(c.Global("SEED_H"));
	for (double cx = 1; cx <= SEED_W + 1; ++cx)
		for (double cy = 1; cy <= SEED_H + 1; ++cy) Render_corner(c, LEVEL, cx, cy);
	for (const auto& [_, depot] : Pairs("scripts/render.lua:3066", T(Get(LEVEL, "depots")))) Render_depot(c, LEVEL, depot);
	Render_skybox(c, LEVEL);
	if (Get(LEVEL, "has_streets") && c.Global("PARAM")["bool_road_markings"] == Value(1)) throw NotPorted("street markings");
	Render_scenic_fabs(c, LEVEL, SEEDS);
}
}
