// SPDX-License-Identifier: GPL-3.0-or-later
// Port of Obsidian v20 (cdb1b64d) scripts/area.lua:568-1131, 1332-1397,
// 1749-1934 (analysis, junctions, corners, inner points, closet edges) and
// seed.lua:1065-1140, 1450-1480 (edges). Copyright (C) 2015-2017 Andrew Apted,
// 2018-2022 MsrSgtShooterPerson and the Obsidian team. GPL-2.0-or-later, used
// under the GPLv3 option.
#include "v20_area.h"

#include "v20_geom.h"
#include "v20_seed.h"

#include <algorithm>

namespace BloomProc::Obsidian::V20
{
using namespace Lua;

// area.lua:1332
void Area_calc_volumes(Table* LEVEL)
{
	for (const auto& [_, R] : Pairs("scripts/area.lua:1335", T(Get(LEVEL, "rooms")))) T(R)->Set("svolume", 0);
	for (const auto& [_, A] : Pairs("scripts/area.lua:1339", T(Get(LEVEL, "areas"))))
	{
		Area_calc_volume(T(A));
		if (A["room"]) T(A["room"])->Set("svolume", N(A["room"]["svolume"]) + N(A["svolume"]));
	}
}

// area.lua:1350
void Area_find_neighbors(Context& c, Table* LEVEL, const Value& SEEDS)
{
	Table* nb_map = c.New();
	auto try_pair_up = [&](Value A1, Value A2) {
		if (N(A1["id"]) > N(A2["id"])) std::swap(A1, A2);
		const std::string str = NumberText(N(A1["id"])) + "_" + NumberText(N(A2["id"]));
		if (nb_map->Get(Value(str))) return;
		T(A1["neighbors"])->Insert(A2);
		T(A2["neighbors"])->Insert(A1);
		nb_map->Set(Value(str), 1);
	};

	// clear previous stuff
	for (const auto& [_, A] : Pairs("scripts/area.lua:1377", T(Get(LEVEL, "areas"))))
		if (!Empty(T(A["neighbors"]))) T(A)->Set("neighbors", c.New());

	for (const auto& [_, A] : Pairs("scripts/area.lua:1383", T(Get(LEVEL, "areas"))))
		for (const auto& [_2, S] : Pairs("scripts/area.lua:1384", T(A["seeds"])))
			for (const int dir : Geom::ALL_DIRS) // area.lua:1385
			{
				const Value N_ = Seed_neighbor(c, T(S), dir, {}, SEEDS);
				if (N_ && N_["area"] && N_["area"] != A) try_pair_up(A, N_["area"]);
			}
}

// area.lua:1749
void Area_analyse_areas(Context& c, Table* LEVEL, const Value& SEEDS)
{
	Area_calc_volumes(LEVEL);
	for (const auto& [_, R] : Pairs("scripts/area.lua:1755", T(Get(LEVEL, "rooms")))) Room_collect_seeds(c, T(R), SEEDS);
	Area_find_neighbors(c, LEVEL, SEEDS);
}

// area.lua:568
Value Junction_lookup(Context& c, Table* LEVEL, Value A1, Value A2, bool create_it)
{
	if (A1 == A2) return {};
	if (Is(A1, "map_edge")) std::swap(A1, A2);

	std::string index;
	if (Is(A2, "map_edge")) index = NumberText(N(A1["id"])) + "_map_edge";
	else
	{
		const double low_id = std::min(N(A1["id"]), N(A2["id"]));
		const double high_id = std::max(N(A1["id"]), N(A2["id"]));
		index = NumberText(low_id) + "_" + NumberText(high_id);
	}

	Table* junctions = T(Get(LEVEL, "junctions"));
	if (create_it && !junctions->Get(Value(index)))
	{
		Table* junc = c.New();
		junc->Set("A1", A1);
		junc->Set("A2", A2);
		junc->Set("perimeter", 0);
		junctions->Set(Value(index), junc);
	}
	return junctions->Get(Value(index));
}

// area.lua:599
void Junction_init(Context& c, Table* LEVEL, const Value& SEEDS)
{
	LEVEL->Set("junctions", c.New());

	for (const auto& [_, A] : Pairs("scripts/area.lua:604", T(Get(LEVEL, "areas"))))
		for (const auto& [_2, N_] : Pairs("scripts/area.lua:605", T(A["neighbors"])))
			Junction_lookup(c, LEVEL, A, N_, true);

	// compute the perimeter of each junction.
	for (const auto& [_, A] : Pairs("scripts/area.lua:612", T(Get(LEVEL, "areas"))))
		for (const auto& [_2, S] : Pairs("scripts/area.lua:613", T(A["seeds"])))
			for (const int dir : Geom::ALL_DIRS) // area.lua:614
			{
				const Value N_ = Seed_neighbor(c, T(S), dir, "NODIR", SEEDS);
				if (Is(N_, "NODIR")) continue;

				// edge of map?
				if (!(N_ && N_["area"]))
				{
					Table* junc = T(Junction_lookup(c, LEVEL, A, "map_edge", true));
					junc->Set("perimeter", N(junc->Get("perimeter")) + 1);
					continue;
				}

				if (N_["area"] == S["area"]) continue;

				const Value junc = Junction_lookup(c, LEVEL, A, N_["area"], false);
				if (dir < 5) T(junc)->Set("perimeter", N(junc["perimeter"]) + 1);
			}
}

// area.lua:981
Table* Corner_lookup(Table* LEVEL, double cx, double cy)
{
	const Value corners = Get(LEVEL, "corners");
	if (!(1 <= cx && cx <= N(corners["w"]) && 1 <= cy && cy <= N(corners["h"])))
		throw std::runtime_error("assertion failed: table.valid_pos(LEVEL.corners, cx, cy)");
	const Value corner = corners[Value(cx)][Value(cy)];
	if (!corner) throw std::runtime_error("assertion failed: corner");
	return T(corner);
}

// area.lua:991
void Corner_init(Context& c, Table* LEVEL)
{
	const double SEED_W = N(c.Global("SEED_W")), SEED_H = N(c.Global("SEED_H"));
	const double SEED_SIZE = N(c.Global("SEED_SIZE"));
	const double BASE_X = N(c.Global("BASE_X")), BASE_Y = N(c.Global("BASE_Y"));

	// table.array_2D(w, h)
	Table* corners = c.New();
	corners->Set("w", SEED_W + 1);
	corners->Set("h", SEED_H + 1);
	for (double x = 1; x <= SEED_W + 1; ++x) corners->Set(x, c.New());
	LEVEL->Set("corners", corners);

	for (double cx = 1; cx <= SEED_W + 1; ++cx)
		for (double cy = 1; cy <= SEED_H + 1; ++cy)
		{
			Table* CORNER = c.New();
			CORNER->Set("cx", cx);
			CORNER->Set("cy", cy);
			CORNER->Set("x", BASE_X + (cx - 1) * SEED_SIZE);
			CORNER->Set("y", BASE_Y + (cy - 1) * SEED_SIZE);
			for (const char* list : { "areas", "junctions", "edges", "walls", "fences", "seeds" }) CORNER->Set(list, c.New());
			T(corners->Get(cx))->Set(cy, CORNER);
		}

	// find touching areas
	for (const auto& [_, A] : Pairs("scripts/area.lua:1016", T(Get(LEVEL, "areas"))))
		for (const auto& [_2, S] : Pairs("scripts/area.lua:1017", T(A["seeds"])))
			for (const int dir : Geom::CORNERS) // area.lua:1018
			{
				if (S["diagonal"] && S["diagonal"] == Value(10 - dir)) continue;
				// SEED_CLASS.get_corner / raw_corner
				double cx = N(S["sx"]), cy = N(S["sy"]);
				if (dir == 3 || dir == 9) cx = cx + 1;
				if (dir == 7 || dir == 9) cy = cy + 1;
				Table* corner = Corner_lookup(LEVEL, cx, cy);
				AddUnique(T(corner->Get("areas")), A);
				AddUnique(T(corner->Get("seeds")), S);
			}

	// collect the junctions
	for (double cx = 1; cx <= SEED_W + 1; ++cx)
		for (double cy = 1; cy <= SEED_H + 1; ++cy)
		{
			Table* corner = T(T(corners->Get(cx))->Get(cy));
			Table* areas = T(corner->Get("areas"));
			for (size_t i = 1; i <= areas->Length(); ++i)
				for (size_t k = i + 1; k <= areas->Length(); ++k)
				{
					const Value A1 = areas->Get(double(i)), A2 = areas->Get(double(k));
					const Value junc = Junction_lookup(c, LEVEL, A1, A2, false);
					if (junc) AddUnique(T(corner->Get("junctions")), junc);
					AddUnique(T(A1["corner_neighbors"]), A2);
					AddUnique(T(A2["corner_neighbors"]), A1);
				}
		}
}

// area.lua:1108
void Corner_add_edge(Table* E, Table* LEVEL)
{
	double cx = N(Get(E, "S")["sx"]), cy = N(Get(E, "S")["sy"]);
	const int dir = int(N(Get(E, "dir")));
	if (dir == 2 || dir == 6 || dir == 1 || dir == 3) cx = cx + 1;
	if (dir == 8 || dir == 6 || dir == 9 || dir == 3) cy = cy + 1;

	const auto [dx, dy] = Geom::Delta(Geom::Right(dir));
	for (double i = 1; i <= N(Get(E, "long")) + 1; ++i)
	{
		T(Corner_lookup(LEVEL, cx, cy)->Get("edges"))->Insert(E);
		cx = cx + dx;
		cy = cy + dy;
	}
}

// seed.lua:1065
Table* Edge_new(Context& c, const Value& kind, Value S, int dir, double long_, Table* LEVEL, const Value& SEEDS)
{
	Table* EDGE = c.New();
	EDGE->Set("S", S);
	EDGE->Set("dir", dir);
	EDGE->Set("long", long_);
	EDGE->Set("kind", kind);
	EDGE->Set("area", S["area"]);

	for (double i = 1; i <= long_; ++i)
	{
		if (!S) throw std::runtime_error("Room connection check failed. Junction edge run has encountered to a missing seed.");
		T(S["edge"])->Set(dir, EDGE);
		S = Seed_neighbor(c, T(S), Geom::Right(dir), {}, SEEDS);
	}

	if (!EDGE->Get("area")) throw std::runtime_error("assertion failed: EDGE.area");
	T(EDGE->Get("area")["edges"])->Insert(EDGE);

	Corner_add_edge(EDGE, LEVEL);
	return EDGE;
}

// seed.lua:1123
Table* Edge_new_opposite(Context& c, const Value& kind, Table* S, int dir, double long_, Table* LEVEL, const Value& SEEDS)
{
	Value N_ = Seed_neighbor(c, S, dir, {}, SEEDS);
	if (!N_) throw std::runtime_error("assertion failed: N");
	for (double k = 1; k <= long_ - 1; ++k)
	{
		N_ = Seed_neighbor(c, T(N_), Geom::Right(dir), {}, SEEDS);
		if (!N_)
		{
			S->Set("error", B(true));
			throw std::runtime_error("assertion failed: N");
		}
	}
	return Edge_new(c, kind, N_, 10 - dir, long_, LEVEL, SEEDS);
}

// seed.lua:1450
Value Chunk_create_edge(Context& c, Table* chunk, Table* LEVEL, const Value& kind, int side, const Value& SEEDS)
{
	double sx = 0, sy = 0;
	if (side == 2) { sx = N(Get(chunk, "sx1")); sy = N(Get(chunk, "sy1")) - 1; }
	if (side == 8) { sx = N(Get(chunk, "sx2")); sy = N(Get(chunk, "sy2")) + 1; }
	if (side == 4) { sx = N(Get(chunk, "sx1")) - 1; sy = N(Get(chunk, "sy2")); }
	if (side == 6) { sx = N(Get(chunk, "sx2")) + 1; sy = N(Get(chunk, "sy1")); }
	if (!Seed_valid(c, sx, sy)) throw std::runtime_error("assertion failed: Seed_valid(sx, sy)");

	const double long_ = Geom::VertSel(side, N(Get(chunk, "sw")), N(Get(chunk, "sh")));
	const Value S = SeedAt(SEEDS, sx, sy);
	if (!S) return {};
	Table* E = Edge_new(c, kind, S, 10 - side, long_, LEVEL, SEEDS);
	E->Set("other_area", Get(chunk, "area"));
	return E;
}

// area.lua:1775
void Area_find_inner_points(Context& c, Table* LEVEL, const Value& SEEDS)
{
	auto collect_inner_points = [&](const Value& A) {
		for (const auto& [_, S] : Pairs("scripts/area.lua:1780", T(A["seeds"])))
		{
			const Value diagonal = S["diagonal"];
			if (diagonal == Value(9)) continue;
			if (diagonal == Value(3) || diagonal == Value(7)) continue;

			const Value NA = Seed_neighbor(c, T(S), 4, {}, SEEDS);
			const Value NB = Seed_neighbor(c, T(S), 2, {}, SEEDS);
			if (!(NA && NA["area"] == A)) continue;
			if (!(NB && NB["area"] == A)) continue;

			const Value NC = Seed_neighbor(c, T(NA), 2, {}, SEEDS);
			const Value ND = Seed_neighbor(c, T(NB), 4, {}, SEEDS);
			if (!(NC && NC["area"] == A)) continue;
			if (ND != NC) continue;

			Table* corner = Corner_lookup(LEVEL, N(S["sx"]), N(S["sy"]));
			corner->Set("inner_point", A);
			T(A["inner_points"])->Insert(corner);
		}
	};

	for (const auto& [_, A] : Pairs("scripts/area.lua:1816", T(Get(LEVEL, "areas"))))
	{
		collect_inner_points(A);
		T(A)->Set("openness", double(T(A["inner_points"])->Length()) / N(A["svolume"]));
		if (A["room"])
		{
			Table* R = T(A["room"]);
			if (!Get(R, "openness")) R->Set("openness", A["openness"]);
			else R->Set("openness", (N(Get(R, "openness")) + N(A["openness"])) / 2);
		}
	}
}

// area.lua:1907
void Area_closet_edges(Context& c, Table* LEVEL, const Value& SEEDS)
{
	for (const auto& [_, R] : Pairs("scripts/area.lua:1926", T(Get(LEVEL, "rooms"))))
		for (const auto& [_2, CL] : Pairs("scripts/area.lua:1927", T(R["closets"])))
		{
			Table* chunk = T(CL);
			const Value E = Chunk_create_edge(c, chunk, LEVEL, "nothing", int(N(Get(chunk, "from_dir"))), SEEDS);
			T(E)->Set("is_wallish", B(true));
			Table* edges = c.New();
			edges->Insert(E);
			chunk->Set("edges", edges);
			// killed joiners need the edge to be ignored
			if (Is(Get(chunk, "content"), "void")) T(E)->Set("kind", "ignore");
		}
}
}
