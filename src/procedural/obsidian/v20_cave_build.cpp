// SPDX-License-Identifier: GPL-3.0-or-later
// Port of Obsidian v20 (cdb1b64d) scripts/cave.lua: Cave_is_edge (90),
// Cave_generate_cave (440), Cave_create_areas (814), Cave_bunch_areas (1379),
// Cave_floor_heights (1568), Cave_fill_lakes/lake_fences/make_waterfalls
// (lake mode only), Cave_decorations (2515), Cave_decide_properties (2664)
// and Cave_build_a_cave (2767). Copyright (C) 2009-2017 Andrew Apted,
// 2020-2022 MsrSgtShooterPerson and the Obsidian team. GPL-2.0-or-later, used
// under the GPLv3 option.
#include "v20_cave.h"

#include "v20_geom.h"
#include "v20_grid.h"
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

// string.match with '.' wildcards on a fixed-length 0/1 string
bool MatchMask(const std::string& text, const char* pattern)
{
	const std::string p(pattern);
	if (p.size() != text.size()) return false;
	for (size_t i = 0; i < p.size(); ++i)
		if (p[i] != '.' && p[i] != text[i]) return false;
	return true;
}
}

// cave.lua:90
bool Cave_is_edge(Context& c, const Value& S, int dir, const Value& SEEDS)
{
	const Value N_ = Seed_raw_neighbor(c, T(S), dir, 0, SEEDS);
	if (!N_) return true;
	if (Ne(N_["room"], S["room"])) return true;
	if (N_["area"] && Is(N_["area"]["mode"], "void")) return true;
	if (N_["chunk"] && Is(N_["chunk"]["kind"], "closet")) return dir != 10 - N(N_["chunk"]["from_dir"]);
	// v20: "N.chunk == 'joiner'" compares a table with a string, never true
	return false;
}

// cave.lua:2664
void Cave_decide_properties(Context& c, const Value& R, const Value& area, Table* LEVEL)
{
	Table* STYLE = T(c.Global("STYLE"));
	const Value PARAM = c.Global("PARAM");
	Table* a = T(area);

	a->Set("step_mode", "walkway");
	if (Odds(c, StyleSel(STYLE, "steepness", 0, 25, 50, 75)) || (PARAM["steppy_caves"] && Is(PARAM["steppy_caves"], "always")))
		a->Set("step_mode", Odds(c, 50) ? "up" : "down");
	if (PARAM["steppy_caves"] && Is(PARAM["steppy_caves"], "no")) a->Set("step_mode", "walkway");

	const Value liquid = Get(LEVEL, "liquid");
	Table* LIQUID_MODES = c.New();
	LIQUID_MODES->Set("none", 60);
	LIQUID_MODES->Set("some", 30);
	LIQUID_MODES->Set("heaps", 10);
	if (!liquid) a->Set("liquid_mode", "none");
	else
	{
		const double factor = StyleSel(STYLE, "liquids", 33, 3, 1, 0.3);
		LIQUID_MODES->Set("none", N(LIQUID_MODES->Get("none")) * factor);
		a->Set("liquid_mode", KeyByProbs(c, LIQUID_MODES));
	}

	Table* SKY_MODES = c.New();
	SKY_MODES->Set("none", 60);
	SKY_MODES->Set("some", 40);
	SKY_MODES->Set("heaps", 40);
	if (Is(R["light_level"], "verydark")) SKY_MODES->Set("none", 300);
	if (Is(R["light_level"], "bright")) SKY_MODES->Set("none", 10);
	a->Set("sky_mode", KeyByProbs(c, SKY_MODES));

	Table* TORCH_MODES = c.New();
	TORCH_MODES->Set("none", 60);
	TORCH_MODES->Set("few", 40);
	TORCH_MODES->Set("some", 20);
	if (Is(R["light_level"], "bright") || (!Is(area["sky_mode"], "none") && !Get(LEVEL, "is_dark")) || !Is(area["liquid_mode"], "none"))
		a->Set("torch_mode", "none");
	else
	{
		if (Is(R["light_level"], "verydark")) TORCH_MODES->Set("none", 10);
		if (Is(R["light_level"], "dark")) TORCH_MODES->Set("none", 20);
		a->Set("torch_mode", KeyByProbs(c, TORCH_MODES));
	}

	if (!Is(area["torch_mode"], "none")) a->Set("cave_lighting", 1);

	if (!Is(area["liquid_mode"], "none") && liquid["damage"])
		T(R)->Set("hazard_health", N(R["hazard_health"]) + N(R["svolume"]) * 0.7);
}

// cave.lua:440
void Cave_generate_cave(Context& c, const Value& R, const Value& area, const Value& SEEDS)
{
	const bool is_lake = Is(area["liquid_mode"], "lake");
	if (is_lake) throw NotPorted("cave lake mode");
	Table* map = T(area["walk_map"]);
	Table* cave = nullptr;

	auto seed_cell = [&](const Value& S) {
		return std::make_pair((N(S["sx"]) - N(area["base_sx"])) * 2 + 1, (N(S["sy"]) - N(area["base_sy"])) * 2 + 1);
	};
	auto set_whole = [&](const Value& S, double value) {
		const auto [cx, cy] = seed_cell(S);
		Grid::Fill(map, cx, cy, cx + 1, cy + 1, value);
	};
	auto set_side = [&](const Value& S, int side, double value) {
		const auto [cx, cy] = seed_cell(S);
		double x1 = cx, y1 = cy, x2 = cx + 1, y2 = cy + 1;
		if (side == 2) y2 = y1;
		else if (side == 8) y1 = y2;
		else if (side == 4) x2 = x1;
		else if (side == 6) x1 = x2;
		Grid::Fill(map, x1, y1, x2, y2, value);
	};
	auto set_corner = [&](const Value& S, int side, double value) {
		const auto [cx, cy] = seed_cell(S);
		const double nx = (side == 3 || side == 9) ? cx + 1 : cx;
		const double ny = (side == 7 || side == 9) ? cy + 1 : cy;
		Grid::SetCell(map, nx, ny, value);
	};

	auto mark_boundaries = [&]() {
		for (const auto& [_, S] : Pairs("scripts/cave.lua:483", T(area["seeds"])))
		{
			for (int dir = 2; dir <= 8; dir += 2)
				if (Cave_is_edge(c, S, dir, SEEDS)) set_side(S, dir, 1);
			// cave.lua:496 iterates geom.CORNERS, a plain sequence
			for (const int dir : Geom::CORNERS)
				if (Cave_is_edge(c, S, dir, SEEDS)) set_corner(S, dir, 1);
		}
	};

	auto is_fully_interior = [&](const Value& S) {
		for (const int dir : Geom::ALL_DIRS)
			if (Cave_is_edge(c, S, dir, SEEDS)) return false;
		return true;
	};

	auto clear_some_seeds = [&]() {
		for (const auto& [_, S] : Pairs("scripts/cave.lua:546", T(area["seeds"])))
			if (Odds(c, 10) && is_fully_interior(S)) set_whole(S, -1);
	};

	auto check_walks_reachable = [&]() {
		Need(cave->Get("flood"));
		Table* flood = T(cave->Get("flood"));
		Value walk_id;
		for (const auto& [_, P] : Pairs("scripts/cave.lua:563", T(area["walk_rects"])))
		{
			const Value f = Grid::Cell(flood, N(P["cx1"]), N(P["cy1"]));
			if (N(Or(f, 0)) >= 0) return false;
			if (!walk_id)
			{
				walk_id = f;
				continue;
			}
			if (Ne(walk_id, f)) return false;
		}
		cave->Set("walk_id", walk_id);
		return true;
	};

	auto is_cave_good = [&]() {
		if (!check_walks_reachable()) return false;
		const Value walk_id = Need(cave->Get("walk_id"));
		if (!(N(walk_id) < 0)) throw std::runtime_error("assertion failed: cave.walk_id < 0");
		const Value empty_reg = Need(T(cave->Get("regions"))->Get(walk_id));
		const double Wd = N(cave->Get("w")), Hd = N(cave->Get("h"));
		const double cw = N(empty_reg["cx2"]) - N(empty_reg["cx1"]) + 1;
		const double ch = N(empty_reg["cy2"]) - N(empty_reg["cy1"]) + 1;
		if (cw < Wd / 2 || ch < Hd / 2 || cw * ch < Wd * Hd / 2.5) return false;
		return true;
	};

	auto generate_cave = [&]() {
		const double solid_prob = 38;
		const int MAX_LOOP = 20;
		for (int loop = 1; loop <= MAX_LOOP; ++loop)
		{
			if (loop >= MAX_LOOP)
			{
				c.Print("Failed to generate a usable cave! (" + ToString(R["name"]) + ")\n");
				cave = Grid::GenEmptyCave(c, map);
				Grid::FloodFill(c, cave);
				is_cave_good();
				break;
			}
			cave = Grid::GenerateCave(c, map, solid_prob);
			Grid::RemoveDots(cave);
			Grid::FloodFill(c, cave);
			if (is_cave_good()) break;
			clear_some_seeds();
		}
		Grid::SolidifyPockets(c, cave, cave->Get("walk_id"));
		return cave;
	};

	mark_boundaries();
	Cave_clear_walk_rects(area);
	T(area)->Set("cave_map", generate_cave());
}

// cave.lua:814
void Cave_create_areas(Context& c, const Value& R, const Value& area, Table* LEVEL)
{
	Table* a = T(area);
	Table* cave = T(area["cave_map"]);
	const bool is_lake = Is(area["liquid_mode"], "lake");
	const Value liquid = Get(LEVEL, "liquid");
	Table* group_map = nullptr;

	auto blobs = [&]() { return T(area["blobs"]); };
	auto cw = [&]() { return N(area["cw"]); };
	auto ch = [&]() { return N(area["ch"]); };

	auto install_blob = [&](Table* Bl, Table* tmpl, double mul, bool empty_ok) {
		for (double cx = 1; cx <= cw(); ++cx)
			for (double cy = 1; cy <= ch(); ++cy)
				if (N(Or(Grid::Cell(tmpl, cx, cy), 0)) * mul > 0)
				{
					Grid::SetCell(blobs(), cx, cy, Bl);
					Bl->Set("cx1", std::min(N(Or(Bl->Get("cx1"), 9999)), cx));
					Bl->Set("cy1", std::min(N(Or(Bl->Get("cy1"), 9999)), cy));
					Bl->Set("cx2", std::max(N(Or(Bl->Get("cx2"), -9999)), cx));
					Bl->Set("cy2", std::max(N(Or(Bl->Get("cy2"), -9999)), cy));
				}
		if (!Bl->Get("cx1") && !empty_ok) throw std::runtime_error("Cave install_blob: no cells!");
	};

	auto copy_cave_without_fences = [&]() {
		Table* new_cave = Grid::Copy(c, cave);
		if (area["fence_blob"])
			for (double cx = 1; cx <= cw(); ++cx)
				for (double cy = 1; cy <= ch(); ++cy)
				{
					const Value Bv = Grid::Cell(blobs(), cx, cy);
					if (Bv && Bv["is_fence"]) Grid::SetCell(new_cave, cx, cy, {});
				}
		return new_cave;
	};

	auto apply_walk_chunks = [&](Table* map) {
		for (const auto& [_, rect] : Pairs("scripts/cave.lua:870", T(area["walk_rects"])))
		{
			const double cx1 = N(rect["cx1"]), cy1 = N(rect["cy1"]), cx2 = N(rect["cx2"]), cy2 = N(rect["cy2"]);
			if (rect["walk_shrinkage"] == Value(2)) Grid::Fill(map, cx1 + 1, cy1 + 1, cx2 - 1, cy2 - 1, 1);
			else Grid::Fill(map, cx1, cy1, cx2, cy2, 1);
		}
	};

	auto compute_floor_sinks = [&](Table* SINK1, Table* SINK2, Table* AREA) {
		const Value mode = area["liquid_mode"];
		if (Is(mode, "some") && Odds(c, 15))
		{
			SINK1->Set("floor_dz", -12);
			SINK1->Set("is_liquid", B(true));
			SINK2->Set("floor_dz", -4);
			SINK2->Set("floor_mat", AREA->Get("floor_mat"));
			return;
		}
		if (Is(mode, "heaps") && !liquid["damage"] && Odds(c, 25))
		{
			AREA->Set("is_liquid", B(true));
			SINK1->Set("is_liquid", B(true));
			SINK2->Set("is_liquid", B(true));
			SINK1->Set("floor_dz", 0);
			SINK2->Set("floor_dz", 0);
			if (Odds(c, 30))
			{
				SINK2->Set("is_liquid", {});
				SINK2->Set("floor_mat", Need(R["floor_mat"]));
				SINK2->Set("floor_dz", 8);
			}
			return;
		}
		SINK1->Set("floor_dz", -8);
		SINK1->Set("floor_mat", Need(R["alt_floor_mat"]));
		if (Is(mode, "heaps")) SINK1->Set("is_liquid", B(true));
		if (Is(mode, "none") && Odds(c, 50))
		{
			SINK2->Set("floor_dz", SINK1->Get("floor_dz"));
			SINK2->Set("floor_mat", SINK1->Get("floor_mat"));
			return;
		}
		SINK2->Set("floor_dz", -16);
		SINK2->Set("floor_mat", AREA->Get("floor_mat"));
		if (!Is(mode, "none")) SINK2->Set("is_liquid", B(true));
		if (SINK1->Get("is_liquid") && SINK2->Get("is_liquid"))
		{
			SINK1->Set("floor_dz", -12);
			SINK2->Set("floor_dz", SINK1->Get("floor_dz"));
		}
	};

	auto compute_ceiling_sinks = [&](Table* SINK1, Table* SINK2) {
		const double bump1 = N(Pick(c, c.List({ 48, 64, 80, 96 })));
		const double bump2 = N(Pick(c, c.List({ 48, 64, 80, 96 })));
		SINK1->Set("ceil_dz", bump1);
		SINK2->Set("ceil_dz", bump1 + bump2);
		SINK1->Set("ceil_mat", Need(R["alt_ceil_mat"]));
		SINK2->Set("ceil_mat", Need(R["ceil_mat"]));
		if (Odds(c, 10))
		{
			const Value m1 = SINK1->Get("ceil_mat");
			SINK1->Set("ceil_mat", SINK2->Get("ceil_mat"));
			SINK2->Set("ceil_mat", m1);
		}
		if (Is(area["sky_mode"], "heaps")) SINK1->Set("is_sky", B(true));
		if (!Is(area["sky_mode"], "none")) SINK2->Set("is_sky", B(true));
	};

	auto make_walkway = [&]() {
		Table* AREA = c.New();
		AREA->Set("neighbors", c.New());
		AREA->Set("children", c.New());
		AREA->Set("floor_mat", R["floor_mat"]);
		AREA->Set("ceil_mat", R["ceil_mat"]);
		Need(AREA->Get("floor_mat"));
		Need(AREA->Get("ceil_mat"));
		T(area["walk_floors"])->Insert(AREA);
		install_blob(AREA, cave, -1, false);

		Table* SINK1 = c.New();
		SINK1->Set("parent", AREA);
		Table* SINK2 = c.New();
		SINK2->Set("parent", AREA);
		compute_floor_sinks(SINK1, SINK2, AREA);
		compute_ceiling_sinks(SINK1, SINK2);

		T(R)->Set("mon_tele_floor", AREA->Get("floor_mat"));
		a->Set("floor_mat", AREA->Get("floor_mat"));
		a->Set("ceil_mat", AREA->Get("ceil_mat"));

		Table* walk_way = copy_cave_without_fences();
		apply_walk_chunks(walk_way);
		Grid::Negate(walk_way);
		Grid::Shrink8(c, walk_way, true);
		Grid::RemoveDots(walk_way);
		install_blob(SINK1, walk_way, 1, true);
		T(AREA->Get("children"))->Insert(SINK1);

		Grid::Shrink8(c, walk_way, true);
		Grid::RemoveDots(walk_way);
		install_blob(SINK2, walk_way, 1, true);
		T(AREA->Get("children"))->Insert(SINK2);
	};

	auto add_group_to_map = [&](const Value& G) {
		for (double x = N(G["cx1"]); x <= N(G["cx2"]); ++x)
			for (double y = N(G["cy1"]); y <= N(G["cy2"]); ++y) Grid::SetCell(group_map, x, y, G);
	};
	auto remove_group_from_map = [&](const Value& G) {
		for (double x = N(G["cx1"]); x <= N(G["cx2"]); ++x)
			for (double y = N(G["cy1"]); y <= N(G["cy2"]); ++y) Grid::SetCell(group_map, x, y, {});
	};
	auto create_group_map = [&]() {
		group_map = Grid::BlankCopy(c, cave);
		for (const auto& [_, WC] : Pairs("scripts/cave.lua:1064", T(area["walk_rects"]))) add_group_to_map(WC);
	};

	auto grow_step_areas = [&]() {
		struct Pos
		{
			double x, y;
			Value prev;
		};
		std::vector<Pos> pos_list;
		pos_list.push_back({ N(area["walk_rects"][1]["cx1"]), N(area["walk_rects"][1]["cy1"]), {} });

		Table* free = copy_cave_without_fences();
		Table* step = nullptr;
		double size = 0;
		const double fw = N(free->Get("w")), fh = N(free->Get("h"));
		double cx1 = 0, cy1 = 0, cx2 = 0, cy2 = 0;
		std::vector<Value> touched_groups;

		a->Set("floor_mat", area["room"]["floor_mat"]);
		a->Set("ceil_mat", area["room"]["ceil_mat"]);

		for (double fx = 1; fx <= fw; ++fx)
			for (double fy = 1; fy <= fh; ++fy)
				if (N(Or(Grid::Cell(free, fx, fy), 0)) < 0) Grid::SetCell(free, fx, fy, 0);

		auto cell_is = [](Table* g, double x, double y, double v) { return Grid::Cell(g, x, y) == Value(v); };

		auto touch_a_group = [&](const Value& G) {
			remove_group_from_map(G);
			touched_groups.push_back(G);
			for (double x = N(G["cx1"]); x <= N(G["cx2"]); ++x)
				for (double y = N(G["cy1"]); y <= N(G["cy2"]); ++y)
				{
					Grid::SetCell(step, x, y, 1);
					Grid::SetCell(free, x, y, 1);
					size = size + 1;
				}
			cx1 = std::min(cx1, N(G["cx1"]));
			cy1 = std::min(cy1, N(G["cy1"]));
			cx2 = std::max(cx2, N(G["cx2"]));
			cy2 = std::max(cy2, N(G["cy2"]));
		};

		auto grow_add = [&](double x, double y) {
			Grid::SetCell(step, x, y, 1);
			Grid::SetCell(free, x, y, 1);
			size = size + 1;
			if (x < cx1) cx1 = x;
			if (x > cx2) cx2 = x;
			if (y < cy1) cy1 = y;
			if (y > cy2) cy2 = y;
			const Value G = Grid::Cell(group_map, x, y);
			if (G) touch_a_group(G);
		};

		auto grow_horiz = [&](double y, double prob) {
			const double x1 = cx1, x2 = cx2;
			for (double x = x1; x <= x2; ++x)
				if (x > 1 && cell_is(step, x, y, 1) && cell_is(step, x - 1, y, 0) && cell_is(free, x - 1, y, 0) && Odds(c, prob))
					grow_add(x - 1, y);
			const double x3 = cx2, x4 = cx1;
			for (double x = x3; x >= x4; --x)
				if (x < fw && cell_is(step, x, y, 1) && cell_is(step, x + 1, y, 0) && cell_is(free, x + 1, y, 0) && Odds(c, prob))
					grow_add(x + 1, y);
		};

		auto grow_vert = [&](double x, double prob) {
			const double y1 = cy1, y2 = cy2;
			for (double y = y1; y <= y2; ++y)
				if (y > 1 && cell_is(step, x, y, 1) && cell_is(step, x, y - 1, 0) && cell_is(free, x, y - 1, 0) && Odds(c, prob))
					grow_add(x, y - 1);
			const double y3 = cy2, y4 = cy1;
			for (double y = y3; y >= y4; --y)
				if (y < fh && cell_is(step, x, y, 1) && cell_is(step, x, y + 1, 0) && cell_is(free, x, y + 1, 0) && Odds(c, prob))
					grow_add(x, y + 1);
		};

		auto grow_it = [&](double prob) {
			const double y1 = cy1, y2 = cy2;
			for (double y = y1; y <= y2; ++y) grow_horiz(y, prob);
			const double x1 = cx1, x2 = cx2;
			for (double x = x1; x <= x2; ++x) grow_vert(x, prob);
		};

		auto grow_an_area = [&](double cx, double cy, Value prev_B) {
			step = Grid::BlankCopy(c, free);
			Grid::SetAll(step, 0);
			size = 0;
			touched_groups.clear();
			cx1 = cx;
			cx2 = cx;
			cy1 = cy;
			cy2 = cy;
			grow_add(cx, cy);
			const double count = N(Pick(c, c.List({ 1, 2, 3 })));
			grow_it(100);
			for (double loop = 1; loop <= count; ++loop) grow_it(50);
			if (size < 4 || !touched_groups.empty())
			{
				grow_it(100);
				grow_it(40);
			}

			Table* AREA = c.New();
			AREA->Set("neighbors", c.New());
			AREA->Set("floor_mat", area["room"]["floor_mat"]);
			AREA->Set("ceil_mat", area["room"]["ceil_mat"]);
			T(area["walk_floors"])->Insert(AREA);
			install_blob(AREA, step, 1, false);
			prev_B = AREA;

			// cave.lua:1248 iterates a plain sequence
			for (const Value& G : touched_groups)
			{
				T(G)->Set("area", prev_B);
				T(prev_B)->Set("goal_type", G["portal"] ? "portal" : "important");
			}

			for (double x = cx1; x <= cx2; ++x)
				for (double y = cy1; y <= cy2; ++y)
				{
					if (!cell_is(step, x, y, 1)) continue;
					for (int dir = 2; dir <= 8; dir += 2)
					{
						const auto [nx, ny] = Geom::Nudge(x, y, dir, 1);
						if (Grid::Valid(free, nx, ny) && cell_is(free, nx, ny, 0)) pos_list.push_back({ nx, ny, prev_B });
					}
				}
		};

		while (!pos_list.empty())
		{
			const size_t index = size_t(Irange(c, 1, double(pos_list.size())));
			const Pos pos = pos_list[index - 1];
			pos_list.erase(pos_list.begin() + std::ptrdiff_t(index - 1));
			if (!cell_is(free, pos.x, pos.y, 0)) continue;
			grow_an_area(pos.x, pos.y, pos.prev);
		}
	};

	auto determine_touching_areas = [&]() {
		for (double x = 1; x <= cw(); ++x)
			for (double y = 1; y <= ch(); ++y)
			{
				const Value B1 = Grid::Cell(blobs(), x, y);
				if (!(B1 && B1["neighbors"])) continue;
				for (int dir = 2; dir <= 4; dir += 2)
				{
					const auto [nx, ny] = Geom::Nudge(x, y, dir, 1);
					if (!Grid::Valid(cave, nx, ny)) continue;
					const Value B2 = Grid::Cell(blobs(), nx, ny);
					if (!(B2 && B2["neighbors"])) continue;
					if (Ne(B2, B1))
					{
						AddUnique(T(B1["neighbors"]), B2);
						AddUnique(T(B2["neighbors"]), B1);
					}
				}
			}
		if (T(area["walk_floors"])->Length() > 1)
			for (const auto& [_, Bv] : Pairs("scripts/cave.lua:1322", T(area["walk_floors"])))
				if (Empty(T(Bv["neighbors"]))) throw std::runtime_error("assertion failed: not table.empty(B.neighbors)");
	};

	auto set_walls = [&]() {
		Table* wall = c.New();
		wall->Set("is_wall", B(true));
		wall->Set("wall_mat", Need(area["room"]["main_tex"]));
		a->Set("wall_blob", wall);
		for (double x = 1; x <= cw(); ++x)
			for (double y = 1; y <= ch(); ++y)
				if (N(Or(Grid::Cell(cave, x, y), 0)) > 0) Grid::SetCell(blobs(), x, y, wall);
	};

	if (Is(area["step_mode"], "walkway")) make_walkway();
	else
	{
		create_group_map();
		grow_step_areas();
	}
	determine_touching_areas();
	if (!is_lake) set_walls();
}

// cave.lua:1379
void Cave_bunch_areas(Context& c, const Value& R, const std::string& mode, Table* LEVEL)
{
	const Value area = R["cave_area"];
	Table* walk_floors = T(area["walk_floors"]);

	auto setup = [&]() {
		for (const auto& [_, Bv] : Pairs("scripts/cave.lua:1389", walk_floors))
			if (Bv["goal_type"]) T(Bv)->Set("near_bunch", 0);
	};

	auto pick_start_area = [&]() -> Value {
		Table* poss = c.New();
		for (const auto& [_, Bv] : Pairs("scripts/cave.lua:1398", walk_floors))
			if (!Bv["near_bunch"]) poss->Insert(Bv);
		if (Empty(poss)) return {};
		return Pick(c, poss);
	};

	auto touches_the_list = [&](const Value& Nv, Table* list, const Value& except) {
		for (const auto& [_, N2] : Pairs("scripts/cave.lua:1411", T(Nv["neighbors"])))
			if (list->Get(N2) && Ne(N2, except)) return true;
		return false;
	};

	auto grow_bunch = [&](Table* list) {
		Table* poss = c.New();
		for (const auto& [Bv, _] : Pairs("scripts/cave.lua:1424", list))
			for (const auto& [_2, Nv] : Pairs("scripts/cave.lua:1425", T(Bv["neighbors"])))
			{
				if (list->Get(Nv)) continue;
				if (Nv["near_bunch"]) continue;
				if (touches_the_list(Nv, list, Bv)) continue;
				poss->Insert(Nv);
			}
		if (Empty(poss)) return false;
		list->Set(Pick(c, poss), 1);
		return true;
	};

	auto install_bunch = [&](Table* list) {
		Value head_B;
		for (const auto& [Bv, _] : Pairs("scripts/cave.lua:1449", list))
		{
			if (!head_B) head_B = Bv;
			if (mode == "sky")
			{
				T(Bv)->Set("sky_bunch", head_B);
				T(Bv)->Set("is_sky", B(true));
			}
			if (mode == "liquid")
			{
				T(Bv)->Set("liquid_bunch", head_B);
				T(Bv)->Set("is_liquid", B(true));
			}
			T(Bv)->Set("near_bunch", 0);
			for (const auto& [_2, Nv] : Pairs("scripts/cave.lua:1457", T(Bv["neighbors"])))
				if (!Nv["near_bunch"] || N(Nv["near_bunch"]) > 1) T(Nv)->Set("near_bunch", 1);
		}
		if (mode == "liquid" && Get(LEVEL, "liquid")["damage"]) T(R)->Set("hazard_health", N(R["hazard_health"]) + 20);
	};

	auto clear = [&]() {
		for (const auto& [_, Bv] : Pairs("scripts/cave.lua:1472", walk_floors)) T(Bv)->Set("near_bunch", {});
	};

	if (Is(area["step_mode"], "walkway")) return;
	if (Is(area["liquid_mode"], "lake")) return;
	if (mode == "sky" && !Is(area["sky_mode"], "some")) return;
	if (mode == "liquid" && !Is(area["liquid_mode"], "some")) return;

	setup();
	const double try_count = Int(double(walk_floors->Length()) / N(Sel(c, 50, 8, 14)));
	for (double i = 1; i <= try_count; ++i)
	{
		const Value B1 = pick_start_area();
		if (!B1) break;
		Table* list = c.New();
		list->Set(B1, 1);
		while (grow_bunch(list) && Odds(c, 64))
		{
		}
		if (Size(list) >= 2) install_bunch(list);
	}
	clear();
}

// cave.lua:1568
void Cave_floor_heights(Context& c, const Value& R, const Value& entry_h_v)
{
	Need(entry_h_v);
	const double entry_h = N(entry_h_v);
	const Value area = R["cave_area"];
	Table* a = T(area);
	Table* walk_floors = T(area["walk_floors"]);

	double z_change_prob = N(Sel(c, 15, 40, 10));
	if (Is(area["step_mode"], "up") || Is(area["step_mode"], "down")) z_change_prob = 0;

	auto blobify = [&]() {
		Table* src = Grid::Copy(c, T(area["walk_map"]));
		for (double x = 1; x <= N(area["cw"]); ++x)
			for (double y = 1; y <= N(area["ch"]); ++y)
				if (Grid::Cell(src, x, y)) Grid::SetCell(src, x, y, 1);
		// v20: blob_map is a global here
		Table* blob_map = Grid::CreateBlobs(c, src, 4, 3);
		c.SetGlobal("blob_map", blob_map);
		Grid::WalkifyBlobs(blob_map, T(area["walk_rects"]));
		Grid::ExtentOfBlobs(blob_map);
		Grid::NeighborsOfBlobs(c, blob_map);
		Grid::DumpBlobs(blob_map);
	};

	auto floor_for_river = [&](const Value& bunch_B, double h) {
		if (bunch_B["floor_h"]) throw std::runtime_error("assertion failed: not bunch_B.floor_h");
		const double diff_h = 16;
		for (const auto& [_, Bv] : Pairs("scripts/cave.lua:1615", walk_floors))
		{
			if (Ne(Bv["liquid_bunch"], bunch_B)) continue;
			for (const auto& [_2, Nv] : Pairs("scripts/cave.lua:1618", T(Bv["neighbors"])))
			{
				if (Nv["liquid_bunch"]) continue;
				if (Nv["floor_h"]) h = std::min(h, N(Nv["floor_h"]) - diff_h);
			}
		}
		for (const auto& [_, Bv] : Pairs("scripts/cave.lua:1629", walk_floors))
			if (Bv["liquid_bunch"] == bunch_B) T(Bv)->Set("floor_h", h);
		return h;
	};

	auto spread_river_banks = [&](const Value& bunch_B, double h) {
		for (const auto& [_, Bv] : Pairs("scripts/cave.lua:1643", walk_floors))
		{
			if (Ne(Bv["liquid_bunch"], bunch_B)) continue;
			for (const auto& [_2, Nv] : Pairs("scripts/cave.lua:1646", T(Bv["neighbors"])))
			{
				if (Nv["liquid_bunch"]) continue;
				if (!Nv["floor_h"]) T(Nv)->Set("floor_h", h + N(Pick(c, c.List({ 8, 16, 24 }))));
			}
		}
	};

	std::function<void(const Value&, double, double)> visit_area = [&](const Value& Bv, double z_dir, double h) {
		if (Bv["visited"]) throw std::runtime_error("assertion failed: not B.visited");
		T(Bv)->Set("visited", B(true));
		if (Odds(c, z_change_prob)) z_dir = -z_dir;

		if (Bv["floor_h"]) h = N(Bv["floor_h"]);
		else if (Bv["liquid_bunch"]) h = floor_for_river(Bv["liquid_bunch"], h);
		else T(Bv)->Set("floor_h", h);

		if (Bv["liquid_bunch"]) spread_river_banks(Bv["liquid_bunch"], h);

		if (Bv["goal_type"]) T(Bv)->Set("ceil_h", h + 192);
		else T(Bv)->Set("ceil_h", h + N(R["walkway_height"]));

		Shuffle(c, T(Bv["neighbors"]));
		for (const auto& [_, Nv] : Pairs("scripts/cave.lua:1701", T(Bv["neighbors"])))
			if (!Nv["visited"])
			{
				const double new_h = h + z_dir * N(Sel(c, 35, 8, 16));
				visit_area(Nv, z_dir, new_h);
			}
	};

	auto find_entry_area = [&]() -> Value {
		const Value e_blob = area["entry_walk"];
		for (const auto& [_, WF] : Pairs("scripts/cave.lua:1718", walk_floors))
			T(WF)->Set("dist_to_entry", Geom::BoxDist(N(e_blob["cx1"]), N(e_blob["cy1"]), N(e_blob["cx2"]), N(e_blob["cy2"]),
				N(WF["cx1"]), N(WF["cy1"]), N(WF["cx2"]), N(WF["cy2"])));
		for (const auto& [_, WF] : Pairs("scripts/cave.lua:1733", walk_floors))
			if (N(WF["dist_to_entry"]) == 0) return WF;
		throw std::runtime_error("No entry walk floor found!!! Life is meaningless meow\nEverything is terrible and food doesn't taste the same and the bottle is running low on pills");
	};

	double z_dir;
	if (Is(area["step_mode"], "up")) z_dir = 1;
	else if (Is(area["step_mode"], "down")) z_dir = -1;
	else z_dir = N(Sel(c, 37, 1, -1));

	a->Set("floor_h", entry_h);
	a->Set("ceil_h", entry_h + N(R["walkway_height"]));

	const Value entry_area = Need(find_entry_area());
	blobify();
	visit_area(entry_area, z_dir, entry_h);

	// update_min_max_floor
	T(R)->Set("floor_min_h", entry_h);
	T(R)->Set("floor_max_h", entry_h);
	for (const auto& [_, Bv] : Pairs("scripts/cave.lua:1778", walk_floors))
	{
		T(R)->Set("floor_min_h", std::min(N(R["floor_min_h"]), N(Bv["floor_h"])));
		T(R)->Set("floor_max_h", std::max(N(R["floor_max_h"]), N(Bv["floor_h"])));
	}

	// update_walk_ways
	for (const auto& [_, Bv] : Pairs("scripts/cave.lua:1786", walk_floors))
	{
		if (!Bv["children"]) continue;
		for (const auto& [_2, SINK] : Pairs("scripts/cave.lua:1789", T(Bv["children"])))
		{
			T(SINK)->Set("floor_h", N(Bv["floor_h"]) + N(SINK["floor_dz"]));
			if (Bv["ceil_h"]) T(SINK)->Set("ceil_h", N(Bv["ceil_h"]) + N(SINK["ceil_dz"]));
		}
	}

	// update_fences
	if (Is(area["liquid_mode"], "lake")) throw NotPorted("cave lake mode");
	if (Is(area["sky_mode"], "low_wall"))
	{
		T(area["wall_blob"])->Set("floor_h", N(R["floor_max_h"]) + 80);
		T(R)->Set("cave_fence_z", area["wall_blob"]["floor_h"]);
	}

	// update_lakes
	if (area["lakes"]) throw NotPorted("cave lakes");

	// update_sky_bunches
	for (const auto& [_, Bv] : Pairs("scripts/cave.lua:1868", walk_floors))
		if (Bv["sky_bunch"] == Bv)
		{
			double h = N(Or(Bv["ceil_h"], 0));
			for (const auto& [_2, B2] : Pairs("scripts/cave.lua:1843", walk_floors))
			{
				if (Ne(B2["sky_bunch"], Bv)) continue;
				for (const auto& [_3, Nv] : Pairs("scripts/cave.lua:1846", T(B2["neighbors"])))
				{
					if (Nv["sky_bunch"]) continue;
					if (Nv["ceil_h"]) h = std::max(h, N(Nv["ceil_h"]));
				}
			}
			h = h + N(Pick(c, c.List({ 32, 48, 64, 96 })));
			for (const auto& [_2, B2] : Pairs("scripts/cave.lua:1859", walk_floors))
				if (B2["sky_bunch"] == Bv) T(B2)->Set("ceil_h", h);
		}

	// temp_chunk_crud
	for (const auto& [_, chunk] : Pairs("scripts/cave.lua:1877", T(R["floor_chunks"])))
		if (Is(chunk["content"], "MON_TELEPORT"))
		{
			T(chunk)->Set("floor_h", entry_h);
			T(chunk)->Set("floor_mat", R["mon_tele_floor"]);
		}
}

// cave.lua:2515
void Cave_decorations(Context& c, const Value& R)
{
	const Value area = R["cave_area"];
	Table* cave = T(area["cave_map"]);
	Table* blobs = T(area["blobs"]);

	auto block_is_bounded = [&](double x, double y, const Value& Bv, int dir) {
		const auto [nx, ny] = Geom::Nudge(x, y, dir, 1);
		if (!Grid::Valid(cave, nx, ny)) return true;
		const Value Nv = Grid::Cell(blobs, nx, ny);
		if (!(Nv && Nv["floor_h"])) return true;
		if (Nv["is_wall"] || Nv["is_fence"] || Nv["is_liquid"]) return true;
		if (std::fabs(N(Nv["floor_h"]) - N(Bv["floor_h"])) > 16) return true;
		return false;
	};

	auto usable_corner = [&](double x, double y) {
		const Value Bv = Grid::Cell(blobs, x, y);
		if (!(Bv && Bv["floor_h"])) return false;
		std::string nb_str;
		for (int dir = 1; dir <= 9; ++dir) nb_str += block_is_bounded(x, y, Bv, dir) ? '1' : '0';
		return MatchMask(nb_str, "11.100.00") || MatchMask(nb_str, ".1100100.") || MatchMask(nb_str, ".0010011.") ||
			MatchMask(nb_str, "00.001.11");
	};

	if (Is(area["torch_mode"], "none")) return;

	// place_torches_in_corners
	const Value tab = Or(R["theme"]["torches"], c.Global("THEME")["cave_torches"]);
	if (!tab) return;
	const Value torch_ent = KeyByProbs(c, T(tab));

	Table* locs = c.New();
	for (double x = 2; x <= N(area["cw"]) - 1; ++x)
		for (double y = 2; y <= N(area["ch"]) - 1; ++y)
			if (usable_corner(x, y))
			{
				Table* loc = c.New();
				loc->Set("cx", x);
				loc->Set("cy", y);
				locs->Insert(loc);
			}
	Shuffle(c, locs);

	const double perc = Is(area["torch_mode"], "few") ? 5 : 12;
	double quota = double(locs->Length()) * perc / 100;
	quota = quota * Range(c, 0.8, 1.2);
	quota = Int(quota + c.Random());
	if (!Is(area["torch_mode"], "few") && Odds(c, 1)) quota = double(locs->Length()) / 2;

	while (quota > 0)
	{
		if (Empty(locs)) break;
		const Value loc = locs->Remove(1);
		if (loc["dead"]) continue;

		const double x = N(loc["cx"]), y = N(loc["cy"]);
		const Value Bv = Grid::Cell(blobs, x, y);
		if (!(Bv && Bv["floor_h"])) throw std::runtime_error("assertion failed: B and B.floor_h");
		const double mx = N(area["base_x"]) + (x - 1) * 64 + 32;
		const double my = N(area["base_y"]) + (y - 1) * 64 + 32;
		Trans_entity(c, torch_ent, mx, my, N(Bv["floor_h"]), {});
		Room_add_solid_ent(c, R, torch_ent, mx, my, N(Bv["floor_h"]));
		Table* light = c.New();
		light->Set("x", mx);
		light->Set("y", my);
		light->Set("z", N(Bv["floor_h"]) + 64);
		T(area["cave_lights"])->Insert(light);

		// cave.lua:2592 iterates a plain sequence
		for (size_t i = 1; i <= locs->Length(); ++i)
		{
			const Value other = locs->Get(double(i));
			if (std::fabs(N(other["cx"]) - x) <= 2 && std::fabs(N(other["cy"]) - y) <= 2) T(other)->Set("dead", B(true));
		}
		quota = quota - 1;
	}
}

// cave.lua:2767
void Cave_build_a_cave(Context& c, const Value& R, const Value& entry_h, const Value& SEEDS, Table* LEVEL)
{
	const Value area = Cave_find_area_for_room(R);
	T(R)->Set("cave_area", area);
	Cave_setup_stuff(c, area, SEEDS);
	Cave_collect_walk_rects(c, R, area);
	Cave_decide_properties(c, R, area, LEVEL);
	Cave_map_usable_area(area);
	Cave_generate_cave(c, R, area, SEEDS);
	// Cave_lake_fences and Cave_fill_lakes only act in lake mode, which
	// Cave_decide_properties never selects (Cave_generate_cave rejects it).
	Cave_create_areas(c, R, area, LEVEL);
	Cave_bunch_areas(c, R, "liquid", LEVEL);
	Cave_bunch_areas(c, R, "sky", LEVEL);
	Cave_floor_heights(c, R, entry_h);
	// Cave_make_waterfalls: lake mode only
	Cave_decorations(c, R);

	for (const auto& [_, WC] : Pairs("scripts/cave.lua:2798", T(area["walk_rects"])))
	{
		const Value blob = Need(Grid::Cell(T(area["blobs"]), N(WC["cx1"]), N(WC["cy1"])));
		if (Is(WC["kind"], "conn") && !Is(WC["conn"]["kind"], "teleporter"))
			T(WC["conn"])->Set("conn_h", Need(blob["floor_h"]));
		if (WC["chunk"])
		{
			Table* chunk = T(WC["chunk"]);
			chunk->Set("floor_h", Need(blob["floor_h"]));
			chunk->Set("ceil_h", Need(blob["ceil_h"]));
			chunk->Set("floor_mat", Need(Or(blob["floor_mat"], area["room"]["floor_mat"])));
			for (double x = N(chunk->Get("sx1")); x <= N(chunk->Get("sx2")); ++x)
				for (double y = N(chunk->Get("sy1")); y <= N(chunk->Get("sy2")); ++y)
				{
					Table* S = T(SeedAt(SEEDS, x, y));
					S->Set("floor_h", chunk->Get("floor_h"));
					S->Set("ceil_h", chunk->Get("ceil_h"));
					S->Set("floor_mat", chunk->Get("floor_mat"));
				}
		}
	}
}
}
