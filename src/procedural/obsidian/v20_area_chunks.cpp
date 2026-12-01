// SPDX-License-Identifier: GPL-3.0-or-later
// Port of Obsidian v20 (cdb1b64d) scripts/area.lua:1398-1748,
// Area_locate_chunks. Copyright (C) 2015-2017 Andrew Apted, 2018-2022
// MsrSgtShooterPerson and the Obsidian team. GPL-2.0-or-later, used under the
// GPLv3 option.
#include "v20_area.h"

#include "v20_geom.h"
#include "v20_seed.h"

#include <algorithm>
#include <array>

namespace BloomProc::Obsidian::V20
{
using namespace Lua;

// area.lua:1398
void Area_locate_chunks(Context& c, Table* LEVEL, const Value& SEEDS)
{
	double sym_pass = 0, max_vol = 0;

	constexpr std::array<int, 10> PASSES{ 44, 33, 42, 24, 32, 23, 22, 21, 12, 11 };
	auto USE_PROBS = [](int pass) -> double {
		switch (pass)
		{
		case 44: return 60;
		case 33: return 90;
		case 42: case 24: case 32: case 23: return 15;
		}
		return -1; // nil
	};

	auto check_touches_wall = [&](double sx1, double sy1, double sx2, double sy2) {
		for (const int dir : Geom::SIDES) // area.lua:1429, a plain sequence
		{
			double tx1 = sx1, ty1 = sy1, tx2 = sx2, ty2 = sy2;
			if (dir == 2) ty2 = ty1;
			if (dir == 8) ty1 = ty2;
			if (dir == 4) tx2 = tx1;
			if (dir == 6) tx1 = tx2;
			for (double x = tx1; x <= tx2; ++x)
				for (double y = ty1; y <= ty2; ++y)
				{
					const Value S = SeedAt(SEEDS, x, y);
					const Value N_ = Seed_neighbor(c, T(S), dir, {}, SEEDS);
					if (!N_) return true;
					if (N_["room"] != S["room"]) return true;
					// v20: N.chunk is a table compared with strings, so any chunk counts
					if (N_["chunk"]) return true;
				}
		}
		return false;
	};

	auto make_chunk = [&](const Value& kind, const Value& A, double sx1, double sy1, double sx2, double sy2) {
		Table* CK = Chunk_new(c, SEEDS, LEVEL, kind, sx1, sy1, sx2, sy2);
		CK->Set("area", A);
		if (N(CK->Get("sw")) < 2 || N(CK->Get("sh")) < 2) CK->Set("is_small", B(true));
		else if (N(CK->Get("sw")) > 2 && N(CK->Get("sh")) > 2) CK->Set("is_large", B(true));
		CK->Set("touches_wall", B(check_touches_wall(sx1, sy1, sx2, sy2)));
		return CK;
	};

	auto create_chunk = [&](const Value& A, double sx1, double sy1, double sx2, double sy2) {
		if (!A["room"]) throw std::runtime_error("assertion failed: A.room");
		Table* R = T(A["room"]);

		Value kind = "floor";
		if (Is(A["mode"], "liquid"))
		{
			kind = "liquid";
			// run the liquid pick code again
			if (!Get(LEVEL, "liquid"))
			{
				c.Print("\nLiquid chunk found in map with no liquid style! " + Tostr(c, Get(LEVEL, "liquid"), 3) + "\n");
				Table* liq_tab = T(c.Global("THEME")["liquids"]);
				const Value outdoor_theme = Get(LEVEL, "outdoor_theme");
				if (outdoor_theme && c.Global("ARMAETUS_LIQUIDS"))
				{
					const Value exclusions = c.Global("ARMAETUS_LIQUIDS")["exclusions"][outdoor_theme];
					if (exclusions)
						for (const auto& [_, L] : Pairs("scripts/area.lua:1495", T(exclusions))) liq_tab->Set(L, 0);
				}
				const Value name = KeyByProbs(c, liq_tab);
				const Value liquid = c.Global("GAME")["LIQUIDS"][name];
				if (!liquid) throw std::runtime_error("No such liquid: " + ToString(name));
				LEVEL->Set("liquid", liquid);
				LEVEL->Set("liquid_name", name);
				LEVEL->Set("liquid_usage", 1);
				LEVEL->Set("late_liquid", B(true));
				if (!Get(LEVEL, "description").IsString() && !Get(LEVEL, "description").IsNumber())
					throw std::runtime_error("attempt to concatenate field 'description' (a nil value)");
				LEVEL->Set("description", ToString(Get(LEVEL, "description")) + "New: " + name.AsString() + " [LATE]");
				c.Print("New liquid is " + name.AsString() + ".\n");
			}
		}

		Table* CK = make_chunk(kind, A, sx1, sy1, sx2, sy2);

		CK->Set("space", 24);
		const double minimum = std::min(N(CK->Get("sw")), N(CK->Get("sh")));
		if (minimum >= 2) CK->Set("space", 104);
		if (minimum >= 3) CK->Set("space", 224);
		if (minimum >= 4) CK->Set("space", 344);

		if (Is(kind, "liquid")) T(Get(R, "liquid_chunks"))->Insert(CK);
		else T(Get(R, "floor_chunks"))->Insert(CK);

		if (!A["is_outdoor"] && !Is(A["mode"], "liquid"))
		{
			Table* CEIL = make_chunk("ceil", A, sx1, sy1, sx2, sy2);
			T(Get(R, "ceil_chunks"))->Insert(CEIL);
			CEIL->Set("floor_below", CK);
			CK->Set("ceil_above", CEIL);
		}
		return CK;
	};

	auto raw_test_chunk = [&](const Value& A, double sx1, double sy1, double sx2, double sy2) {
		const double sw = sx2 - sx1 + 1, sh = sy2 - sy1 + 1;
		if (sw * sh > max_vol) return false;
		for (double x = sx1; x <= sx2; ++x)
			for (double y = sy1; y <= sy2; ++y)
			{
				if (!Seed_valid(c, x, y)) return false;
				const Value N_ = SeedAt(SEEDS, x, y);
				if (!N_) return false;
				if (N_["area"] != A) return false;
				if (N_["diagonal"] || N_["chunk"]) return false;
			}
		return true;
	};

	auto install_chunk_at_seed = [&](const Value& A, double sx1, double sy1, double sx2, double sy2) {
		Table* CK = create_chunk(A, sx1, sy1, sx2, sy2);
		for (double x = sx1; x <= sx2; ++x)
			for (double y = sy1; y <= sy2; ++y) T(SeedAt(SEEDS, x, y))->Set("chunk", CK);

		// this marks the exit room boss area
		if (A["is_bossy"] && sx2 > sx1 && sy2 > sy1)
		{
			CK->Set("is_bossy", A["is_bossy"]);
			T(A)->Set("is_bossy", Value{});
		}
		return CK;
	};

	auto try_chunk_at_seed = [&](const Value& A, double sx1, double sy1, double sx2, double sy2) {
		if (!raw_test_chunk(A, sx1, sy1, sx2, sy2)) return false;

		if (!(A["room"] && A["room"]["symmetry"]))
		{
			install_chunk_at_seed(A, sx1, sy1, sx2, sy2);
			return true;
		}

		// handle symmetrical rooms
		Table* sym = T(A["room"]["symmetry"]);
		const Value N1 = Symmetry_transform(c, sym, T(SeedAt(SEEDS, sx1, sy1)), SEEDS);
		const Value N2 = Symmetry_transform(c, sym, T(SeedAt(SEEDS, sx2, sy2)), SEEDS);
		if (!(N1 && N2)) return false;

		if (N1["area"] != A) return false;
		if (N2["area"] != A) return false;

		const double nx1 = std::min(N(N1["sx"]), N(N2["sx"]));
		const double ny1 = std::min(N(N1["sy"]), N(N2["sy"]));
		const double nx2 = std::max(N(N1["sx"]), N(N2["sx"]));
		const double ny2 = std::max(N(N1["sy"]), N(N2["sy"]));

		const bool is_straddler = nx1 == sx1 && ny1 == sy1 && nx2 == sx2 && ny2 == sy2;
		if (sym_pass == 1 && !is_straddler) return false;
		if (sym_pass != 1 && is_straddler) return false;

		if (is_straddler)
		{
			Table* CHUNK = install_chunk_at_seed(A, sx1, sy1, sx2, sy2);
			CHUNK->Set("is_straddler", B(true));
			return true;
		}

		// check for overlap
		if (!(nx2 < sx1 || ny2 < sy1 || nx1 > sx2 || ny1 > sy2)) return false;

		if (!raw_test_chunk(A, nx1, ny1, nx2, ny2)) return false;

		Table* CHUNK1 = install_chunk_at_seed(A, sx1, sy1, sx2, sy2);
		Table* CHUNK2 = install_chunk_at_seed(A, nx1, ny1, nx2, ny2);
		CHUNK1->Set("peer", CHUNK2);
		CHUNK2->Set("peer", CHUNK1);
		if (CHUNK1->Get("is_bossy")) CHUNK2->Set("is_bossy", B(true));

		// peer up ceiling chunks too
		const Value CEIL1 = CHUNK1->Get("ceil_above"), CEIL2 = CHUNK2->Get("ceil_above");
		if (CEIL1 && CEIL2)
		{
			T(CEIL1)->Set("peer", CEIL2);
			T(CEIL2)->Set("peer", CEIL1);
		}
		return true;
	};

	auto can_skip_for_symmetry = [&](const Value& R, const Value& S) {
		if (!R) return false;
		if (!R["symmetry"]) return false;
		const Value sym = R["symmetry"];
		if (!Is(sym["kind"], "mirror")) return false;
		const int dir = int(N(sym["dir"]));
		if (Geom::IsVert(dir)) return N(S["sx"]) > N(sym["x"]);
		if (Geom::IsHoriz(dir)) return N(S["sy"]) > N(sym["y"]);
		return false;
	};

	auto find_sized_chunks = [&](const Value& A, Table* seed_list, int pass) {
		const double dx = Int(double(pass) / 10) - 1;
		const double dy = LuaMod(pass, 10) - 1;
		const double use_prob = USE_PROBS(pass) < 0 ? 99 : USE_PROBS(pass);

		for (const auto& [_, S] : Pairs("scripts/area.lua:1686", seed_list))
		{
			const double sx1 = N(S["sx"]), sy1 = N(S["sy"]);
			const double sx2 = sx1 + dx, sy2 = sy1 + dy;

			// we can do less checks in symmetrical rooms
			if (can_skip_for_symmetry(A["room"], S)) continue;

			// save time by checking the usage prob *first*
			if (pass != 11 && !Odds(c, use_prob)) continue;

			try_chunk_at_seed(A, sx1, sy1, sx2, sy2);
		}
	};

	auto find_chunks_in_area = [&](const Value& A) {
		Table* seed_list = T(Copy(c, A["seeds"]));
		for (const int pass : PASSES) // area.lua:1707, a plain sequence
		{
			Shuffle(c, seed_list);
			find_sized_chunks(A, seed_list, pass);
		}
	};

	auto visit_room = [&](const Value& R) {
		for (const auto& [_, A] : Pairs("scripts/area.lua:1716", T(R["areas"])))
			if (Is(A["mode"], "floor") || Is(A["mode"], "nature") || Is(A["mode"], "liquid")) find_chunks_in_area(A);
	};

	// in symmetrical rooms, perform two passes, where the first
	// pass ONLY checks for straddling chunks
	for (const auto& [_, R] : Pairs("scripts/area.lua:1729", T(Get(LEVEL, "rooms"))))
	{
		max_vol = Room_calc_walk_vol(T(R));
		// smaller max_vol for caves
		if (R["is_cave"]) max_vol = 4;
		else max_vol = max_vol * 0.35;

		for (double pass = R["symmetry"] ? 1 : 2; pass <= 2; ++pass)
		{
			sym_pass = pass;
			visit_room(R);
		}
	}
}
}
