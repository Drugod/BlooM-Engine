// SPDX-License-Identifier: GPL-3.0-or-later
// Port of Obsidian v20 (cdb1b64d) scripts/area.lua (borders, analysis,
// junctions, corners, inner points, closets and chunk location).
// Copyright (C) 2015-2017 Andrew Apted, 2018-2022 MsrSgtShooterPerson and the
// Obsidian team. GPL-2.0-or-later, used under the GPLv3 option.
#include "v20_area.h"

#include "v20_geom.h"
#include "v20_seed.h"

#include <functional>

namespace BloomProc::Obsidian::V20
{
using namespace Lua;

// area.lua:2153
void Area_divvy_up_borders(Context& c, Table* LEVEL, const Value& SEEDS)
{
	Table* seed_list = nullptr;
	Table* temp_areas = nullptr;

	Table* VOID = c.New();
	VOID->Set("name", "<VOID>");
	VOID->Set("id", 9999);

	const double MIN_SIZE = 60;

	auto get_zborder = [&](const Value& S) -> Value {
		if (S["zborder"]) return S["zborder"];
		return S["area"] ? S["area"]["room"] : Value{};
	};

	auto set_zborder = [&](const Value& S, const Value& zborder) { T(S)->Set("zborder", zborder); };

	auto collect_seeds = [&]() {
		Table* list = c.New();
		for (double sy = N(Get(LEVEL, "absolute_y1")); sy <= N(Get(LEVEL, "absolute_y2")); ++sy)
			for (double sx = N(Get(LEVEL, "absolute_x1")); sx <= N(Get(LEVEL, "absolute_x2")); ++sx)
			{
				const Value S = SeedAt(SEEDS, sx, sy);
				if (!S["area"]) list->Insert(S);
				if (S["top"] && !S["top"]["area"]) list->Insert(S["top"]);
			}
		return list;
	};

	auto neighbor = [&](const Value& S, int dir) { return Seed_neighbor(c, T(S), dir, {}, SEEDS); };

	auto process = [&](const std::function<Value(const Value&)>& func, bool no_diags) {
		while (true)
		{
			Table* changes = c.New();
			for (const auto& [_, S] : Pairs("scripts/area.lua:2233", seed_list))
			{
				if (!S["zborder"].IsNil()) throw std::runtime_error("assertion failed: S.zborder == nil");
				if (no_diags && S["diagonal"]) continue;
				const Value zborder = func(S);
				if (zborder)
				{
					Table* change = c.New();
					change->Set("S", S);
					change->Set("zborder", zborder);
					changes->Insert(change);
				}
			}

			// apply the changes
			for (const auto& [_, tab] : Pairs("scripts/area.lua:2247", changes))
			{
				set_zborder(tab["S"], tab["zborder"]);
				KillElem(seed_list, tab["S"]);
			}

			if (Empty(changes)) break;
		}
	};

	auto marking_func = [&](const Value& S) -> Value {
		Value zb;
		for (const int dir : Geom::ALL_DIRS) // area.lua:2259
		{
			const Value N_ = neighbor(S, dir);
			if (!N_) continue;
			const Value nz = get_zborder(N_);
			if (!nz) continue;
			// fail if we have two neighbors with differing rooms
			if (zb && zb != nz) return {};
			zb = nz;
		}
		return zb;
	};

	struct Sides { Value top, bottom, left, right; bool ok; };
	auto sides = [&](const Value& S) {
		const Value Tn = neighbor(S, 8), Bn = neighbor(S, 2), Ln = neighbor(S, 4), Rn = neighbor(S, 6);
		if (!(Tn && Bn && Ln && Rn)) return Sides{ {}, {}, {}, {}, false };
		return Sides{ get_zborder(Tn), get_zborder(Bn), get_zborder(Ln), get_zborder(Rn), true };
	};

	auto horizontal_func = [&](const Value& S) -> Value {
		const Sides s = sides(S);
		if (!s.ok) return {};
		if (s.top.IsNil() && s.bottom.IsNil() && s.left && s.right) return s.left;
		return {};
	};

	auto vertical_func = [&](const Value& S) -> Value {
		const Sides s = sides(S);
		if (!s.ok) return {};
		if (s.left.IsNil() && s.right.IsNil() && s.bottom && s.top) return s.bottom;
		return {};
	};

	auto diagonal_func = [&](const Value& S) -> Value {
		const Sides s = sides(S);
		if (!s.ok) return {};
		if (!(s.top && s.bottom && s.left && s.right)) return {};
		if (s.top == s.left && s.bottom == s.right) Seed_split(c, T(S), 3);
		else if (s.top == s.right && s.bottom == s.left) Seed_split(c, T(S), 1);
		else return {};
		set_zborder(S["top"], s.top);
		return s.bottom;
	};

	auto majority_func = [&](const Value& S) -> Value {
		Table* counts = c.New();
		for (const int dir : Geom::ALL_DIRS) // area.lua:2349
		{
			const Value N_ = neighbor(S, dir);
			if (!N_) continue;
			const Value z = get_zborder(N_);
			if (!z) continue;
			counts->Set(z, N(Or(counts->Get(z), 0)) + 1);
		}
		for (const auto& [z, num] : Pairs("scripts/area.lua:2360", counts))
			if (N(num) >= 3) return z;

		Value double_z;
		for (const auto& [z, num] : Pairs("scripts/area.lua:2366", counts))
			if (N(num) == 2)
			{
				if (double_z) return {};
				double_z = z;
			}
		return double_z;
	};

	auto emergency_func = [&](const Value& S) -> Value {
		for (const int dir : Geom::ALL_DIRS) // area.lua:2380
		{
			const Value N_ = neighbor(S, dir);
			if (!N_) continue;
			const Value z = get_zborder(N_);
			if (z && z != Value(VOID)) return z;
		}
		return VOID;
	};

	auto mark_all_seeds = [&]() {
		process(marking_func, false);
		process(horizontal_func, true);
		process(vertical_func, true);
		process(diagonal_func, true);
		process(majority_func, false);
		// this handles all remaining unmarked seeds
		process(emergency_func, false);
	};

	// ------------------------------------------------

	auto add_seed = [&](Table* temp, const Value& S) {
		T(S)->Set("temp_area", temp);
		T(temp->Get("seeds"))->Insert(S);
		// check if sits along edge of map
		if (N(S["sx"]) <= N(Get(LEVEL, "absolute_x1")) || N(S["sy"]) <= N(Get(LEVEL, "absolute_y1")) ||
			N(S["sx"]) >= N(Get(LEVEL, "absolute_x2")) || N(S["sy"]) >= N(Get(LEVEL, "absolute_y2")))
			temp->Set("touches_edge", B(true));
	};

	auto new_temp_area = [&](const Value& S) {
		Table* TEMP = c.New();
		TEMP->Set("name", "TEMP_" + NumberText(AllocId(LEVEL, "temp_area")));
		TEMP->Set("seeds", c.New());
		if (S["zborder"] == Value(VOID)) TEMP->Set("is_void", B(true));
		else TEMP->Set("zroom", S["zborder"]);
		temp_areas->Insert(TEMP);
		add_seed(TEMP, S);
	};

	auto void_up_temp = [&](const Value& Tm) {
		T(Tm)->Set("is_void", B(true));
		T(Tm)->Set("is_inner", Value{});
		T(Tm)->Set("zroom", Value{});
	};

	auto fill_at_seed = [&](const Value& S) {
		if (!S["zborder"]) throw std::runtime_error("assertion failed: S.zborder");
		// optimise by checking earlier neighbors
		for (int dir = 1; dir <= 4; ++dir)
		{
			const Value N_ = neighbor(S, dir);
			if (N_ && N_["temp_area"] && N_["zborder"] == S["zborder"])
			{
				add_seed(T(N_["temp_area"]), S);
				return;
			}
		}
		new_temp_area(S);
	};

	auto create_temp_areas = [&]() {
		temp_areas = c.New();
		for (const auto& [_, S] : Pairs("scripts/area.lua:2475", collect_seeds())) fill_at_seed(S);
	};

	auto perform_merge = [&](Value T1, Value T2, bool no_swap) {
		// merges T2 into T1 (killing T2)
		if (!no_swap && T(T2["seeds"])->Length() > T(T1["seeds"])->Length()) std::swap(T1, T2);

		if (T2["touches_edge"]) T(T1)->Set("touches_edge", B(true));

		// update seed references (replace T2 with T1)
		for (const auto& [_, S] : Pairs("scripts/area.lua:2493", T(T2["seeds"]))) T(S)->Set("temp_area", T1);

		Append(T(T1["seeds"]), T(T2["seeds"]));

		if (T1["viewables"] && T2["viewables"]) T(T1)->Set("viewables", N(T1["viewables"]) + N(T2["viewables"]));

		// mark T2 as dead
		T(T2)->Set("name", "DEAD_TEMP_AREA");
		T(T2)->Set("is_dead", B(true));
		T(T2)->Set("seeds", Value{});
	};

	auto try_merge_an_area = [&](const Value& T1) {
		for (const auto& [_, S] : Pairs("scripts/area.lua:2511", T(T1["seeds"])))
			for (const int dir : Geom::ALL_DIRS) // area.lua:2512
			{
				const Value N_ = neighbor(S, dir);
				const Value T2 = N_ ? N_["temp_area"] : Value{};
				if (!T2) continue;
				if (T2 == T1) continue;
				if (T2["is_dead"]) throw std::runtime_error("assertion failed: not T2.is_dead");
				if (S["zborder"] != N_["zborder"]) continue;
				perform_merge(T1, T2, false);
				return true; // v20: "if dir then return true end" always holds
			}
		return false;
	};

	auto prune_dead_areas = [&]() {
		for (size_t i = temp_areas->Length(); i >= 1; --i)
			if (temp_areas->Get(double(i))["is_dead"]) temp_areas->Remove(i);
	};

	auto merge_temp_areas = [&]() {
		while (true)
		{
			bool changed = false;
			for (const auto& [_, T1] : Pairs("scripts/area.lua:2549", temp_areas))
			{
				if (T1["is_dead"]) continue;
				if (try_merge_an_area(T1)) changed = true;
			}
			prune_dead_areas();
			if (!changed) break;
		}
	};

	auto test_neighbor_at_seed = [&](const Value& T1, const Value& S, int dir) {
		const Value N_ = neighbor(S, dir);
		if (!N_) return;
		const Value T2 = N_["temp_area"];
		if (!T2) return;
		if (T2 == T1) return;
		AddUnique(T(T1["neighbors"]), T2);
		AddUnique(T(T2["neighbors"]), T1);
	};

	auto determine_neighbors = [&]() {
		for (const auto& [_, Tm] : Pairs("scripts/area.lua:2579", temp_areas)) T(Tm)->Set("neighbors", c.New());
		for (const auto& [_, Tm] : Pairs("scripts/area.lua:2583", temp_areas))
			for (const auto& [_2, S] : Pairs("scripts/area.lua:2584", T(Tm["seeds"])))
				for (const int dir : Geom::ALL_DIRS) // area.lua:2585
					test_neighbor_at_seed(Tm, S, dir);
	};

	auto assign_inners = [&]() {
		determine_neighbors();
		for (const auto& [_, Tm] : Pairs("scripts/area.lua:2599", temp_areas))
			if (!Tm["touches_edge"]) T(Tm)->Set("is_inner", B(true));

		for (int loop = 1; loop <= 9; ++loop)
			for (const auto& [_, Tm] : Pairs("scripts/area.lua:2606", temp_areas))
				for (const auto& [_2, N_] : Pairs("scripts/area.lua:2607", T(Tm["neighbors"])))
					if (Tm["is_inner"] && !N_["is_inner"])
					{
						T(Tm)->Set("is_inner", Value{});
						break;
					}
	};

	auto handle_inners = [&]() {
		// merge contiguous inner areas
		for (const auto& [_, Tm] : Pairs("scripts/area.lua:2621", temp_areas))
			for (const auto& [_2, N_] : Pairs("scripts/area.lua:2622", T(Tm["neighbors"])))
				if (Tm["is_inner"] && !Tm["is_dead"] && N_["is_inner"] && !N_["is_dead"]) perform_merge(Tm, N_, false);

		prune_dead_areas();
		determine_neighbors();

		for (const auto& [_, Tm] : Pairs("scripts/area.lua:2636", temp_areas))
		{
			if (Tm["is_void"]) continue;
			if (Tm["is_inner"]) void_up_temp(Tm);
		}
	};

	auto handle_voids = [&]() {
		for (const auto& [_, Tm] : Pairs("scripts/area.lua:2648", temp_areas))
			for (const auto& [_2, N_] : Pairs("scripts/area.lua:2649", T(Tm["neighbors"])))
				if (Tm["is_void"] && !Tm["is_dead"] && N_["is_void"] && !N_["is_dead"]) perform_merge(Tm, N_, false);
		prune_dead_areas();
		determine_neighbors();
	};

	auto area_too_small = [&](const Value& Tm) { return double(T(Tm["seeds"])->Length()) < MIN_SIZE; };

	auto handle_runts = [&]() {
		Shuffle(c, temp_areas);

		for (int pass = 1; pass <= 6; ++pass)
			for (const auto& [_, Tm] : Pairs("scripts/area.lua:2672", temp_areas))
			{
				if (Tm["is_dead"] || Tm["is_inner"] || Tm["is_void"]) continue;
				if (!area_too_small(Tm)) continue;

				Shuffle(c, T(Tm["neighbors"]));

				for (const auto& [_2, N_] : Pairs("scripts/area.lua:2679", T(Tm["neighbors"])))
				{
					if (N_["is_dead"] || N_["is_inner"] || N_["is_void"]) continue;
					// only merge small areas with other small areas in the first passes
					if (area_too_small(N_) || pass >= 5)
					{
						perform_merge(Tm, N_, false);
						if (Tm["is_dead"]) break;
					}
				}
			}

		for (const auto& [_, Tm] : Pairs("scripts/area.lua:2695", temp_areas))
		{
			if (Tm["is_dead"] || Tm["is_inner"] || Tm["is_void"]) continue;
			if (area_too_small(Tm)) void_up_temp(Tm);
		}

		prune_dead_areas();
		determine_neighbors();
	};

	auto make_real_areas = [&]() {
		for (const auto& [_, Tm] : Pairs("scripts/area.lua:2710", temp_areas))
		{
			Table* A = Area_new(c, LEVEL, "scenic");
			A->Set("is_boundary", B(true));
			A->Set("seeds", Tm["seeds"]);
			A->Set("touches_edge", Tm["touches_edge"]);
			if (Tm["is_void"]) A->Set("mode", "void");
			else A->Set("is_outdoor", B(true));

			// install into seeds
			for (const auto& [_2, S] : Pairs("scripts/area.lua:2725", T(A->Get("seeds"))))
			{
				T(S)->Set("area", A);
				T(S)->Set("temp_area", Value{});
			}
		}
	};

	auto flood_fill_temp_areas = [&]() {
		create_temp_areas();
		merge_temp_areas();
		assign_inners();
		handle_inners();
		handle_runts();
		handle_voids();
		for (const auto& [_, Tm] : Pairs("scripts/area.lua:2744", temp_areas)) T(Tm)->Set("zroom", Value{});
	};

	seed_list = collect_seeds();
	mark_all_seeds();
	flood_fill_temp_areas();
	make_real_areas();
	Seed_squarify(c, LEVEL, SEEDS);
}
}
