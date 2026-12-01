// SPDX-License-Identifier: GPL-3.0-or-later
// Port of Obsidian v20 (cdb1b64d) scripts/cave.lua: common cave setup
// (117-372) and Cave_build_a_park (2890-4775). Copyright (C) 2009-2017
// Andrew Apted, 2020-2022 MsrSgtShooterPerson and the Obsidian team.
// GPL-2.0-or-later, used under the GPLv3 option.
#include "v20_cave.h"
#include "v20_fabricate.h"

#include "v20_geom.h"
#include "v20_grid.h"
#include "v20_prefab.h"
#include "v20_quest.h"
#include "v20_seed.h"
#include "v20_trans.h"

#include <algorithm>
#include <cmath>
#include <functional>
#include <vector>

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
}

// cave.lua:117
Value Cave_find_area_for_room(const Value& R)
{
	for (const auto& [_, A] : Pairs("scripts/cave.lua:118", T(R["areas"])))
		if (Is(A["mode"], "nature")) return A;
	throw std::runtime_error("Cave/park room has no nature area");
}

// cave.lua:129
void Cave_setup_stuff(Context& c, const Value& area, const Value& SEEDS)
{
	Need(area);
	const auto [sx1, sy1, sx2, sy2] = Area_calc_seed_bbox(T(area));
	Table* a = T(area);
	a->Set("cw", 2 * (sx2 - sx1 + 1));
	a->Set("ch", 2 * (sy2 - sy1 + 1));
	a->Set("base_sx", sx1);
	a->Set("base_sy", sy1);
	a->Set("bound_sx", sx2);
	a->Set("bound_sy", sy2);
	a->Set("base_x", SeedAt(SEEDS, sx1, sy1)["x1"]);
	a->Set("base_y", SeedAt(SEEDS, sx1, sy1)["y1"]);
	Table* walk_map = Grid::New(c, N(area["cw"]), N(area["ch"]));
	a->Set("walk_map", walk_map);
	a->Set("diagonals", Grid::BlankCopy(c, walk_map));
	a->Set("blobs", Grid::BlankCopy(c, walk_map));
	a->Set("walk_floors", c.New());
	a->Set("cave_lights", c.New());
}

// cave.lua:161
void Cave_collect_walk_rects(Context& c, const Value& R, const Value& area)
{
	auto rect_for_seeds = [&](const char* kind, double sx1, double sy1, double sx2, double sy2) {
		Table* rect = c.New();
		rect->Set("kind", kind);
		rect->Set("cx1", (sx1 - N(area["base_sx"])) * 2 + 1);
		rect->Set("cy1", (sy1 - N(area["base_sy"])) * 2 + 1);
		rect->Set("cx2", N(rect->Get("cx1")) + (sx2 - sx1 + 1) * 2 - 1);
		rect->Set("cy2", N(rect->Get("cy1")) + (sy2 - sy1 + 1) * 2 - 1);
		T(area["walk_rects"])->Insert(rect);
		return rect;
	};

	auto rect_for_edge = [&](const Value& E, const char* kind) {
		double sx1 = N(E["S"]["sx"]), sy1 = N(E["S"]["sy"]);
		double sx2 = sx1, sy2 = sy1;
		if (N(E["long"]) > 1)
		{
			const int along_dir = Geom::Right(int(N(E["dir"])));
			std::tie(sx2, sy2) = Geom::Nudge(sx1, sy1, along_dir, N(E["long"]) - 1);
		}
		if (sx2 < sx1) std::swap(sx1, sx2);
		if (sy2 < sy1) std::swap(sy1, sy2);
		return rect_for_seeds(kind, sx1, sy1, sx2, sy2);
	};

	auto rect_for_connection = [&](const Value& C) {
		if (Is(C["kind"], "teleporter")) return;
		Value E;
		if (R == C["R1"]) E = C["E1"];
		else if (R == C["R2"]) E = C["E2"];
		else throw std::runtime_error("wrong room for CONN_CLASS.edge_for_room");
		Need(E);
		Table* WC = rect_for_edge(E, "conn");
		WC->Set("conn", C);
		if (R["entry_conn"] && R["entry_conn"] == C) T(area)->Set("entry_walk", WC);
	};

	auto check_entry_chunk = [&](Table* WC, const Value& chunk) {
		if (R["is_start"] && !R["entry_conn"] && Is(chunk["content"], "START")) T(area)->Set("entry_walk", WC);
		if (R["entry_conn"] && Is(R["entry_conn"]["kind"], "teleporter"))
		{
			const Value R2 = Conn_other_room(R["entry_conn"], R);
			if (N(R2["lev_along"]) < N(R["lev_along"])) T(area)->Set("entry_walk", WC);
		}
	};

	auto rect_for_floor_chunk = [&](const Value& chunk) {
		if (!chunk["content"]) return;
		const char* kind = "floor";
		if (Is(chunk["content"], "DECORATION") || Is(chunk["content"], "CAGE")) kind = "decor";
		Table* WC = rect_for_seeds(kind, N(chunk["sx1"]), N(chunk["sy1"]), N(chunk["sx2"]), N(chunk["sy2"]));
		if (N(chunk["sw"]) >= 2 && N(chunk["sh"]) >= 2) WC->Set("walk_shrinkage", 2);
		WC->Set("chunk", chunk);
		check_entry_chunk(WC, chunk);
	};

	auto rect_for_closet = [&](const Value& chunk) {
		if (!chunk["content"]) return;
		if (Is(chunk["content"], "void")) return;
		const Value E = Need(chunk["edges"][1]);
		Table* WC = rect_for_edge(E, "closet");
		WC->Set("chunk", chunk);
		check_entry_chunk(WC, chunk);
	};

	T(area)->Set("walk_rects", c.New());
	for (const auto& [_, C] : Pairs("scripts/cave.lua:276", T(R["conns"]))) rect_for_connection(C);
	for (const auto& [_, chunk] : Pairs("scripts/cave.lua:280", T(R["floor_chunks"]))) rect_for_floor_chunk(chunk);
	for (const auto& [_, chunk] : Pairs("scripts/cave.lua:284", T(R["closets"]))) rect_for_closet(chunk);
}

// cave.lua:291
void Cave_map_usable_area(const Value& area)
{
	auto cell_within_triangle = [](int diag_mode, int dx, int dy) {
		if (diag_mode == 1) return !(dx == 1 && dy == 1);
		if (diag_mode == 3) return !(dx == 0 && dy == 1);
		if (diag_mode == 7) return !(dx == 1 && dy == 0);
		if (diag_mode == 9) return !(dx == 0 && dy == 0);
		throw std::runtime_error("bad diag_mode");
	};
	auto cell_touches_diagonal = [](int diag_mode, int dx, int dy) {
		const int val = dx * 10 + dy;
		if (diag_mode == 1 || diag_mode == 9) return val == 1 || val == 10;
		return val == 0 || val == 11;
	};

	Table* walk_map = T(area["walk_map"]);
	Table* diagonals = T(area["diagonals"]);
	for (const auto& [_, S] : Pairs("scripts/cave.lua:358", T(area["seeds"])))
	{
		const double cx1 = (N(S["sx"]) - N(area["base_sx"])) * 2 + 1;
		const double cy1 = (N(S["sy"]) - N(area["base_sy"])) * 2 + 1;
		int diag_mode = 0;
		if (S["diagonal"])
		{
			diag_mode = int(N(S["diagonal"]));
			if (Ne(S["area"], area)) diag_mode = 10 - diag_mode;
		}
		for (int dx = 0; dx <= 1; ++dx)
			for (int dy = 0; dy <= 1; ++dy)
			{
				const double cx = cx1 + dx, cy = cy1 + dy;
				if (diag_mode == 0 || cell_within_triangle(diag_mode, dx, dy)) Grid::SetCell(walk_map, cx, cy, 0);
				if (diag_mode != 0 && cell_touches_diagonal(diag_mode, dx, dy)) Grid::SetCell(diagonals, cx, cy, diag_mode);
			}
	}
}

// cave.lua:365
void Cave_clear_walk_rects(const Value& area)
{
	for (const auto& [_, rect] : Pairs("scripts/cave.lua:366", T(area["walk_rects"])))
		Grid::Fill(T(area["walk_map"]), N(rect["cx1"]), N(rect["cy1"]), N(rect["cx2"]), N(rect["cy2"]), -1);
}

// cave.lua:2890
void Cave_build_a_park(Context& c, Table* LEVEL, const Value& R, const Value& entry_h_v, const Value& SEEDS)
{
	const Value area = Cave_find_area_for_room(R);
	Table* a = T(area);
	const double entry_h = N(entry_h_v);
	const Value THEME = c.Global("THEME");
	Table* STYLE = T(c.Global("STYLE"));
	const Value liquid = Get(LEVEL, "liquid");

	Table* blob_map = nullptr;
	double floor_num = 0;
	Table* tree_locs = nullptr;

	Table* RAISE_HEIGHTS = c.New();
	RAISE_HEIGHTS->Set(16, 40);
	RAISE_HEIGHTS->Set(32, 60);
	RAISE_HEIGHTS->Set(48, 40);
	RAISE_HEIGHTS->Set(64, 20);

	auto cw = [&]() { return N(area["cw"]); };
	auto ch = [&]() { return N(area["ch"]); };
	auto walk = [&](double x, double y) { return Grid::Cell(T(area["walk_map"]), x, y); };
	auto blobs = [&]() { return T(area["blobs"]); };
	auto regions = [&]() { return T(blob_map->Get("regions")); };
	auto bm = [&](double x, double y) { return Grid::Cell(blob_map, x, y); };

	auto blobify = [&]() {
		Table* src = Grid::Copy(c, T(area["walk_map"]));
		for (double x = 1; x <= cw(); ++x)
			for (double y = 1; y <= ch(); ++y)
				if (Grid::Cell(src, x, y)) Grid::SetCell(src, x, y, 1);
		blob_map = Grid::CreateBlobs(c, src, 3, 2);
		Grid::WalkifyBlobs(blob_map, T(area["walk_rects"]));
		Grid::MergeDiagonalBlobs(blob_map, T(area["diagonals"]));
		Grid::MergeSmallBlobs(c, blob_map, 4);
		Grid::ExtentOfBlobs(blob_map);
		Grid::NeighborsOfBlobs(c, blob_map);
		Grid::DumpBlobs(blob_map);
	};

	auto temp_install_floor = [&](Table* FL) {
		for (double cx = 1; cx <= cw(); ++cx)
			for (double cy = 1; cy <= ch(); ++cy)
			{
				if (walk(cx, cy).IsNil()) continue;
				Grid::SetCell(blobs(), cx, cy, FL);
				FL->Set("cx1", std::min(N(Or(FL->Get("cx1"), 9999)), cx));
				FL->Set("cy1", std::min(N(Or(FL->Get("cy1"), 9999)), cy));
				FL->Set("cx2", std::max(N(Or(FL->Get("cx2"), -9999)), cx));
				FL->Set("cy2", std::max(N(Or(FL->Get("cy2"), -9999)), cy));
			}
	};

	auto temp_install_blob = [&](Table* Bl, const Value& reg) {
		Bl->Set("cx1", reg["cx1"]);
		Bl->Set("cy1", reg["cy1"]);
		Bl->Set("cx2", reg["cx2"]);
		Bl->Set("cy2", reg["cy2"]);
		for (double cx = N(Bl->Get("cx1")); cx <= N(Bl->Get("cx2")); ++cx)
			for (double cy = N(Bl->Get("cy1")); cy <= N(Bl->Get("cy2")); ++cy)
				if (bm(cx, cy) == reg["id"]) Grid::SetCell(blobs(), cx, cy, Bl);
	};

	auto do_parky_stuff = [&]() {
		Table* FLOOR = c.New();
		FLOOR->Set("neighbors", c.New());
		FLOOR->Set("children", c.New());
		FLOOR->Set("floor_mat", Need(R["floor_mat"]));
		FLOOR->Set("floor_h", entry_h);
		a->Set("floor_blob", FLOOR);
		T(area["walk_floors"])->Insert(FLOOR);
		a->Set("external_sky", B(true));
		temp_install_floor(FLOOR);
	};

	auto do_install_floor_blob = [&](const Value& Bv, double base_h) {
		Table* BLOB = c.New();
		BLOB->Set("floor_h", N(Bv["prelim_h"]) + base_h);
		BLOB->Set("floor_mat", Bv["floor_mat"]);
		Need(BLOB->Get("floor_h"));
		Need(BLOB->Get("floor_mat"));
		if (area["room"]) T(area["room"]["floor_mats"])->Set(BLOB->Get("floor_h"), BLOB->Get("floor_mat"));
		temp_install_blob(BLOB, Bv);
		T(area["walk_floors"])->Insert(BLOB);
		a->Set("min_floor_h", std::min(N(area["min_floor_h"]), N(BLOB->Get("floor_h"))));
		a->Set("max_floor_h", std::max(N(area["max_floor_h"]), N(BLOB->Get("floor_h"))));
		if (Bv["decor"])
		{
			const Value decor = Bv["decor"];
			const double mx = N(area["base_x"]) + (N(decor["cx"]) - 1) * 64 + 32;
			const double my = N(area["base_y"]) + (N(decor["cy"]) - 1) * 64 + 32;
			Trans_entity(c, decor["ent"], mx, my, N(BLOB->Get("floor_h")), decor["props"]);
			Room_add_solid_ent(c, R, decor["ent"], mx, my, N(BLOB->Get("floor_h")));
		}
		if (Is(BLOB->Get("floor_mat"), "_LIQUID") && liquid["damage"]) BLOB->Set("no_items", B(true));
	};

	// ----===========  RIVER STUFF  ===========----

	auto check_river_point = [&](double cx, double cy) -> int {
		if (cx < 1 || cx > cw()) return 0;
		if (cy < 1 || cy > ch()) return 0;
		for (double nx = cx - 1; nx <= cx + 1; ++nx)
			for (double ny = cy - 1; ny <= cy + 1; ++ny)
			{
				if (nx < 1 || nx > cw()) continue;
				if (ny < 1 || ny > ch()) continue;
				const Value v2 = walk(nx, ny);
				if (v2 && N(v2) < 0) return -1;
			}
		if (walk(cx, cy).IsNil()) return 0;
		return 1;
	};

	auto check_river_start_point = [&](double cx, double cy) {
		for (int dx = 0; dx <= 1; ++dx)
			for (int dy = -3; dy <= 3; ++dy)
				if (check_river_point(cx + dx, cy + dy) < 1) return false;
		for (int dx = -4; dx <= 4; ++dx)
			if (check_river_point(cx + dx, cy) < 1) return false;
		return true;
	};

	using Points = std::vector<std::pair<double, double>>;

	auto meander = [&](Points& points, double x, double y, double dx) {
		x = x + dx;
		if (check_river_point(x, y) < 1) return false;
		const double decide_prob = N(Sel(c, 50, 25, 75));
		double max_loop = 1;
		for (;;)
		{
			points.emplace_back(x, y);
			double dy = 0;
			const double loops = Irange(c, 1, max_loop);
			for (double loop = 1; loop <= loops; ++loop)
			{
				const int v1 = check_river_point(x + dx, y);
				const int v2 = check_river_point(x, y - 1);
				const int v3 = check_river_point(x, y + 1);
				if (v1 == 0) return true;
				const bool b1 = v1 > 0;
				bool b2 = v2 > 0, b3 = v3 > 0;
				if (dy != 0)
				{
					if (dy < 0) b3 = false;
					else b2 = false;
				}
				if (!(b1 || b2 || b3)) return false;
				if (b2) b2 = check_river_point(x + dx, y - 1) > 0;
				if (b3) b3 = check_river_point(x + dx, y + 1) > 0;
				if ((b2 || b3) && (!b1 || Odds(c, 70)))
				{
					if (dy == 0)
					{
						if (b2 && b3)
						{
							if (Odds(c, decide_prob)) b2 = false;
							else b3 = false;
						}
						dy = b2 ? -1 : 1;
					}
					y = y + dy;
					points.emplace_back(x, y);
				}
				else
					break;
			}
			x = x + dx;
			if (max_loop < 4) max_loop = max_loop + 1;
		}
	};

	auto score_river = [&](const Points& points) {
		Table* y_ranges = c.New();
		// cave.lua:3153 iterates a plain sequence
		for (const auto& [px, py] : points)
		{
			const Value r = y_ranges->Get(px);
			if (!r)
			{
				Table* nr = c.New();
				nr->Set("y1", py);
				nr->Set("y2", py);
				y_ranges->Set(px, nr);
			}
			else
			{
				T(r)->Set("y1", std::min(N(r["y1"]), py));
				T(r)->Set("y2", std::max(N(r["y2"]), py));
			}
		}
		double sum = 0, count = 0;
		for (const auto& [xv, r] : Pairs("scripts/cave.lua:3180", y_ranges))
		{
			const double x = N(xv);
			double top = 0, bottom = 0;
			for (double y = N(r["y2"]) + 1; y <= ch(); ++y)
				if (!walk(x, y).IsNil()) top = top + 1;
			for (double y = 1; y <= N(r["y1"]) - 1; ++y)
				if (!walk(x, y).IsNil()) bottom = bottom + 1;
			const double val = std::fabs(top - bottom) / ch();
			sum = sum + val;
			count = count + 1;
		}
		if (count < 15) return -1.0;
		sum = sum / count;
		if (sum > 0.31) return -1.0;
		const double score = (1.0 - sum) * 30 + count;
		return score + c.Random() * 0.1;
	};

	auto try_a_river = [&](Points& points) -> std::optional<double> {
		double x = 0, y = 0;
		bool found = false;
		for (int loop = 1; loop <= 50; ++loop)
		{
			x = Irange(c, 1, cw());
			y = Irange(c, 1, ch());
			if (check_river_start_point(x, y))
			{
				found = true;
				break;
			}
		}
		if (!found) return std::nullopt;
		points.emplace_back(x, y);
		points.emplace_back(x + 1, y);
		if (!meander(points, x + 1, y, 1)) return std::nullopt;
		if (!meander(points, x, y, -1)) return std::nullopt;
		if (points.size() < 10) return std::nullopt;
		return score_river(points);
	};

	auto find_river_banks = [&](const Value& RIVER) {
		Table* map2 = Grid::Copy(c, T(area["walk_map"]));
		for (double x = 1; x <= cw(); ++x)
			for (double y = 1; y <= ch(); ++y)
			{
				if (Grid::Cell(map2, x, y) == Value(0)) Grid::SetCell(map2, x, y, -1);
				if (Grid::Cell(blobs(), x, y) == RIVER) Grid::SetCell(map2, x, y, {});
			}
		Grid::FloodFill(c, map2);
		return map2;
	};

	auto check_walkables = [&](const Value& RIVER, double bx, double by) {
		Table* map2 = find_river_banks(RIVER);
		Table* flood = T(map2->Get("flood"));
		const Value B1 = Grid::Cell(flood, bx, by - 2);
		const Value B2 = Grid::Cell(flood, bx, by + 2);
		if (!(B1 && N(B1) < 0)) throw std::runtime_error("assertion failed: B1 and B1 < 0");
		if (!(B2 && N(B2) < 0)) throw std::runtime_error("assertion failed: B2 and B2 < 0");
		bool result = true;
		for (const auto& [_, P] : Pairs("scripts/cave.lua:3303", T(area["walk_rects"])))
		{
			const Value Bv = Grid::Cell(flood, N(P["cx1"]), N(P["cy1"]));
			if (!(Bv == B1 || Bv == B2))
			{
				result = false;
				break;
			}
		}
		for (const auto& [_, reg] : Pairs("scripts/cave.lua:3314", T(map2->Get("regions"))))
			if (N(reg["size"]) < 6 && Ne(reg["id"], B1) && Ne(reg["id"], B2))
				for (double rx = N(reg["cx1"]); rx <= N(reg["cx2"]); ++rx)
					for (double ry = N(reg["cy1"]); ry <= N(reg["cy2"]); ++ry)
						if (Grid::Cell(flood, rx, ry) == reg["id"]) Grid::SetCell(blobs(), rx, ry, RIVER);
		return result;
	};

	auto add_the_bridge = [&](const Value& RIVER, double bx, double by) {
		Table* BRIDGE = T(Copy(c, RIVER));
		BRIDGE->Set("is_river", {});
		BRIDGE->Set("is_bridge", B(true));
		for (int dx = 0; dx <= 1; ++dx)
			for (int dy = -1; dy <= 1; ++dy) Grid::SetCell(blobs(), bx + dx, by + dy, BRIDGE);
		Table* reqs = c.New();
		reqs->Set("kind", "bridge");
		reqs->Set("where", "point");
		const Value def = Fab_pick(c, LEVEL, reqs);

		const double mx = N(area["base_x"]) + (bx - 1) * 64 + 64;
		const double my = N(area["base_y"]) + (by - 1) * 64 + 32;

		const Value Tr = Trans_spot_transform(c, mx, my, entry_h, 2);

		Fabricate(c, LEVEL, R, def, Tr, c.New());
	};

	auto install_river = [&](const Points& points, const Value& RIVER) {
		T(R)->Set("has_river", B(true));
		const double bx = points[0].first, by = points[0].second;
		// cave.lua:3361 iterates a plain sequence
		for (const auto& [px, py] : points)
		{
			Grid::SetCell(blobs(), px, py, RIVER);
			if (check_river_point(px, py - 1) > 0) Grid::SetCell(blobs(), px, py - 1, RIVER);
			if (check_river_point(px, py + 1) > 0) Grid::SetCell(blobs(), px, py + 1, RIVER);
			if (std::fabs(px - points[0].first) < 2) continue;
			if (check_river_point(px, py - 2) > 0) Grid::SetCell(blobs(), px, py - 2, RIVER);
			if (check_river_point(px, py + 2) > 0) Grid::SetCell(blobs(), px, py + 2, RIVER);
		}
		if (!check_walkables(RIVER, bx, by)) T(RIVER)->Set("floor_h", entry_h - 24);
		else add_the_bridge(RIVER, bx, by);
	};

	auto make_a_river = [&]() {
		Table* RIVER = c.New();
		RIVER->Set("neighbors", c.New());
		RIVER->Set("children", c.New());
		RIVER->Set("is_liquid", B(true));
		RIVER->Set("is_river", B(true));
		RIVER->Set("floor_h", entry_h - N(Pick(c, c.List({ 48, 64, 80, 96, 128 }))));
		Points best;
		double best_score = 0;
		for (int loop = 1; loop <= 30; ++loop)
		{
			Points points;
			const auto score = try_a_river(points);
			if (score && *score > best_score)
			{
				best = points;
				best_score = *score;
			}
		}
		if (!best.empty()) install_river(best, RIVER);
	};

	// ----===========  HILLSIDE STUFF  ===========----

	auto hill_clear = [&]() {
		for (const auto& [_, Bv] : Pairs("scripts/cave.lua:3480", regions()))
		{
			T(Bv)->Set("floor_id", {});
			T(Bv)->Set("stair", {});
		}
	};

	auto hill_save = [&](Table* HILL) {
		Table* bf = c.New();
		HILL->Set("blob_floors", bf);
		for (const auto& [_, Bv] : Pairs("scripts/cave.lua:3490", regions())) bf->Set(Bv["id"], Bv["floor_id"]);
	};

	auto hill_restore = [&](const Value& HILL) {
		for (const auto& [_, Bv] : Pairs("scripts/cave.lua:3497", regions()))
			T(Bv)->Set("floor_id", HILL["blob_floors"][Bv["id"]]);
	};

	auto hill_best_stair_neighbor = [&](const Value& Bv, int dir) -> Value {
		double cx1 = N(Bv["cx1"]), cy1 = N(Bv["cy1"]), cx2 = N(Bv["cx2"]), cy2 = N(Bv["cy2"]);
		if (dir == 2) cy2 = cy1;
		if (dir == 8) cy1 = cy2;
		if (dir == 4) cx2 = cx1;
		if (dir == 6) cx1 = cx2;
		Table* counts = c.New();
		for (double x = cx1; x <= cx2; ++x)
			for (double y = cy1; y <= cy2; ++y)
			{
				if (Ne(bm(x, y), Bv["id"])) continue;
				const auto [nx, ny] = Geom::Nudge(x, y, dir, 1);
				if (!Grid::Valid(blob_map, nx, ny)) continue;
				const Value id = bm(nx, ny);
				if (id.IsNil()) continue;
				if (id == Bv["id"]) continue;
				if (!counts->Get(id)) counts->Set(id, 1 + c.Random() / 10);
				else counts->Set(id, N(counts->Get(id)) + 1);
			}
		Value best;
		for (const auto& [id, count] : Pairs("scripts/cave.lua:3538", counts))
			if (!best || N(count) > N(counts->Get(best))) best = id;
		if (best && N(counts->Get(best)) < 2) best = {};
		return regions()->Get(best);
	};

	struct GoodStair
	{
		bool ok = false;
		Value src, dest;
	};
	auto hill_blob_is_good_stair = [&](const Value& Bv, bool is_vert) -> GoodStair {
		if (Bv["is_walk"]) return {};
		const double bw = N(Bv["cx2"]) - N(Bv["cx1"]) + 1;
		const double bh = N(Bv["cy2"]) - N(Bv["cy1"]) + 1;
		if (N(Bv["size"]) < 6) return {};
		if (N(Bv["size"]) >= 20) return {};
		if (is_vert)
		{
			if (bh < 3 || bh > 6) return {};
			if (bw < 2 || bw > 9) return {};
		}
		else
		{
			if (bw < 3 || bw > 6) return {};
			if (bh < 2 || bh > 9) return {};
		}
		const Value src = hill_best_stair_neighbor(Bv, is_vert ? 2 : 4);
		const Value dest = hill_best_stair_neighbor(Bv, is_vert ? 8 : 6);
		if (!src) return {};
		if (!dest) return {};
		if (src == dest) return {};
		return { true, src, dest };
	};

	auto hill_can_use_stair = [&](const Value& st, Table* others) {
		for (const auto& [_, st2] : Pairs("scripts/cave.lua:3586", others))
		{
			if (st2["B"] == st["B"]) return false;
			if (HasElem(T(st["B"]["neighbors"]), st2["B"])) return false;
		}
		return true;
	};

	auto hill_select_stairs = [&](Table* all_stairs, double want_num) -> Table* {
		Table* list = T(Copy(c, all_stairs));
		Shuffle(c, list);
		Table* result = c.New();
		while (double(result->Length()) < want_num)
		{
			if (Empty(list)) return nullptr;
			const Value st = list->Remove(1);
			if (hill_can_use_stair(st, result)) result->Insert(st);
		}
		return result;
	};

	auto hill_new_floor = [&]() {
		floor_num = floor_num + 1;
		return floor_num;
	};

	std::function<bool(const Value&, const Value&, const Value&, Table*)> hill_change_floor =
		[&](const Value& Bv, const Value& f_id, const Value& old, Table* stairs) {
			if (Bv["floor_id"] == f_id) return true;
			if (Ne(Bv["floor_id"], old)) return false;
			T(Bv)->Set("floor_id", f_id);
			for (const auto& [_, st] : Pairs("scripts/cave.lua:3641", stairs))
			{
				if (!st["is_contained"]) continue;
				if (st["src"] == Bv)
					if (!hill_change_floor(st["dest"], f_id, old, stairs)) return false;
				if (st["dest"] == Bv)
					if (!hill_change_floor(st["src"], f_id, old, stairs)) return false;
			}
			return true;
		};

	auto hill_divide_floor = [&](const Value& st, Table* stairs) {
		const Value old = Need(st["src"]["floor_id"]);
		if (Ne(st["dest"]["floor_id"], old)) throw std::runtime_error("assertion failed: st.dest.floor_id == old");

		for (const auto& [_, st2] : Pairs("scripts/cave.lua:3670", stairs))
		{
			T(st2)->Set("is_contained", B(false));
			if (Ne(st2, st) && st2["src"]["floor_id"] == old && st2["dest"]["floor_id"] == old)
				T(st2)->Set("is_contained", B(true));
		}

		const Value new1 = hill_new_floor();
		const Value new2 = hill_new_floor();
		if (!hill_change_floor(st["src"], new1, old, stairs)) return false;
		if (!hill_change_floor(st["dest"], new2, old, stairs)) return false;

		Table* unfilled = c.New();
		for (const auto& [_, Bv] : Pairs("scripts/cave.lua:3694", regions()))
			if (Bv["floor_id"] == old) unfilled->Insert(Bv);
		Shuffle(c, unfilled);
		for (const auto& [_, Bv] : Pairs("scripts/cave.lua:3702", regions())) Shuffle(c, T(Bv["neighbors"]));

		auto get_a_neighbor = [&](const Value& Bv) -> Value {
			for (const auto& [_, Nv] : Pairs("scripts/cave.lua:3707", T(Bv["neighbors"])))
			{
				if (Nv["floor_id"] == new1) return new1;
				if (Nv["floor_id"] == new2) return new2;
			}
			return {};
		};

		bool changes;
		do
		{
			changes = false;
			for (size_t i = unfilled->Length(); i >= 1; --i)
			{
				const Value Bv = unfilled->Get(double(i));
				if (Ne(Bv["floor_id"], old))
				{
					unfilled->Remove(i);
					continue;
				}
				const Value use_id = get_a_neighbor(Bv);
				if (!use_id) continue;
				if (!hill_change_floor(Bv, use_id, old, stairs)) return false;
				changes = true;
			}
		} while (changes);

		for (const auto& [_, Bv] : Pairs("scripts/cave.lua:3743", regions()))
			if (Bv["floor_id"] == old) return false;
		return true;
	};

	auto hill_create_a_division = [&](Table* all_stairs, double want_stairs, Table* info) {
		hill_clear();
		floor_num = 0;
		if (want_stairs > double(all_stairs->Length())) return;
		Table* stairs = hill_select_stairs(all_stairs, want_stairs);
		if (!stairs) return;

		const Value F1 = hill_new_floor();
		for (const auto& [_, Bv] : Pairs("scripts/cave.lua:3784", regions())) T(Bv)->Set("floor_id", F1);
		for (const auto& [_, st] : Pairs("scripts/cave.lua:3788", stairs)) T(st["B"])->Set("floor_id", "stair");
		for (const auto& [_, st] : Pairs("scripts/cave.lua:3796", stairs))
			if (!hill_divide_floor(st, stairs)) return;

		Table* floor_sizes = c.New();
		for (const auto& [_, Bv] : Pairs("scripts/cave.lua:3807", regions()))
		{
			const Value f_id = Bv["floor_id"];
			if (!Is(f_id, "stair")) floor_sizes->Set(f_id, N(Or(floor_sizes->Get(f_id), 0)) + N(Bv["size"]));
		}
		double total_size = 0, min_size = 9e9;
		for (const auto& [_, size] : Pairs("scripts/cave.lua:3818", floor_sizes))
		{
			total_size = total_size + N(size);
			min_size = std::min(min_size, N(size));
		}
		if (!(total_size > 0)) throw std::runtime_error("assertion failed: total_size > 0");
		const double score = 20 * min_size / total_size + c.Random();
		if (score > N(info->Get("score")))
		{
			Table* HILL = c.New();
			HILL->Set("stairs", stairs);
			hill_save(HILL);
			info->Set("best", HILL);
			info->Set("score", score);
		}
	};

	auto mark_features_of_floors = [&](const Value& HILL) {
		const Value floors = HILL["floors"];
		for (const auto& [_, st] : Pairs("scripts/cave.lua:3846", T(HILL["stairs"])))
		{
			const Value src = Need(st["src"]["floor_id"]);
			const Value dest = Need(st["dest"]["floor_id"]);
			T(floors[src])->Set("stair_num", N(floors[src]["stair_num"]) + 1);
			T(floors[dest])->Set("stair_num", N(floors[dest]["stair_num"]) + 1);
		}
		for (const auto& [_, WC] : Pairs("scripts/cave.lua:3855", T(area["walk_rects"])))
		{
			const Value id = Need(bm(N(WC["cx1"]), N(WC["cy1"])));
			const Value Bv = Need(regions()->Get(id));
			T(floors[Bv["floor_id"]])->Set("is_walk", B(true));
			if (Is(WC["kind"], "conn") || Is(WC["kind"], "closet"))
			{
				T(Bv)->Set("has_conn", B(true));
				T(floors[Bv["floor_id"]])->Set("has_conn", B(true));
			}
		}
	};

	auto create_a_height_profile = [&](const Value& HILL) {
		Table* profile = c.New();
		for (const auto& [id, _] : Pairs("scripts/cave.lua:3880", T(HILL["floors"]))) profile->Set(id, c.New());
		Value start_f;
		for (const auto& [id, F] : Pairs("scripts/cave.lua:3888", T(HILL["floors"])))
		{
			if (!(N(F["stair_num"]) >= 1)) throw std::runtime_error("assertion failed: F.stair_num >= 1");
			if (N(F["stair_num"]) == 1 && (!start_f || Odds(c, 50))) start_f = id;
		}
		T(Need(profile->Get(start_f), "attempt to index a nil value"))->Set("prelim_h", 0);

		bool changes;
		do
		{
			changes = false;
			Shuffle(c, T(HILL["stairs"]));
			for (const auto& [_, st] : Pairs("scripts/cave.lua:3906", T(HILL["stairs"])))
			{
				Value P1 = profile->Get(st["src"]["floor_id"]);
				Value P2 = profile->Get(st["dest"]["floor_id"]);
				if (!(P1 && P2)) throw std::runtime_error("assertion failed: P1 and P2");
				if (!P1["prelim_h"]) std::swap(P1, P2);
				const double raise_h = N(KeyByProbs(c, RAISE_HEIGHTS));
				if (P1["prelim_h"] && !P2["prelim_h"])
				{
					T(P2)->Set("prelim_h", N(P1["prelim_h"]) + raise_h);
					changes = true;
				}
			}
		} while (changes);

		for (const auto& [_, P] : Pairs("scripts/cave.lua:3928", profile))
			if (!P["prelim_h"]) throw std::runtime_error("assertion failed: P.prelim_h");

		const double score = 1 + c.Random();
		if (score > N(Or(HILL["score"], 0)))
		{
			T(HILL)->Set("score", score);
			T(HILL)->Set("profile", profile);
		}
	};

	auto can_make_tower = [&](const Value& Bv) {
		if (Is(Bv["floor_id"], "stair")) return false;
		if (Bv["is_walk"]) return false;
		for (double cx = N(Bv["cx1"]); cx <= N(Bv["cx2"]); ++cx)
			for (double cy = N(Bv["cy1"]); cy <= N(Bv["cy2"]); ++cy)
			{
				if (Ne(bm(cx, cy), Bv["id"])) continue;
				// cave.lua:3954 iterates geom.ALL_DIRS, a plain sequence
				for (const int dir : Geom::ALL_DIRS)
				{
					const auto [nx, ny] = Geom::Nudge(cx, cy, dir, 1);
					if (!Grid::Valid(blob_map, nx, ny)) return false;
					const Value n_id = bm(nx, ny);
					if (!n_id) return false;
					if (n_id == Bv["id"]) continue;
					const Value Nv = Need(regions()->Get(n_id));
					if (Ne(Nv["floor_id"], Bv["floor_id"])) return false;
					if (Nv["is_tower"]) return false;
				}
			}
		return true;
	};

	auto hill_add_towers = [&]() {
		const double prob = N(Pick(c, c.List({ 10, 30, 90 })));
		for (const auto& [_, Bv] : Pairs("scripts/cave.lua:3981", regions()))
			if (Odds(c, prob) && can_make_tower(Bv))
			{
				T(Bv)->Set("is_tower", B(true));
				T(Bv)->Set("prelim_h", N(Bv["prelim_h"]) + 64);
				if (Is(Bv["floor_mat"], "_LIQUID")) T(Bv)->Set("floor_mat", R["alt_floor_mat"]);
			}
	};

	auto hill_make_a_pool = [&](const Value& Bv) {
		T(Bv)->Set("prelim_h", N(Bv["prelim_h"]) - 12);
		T(Bv)->Set("floor_mat", "_LIQUID");
		if (liquid["damage"]) T(R)->Set("hazard_health", N(R["hazard_health"]) + Int(N(Bv["size"]) / 4));
	};

	auto can_make_pool = [&](const Value& Bv) {
		if (Is(Bv["floor_id"], "stair")) return false;
		if (Bv["is_tower"]) return false;
		for (const auto& [_, Nv] : Pairs("scripts/cave.lua:4009", T(Bv["neighbors"])))
		{
			if (Is(Nv["floor_id"], "stair")) return false;
			if (N(Nv["prelim_h"]) < N(Bv["prelim_h"])) return false;
		}
		if (Bv["has_conn"]) return false;
		if (Bv["is_walk"] && liquid["damage"] && Odds(c, 85)) return false;
		return true;
	};

	auto hill_add_pools = [&](const Value& HILL) {
		double prob = N(Sel(c, 30, 30, 10));
		double room_prob = StyleSel(STYLE, "liquids", 0, 30, 60, 90);
		double all_prob = StyleSel(STYLE, "liquids", 0, 10, 35, 70);
		if (HILL["has_liquid"])
		{
			room_prob = room_prob / 2;
			all_prob = all_prob / 4;
		}
		if (!liquid) return;
		if (!Odds(c, room_prob)) return;
		if (Odds(c, all_prob))
		{
			prob = 95;
			if (R["is_plain"]) prob = 45;
		}
		for (const auto& [_, Bv] : Pairs("scripts/cave.lua:4048", regions()))
			if (Odds(c, prob) && can_make_pool(Bv)) T(Bv)->Set("is_pool", B(true));
		for (const auto& [_, Bv] : Pairs("scripts/cave.lua:4054", regions()))
			if (Bv["is_pool"]) hill_make_a_pool(Bv);
	};

	auto pick_spot_for_tree = [&](const Value& Bv) -> std::optional<std::pair<double, double>> {
		const auto cell = Grid::RandomBlobCell(c, blob_map, Bv["id"], false);
		if (!cell) return std::nullopt;
		const auto [cx, cy] = *cell;
		Table* diagonals = T(area["diagonals"]);
		if (Grid::Cell(diagonals, cx, cy)) return std::nullopt;
		// cave.lua:4069 iterates geom.ALL_DIRS, a plain sequence
		for (const int dir : Geom::ALL_DIRS)
		{
			const auto [nx, ny] = Geom::Nudge(cx, cy, dir, 1);
			if (!Grid::Valid(blob_map, nx, ny)) return std::nullopt;
			if (Grid::Cell(diagonals, nx, ny)) return std::nullopt;
			const Value n_id = bm(nx, ny);
			if (!n_id) return std::nullopt;
			const Value Nv = Need(regions()->Get(n_id));
			if (Ne(Nv["floor_id"], Bv["floor_id"])) return std::nullopt;
		}
		for (const auto& [_, loc] : Pairs("scripts/cave.lua:4085", tree_locs))
			if (std::fabs(cx - N(loc["cx"])) <= 1 && std::fabs(cy - N(loc["cy"])) <= 1) return std::nullopt;
		return cell;
	};

	auto try_add_decor_item = [&](const Value& Bv) {
		if (Is(Bv["floor_id"], "stair")) return false;
		if (Bv["is_walk"]) return false;
		if (Bv["is_pool"])
		{
			if (liquid["damage"]) return false;
			if (Odds(c, 50)) return false;
		}
		std::optional<std::pair<double, double>> cell;
		for (int loop = 1; loop <= 5; ++loop)
		{
			cell = pick_spot_for_tree(Bv);
			if (cell) break;
		}
		if (!cell) return false;
		Table* decor = c.New();
		decor->Set("ent", KeyByProbs(c, T(THEME["park_decor"])));
		decor->Set("cx", cell->first);
		decor->Set("cy", cell->second);
		T(Bv)->Set("decor", decor);
		tree_locs->Insert(decor);
		return true;
	};

	auto hill_add_decor = [&]() {
		if (!THEME["park_decor"]) return;
		tree_locs = c.New();
		const double prob = StyleSel(STYLE, "park_detail", 0, 30, 60, 90);
		for (const auto& [_, Bv] : Pairs("scripts/cave.lua:4139", regions()))
			if (Odds(c, prob)) try_add_decor_item(Bv);
	};

	auto install_hillside = [&](const Value& HILL) {
		T(R)->Set("has_hills", B(true));
		hill_clear();
		hill_restore(HILL);

		Table* floors = c.New();
		for (const auto& [_, f_id] : Pairs("scripts/cave.lua:4157", T(HILL["blob_floors"])))
			if (!Is(f_id, "stair") && !floors->Get(f_id))
			{
				Table* F = c.New();
				F->Set("id", f_id);
				F->Set("stair_num", 0);
				floors->Set(f_id, F);
			}
		T(HILL)->Set("floors", floors);
		mark_features_of_floors(HILL);

		for (int loop = 1; loop <= 5; ++loop) create_a_height_profile(HILL);

		Table* h_list = c.New();
		for (const auto& [_, P] : Pairs("scripts/cave.lua:4181", T(HILL["profile"]))) AddUnique(h_list, P["prelim_h"]);
		LuaSort(h_list, [](const Value& x, const Value& y) { return N(x) < N(y); });

		Value mat1 = R["floor_mat"];
		Value mat2 = R["alt_floor_mat"];
		if (Odds(c, 50)) std::swap(mat1, mat2);
		Table* h_mats = c.New();
		// cave.lua:4192 iterates a plain sequence
		for (size_t i = 1; i <= h_list->Length(); ++i)
		{
			h_mats->Set(h_list->Get(double(i)), mat1);
			std::swap(mat1, mat2);
		}

		for (const auto& [_, Bv] : Pairs("scripts/cave.lua:4201", regions()))
			if (!Is(Bv["floor_id"], "stair"))
			{
				const Value P1 = Need(HILL["profile"][Bv["floor_id"]]);
				T(Bv)->Set("prelim_h", Need(P1["prelim_h"]));
				if (P1["is_liquid"])
				{
					T(Bv)->Set("floor_mat", "_LIQUID");
					T(HILL)->Set("has_liquid", B(true));
				}
				else
					T(Bv)->Set("floor_mat", Need(h_mats->Get(Bv["prelim_h"])));
			}

		for (const auto& [_, st] : Pairs("scripts/cave.lua:4217", T(HILL["stairs"]))) T(st["B"])->Set("stair_info", st);

		hill_add_towers();
		hill_add_pools(HILL);
		hill_add_decor();
	};

	auto hill_grow_with_stairs = [&]() {
		Table* all_stairs = c.New();
		for (const auto& [_, Bv] : Pairs("scripts/cave.lua:4235", regions()))
			for (int pass = 1; pass <= 2; ++pass)
			{
				const bool is_vert = pass == 2;
				const GoodStair g = hill_blob_is_good_stair(Bv, is_vert);
				if (g.ok)
				{
					Table* st = c.New();
					st->Set("B", Bv);
					st->Set("is_vert", B(is_vert));
					st->Set("src", g.src);
					st->Set("dest", g.dest);
					all_stairs->Insert(st);
				}
			}

		const double max_stairs = 4;
		Table* info = c.New();
		info->Set("score", -1);
		for (double want_stairs = max_stairs; want_stairs >= 1; --want_stairs)
		{
			for (int loop = 1; loop <= 50; ++loop) hill_create_a_division(all_stairs, want_stairs, info);
			if (info->Get("best"))
			{
				install_hillside(info->Get("best"));
				return true;
			}
		}
		return false;
	};

	auto division_for_stair = [&](double width, double num_div) {
		if (!(num_div <= width)) throw std::runtime_error("assertion failed: num_div <= width");
		Table* result = c.New();
		if (num_div == 1)
		{
			result->Insert(width);
			return result;
		}
		for (double i = 1; i <= num_div; ++i) result->Insert(1);
		for (double k = 1; k <= width - num_div; ++k)
		{
			const Value m = result->Remove(result->Length());
			result->Insert(1, N(m) + 1);
		}
		return result;
	};

	auto do_make_stair_step = [&](const Value& Bv, int st_dir, double along, double w, double z, const Value& mat) {
		Table* STEP = c.New();
		STEP->Set("floor_h", z);
		STEP->Set("floor_mat", mat);
		double cx1 = N(Bv["cx1"]), cy1 = N(Bv["cy1"]), cx2 = N(Bv["cx2"]), cy2 = N(Bv["cy2"]);
		if (st_dir == 8)
		{
			cy1 = cy1 + along;
			cy2 = cy1 + (w - 1);
		}
		if (st_dir == 2)
		{
			cy2 = cy2 - along;
			cy1 = cy2 - (w - 1);
		}
		if (st_dir == 6)
		{
			cx1 = cx1 + along;
			cx2 = cx1 + (w - 1);
		}
		if (st_dir == 4)
		{
			cx2 = cx2 - along;
			cx1 = cx2 - (w - 1);
		}
		for (double cx = cx1; cx <= cx2; ++cx)
			for (double cy = cy1; cy <= cy2; ++cy)
				if (bm(cx, cy) == Bv["id"]) Grid::SetCell(blobs(), cx, cy, STEP);
	};

	auto do_install_stair_blob = [&](const Value& Bv, double base_h) {
		const Value st = Need(Bv["stair_info"]);
		const double z1 = N(st["src"]["prelim_h"]) + base_h;
		const double z2 = N(st["dest"]["prelim_h"]) + base_h;
		const double z_diff = std::fabs(z1 - z2);
		if (z_diff <= 16)
		{
			const Value Nv = Sel(c, 50, st["src"], st["dest"]);
			T(Bv)->Set("prelim_h", Nv["prelim_h"]);
			T(Bv)->Set("floor_mat", Nv["floor_mat"]);
			do_install_floor_blob(Bv, base_h);
			return;
		}
		const Value floor_mat = Need(z1 > z2 ? st["src"]["floor_mat"] : st["dest"]["floor_mat"]);
		const double width = st["is_vert"] ? N(Bv["cy2"]) - N(Bv["cy1"]) + 1 : N(Bv["cx2"]) - N(Bv["cx1"]) + 1;
		const double num_div = z_diff >= 64 ? std::min(width, 6.0) : std::min(width, 3.0);
		Table* div = division_for_stair(width, num_div);
		const int st_dir = st["is_vert"] ? 8 : 6;
		if (z1 > z2) Reverse(div);
		double along = 0;
		// cave.lua:4380 iterates a plain sequence
		for (size_t index = 1; index <= div->Length(); ++index)
		{
			const double w = N(div->Get(double(index)));
			const double z = z1 + (z2 - z1) * double(index) / double(div->Length() + 1);
			do_make_stair_step(Bv, st_dir, along, w, z, floor_mat);
			along = along + w;
		}
	};

	auto make_a_hillside = [&]() {
		if (!area["entry_walk"]) return;
		const double ecx = N(area["entry_walk"]["cx1"]);
		const double ecy = N(area["entry_walk"]["cy1"]);
		if (!hill_grow_with_stairs())
		{
			T(area["room"])->Set("cannot_into_hills", B(true));
			return;
		}
		const Value entry_id = Need(bm(ecx, ecy));
		const Value entry_reg = regions()->Get(entry_id);
		const double base_h = entry_h - N(Need(entry_reg["prelim_h"]));
		a->Set("walk_floors", c.New());
		for (const auto& [_, reg] : Pairs("scripts/cave.lua:4573", regions()))
		{
			if (Is(reg["floor_id"], "stair")) do_install_stair_blob(reg, base_h);
			else if (reg["prelim_h"]) do_install_floor_blob(reg, base_h);
		}
	};

	auto update_chunk_textures = [&]() {
		for (const auto& [_, WC] : Pairs("scripts/cave.lua:4629", T(area["walk_rects"])))
		{
			const Value blob = Need(Grid::Cell(blobs(), N(WC["cx1"]), N(WC["cy1"])));
			if (Is(WC["kind"], "conn") && !Is(WC["conn"]["kind"], "teleporter"))
				T(WC["conn"])->Set("conn_h", Need(blob["floor_h"]));
			if (WC["chunk"])
			{
				Table* chunk = T(WC["chunk"]);
				chunk->Set("floor_h", Need(blob["floor_h"]));
				chunk->Set("floor_mat", Need(blob["floor_mat"]));
				for (double x = N(chunk->Get("sx1")); x <= N(chunk->Get("sx2")); ++x)
					for (double y = N(chunk->Get("sy1")); y <= N(chunk->Get("sy2")); ++y)
					{
						Table* S = T(SeedAt(SEEDS, x, y));
						S->Set("floor_h", chunk->Get("floor_h"));
						S->Set("floor_mat", chunk->Get("floor_mat"));
					}
			}
		}
		for (const auto& [_, CL] : Pairs("scripts/cave.lua:4663", T(area["room"]["closets"])))
			T(CL)->Set("floor_mat", area["room"]["floor_mats"][CL["floor_h"]]);
	};

	auto make_some_plains = [&]() {
		if (!area["entry_walk"]) return;
		T(R)->Set("has_hills", B(true));
		T(R)->Set("is_plain", B(true));
		for (double cx = 1; cx <= cw(); ++cx)
			for (double cy = 1; cy <= ch(); ++cy)
			{
				if (!bm(cx, cy)) continue;
				Table* info = c.New();
				info->Set("floor_h", entry_h);
				info->Set("floor_mat", R["floor_mat"]);
				Grid::SetCell(blobs(), cx, cy, info);
			}
		for (const auto& [_, Bv] : Pairs("scripts/cave.lua:4696", regions()))
		{
			T(Bv)->Set("prelim_h", entry_h);
			T(Bv)->Set("floor_mat", R["floor_mat"]);
		}
		hill_add_towers();
		hill_add_pools(Value(blob_map));
		hill_add_decor();
		for (const auto& [_, reg] : Pairs("scripts/cave.lua:4706", regions()))
			if (reg["prelim_h"]) do_install_floor_blob(reg, 0);
	};

	// ---| Cave_build_a_park |---
	T(R)->Set("cave_area", area);
	Cave_setup_stuff(c, area, SEEDS);
	Cave_collect_walk_rects(c, R, area);
	Cave_map_usable_area(area);
	Cave_clear_walk_rects(area);

	a->Set("min_floor_h", entry_h);
	a->Set("max_floor_h", entry_h);
	a->Set("floor_h", entry_h);
	a->Set("ceil_h", entry_h + 256);
	a->Set("ceil_mat", "_SKY");

	blobify();
	do_parky_stuff();

	if (liquid && Odds(c, StyleSel(STYLE, "liquids", 0, 16.67, 33.33, 50))) T(R)->Set("park_type", "river");
	if (Odds(c, StyleSel(STYLE, "steepness", 0, 33, 66, 100))) T(R)->Set("park_type", "hills");

	if (Is(R["park_type"], "hills")) make_a_hillside();
	else if (Is(R["park_type"], "river")) make_a_river();

	if (R["cannot_into_hills"] || !R["park_type"])
	{
		T(R)->Set("park_type", "plains");
		make_some_plains();
	}

	update_chunk_textures();
}
}
