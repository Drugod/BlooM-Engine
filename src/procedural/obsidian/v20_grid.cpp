// SPDX-License-Identifier: GPL-3.0-or-later
// Port of Obsidian v20 (cdb1b64d) scripts/automata.lua GRID_CLASS.
// Copyright (C) 2009-2017 Andrew Apted, 2018-2022 MsrSgtShooterPerson and the
// Obsidian team. GPL-2.0-or-later, used under the GPLv3 option.
#include "v20_grid.h"

#include "v20_geom.h"
#include "v20_level.h"

#include <algorithm>
#include <cmath>
#include <map>
#include <set>
#include <vector>

namespace BloomProc::Obsidian::V20::Grid
{
using namespace Lua;

namespace
{
double W(const Table* g) { return N(g->Get("w")); }
double H(const Table* g) { return N(g->Get("h")); }
Table* Column(const Table* g, double x) { return T(g->Get(x)); }
Table* Regions(const Table* g) { return T(g->Get("regions")); }
void Assert(bool ok, const char* what)
{
	if (!ok) throw std::runtime_error(what);
}
}

Table* Array2D(Context& c, double w, double h)
{
	Table* array = c.New();
	array->Set("w", w);
	array->Set("h", h);
	for (double x = 1; x <= w; ++x) array->Set(x, c.New());
	return array;
}

// automata.lua:57
Table* New(Context& c, double w, double h)
{
	Table* grid = Array2D(c, w, h);
	SetClass(c, grid, c.Global("GRID_CLASS"));
	return grid;
}

Table* BlankCopy(Context& c, Table* grid) { return New(c, W(grid), H(grid)); }

bool Valid(const Table* grid, double x, double y) { return 1 <= x && x <= W(grid) && 1 <= y && y <= H(grid); }

Value Cell(const Table* grid, double x, double y)
{
	const Value col = grid->Get(x);
	return col.IsTable() ? T(col)->Get(y) : Value{};
}

void SetCell(Table* grid, double x, double y, const Value& value) { Column(grid, x)->Set(y, value); }

// automata.lua:86
void Fill(Table* grid, double cx1, double cy1, double cx2, double cy2, const Value& value)
{
	for (double x = cx1; x <= cx2; ++x)
		for (double y = cy1; y <= cy2; ++y) SetCell(grid, x, y, value);
}

// automata.lua:118
Table* Copy(Context& c, Table* grid)
{
	Table* newbie = BlankCopy(c, grid);
	for (double x = 1; x <= W(grid); ++x)
		for (double y = 1; y <= H(grid); ++y) SetCell(newbie, x, y, Cell(grid, x, y));
	return newbie;
}

// automata.lua:400
void FloodFill(Context& c, Table* grid)
{
	const double w = W(grid), h = H(grid);
	Table* flood = Array2D(c, w, h);
	double cur_solid = 1, cur_empty = -1;
	std::vector<std::pair<double, double>> next_points;

	auto flood_point = [&](double x, double y) {
		const Value A = Cell(flood, x, y);
		Assert(A.Truthy(), "assertion failed: A");
		const double a = N(A);
		for (int dir = 2; dir <= 8; dir += 2)
		{
			const auto [nx, ny] = Geom::Nudge(x, y, dir, 1);
			if (nx >= 1 && nx <= w && ny >= 1 && ny <= h)
			{
				const Value Bv = Cell(flood, nx, ny);
				if (Bv && ((a > 0 && a < N(Bv)) || (a < 0 && a > N(Bv))))
				{
					SetCell(flood, nx, ny, a);
					next_points.emplace_back(nx, ny);
				}
			}
		}
	};

	for (double x = 1; x <= w; ++x)
		for (double y = 1; y <= h; ++y)
		{
			const Value v = Cell(grid, x, y);
			if (!v) continue;
			if (N(v) < 0) SetCell(flood, x, y, cur_empty--);
			else SetCell(flood, x, y, cur_solid++);
		}

	for (double x = 1; x <= w; ++x)
		for (double y = 1; y <= h; ++y)
			if (Cell(flood, x, y)) flood_point(x, y);

	// automata.lua:497 iterates a plain sequence
	while (!next_points.empty())
	{
		const auto np_list = std::move(next_points);
		next_points.clear();
		for (const auto& [px, py] : np_list) flood_point(px, py);
	}

	Table* regions = c.New();
	grid->Set("regions", regions);
	for (double x = 1; x <= w; ++x)
		for (double y = 1; y <= h; ++y)
		{
			const Value id = Cell(flood, x, y);
			if (!id) continue;
			Assert(N(id) != 0, "assertion failed: id ~= 0");
			Value REG = regions->Get(id);
			if (!REG)
			{
				Table* r = c.New();
				r->Set("id", id);
				r->Set("cx1", x);
				r->Set("cy1", y);
				r->Set("cx2", x);
				r->Set("cy2", y);
				r->Set("size", 0);
				regions->Set(id, r);
				REG = r;
			}
			Table* r = T(REG);
			if (x < N(r->Get("cx1"))) r->Set("cx1", x);
			if (y < N(r->Get("cy1"))) r->Set("cy1", y);
			if (x > N(r->Get("cx2"))) r->Set("cx2", x);
			if (y > N(r->Get("cy2"))) r->Set("cy2", y);
			r->Set("size", N(r->Get("size")) + 1);
		}
	grid->Set("flood", flood);
}

// automata.lua:1060
Table* CreateBlobs(Context& c, Table* grid, int step_x, int step_y)
{
	Table* result = BlankCopy(c, grid);
	Table* regions = c.New();
	result->Set("regions", regions);

	const double w = W(grid), h = H(grid);
	double total_blobs = 0;
	std::map<double, int> grow_dirs;

	auto is_usable = [&](double cx, double cy) {
		if (cx < 1 || cx > w) return false;
		if (cy < 1 || cy > h) return false;
		const Value v = Cell(grid, cx, cy);
		if (v.IsNil()) return false;
		return N(v) > 0;
	};
	auto is_free = [&](double cx, double cy) {
		if (!is_usable(cx, cy)) return false;
		if (Cell(result, cx, cy)) return false;
		return true;
	};
	auto neighbor_blob = [&](double cx, double cy, int dir) -> Value {
		const auto [nx, ny] = Geom::Nudge(cx, cy, dir, 1);
		if (!is_usable(nx, ny)) return {};
		return Cell(result, nx, ny);
	};
	auto set_cell = [&](double cx, double cy, double id) {
		Assert(is_free(cx, cy), "assertion failed: is_free(cx, cy)");
		SetCell(result, cx, cy, id);
		Value reg = regions->Get(id);
		if (!reg)
		{
			Table* r = c.New();
			r->Set("id", id);
			r->Set("size", 0);
			regions->Set(id, r);
			reg = r;
		}
		T(reg)->Set("size", N(reg["size"]) + 1);
	};
	auto try_set_cell = [&](double cx, double cy, double id) {
		if (is_free(cx, cy)) set_cell(cx, cy, id);
	};

	auto spawn_blobs = [&]() {
		for (double cx = 1; cx <= w; cx += step_x)
			for (double cy = 1; cy <= h; cy += step_y)
			{
				if (Odds(c, 5)) continue;
				const double dx = Irange(c, 0, step_x - 1);
				const double dy = Irange(c, 0, step_y - 1);
				if (!is_free(cx + dx, cy + dy)) continue;
				total_blobs = total_blobs + 1;
				set_cell(cx + dx, cy + dy, total_blobs);
			}
		if (total_blobs > 0) return;
		for (double cx = 1; cx <= w; cx += step_x)
			for (double cy = 1; cy <= h; cy += step_y)
				if (is_free(cx, cy))
				{
					total_blobs = total_blobs + 1;
					set_cell(cx, cy, total_blobs);
					return;
				}
		throw std::runtime_error("create_blobs: no usable cells");
	};

	auto growth_spurt_one = [&]() {
		for (double cx = 1; cx <= w; ++cx)
			for (double cy = 1; cy <= h; ++cy)
			{
				const Value idv = Cell(result, cx, cy);
				if (!idv) continue;
				const double id = N(idv);
				if (N(regions->Get(id)["size"]) >= 2) continue;
				if (Odds(c, 15))
				{
					const double dx = N(Sel(c, 50, -1, 1));
					const double dy = N(Sel(c, 50, -1, 1));
					try_set_cell(cx + dx, cy, id);
					try_set_cell(cx, cy + dy, id);
					try_set_cell(cx + dx, cy + dy, id);
					continue;
				}
				const double x_dir = Irange(c, -2, 2);
				const double y_dir = Irange(c, -2, 2);
				if (x_dir <= 1) try_set_cell(cx - 1, cy, id);
				if (x_dir >= -1) try_set_cell(cx + 1, cy, id);
				if (y_dir <= 1) try_set_cell(cx, cy - 1, id);
				if (y_dir >= -1) try_set_cell(cx, cy + 1, id);
			}
	};

	auto try_grow_at_cell = [&](double cx, double cy, int dir) {
		if (!is_free(cx, cy)) return;
		const Value id = neighbor_blob(cx, cy, dir);
		if (!id) return;
		const auto it = grow_dirs.find(N(id));
		if (it == grow_dirs.end() || it->second != dir) return;
		if (Odds(c, 15)) return;
		set_cell(cx, cy, N(id));
	};

	auto directional_pass = [&](int dir) {
		if (dir == 2 || dir == 4)
		{
			for (double cx = w; cx >= 1; --cx)
				for (double cy = h; cy >= 1; --cy) try_grow_at_cell(cx, cy, dir);
		}
		else
		{
			for (double cx = 1; cx <= w; ++cx)
				for (double cy = 1; cy <= h; ++cy) try_grow_at_cell(cx, cy, dir);
		}
	};

	auto check_all_done = [&]() {
		for (double cx = 1; cx <= w; ++cx)
			for (double cy = 1; cy <= h; ++cy)
				if (is_usable(cx, cy) && is_free(cx, cy)) return false;
		return true;
	};

	auto normal_grow_pass = [&]() {
		for (double i = 1; i <= total_blobs; ++i) grow_dirs[i] = int(Dir(c));
		for (int dir = 2; dir <= 8; dir += 2) directional_pass(dir);
	};

	spawn_blobs();
	growth_spurt_one();

	const int MAX_LOOP = 500;
	for (int loop = 1; loop <= MAX_LOOP; ++loop)
	{
		normal_grow_pass();
		normal_grow_pass();
		normal_grow_pass();
		if (check_all_done()) break;
		if (loop >= MAX_LOOP) throw std::runtime_error("blob creation failed!");
	}
	return result;
}

// automata.lua:1295
void MergeTwoBlobs(Table* grid, const Value& id1, const Value& id2)
{
	for (double cx = 1; cx <= W(grid); ++cx)
		for (double cy = 1; cy <= H(grid); ++cy)
			if (Cell(grid, cx, cy) == id2) SetCell(grid, cx, cy, id1);

	Table* regions = Regions(grid);
	Table* reg1 = T(regions->Get(id1));
	Table* reg2 = T(regions->Get(id2));
	reg1->Set("size", N(reg1->Get("size")) + N(reg2->Get("size")));
	reg2->Set("size", -1);
	reg1->Set("is_walk", Or(reg1->Get("is_walk"), reg2->Get("is_walk")));
	regions->Set(id2, {});
}

// automata.lua:1318
void MergeSmallBlobs(Context& c, Table* grid, double min_size)
{
	bool allow_large = false;

	auto candidate_to_merge = [&](const Value& id) -> Value {
		Value best;
		double best_cost = 9e9;
		std::set<double> seen;
		Table* regions = Regions(grid);
		for (double cx = 1; cx <= W(grid); ++cx)
			for (double cy = 1; cy <= H(grid); ++cy)
			{
				if (!(Cell(grid, cx, cy) == id)) continue;
				for (int dir = 2; dir <= 8; dir += 2)
				{
					const auto [nx, ny] = Geom::Nudge(cx, cy, dir, 1);
					Value nb;
					if (Valid(grid, nx, ny)) nb = Cell(grid, nx, ny);
					if (nb && !(nb == id) && !seen.count(N(nb)) &&
						(allow_large || N(regions->Get(nb)["size"]) < min_size))
					{
						seen.insert(N(nb));
						const double cost = N(regions->Get(nb)["size"]) + c.Random() * 0.1;
						if (cost < best_cost)
						{
							best = nb;
							best_cost = cost;
						}
					}
				}
			}
		return best;
	};

	auto merge_pass = [&]() {
		Table* id_list = Keys(c, Regions(grid));
		// automata.lua:1364 iterates a plain sequence
		for (size_t i = 1; i <= id_list->Length(); ++i)
		{
			const Value id = id_list->Get(double(i));
			const Value reg = Regions(grid)->Get(id);
			if (reg && N(reg["size"]) < min_size)
			{
				const Value nb = candidate_to_merge(id);
				if (nb) MergeTwoBlobs(grid, id, nb);
			}
		}
	};

	for (int loop = 1; loop <= 8; ++loop)
	{
		allow_large = loop > 4;
		merge_pass();
	}
}

// automata.lua:1386
void WalkifyBlobs(Table* grid, Table* walk_rects)
{
	for (const auto& [_, rect] : Pairs("scripts/automata.lua:1421", walk_rects))
	{
		Value cur_blob;
		for (double cx = N(rect["cx1"]); cx <= N(rect["cx2"]); ++cx)
			for (double cy = N(rect["cy1"]); cy <= N(rect["cy2"]); ++cy)
			{
				const Value id = Cell(grid, cx, cy);
				Assert(id.Truthy(), "assertion failed: id");
				if (cur_blob.IsNil())
				{
					cur_blob = id;
					continue;
				}
				T(Regions(grid)->Get(cur_blob))->Set("is_walk", B(true));
				if (!(cur_blob == id)) MergeTwoBlobs(grid, cur_blob, id);
			}
	}
}

// automata.lua:1427
void MergeDiagonalBlobs(Table* grid, Table* diagonals)
{
	auto grab = [&](double x, double y) -> Value { return Valid(grid, x, y) ? Cell(grid, x, y) : B(false); };
	for (double cx = 1; cx <= W(grid); ++cx)
		for (double cy = 1; cy <= H(grid); ++cy)
		{
			const Value C = Cell(grid, cx, cy);
			if (!C) continue;
			const Value dirv = Cell(diagonals, cx, cy);
			if (!dirv) continue;
			const int dir = int(N(dirv));
			const auto [nx, ny] = Geom::Nudge(cx, cy, dir, 1);
			const auto [ax, ay] = Geom::Nudge(cx, cy, Geom::Left45(dir), 1);
			const auto [bx, by] = Geom::Nudge(cx, cy, Geom::Right45(dir), 1);

			const Value Nv = grab(nx, ny);
			if (Nv && !(Nv == C)) MergeTwoBlobs(grid, C, Nv);

			Value A = grab(ax, ay);
			Value Bv = grab(bx, by);
			if (!(A || Bv)) continue;
			if (!A)
			{
				A = Bv;
				Bv = {};
			}
			if (A && A == C) continue;
			if (Bv && Bv == C) continue;
			if (A && Bv) A = std::min(N(A), N(Bv));
			MergeTwoBlobs(grid, C, A);
		}
}

// automata.lua:1474
void ExtentOfBlobs(Table* grid)
{
	for (double cx = 1; cx <= W(grid); ++cx)
		for (double cy = 1; cy <= H(grid); ++cy)
		{
			const Value id = Cell(grid, cx, cy);
			if (id.IsNil()) continue;
			const Value regv = Regions(grid)->Get(id);
			Assert(regv.Truthy(), "assertion failed: reg");
			Table* reg = T(regv);
			if (!reg->Get("cx1"))
			{
				reg->Set("cx1", cx);
				reg->Set("cy1", cy);
				reg->Set("cx2", cx);
				reg->Set("cy2", cy);
			}
			else
			{
				reg->Set("cx1", std::min(N(reg->Get("cx1")), cx));
				reg->Set("cy1", std::min(N(reg->Get("cy1")), cy));
				reg->Set("cx2", std::max(N(reg->Get("cx2")), cx));
				reg->Set("cy2", std::max(N(reg->Get("cy2")), cy));
			}
		}
}

// automata.lua:1501
std::optional<std::pair<double, double>> RandomBlobCell(Context& c, Table* grid, const Value& id, bool req_four)
{
	const Value reg = Regions(grid)->Get(id);
	Assert(reg && reg["cx1"], "assertion failed: reg and reg.cx1");
	std::optional<std::pair<double, double>> best;
	double best_score = 0;
	for (int loop = 1; loop <= 20; ++loop)
	{
		const double cx = Irange(c, N(reg["cx1"]), N(reg["cx2"]));
		const double cy = Irange(c, N(reg["cy1"]), N(reg["cy2"]));
		if (!(Cell(grid, cx, cy) == id)) continue;
		double score = c.Random();
		for (int dir = 2; dir <= 8; dir += 2)
		{
			const auto [nx, ny] = Geom::Nudge(cx, cy, dir, 1);
			if (Valid(grid, nx, ny) && Cell(grid, nx, ny) == id) score = score + 1;
			else if (req_four)
			{
				score = -1;
				break;
			}
		}
		if (score > best_score)
		{
			best = std::make_pair(cx, cy);
			best_score = score;
		}
	}
	return best;
}

// automata.lua:1544
void NeighborsOfBlobs(Context& c, Table* grid)
{
	Table* regions = Regions(grid);
	for (const auto& [_, reg] : Pairs("scripts/automata.lua:1545", regions)) T(reg)->Set("neighbors", c.New());
	for (double cx = 1; cx <= W(grid); ++cx)
		for (double cy = 1; cy <= H(grid); ++cy)
		{
			const Value id = Cell(grid, cx, cy);
			if (id.IsNil()) continue;
			const Value reg1 = regions->Get(id);
			Assert(reg1.Truthy(), "assertion failed: reg1");
			for (int dir = 2; dir <= 8; dir += 2)
			{
				const auto [nx, ny] = Geom::Nudge(cx, cy, dir, 1);
				Value nb;
				if (Valid(grid, nx, ny)) nb = Cell(grid, nx, ny);
				if (!nb || nb == id) continue;
				const Value reg2 = regions->Get(nb);
				Assert(reg2.Truthy(), "assertion failed: reg2");
				AddUnique(T(reg1["neighbors"]), reg2);
				AddUnique(T(reg2["neighbors"]), reg1);
			}
		}
}

// automata.lua:1001 (only dump_sizes traverses a table)
void DumpBlobs(Table* grid)
{
	for (const auto& [_, reg] : Pairs("scripts/automata.lua:1036", Regions(grid))) (void)reg;
}

// automata.lua:95
void SetAll(Table* grid, const Value& value) { Fill(grid, 1, 1, W(grid), H(grid), value); }

// automata.lua:100 (always called without a box)
Table* Negate(Table* grid)
{
	for (double x = 1; x <= W(grid); ++x)
		for (double y = 1; y <= H(grid); ++y)
		{
			const Value v = Cell(grid, x, y);
			if (v) SetCell(grid, x, y, 0 - N(v));
		}
	return grid;
}

// automata.lua:135. v20: swaps the columns 1..h (not 1..w).
void SwapData(Table* grid, Table* other)
{
	Assert(grid->Get("w") == other->Get("w"), "assertion failed: grid.w == other.w");
	Assert(grid->Get("h") == other->Get("h"), "assertion failed: grid.h == other.h");
	for (double y = 1; y <= H(grid); ++y)
	{
		const Value row1 = grid->Get(y);
		const Value row2 = other->Get(y);
		grid->Set(y, row2);
		other->Set(y, row1);
	}
}

// automata.lua:238
Table* GenerateCave(Context& c, Table* grid, double solid_prob)
{
	const double w = W(grid), h = H(grid);
	Table* work = BlankCopy(c, grid);
	Table* temp = BlankCopy(c, grid);

	for (double x = 1; x <= w; ++x)
		for (double y = 1; y <= h; ++y)
		{
			const Value g = Cell(grid, x, y);
			if (!g || N(g) < 0) SetCell(work, x, y, 0);
			else if (N(g) > 0) SetCell(work, x, y, 1);
			else SetCell(work, x, y, Sel(c, solid_prob, 1, 0));
		}

	auto calc_new = [&](double x, double y, int loop) -> double {
		const Value g = Cell(grid, x, y);
		if (!g) return 0;
		if (N(g) > 0) return 1;
		if (N(g) < 0) return 0;
		if (x == 1 || x == w || y == 1 || y == h) return N(Cell(work, x, y));
		double neighbors = 0;
		for (double nx = x - 1; nx <= x + 1; ++nx)
			for (double ny = y - 1; ny <= y + 1; ++ny) neighbors = neighbors + N(Cell(work, nx, ny));
		if (neighbors >= 5) return 1;
		if (loop >= 5) return 0;
		if (x <= 2 || x >= w - 1 || y <= 2 || y >= h - 1) return 0;
		neighbors = 0;
		for (double nx = x - 2; nx <= x + 2; ++nx)
			for (double ny = y - 2; ny <= y + 2; ++ny)
				if (!(std::fabs(x - nx) == 2 && std::fabs(y - ny) == 2)) neighbors = neighbors + N(Cell(work, nx, ny));
		if (neighbors <= 2) return 1;
		return 0;
	};

	for (int loop = 1; loop <= 7; ++loop)
	{
		for (double x = 1; x <= w; ++x)
			for (double y = 1; y <= h; ++y) SetCell(temp, x, y, calc_new(x, y, loop));
		std::swap(work, temp);
	}

	for (double x = 1; x <= w; ++x)
		for (double y = 1; y <= h; ++y)
		{
			const Value g = Cell(grid, x, y);
			if (g == Value(0)) SetCell(work, x, y, N(Cell(work, x, y)) > 0 ? 1 : -1);
			else SetCell(work, x, y, g);
		}
	return work;
}

// automata.lua:341
Table* GenEmptyCave(Context& c, Table* grid)
{
	Table* result = BlankCopy(c, grid);
	for (double x = 1; x <= W(grid); ++x)
		for (double y = 1; y <= H(grid); ++y)
		{
			const Value g = Cell(grid, x, y);
			if (!g) continue;
			SetCell(result, x, y, N(g) > 0 ? 1 : -1);
		}
	return result;
}

// automata.lua:516
void SolidifyPockets(Context& c, Table* grid, const Value& walk_id)
{
	if (!(c.Global("SHAPE_GRAMMAR") == c.Global("SHAPES")["OBSIDIAN"]))
	{
		if (!walk_id) return;
	}
	else
		Assert(walk_id.Truthy(), "assertion failed: walk_id");
	const double solid_id = 1;
	for (;;)
	{
		Value pocket_id, REG;
		for (const auto& [id, reg] : Pairs("scripts/automata.lua:534", Regions(grid)))
			if (N(id) < 0 && !(id == walk_id))
			{
				pocket_id = id;
				REG = reg;
				break;
			}
		if (!pocket_id) break;
		Table* flood = T(grid->Get("flood"));
		for (double x = N(REG["cx1"]); x <= N(REG["cx2"]); ++x)
			for (double y = N(REG["cy1"]); y <= N(REG["cy2"]); ++y)
				if (Cell(flood, x, y) == pocket_id)
				{
					SetCell(flood, x, y, {});
					SetCell(grid, x, y, solid_id);
				}
		Regions(grid)->Set(pocket_id, {});
	}
}

// automata.lua:841
void RemoveDots(Table* grid)
{
	const double w = W(grid), h = H(grid);
	auto is_isolated = [&](double x, double y, const Value& val) {
		for (int dir = 2; dir <= 8; dir += 2)
		{
			const auto [nx, ny] = Geom::Nudge(x, y, dir, 1);
			if (!Valid(grid, nx, ny) || !Cell(grid, nx, ny)) continue;
			if (Cell(grid, nx, ny) == val) return false;
		}
		return true;
	};
	for (double x = 1; x <= w; ++x)
		for (double y = 1; y <= h; ++y)
		{
			const Value val = Cell(grid, x, y);
			if (val && !(val == Value(0)) && is_isolated(x, y, val))
			{
				const double dx = x > w / 2 ? -1 : 1;
				SetCell(grid, x, y, Cell(grid, x + dx, y));
			}
		}
}

// automata.lua:798
void Shrink8(Context& c, Table* grid, bool keep_edges)
{
	const double w = W(grid), h = H(grid);
	Table* work = Array2D(c, w, h);
	auto value_for_spot = [&](double x, double y) {
		Value val = Cell(grid, x, y);
		bool hit_edge = false;
		for (int dir = 1; dir <= 9; ++dir)
		{
			if (dir == 5) continue;
			const auto [nx, ny] = Geom::Nudge(x, y, dir, 1);
			if (!Valid(grid, nx, ny) || !Cell(grid, nx, ny)) hit_edge = true;
			else if (N(Cell(grid, nx, ny)) < 0) val = Cell(grid, nx, ny);
		}
		if (keep_edges && hit_edge) return Cell(grid, x, y);
		return val;
	};
	for (double x = 1; x <= w; ++x)
		for (double y = 1; y <= h; ++y)
			if (Cell(grid, x, y)) SetCell(work, x, y, value_for_spot(x, y));
	SwapData(grid, work);
}
}
