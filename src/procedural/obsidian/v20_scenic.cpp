// SPDX-License-Identifier: GPL-3.0-or-later
// Port of Obsidian v20 (cdb1b64d) scenic vistas: layout.lua:2538
// (Layout_scenic_vistas), area.lua:2007 (Area_pick_facing_rooms),
// cave.lua:373-438 (cell touch tests), 4777 (Cave_prepare_scenic_vista),
// 4882 (Cave_build_a_scenic_vista) and automata.lua:1579 (spread_blob_dists).
// Copyright (C) 2009-2017 Andrew Apted, 2020-2022 MsrSgtShooterPerson and the
// Obsidian team. GPL-2.0-or-later, used under the GPLv3 option.
#include "v20_cave.h"

#include "v20_geom.h"
#include "v20_grid.h"
#include "v20_room.h"
#include "v20_seed.h"
#include "v20_trans.h"

#include <algorithm>
#include <cmath>
#include <map>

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

// automata.lua:1579
void SpreadBlobDists(Table* grid, const Value& field)
{
	bool changes;
	do
	{
		changes = false;
		for (const auto& [_, B1] : Pairs("scripts/automata.lua:1589", T(grid->Get("regions"))))
		{
			Value min_val;
			for (const auto& [_2, B2] : Pairs("scripts/automata.lua:1593", T(B1["neighbors"])))
				if (B2[field] && (!min_val || N(B2[field]) < N(min_val))) min_val = B2[field];
			if (!min_val) continue;
			const double v = N(min_val) + 1;
			if (!B1[field] || v < N(B1[field]))
			{
				T(B1)->Set(field, v);
				changes = true;
			}
		}
	} while (changes);
}
}

// cave.lua:373
bool Cave_cell_touches_map_edge(Table* LEVEL, const Value& area, double cx, double cy)
{
	const double sx = N(area["base_sx"]) + Int((cx - 1) / 2);
	const double sy = N(area["base_sy"]) + Int((cy - 1) / 2);
	if (LuaMod(cx, 2) == 0)
	{
		if (sx >= N(Get(LEVEL, "absolute_x2"))) return true;
	}
	else if (sx <= N(Get(LEVEL, "absolute_x1"))) return true;
	if (LuaMod(cy, 2) == 0)
	{
		if (sy >= N(Get(LEVEL, "absolute_y2"))) return true;
	}
	else if (sy <= N(Get(LEVEL, "absolute_y1"))) return true;
	return false;
}

// cave.lua:394
bool Cave_cell_touches_room(Context& c, const Value& area, double cx, double cy, const Value& R, const Value& SEEDS)
{
	for (const int dir : Geom::ALL_DIRS)
	{
		auto [nx, ny] = Geom::Nudge(cx, cy, dir, 1);
		const double sx = N(area["base_sx"]) + Int((nx - 1) / 2);
		const double sy = N(area["base_sy"]) + Int((ny - 1) / 2);
		if (!Seed_valid(c, sx, sy)) continue;
		Value S1 = SeedAt(SEEDS, sx, sy);
		Value S2 = S1["top"];
		nx = 1 - LuaMod(nx, 2);
		ny = 1 - LuaMod(ny, 2);
		if (S1["diagonal"] == Value(1))
		{
			if ((nx == 0 && ny == 0) || dir == 9) S2 = {};
			else if ((nx == 1 && ny == 1) || dir == 1) S1 = {};
		}
		else if (S1["diagonal"] == Value(3))
		{
			if ((nx == 1 && ny == 0) || dir == 7) S2 = {};
			else if ((nx == 0 && ny == 1) || dir == 3) S1 = {};
		}
		if (S1 && S1["area"] && S1["area"]["room"] == R) return true;
		if (S2 && S2["area"] && S2["area"]["room"] == R) return true;
	}
	return false;
}

// area.lua:2007
void Area_pick_facing_rooms(Context& c, Table* LEVEL, const Value& SEEDS)
{
	Table* scenics = c.New();
	std::map<std::string, double> facings;

	auto face_id = [](const Value& R, const Value& Tv) { return ToString(R["name"]) + "/" + ToString(Tv["name"]); };

	auto build_facing_database = [&](bool want_outdoor) {
		facings.clear();
		for (const auto& [_, A] : Pairs("scripts/area.lua:2023", T(Get(LEVEL, "areas"))))
		{
			if (!A["room"]) continue;
			if (!(Is(A["mode"], "floor") || Is(A["mode"], "nature"))) continue;
			if (A["is_outdoor"].Truthy() != want_outdoor) continue;
			for (const auto& [_2, S] : Pairs("scripts/area.lua:2030", T(A["seeds"])))
				// area.lua:2031 iterates geom.ALL_DIRS, a plain sequence
				for (const int dir : Geom::ALL_DIRS)
				{
					const Value N_ = Seed_neighbor(c, T(S), dir, {}, SEEDS);
					const Value Tv = N_ ? N_["area"] : Value{};
					if (Tv && Is(Tv["mode"], "scenic"))
					{
						const std::string id = face_id(A["room"], Tv);
						const auto it = facings.find(id);
						const double base = it != facings.end() ? it->second : c.Random() / 10;
						facings[id] = base + 1;
					}
				}
		}
	};

	auto best_facing_pair = [&](bool want_outdoor) -> std::pair<Value, Value> {
		Value best_R, best_T;
		double best_score = -1;
		for (const auto& [_, R] : Pairs("scripts/area.lua:2054", T(Get(LEVEL, "rooms"))))
		{
			if (R["border"]) continue;
			if (R["is_outdoor"].Truthy() != want_outdoor) continue;
			// area.lua:2059 iterates a plain sequence
			for (size_t i = 1; i <= scenics->Length(); ++i)
			{
				const Value Tv = scenics->Get(double(i));
				if (Tv["zone"]) continue;
				const auto it = facings.find(face_id(R, Tv));
				if (it != facings.end() && it->second > best_score)
				{
					best_R = R;
					best_T = Tv;
					best_score = it->second;
				}
			}
		}
		return { best_R, best_T };
	};

	auto assign_borders = [&](bool want_outdoor) {
		build_facing_database(want_outdoor);
		for (;;)
		{
			const auto [R, Tv] = best_facing_pair(want_outdoor);
			if (R.IsNil()) break;
			T(R)->Set("border", Tv);
			T(Tv)->Set("face_room", R);
			T(Tv)->Set("zone", R["zone"]);
		}
	};

	auto emergency_zone = [&](const Value& A) -> Value {
		Shuffle(c, T(A["neighbors"]));
		for (const auto& [_, N_] : Pairs("scripts/area.lua:2103", T(A["neighbors"])))
			if (N_["room"]) return N_["room"]["zone"];
		for (const auto& [_, N_] : Pairs("scripts/area.lua:2109", T(A["neighbors"])))
			if (N_["zone"]) return N_["zone"];
		return Get(LEVEL, "zones")[1];
	};

	for (const auto& [_, A] : Pairs("scripts/area.lua:2122", T(Get(LEVEL, "areas"))))
		if (Is(A["mode"], "scenic")) scenics->Insert(A);

	assign_borders(true);
	assign_borders(false);

	for (const auto& [_, A] : Pairs("scripts/area.lua:2132", scenics))
	{
		if (A["zone"])
		{
			T(A)->Set("ceil_h", N(A["zone"]["sky_h"]) + 16);
			T(A)->Set("ceil_mat", "_SKY");
		}
		if (!A["zone"])
		{
			T(A)->Set("mode", "void");
			T(A)->Set("zone", emergency_zone(A));
		}
	}

	for (const auto& [_, A] : Pairs("scripts/area.lua:2146", T(Get(LEVEL, "areas"))))
		if (!A["zone"]) throw std::runtime_error("assertion failed: A.zone");
}

// cave.lua:4777
void Cave_prepare_scenic_vista(Context& c, Table* LEVEL, const Value& area)
{
	const Value room = Need(area["face_room"]);
	Table* STYLE = T(c.Global("STYLE"));
	const Value OB_CONFIG = c.Global("OB_CONFIG");
	Table* a = T(area);

	Table* vista_list = c.New();
	if (Is(OB_CONFIG["zdoom_vista"], "enable"))
	{
		vista_list->Set("bottomless_drop", 3);
		vista_list->Set("cliff_gradient", 7);
	}
	if (Is(OB_CONFIG["zdoom_vista"], "sky_gen_smart") && !c.Global("EPISODE")["has_mountains"])
	{
		vista_list = c.New();
		vista_list->Set("bottomless_drop", 2);
		vista_list->Set("cliff_gradient", 8);
	}
	vista_list->Set("simple_fence", 3);
	vista_list->Set("watery_drop", 3);
	if (Get(LEVEL, "liquid")) vista_list->Set("ocean", 4);
	if (!room["is_exit"]) vista_list->Set("fake_room", 4);

	Value vista_type = KeyByProbs(c, vista_list);

	double nice_view_prob = StyleSel(STYLE, "scenics", 0, 16, 33, 50);
	if (room["is_outdoor"]) nice_view_prob = StyleSel(STYLE, "scenics", 5, 50, 75, 100);
	nice_view_prob = Clamp(0, nice_view_prob - (N(Get(LEVEL, "autodetail_group_walls_factor")) * 4) + 1, 100);
	if (!Odds(c, nice_view_prob)) vista_type = "no_vista";

	if (room["is_natural_park"]) a->Set("is_natural_park", B(true));

	if (Is(vista_type, "watery_drop")) a->Set("border_type", "watery_drop");
	else if (Is(vista_type, "cliff_gradient")) a->Set("border_type", "cliff_gradient");
	else if (Is(vista_type, "bottomless_drop")) a->Set("border_type", "bottomless_drop");
	else if (Is(vista_type, "fake_room") && !room["is_park"] && room["is_outdoor"]) a->Set("border_type", "fake_room");
	else if (Is(vista_type, "ocean") && Get(LEVEL, "liquid")) a->Set("border_type", "ocean");
	else if (Is(vista_type, "no_vista")) a->Set("border_type", "no_vista");
	else if (room["has_hills"] || Is(vista_type, "simple_fence")) a->Set("border_type", "simple_fence");

	if (!area["border_type"] || room["is_cave"]) a->Set("border_type", "no_vista");

	Table* fence_tab = c.New();
	fence_tab->Set("fence", 3);
	fence_tab->Set("railing", 5.5);
	fence_tab->Set("wall", 1.5);
	Table* edge_tab = c.New();
	edge_tab->Set("wall", 1);
	edge_tab->Set("edge", 9);
	if (room["is_park"]) fence_tab->Set("railing", 0);
	if (Is(area["border_type"], "bottomless_drop") || Is(area["border_type"], "cliff_gradient")) edge_tab->Set("wall", 0);

	a->Set("fence_type", KeyByProbs(c, fence_tab));
	a->Set("map_edge_type", KeyByProbs(c, edge_tab));
}

// cave.lua:4882
void Cave_build_a_scenic_vista(Context& c, Table* LEVEL, const Value& area, const Value& SEEDS)
{
	const Value room = Need(area["face_room"]);
	Table* a = T(area);
	const Value THEME = c.Global("THEME");
	const double EXTREME_H = N(c.Global("EXTREME_H"));
	Table* blob_map = nullptr;

	auto cw = [&]() { return N(area["cw"]); };
	auto ch = [&]() { return N(area["ch"]); };
	auto blobs = [&]() { return T(area["blobs"]); };

	auto new_blob = [&]() {
		Table* FL = c.New();
		FL->Set("neighbors", c.New());
		FL->Set("children", c.New());
		return FL;
	};

	auto blobify = [&]() {
		Table* src = Grid::Copy(c, T(area["walk_map"]));
		for (double x = 1; x <= cw(); ++x)
			for (double y = 1; y <= ch(); ++y)
				if (Grid::Cell(src, x, y)) Grid::SetCell(src, x, y, 1);
		blob_map = Grid::CreateBlobs(c, src, 3, 2);
		Grid::MergeSmallBlobs(c, blob_map, 4);
		Grid::ExtentOfBlobs(blob_map);
		Grid::NeighborsOfBlobs(c, blob_map);
	};

	auto regions = [&]() { return T(blob_map->Get("regions")); };

	auto calc_dists = [&](const char* field, bool room_mode) {
		for (double cx = 1; cx <= cw(); ++cx)
			for (double cy = 1; cy <= ch(); ++cy)
			{
				const Value id = Grid::Cell(blob_map, cx, cy);
				if (!id) continue;
				const Value reg = regions()->Get(id);
				if (reg[field]) continue;
				const bool touches = room_mode ? Cave_cell_touches_room(c, area, cx, cy, room, SEEDS)
											   : Cave_cell_touches_map_edge(LEVEL, area, cx, cy);
				if (touches) T(reg)->Set(field, 0);
			}
		SpreadBlobDists(blob_map, field);
	};

	auto temp_install_floor = [&](Table* FL) {
		for (double cx = 1; cx <= cw(); ++cx)
			for (double cy = 1; cy <= ch(); ++cy)
			{
				if (Grid::Cell(T(area["walk_map"]), cx, cy).IsNil()) continue;
				Grid::SetCell(blobs(), cx, cy, FL);
				FL->Set("cx1", std::min(N(Or(FL->Get("cx1"), 9999)), cx));
				FL->Set("cy1", std::min(N(Or(FL->Get("cy1"), 9999)), cy));
				FL->Set("cx2", std::max(N(Or(FL->Get("cx2"), -9999)), cx));
				FL->Set("cy2", std::max(N(Or(FL->Get("cy2"), -9999)), cy));
			}
	};

	auto extreme_neighbor_floor = [&](bool highest) {
		double h = highest ? -EXTREME_H : EXTREME_H;
		for (const auto& [_, N_] : Pairs(highest ? "scripts/cave.lua:4996" : "scripts/cave.lua:5008", T(area["neighbors"])))
			if (N_["floor_h"] && N_["room"]) h = highest ? std::max(h, N(N_["floor_h"])) : std::min(h, N(N_["floor_h"]));
		return h;
	};

	auto place_cliff_trees = [&](const char* site, auto&& skip) {
		if (!THEME["cliff_trees"]) return;
		for (const auto& [id, reg] : Pairs(site, regions()))
		{
			const auto cell = Grid::RandomBlobCell(c, blob_map, id, false);
			if (!cell) continue;
			const auto [cx, cy] = *cell;
			const Value Bv = Need(Grid::Cell(blobs(), cx, cy));
			if (!Bv["floor_h"]) continue;
			if (skip(Bv)) continue;
			if (N(reg["room_dist"]) < 1) continue;
			const double mx = N(area["base_x"]) + (cx - 1) * 64 + 32;
			const double my = N(area["base_y"]) + (cy - 1) * 64 + 32;
			const Value tree = KeyByProbs(c, T(THEME["cliff_trees"]));
			Trans_entity(c, tree, mx, my, N(Bv["floor_h"]), {});
		}
	};

	auto make_simple_fence = [&]() {
		Table* FL = new_blob();
		FL->Set("floor_h", N(Or(room["max_floor_h"], room["entry_h"])) + 72);
		FL->Set("floor_mat", Need(area["zone"]["fence_mat"]));
		FL->Set("floor_y_offset", 0);
		temp_install_floor(FL);
		a->Set("fence_FLOOR", FL);
		a->Set("floor_h", FL->Get("floor_h"));
		auto can_rail = [&]() {
			const double rail_top = N(area["floor_h"]) + N(room["scenic_fences"]["rail_h"]);
			return rail_top <= N(area["zone"]["sky_h"]);
		};
		if (Odds(c, 75) && can_rail()) a->Set("fence_type", "railing");
		else a->Set("fence_type", B(false));
	};

	auto make_bottomless_drop = [&]() {
		Table* FL = new_blob();
		FL->Set("floor_h", extreme_neighbor_floor(false) - 8192);
		FL->Set("floor_mat", "_SKY");
		FL->Set("floor_y_offset", 0);
		temp_install_floor(FL);
		a->Set("fence_FLOOR", FL);
		a->Set("floor_h", FL->Get("floor_h"));
	};

	auto make_ocean = [&]() {
		blobify();
		calc_dists("room_dist", true);
		calc_dists("mapedge_dist", false);
		Table* FL = new_blob();
		FL->Set("floor_h", extreme_neighbor_floor(false) - 16);
		FL->Set("floor_mat", Need(Get(LEVEL, "liquid")["mat"]));
		FL->Set("floor_y_offset", 0);
		temp_install_floor(FL);
		a->Set("fence_FLOOR", FL);

		Table* CLIFF = new_blob();
		Table* WATERFALLS = new_blob();
		CLIFF->Set("floor_h", extreme_neighbor_floor(true) + N(Pick(c, c.List({ 56, 64, 72, 96 }))));
		CLIFF->Set("floor_mat", Need(room["zone"]["nature_facade"]));
		WATERFALLS->Set("floor_h", Irange(c, N(FL->Get("floor_h")) + 16, N(CLIFF->Get("floor_h")) - 16));
		WATERFALLS->Set("floor_mat", Get(LEVEL, "liquid")["mat"]);

		for (double cx = 1; cx <= cw(); ++cx)
			for (double cy = 1; cy <= ch(); ++cy)
			{
				const Value id = Grid::Cell(blob_map, cx, cy);
				if (!id) continue;
				const Value reg = regions()->Get(id);
				if (!(reg["room_dist"] && reg["mapedge_dist"])) continue;
				if (N(reg["mapedge_dist"]) * 2.4 <= N(reg["room_dist"])) Grid::SetCell(blobs(), cx, cy, CLIFF);
				else if (N(reg["mapedge_dist"]) * 2.2 <= N(reg["room_dist"])) Grid::SetCell(blobs(), cx, cy, WATERFALLS);
			}

		const double cliff_h = N(CLIFF->Get("floor_h"));
		place_cliff_trees("scripts/cave.lua:5137", [&](const Value& Bv) { return N(Bv["floor_h"]) < cliff_h; });
		a->Set("floor_h", FL->Get("floor_h"));
	};

	auto make_cliff_gradient = [&]() {
		blobify();
		calc_dists("room_dist", true);
		calc_dists("mapedge_dist", false);
		Table* FL = new_blob();
		const double main_h = extreme_neighbor_floor(false);
		FL->Set("floor_h", main_h - 8192);
		FL->Set("floor_mat", "_SKY");
		temp_install_floor(FL);

		Table* CLIFF = new_blob();
		Table* CLIFF2 = new_blob();
		CLIFF->Set("floor_h", main_h - 16);
		CLIFF->Set("floor_mat", Need(room["zone"]["nature_facade"]));
		CLIFF2->Set("floor_h", N(CLIFF->Get("floor_h")) - 64);
		CLIFF2->Set("floor_mat", Need(room["zone"]["other_nature_facade"]));

		for (double cx = 1; cx <= cw(); ++cx)
			for (double cy = 1; cy <= ch(); ++cy)
			{
				const Value id = Grid::Cell(blob_map, cx, cy);
				if (!id) continue;
				const Value reg = regions()->Get(id);
				if (!(reg["room_dist"] && reg["mapedge_dist"])) continue;
				if (N(reg["mapedge_dist"]) * 0.4 >= N(reg["room_dist"])) Grid::SetCell(blobs(), cx, cy, CLIFF);
				else if (N(reg["mapedge_dist"]) * 1.0 >= N(reg["room_dist"])) Grid::SetCell(blobs(), cx, cy, CLIFF2);
			}

		const double cliff2_h = N(CLIFF2->Get("floor_h"));
		place_cliff_trees("scripts/cave.lua:5213", [&](const Value& Bv) { return N(Bv["floor_h"]) < cliff2_h; });
		a->Set("cliff_FLOOR", CLIFF);
		a->Set("floor_h", CLIFF->Get("floor_h"));
	};

	auto make_watery_drop = [&]() {
		blobify();
		calc_dists("room_dist", true);
		calc_dists("mapedge_dist", false);

		Table* drops = c.New();
		drops->Set(16, 4);
		drops->Set(64, 1);
		drops->Set(96, 1);
		drops->Set(128, 1);
		drops->Set(192, 1);
		double drop_h = N(KeyByProbs(c, drops));
		if (room["has_hills"]) drop_h = drop_h / 2;

		Table* FL = new_blob();
		const double initial_h = extreme_neighbor_floor(false);
		FL->Set("floor_h", initial_h - drop_h);
		if (Get(LEVEL, "liquid")) FL->Set("is_liquid", B(true));
		else FL->Set("floor_mat", Need(room["zone"]["other_nature_facade"]));
		temp_install_floor(FL);
		a->Set("liquid_FLOOR", FL);

		Table* CLIFF = new_blob();
		Table* CLIFF2 = new_blob();
		Table* CLIFF3 = new_blob();
		CLIFF->Set("floor_h", extreme_neighbor_floor(true) + 96);
		CLIFF->Set("floor_mat", Need(room["zone"]["nature_facade"]));
		const double drop_diff = N(CLIFF->Get("floor_h")) - N(FL->Get("floor_h"));
		CLIFF3->Set("floor_h", N(FL->Get("floor_h")) + std::ceil(drop_diff * 0.33));
		CLIFF3->Set("floor_mat", Need(room["zone"]["other_nature_facade"]));
		CLIFF2->Set("floor_h", N(FL->Get("floor_h")) + std::ceil(drop_diff * 0.66));
		CLIFF2->Set("floor_mat", Need(room["zone"]["nature_facade"]));

		for (double cx = 1; cx <= cw(); ++cx)
			for (double cy = 1; cy <= ch(); ++cy)
			{
				const Value id = Grid::Cell(blob_map, cx, cy);
				if (!id) continue;
				const Value reg = regions()->Get(id);
				if (!(reg["room_dist"] && reg["mapedge_dist"])) continue;
				const double me = N(reg["mapedge_dist"]), rd = N(reg["room_dist"]);
				if (me * 1.8 <= rd) Grid::SetCell(blobs(), cx, cy, CLIFF);
				else if (me * 1.0 <= rd) Grid::SetCell(blobs(), cx, cy, CLIFF2);
				else if (me * 0.4 <= rd) Grid::SetCell(blobs(), cx, cy, CLIFF3);
			}
		a->Set("cliff_FLOOR", CLIFF);

		const double c3 = N(CLIFF3->Get("floor_h")), c2 = N(CLIFF2->Get("floor_h"));
		const bool fl_liquid = FL->Get("is_liquid").Truthy();
		place_cliff_trees("scripts/cave.lua:5321", [&](const Value& Bv) {
			if (N(Bv["floor_h"]) < c3 && fl_liquid) return true;
			if (Odds(c, 30)) return true;
			if (N(Bv["floor_h"]) > c2 && Odds(c, 70)) return true;
			return false;
		});
		a->Set("floor_h", initial_h);
	};

	auto make_fake_room = [&]() {
		Table* FL = new_blob();
		Table* tab = c.New();
		for (const auto& [_, A] : Pairs("scripts/cave.lua:5022", T(room["areas"])))
			if (Is(A["mode"], "floor") && A["floor_h"]) tab->Insert(A);
		const Value src_area = Pick(c, tab);
		a->Set("map_edge_type", "wall");
		FL->Set("floor_h", src_area["floor_h"]);
		FL->Set("floor_mat", src_area["floor_mat"]);
		FL->Set("floor_y_offset", 0);
		temp_install_floor(FL);
		a->Set("floor_h", FL->Get("floor_h"));
		a->Set("fence_FLOOR", src_area["fence_mat"]);
		a->Set("floor_mat", FL->Get("floor_mat"));
		a->Set("main_tex", room["main_tex"]);
	};

	if (!Is(area["mode"], "scenic")) throw std::runtime_error("assertion failed: area.mode == scenic");
	Cave_setup_stuff(c, area, SEEDS);
	a->Set("external_sky", B(true));
	Cave_map_usable_area(area);

	const Value bt = area["border_type"];
	if (Is(bt, "simple_fence")) make_simple_fence();
	else if (Is(bt, "watery_drop")) make_watery_drop();
	else if (Is(bt, "cliff_gradient")) make_cliff_gradient();
	else if (Is(bt, "bottomless_drop")) make_bottomless_drop();
	else if (Is(bt, "ocean")) make_ocean();
	else if (Is(bt, "fake_room")) make_fake_room();
	else if (Is(bt, "no_vista")) a->Set("mode", "void");
	else throw std::runtime_error("Unknown border_type: " + ToString(bt));
}

// layout.lua:2538
void Layout_scenic_vistas(Context& c, Table* LEVEL, const Value& SEEDS)
{
	Area_pick_facing_rooms(c, LEVEL, SEEDS);
	LEVEL->Set("scenic_fabs", c.New());
	for (const auto& [_, A] : Pairs("scripts/layout.lua:2543", T(Get(LEVEL, "areas"))))
		if (Is(A["mode"], "scenic")) Cave_prepare_scenic_vista(c, LEVEL, A);
	for (const auto& [_, A] : Pairs("scripts/layout.lua:2549", T(Get(LEVEL, "areas"))))
		if (Is(A["mode"], "scenic")) Cave_build_a_scenic_vista(c, LEVEL, A, SEEDS);
}
}
