// SPDX-License-Identifier: GPL-3.0-or-later
// Port of Obsidian v20 (cdb1b64d) scripts/seed.lua, area.lua:225-345 and
// room.lua:120-310, 2053-2345. Copyright (C) 2015-2017 Andrew Apted,
// 2018-2022 MsrSgtShooterPerson and the Obsidian team. GPL-2.0-or-later, used
// under the GPLv3 option.
#include "v20_seed.h"

#include "v20_geom.h"

#include <algorithm>
#include <cmath>

namespace BloomProc::Obsidian::V20
{
using namespace Lua;

namespace Lua
{
void SetClass(Context& c, Table* child, const Value& parent)
{
	if (!parent.IsTable()) throw std::runtime_error("assertion failed: table.set_class parent");
	if (!c.inheritMeta)
	{
		c.inheritMeta = c.New();
		c.inheritMeta->Set("__index", Value::Function("scripts/util.lua:651"));
		c.inheritMeta->Set("__tostring", Value::Function("scripts/util.lua:655"));
	}
	child->Set("__parent", parent);
	child->metatable = c.inheritMeta;
}

double AllocId(Table* LEVEL, std::string_view kind)
{
	Table* ids = T(Get(LEVEL, "ids"));
	const Value current = ids->Get(Value(kind));
	const double result = (current ? N(current) : 0) + 1;
	ids->Set(Value(kind), result);
	return result;
}
}

namespace
{
double SEED_W(Context& c) { return N(c.Global("SEED_W")); }
double SEED_H(Context& c) { return N(c.Global("SEED_H")); }
int Dir(const Value& v) { return int(N(v)); }
std::string Num(double v) { return NumberText(v); }
}

// ---------------------------------------------------------------- seed.lua

// seed.lua:207
void Seed_split(Context& c, Table* S, double diagonal)
{
	if (!(diagonal == 1 || diagonal == 3)) throw std::runtime_error("assertion failed: diagonal == 1 or 3");
	if (Get(S, "diagonal")) throw std::runtime_error("assertion failed: not S.diagonal");

	S->Set("diagonal", diagonal);

	Table* S2 = Seed_create(c, N(Get(S, "sx")), N(Get(S, "sy")), N(Get(S, "x1")), N(Get(S, "y1")));

	S2->Set("diagonal", 10 - diagonal);

	S2->Set("x1", Get(S, "x1")); S2->Set("y1", Get(S, "y1"));
	S2->Set("x2", Get(S, "x2")); S2->Set("y2", Get(S, "y2"));

	S2->Set("edge_of_map", Get(S, "edge_of_map"));

	const std::string base = "SEED [" + Num(N(Get(S, "sx"))) + "," + Num(N(Get(S, "sy")));
	S->Set("name", base + ",B]");
	S2->Set("name", base + ",T]");

	// link fake seed with real one
	S->Set("top", S2); S2->Set("bottom", S);

	Seed_calc_mid_point(S);
	Seed_calc_mid_point(S2);
}

// seed.lua:234
void Seed_join_halves(Table* S)
{
	if (!Get(S, "diagonal")) throw std::runtime_error("assertion failed: S.diagonal");
	if (!Get(S, "top") || Get(S, "bottom")) throw std::runtime_error("assertion failed: S.top and not S.bottom");

	Table* S2 = T(Get(S, "top"));

	S->Set("diagonal", Value{});
	S->Set("top", Value{});

	S->Set("name", "SEED [" + Num(N(Get(S, "sx"))) + "," + Num(N(Get(S, "sy"))) + "]");

	Seed_calc_mid_point(S);

	S2->Set("name", "DEAD_" + Get(S2, "name").AsString());
	S2->Set("is_dead", B(true));
	S2->Set("diagonal", "dead");

	S2->Set("area", Value{});
	S2->Set("room", Value{});
	S2->Set("edge", Value{});
}

// seed.lua:260
Value Seed_raw_neighbor(Context& c, Table* S, int dir, double dist, const Value& SEEDS)
{
	const auto [nx, ny] = Geom::Nudge(N(Get(S, "sx")), N(Get(S, "sy")), dir, dist == 0 ? 1 : dist);
	if (nx < 1 || nx > SEED_W(c) || ny < 1 || ny > SEED_H(c)) return {};
	return SeedAt(SEEDS, nx, ny);
}

// seed.lua:280
Value Seed_neighbor(Context& c, Table* S, int dir, const Value& nodir, const Value& SEEDS)
{
	const Value diagonal = Get(S, "diagonal");

	// handle square seeds
	if (!diagonal)
	{
		if (!(dir == 2 || dir == 4 || dir == 6 || dir == 8)) return nodir;

		const Value N_ = Seed_raw_neighbor(c, S, dir, 0, SEEDS);
		if (N_)
		{
			const Value nd = N_["diagonal"];
			if (dir == 2 && nd) return N_["top"];
			if (dir == 4 && nd == Value(1)) return N_["top"];
			if (dir == 6 && nd == Value(3)) return N_["top"];
		}
		return N_;
	}

	// handle diagonal seeds
	const double d = N(diagonal);
	if ((d == 7 || d == 9) && dir == 8) return Seed_raw_neighbor(c, S, dir, 0, SEEDS);

	if ((d == 1 || d == 3) && dir == 2)
	{
		const Value N_ = Seed_raw_neighbor(c, S, dir, 0, SEEDS);
		if (N_ && N_["diagonal"]) return N_["top"];
		return N_;
	}

	if ((d == 1 || d == 7) && dir == 4)
	{
		const Value N_ = Seed_raw_neighbor(c, S, dir, 0, SEEDS);
		if (N_ && N_["diagonal"] == Value(1)) return N_["top"];
		return N_;
	}

	if ((d == 3 || d == 9) && dir == 6)
	{
		const Value N_ = Seed_raw_neighbor(c, S, dir, 0, SEEDS);
		if (N_ && N_["diagonal"] == Value(3)) return N_["top"];
		return N_;
	}

	// diagonal directions in directions seeds
	if (d == 1 && dir == 9) return Get(S, "top");
	if (d == 3 && dir == 7) return Get(S, "top");

	if (d == 7 && dir == 3) return Get(S, "bottom");
	if (d == 9 && dir == 1) return Get(S, "bottom");

	return nodir;
}

// seed.lua:338
bool Seed_same_room(Context& c, Table* S, int dir, const Value& SEEDS)
{
	const Value N_ = Seed_neighbor(c, S, dir, {}, SEEDS);
	return N_ && N_["room"] == Get(S, "room");
}

// seed.lua:345
void Seed_calc_mid_point(Table* S)
{
	const double x1 = N(Get(S, "x1")), y1 = N(Get(S, "y1")), x2 = N(Get(S, "x2")), y2 = N(Get(S, "y2"));
	double mx = (x1 + x2) / 2;
	double my = (y1 + y2) / 2;

	const Value diagonal = Get(S, "diagonal");
	if (diagonal == Value(1)) { mx = (x1 + mx) / 2; my = (y1 + my) / 2; }
	else if (diagonal == Value(3)) { mx = (x2 + mx) / 2; my = (y1 + my) / 2; }
	else if (diagonal == Value(7)) { mx = (x1 + mx) / 2; my = (y2 + my) / 2; }
	else if (diagonal == Value(9)) { mx = (x2 + mx) / 2; my = (y2 + my) / 2; }

	S->Set("mid_x", Int(mx));
	S->Set("mid_y", Int(my));
}

// seed.lua:384
std::pair<double, double> Seed_left_corner_coord(Table* S, int dir)
{
	if (Geom::IsCorner(dir)) dir = Geom::Left45(dir);
	const double x1 = N(Get(S, "x1")), y1 = N(Get(S, "y1")), x2 = N(Get(S, "x2")), y2 = N(Get(S, "y2"));
	if (dir == 8) return { x1, y2 };
	if (dir == 2) return { x2, y1 };
	if (dir == 4) return { x1, y1 };
	if (dir == 6) return { x2, y2 };
	throw std::runtime_error("bad dir to SEED:left_corner_coord");
}

// seed.lua:401
std::pair<double, double> Seed_right_corner_coord(Table* S, int dir)
{
	if (Geom::IsCorner(dir)) dir = Geom::Right45(dir);
	const double x1 = N(Get(S, "x1")), y1 = N(Get(S, "y1")), x2 = N(Get(S, "x2")), y2 = N(Get(S, "y2"));
	if (dir == 8) return { x2, y2 };
	if (dir == 2) return { x1, y1 };
	if (dir == 4) return { x1, y2 };
	if (dir == 6) return { x2, y1 };
	throw std::runtime_error("bad dir to SEED:left_corner_coord");
}

// seed.lua:418
std::pair<double, double> Seed_edge_mid_coord(Table* S, int dir)
{
	if (!Get(S, "mid_x")) throw std::runtime_error("assertion failed: S.mid_x");
	const double mx = N(Get(S, "mid_x")), my = N(Get(S, "mid_y"));
	if (dir == 2) return { mx, N(Get(S, "y1")) };
	if (dir == 8) return { mx, N(Get(S, "y2")) };
	if (dir == 4) return { N(Get(S, "x1")), my };
	if (dir == 6) return { N(Get(S, "x2")), my };
	return { mx, my };
}

// seed.lua:457
std::array<double, 4> Seed_line_coords(Table* S, int dir)
{
	double x1 = N(Get(S, "x1")), y1 = N(Get(S, "y1"));
	double x2 = N(Get(S, "x2")), y2 = N(Get(S, "y2"));
	if (dir == 8) y1 = y2;
	if (dir == 2) y2 = y1;
	if (dir == 4) x2 = x1;
	if (dir == 6) x1 = x2;
	if (dir == 2) std::swap(x1, x2);
	if (dir == 6 || dir == 1 || dir == 9) std::swap(y1, y2);
	return { x1, y1, x2, y2 };
}

// seed.lua:531
Table* Seed_create(Context& c, double sx, double sy, double x1, double y1)
{
	Table* S = c.New();
	S->Set("sx", sx);
	S->Set("sy", sy);
	S->Set("x1", x1);
	S->Set("y1", y1);
	S->Set("name", "SEED [" + Num(sx) + "," + Num(sy) + "]");
	S->Set("edge", c.New());
	S->Set("m_cell", c.New());

	const double SEED_SIZE = N(c.Global("SEED_SIZE"));
	S->Set("x2", x1 + SEED_SIZE);
	S->Set("y2", y1 + SEED_SIZE);

	SetClass(c, S, c.Global("SEED_CLASS"));
	Seed_calc_mid_point(S);
	return S;
}

// seed.lua:595
bool Seed_valid(Context& c, double x, double y)
{
	return (x >= 1 && x <= SEED_W(c)) && (y >= 1 && y <= SEED_H(c));
}

// seed.lua:642
void Seed_squarify(Context& c, Table* LEVEL, const Value& SEEDS)
{
	for (double sx = 1; sx <= SEED_W(c); ++sx)
		for (double sy = 1; sy <= SEED_H(c); ++sy)
		{
			Table* S = T(SeedAt(SEEDS, sx, sy));
			if (Get(S, "diagonal") && Get(S, "top")["area"] == Get(S, "area")) Seed_join_halves(S);
		}

	for (const auto& [_, A] : Pairs("scripts/seed.lua:656", T(Get(LEVEL, "areas"))))
		Area_remove_dead_seeds(T(A));
}

// seed.lua:673
Value Seed_from_coord(Context& c, double x, double y, const Value& SEEDS)
{
	const double SEED_SIZE = N(c.Global("SEED_SIZE"));
	double sx = 1 + std::floor((x - N(c.Global("BASE_X"))) / SEED_SIZE);
	double sy = 1 + std::floor((y - N(c.Global("BASE_Y"))) / SEED_SIZE);
	sx = Clamp(1, sx, SEED_W(c));
	sy = Clamp(1, sy, SEED_H(c));
	return SeedAt(SEEDS, sx, sy);
}

// seed.lua:685
std::pair<double, double> Seed_from_loc(Context& c, int loc)
{
	const auto [ix, iy] = Geom::Delta(loc);
	double dx = ix, dy = iy;
	dx = 0.5 + dx * 0.3 + Irange(c, -2, 2) / 20;
	dy = 0.5 + dy * 0.3 + Irange(c, -2, 2) / 20;
	double sx = RandInt(c, SEED_W(c) * dx - 1.5);
	double sy = RandInt(c, SEED_H(c) * dy - 1.5);
	sx = Clamp(1, sx, SEED_W(c));
	sy = Clamp(1, sy, SEED_H(c));
	return { sx, sy };
}

// seed.lua:703
bool Seed_inside_sprout_box(Table* LEVEL, double sx, double sy)
{
	if (sx < N(Get(LEVEL, "sprout_x1")) || sx > N(Get(LEVEL, "sprout_x2"))) return false;
	if (sy < N(Get(LEVEL, "sprout_y1")) || sy > N(Get(LEVEL, "sprout_y2"))) return false;
	return true;
}

// seed.lua:711
bool Seed_inside_boundary(Table* LEVEL, double sx, double sy)
{
	if (sx < N(Get(LEVEL, "walkable_x1")) || sx > N(Get(LEVEL, "walkable_x2"))) return false;
	if (sy < N(Get(LEVEL, "walkable_y1")) || sy > N(Get(LEVEL, "walkable_y2"))) return false;
	return true;
}

// seed.lua:727
Value Seed_alloc_depot(Context& c, Table* LEVEL, const Value& room)
{
	Table* locs = T(Get(LEVEL, "depot_locs"));
	if (Empty(locs)) return {};
	const Value loc = locs->Remove(1);

	Table* DEPOT = c.New();
	DEPOT->Set("room", room);
	DEPOT->Set("x1", loc["x"]);
	DEPOT->Set("y1", loc["y"]);
	DEPOT->Set("skin", c.New());
	T(DEPOT->Get("skin"))->Set("wall", "_ERROR");

	T(Get(LEVEL, "depots"))->Insert(DEPOT);
	return DEPOT;
}

// ---------------------------------------------------------- CHUNK_CLASS

// seed.lua:1251
Table* Chunk_new(Context& c, const Value& SEEDS, Table* LEVEL, const Value& kind, double sx1, double sy1, double sx2, double sy2)
{
	Table* CK = c.New();
	CK->Set("id", AllocId(LEVEL, "chunk"));
	CK->Set("kind", kind);
	CK->Set("sx1", sx1); CK->Set("sy1", sy1);
	CK->Set("sx2", sx2); CK->Set("sy2", sy2);
	CK->Set("sw", sx2 - sx1 + 1);
	CK->Set("sh", sy2 - sy1 + 1);
	CK->Set("encroach", c.New());

	CK->Set("name", "CHUNK_" + Num(N(CK->Get("id"))));

	SetClass(c, CK, c.Global("CHUNK_CLASS"));

	const Value S1 = SeedAt(SEEDS, sx1, sy1);
	const Value S2 = SeedAt(SEEDS, sx2, sy2);

	CK->Set("x1", S1["x1"]); CK->Set("y1", S1["y1"]);
	CK->Set("x2", S2["x2"]); CK->Set("y2", S2["y2"]);

	CK->Set("mx", Mid(N(S1["x1"]), N(S2["x2"])));
	CK->Set("my", Mid(N(S1["y1"]), N(S2["y2"])));
	return CK;
}

// seed.lua:1284
void Chunk_kill_it(Table* CK, const Value& SEEDS)
{
	if (Get(CK, "is_dead")) throw std::runtime_error("assertion failed: not CK.is_dead");

	for (double sx = N(Get(CK, "sx1")); sx <= N(Get(CK, "sx2")); ++sx)
		for (double sy = N(Get(CK, "sy1")); sy <= N(Get(CK, "sy2")); ++sy)
		{
			Table* S = T(SeedAt(SEEDS, sx, sy));
			if (Get(S, "chunk") == Value(CK)) S->Set("chunk", Value{});
		}

	CK->Set("kind", "DEAD_" + Get(CK, "kind").AsString());
	CK->Set("is_dead", B(true));

	CK->Set("area", Value{});
	CK->Set("occupy", Value{});
	CK->Set("shape", Value{});

	CK->Set("sx1", Value{}); CK->Set("sx2", Value{});
	CK->Set("sy1", Value{}); CK->Set("sy2", Value{});

	if (Get(CK, "peer"))
	{
		T(Get(CK, "peer"))->Set("peer", Value{});
		CK->Set("peer", Value{});
	}
}

// seed.lua:1342
bool Chunk_is_slave(Table* chunk)
{
	const Value peer = Get(chunk, "peer");
	if (!peer) return false;
	return N(Get(chunk, "id")) > N(peer["id"]);
}

// seed.lua:1351
bool Chunk_is_must_walk(Table* chunk, const Value& SEEDS)
{
	for (double sx = N(Get(chunk, "sx1")); sx <= N(Get(chunk, "sx2")); ++sx)
		for (double sy = N(Get(chunk, "sy1")); sy <= N(Get(chunk, "sy2")); ++sy)
			if (SeedAt(SEEDS, sx, sy)["must_walk"]) return true;
	return false;
}

namespace
{
template<class Test>
bool ChunkSurroundings(Context& c, Table* chunk, const Value& SEEDS, Test test)
{
	const double sx1 = N(Get(chunk, "sx1")), sy1 = N(Get(chunk, "sy1"));
	const double sx2 = N(Get(chunk, "sx2")), sy2 = N(Get(chunk, "sy2"));
	for (double sx = sx1 - 1; sx <= sx2 + 1; ++sx)
		for (double sy = sy1 - 1; sy <= sy2 + 1; ++sy)
		{
			// only check seeds around the chunk
			if ((sx >= sx1 && sx <= sx2) && (sy >= sy1 && sy <= sy2)) continue;
			if (!Seed_valid(c, sx, sy)) return false;
			const Value S = SeedAt(SEEDS, sx, sy);
			Value A = S["area"];
			if (!(A && test(T(A)))) return false;
			if (S["diagonal"])
			{
				A = S["top"]["area"];
				if (!(A && test(T(A)))) return false;
			}
		}
	return true;
}
}

// seed.lua:1364
bool Chunk_is_open_to_sky(Context& c, Table* chunk, Table* R, const Value& SEEDS)
{
	if (!Get(R, "is_outdoor")) return false;
	return ChunkSurroundings(c, chunk, SEEDS, [&](Table* A) {
		if (!Get(A, "is_outdoor")) return false;
		if (Is(Get(A, "mode"), "void")) return false;
		if (Get(A, "room") && Get(A, "room") != Value(R)) return false;
		if (Is(Get(A, "mode"), "scenic") && Get(A, "face_room") != Value(R)) return false;
		if (Is(Get(A, "border_type"), "no_vista")) return false;
		return true;
	});
}

// seed.lua:1405
bool Chunk_is_open_to_room(Context& c, Table* chunk, Table* R, const Value& SEEDS)
{
	if (Get(R, "is_outdoor")) return false;
	return ChunkSurroundings(c, chunk, SEEDS, [&](Table* A) {
		if (Get(A, "room") != Value(R)) return false;
		const Value mode = Get(A, "mode");
		return Is(mode, "floor") || Is(mode, "nature") || Is(mode, "liquid");
	});
}

// seed.lua:1490
void Chunk_flip(Table* chunk)
{
	const Value A1 = Get(chunk, "from_area");
	const Value A2 = Get(chunk, "dest_area");
	chunk->Set("from_area", A2);
	chunk->Set("dest_area", A1);

	if (Is(Get(chunk, "shape"), "L"))
	{
		const Value from = Get(chunk, "from_dir"), dest = Get(chunk, "dest_dir");
		chunk->Set("from_dir", dest);
		chunk->Set("dest_dir", from);
	}
	else
	{
		chunk->Set("from_dir", 10 - N(Get(chunk, "from_dir")));
		if (Get(chunk, "dest_dir")) chunk->Set("dest_dir", 10 - N(Get(chunk, "dest_dir")));
	}

	chunk->Set("is_flipped", B(!Get(chunk, "is_flipped")));
}

// ----------------------------------------------------------- AREA_CLASS

// area.lua:228
Table* Area_new(Context& c, Table* LEVEL, const Value& mode)
{
	Table* A = c.New();
	A->Set("id", AllocId(LEVEL, "area"));
	A->Set("mode", mode);
	A->Set("svolume", 0);
	A->Set("conns", c.New());
	A->Set("seeds", c.New());
	A->Set("neighbors", c.New());
	A->Set("corner_neighbors", c.New());
	A->Set("edges", c.New());
	A->Set("inner_points", c.New());
	A->Set("floor_brushes", c.New());
	A->Set("side_edges", c.New());

	A->Set("name", "AREA_" + Num(N(A->Get("id"))));

	SetClass(c, A, c.Global("AREA_CLASS"));
	T(Get(LEVEL, "areas"))->Insert(A);
	return A;
}

// area.lua:256
void Area_kill_it(Context& c, Table* A, Table* LEVEL, bool remove_from_room, const Value& SEEDS)
{
	(void)c;
	if (Get(A, "is_dead")) throw std::runtime_error("assertion failed: not A.is_dead");

	if (Is(Get(A, "mode"), "chunk")) Chunk_kill_it(T(Get(A, "chunk")), SEEDS);

	KillElem(T(Get(LEVEL, "areas")), A);

	if (Get(A, "room") && remove_from_room) KillElem(T(Get(A, "room")["areas"]), A);

	A->Set("id", -1);
	A->Set("name", "DEAD_" + Get(A, "name").AsString());
	A->Set("is_dead", B(true));

	A->Set("mode", "DEAD");
	A->Set("kind", "DEAD");

	A->Set("room", Value{});
	A->Set("zone", Value{});
	A->Set("conns", Value{});
	A->Set("chunk", Value{});

	for (const auto& [_, S] : Pairs("scripts/area.lua:286", T(Get(A, "seeds"))))
	{
		T(S)->Set("area", Value{});
		T(S)->Set("room", Value{});
	}
}

// area.lua:293
std::array<double, 4> Area_calc_seed_bbox(Table* A)
{
	const Value first_S = At(Get(A, "seeds"), 1);
	double sx1 = N(first_S["sx"]), sy1 = N(first_S["sy"]);
	double sx2 = sx1, sy2 = sy1;
	for (const auto& [_, S] : Pairs("scripts/area.lua:299", T(Get(A, "seeds"))))
	{
		sx1 = std::min(sx1, N(S["sx"]));
		sy1 = std::min(sy1, N(S["sy"]));
		sx2 = std::max(sx2, N(S["sx"]));
		sy2 = std::max(sy2, N(S["sy"]));
	}
	return { sx1, sy1, sx2, sy2 };
}

// area.lua:311
std::array<double, 4> Area_calc_real_bbox(Table* A, const Value& SEEDS)
{
	const auto [sx1, sy1, sx2, sy2] = Area_calc_seed_bbox(A);
	const Value S1 = SeedAt(SEEDS, sx1, sy1);
	const Value S2 = SeedAt(SEEDS, sx2, sy2);
	return { N(S1["x1"]), N(S1["y1"]), N(S2["x2"]), N(S2["y2"]) };
}

// area.lua:321
void Area_remove_dead_seeds(Table* A)
{
	Table* seeds = T(Get(A, "seeds"));
	for (size_t i = seeds->Length(); i >= 1; --i)
		if (seeds->Get(double(i))["is_dead"]) seeds->Remove(i);
}

// area.lua:330
void Area_calc_volume(Table* A)
{
	double vol = 0;
	for (const auto& [_, S] : Pairs("scripts/area.lua:333", T(Get(A, "seeds"))))
		vol = S["diagonal"] ? vol + 0.5 : vol + 1;
	A->Set("svolume", vol);
}

// ----------------------------------------------------------- ROOM_CLASS

// room.lua:122
Table* Room_new(Context& c, Table* LEVEL)
{
	const double id = AllocId(LEVEL, "room");
	Table* R = c.New();
	R->Set("id", id);
	R->Set("name", "ROOM_" + Num(id));
	R->Set("svolume", 0);
	R->Set("total_inner_points", 0);
	R->Set("num_windows", 0);
	R->Set("need_teleports", 0);
	for (const char* list : { "areas", "seeds", "conns", "internal_conns", "temp_areas", "goals", "teleporters",
		"weapons", "items", "closet_items", "mon_spots", "item_spots", "big_spots", "entry_spots",
		"important_spots", "floor_chunks", "ceil_chunks", "liquid_chunks", "closets", "stairs", "joiners",
		"pieces", "cages", "traps", "triggers", "aversions" })
		R->Set(list, c.New());
	R->Set("used_chunks", 0);
	for (const char* list : { "floor_mats", "ceil_mats", "floor_groups", "ceil_groups", "solid_ents",
		"exclusions", "avoid_mons", "locked_fences" })
		R->Set(list, c.New());
	R->Set("hazard_health", 0);
	R->Set("scenic_fences", c.New());

	SetClass(c, R, c.Global("ROOM_CLASS"));
	T(Get(LEVEL, "rooms"))->Insert(R);
	return R;
}

// room.lua:191
void Room_add_area(Table* R, Table* A)
{
	if (Get(R, "is_dead")) throw std::runtime_error("assertion failed: not R.is_dead");
	A->Set("room", R);
	A->Set("is_outdoor", Get(R, "is_outdoor"));
	T(Get(R, "areas"))->Insert(A);
	R->Set("svolume", N(Get(R, "svolume")) + N(Get(A, "svolume")));
	R->Set("total_inner_points", N(Get(R, "total_inner_points")) + double(T(Get(A, "inner_points"))->Length()));
}

// room.lua:204
Value Room_get_env(Table* R)
{
	if (Get(R, "is_hallway")) return "hallway";
	if (Get(R, "is_cave")) return "cave";
	if (Get(R, "is_park")) return "park";
	if (Get(R, "is_outdoor")) return "outdoor";
	return "building";
}

// room.lua:216
double Room_rough_size(Table* R)
{
	double count = 0;
	for (const auto& [_, A] : Pairs("scripts/room.lua:219", T(Get(R, "areas"))))
		count = count + double(T(A["seeds"])->Length());
	return count;
}

// room.lua:227
double Room_num_floors(Table* R)
{
	double count = 0;
	for (const auto& [_, A] : Pairs("scripts/room.lua:230", T(Get(R, "areas"))))
		if (Is(A["mode"], "floor")) count = count + 1;
	return count;
}

// room.lua:240
void Room_kill_it(Context& c, Table* R, Table* LEVEL, const Value& SEEDS)
{
	if (Get(R, "is_dead")) throw std::runtime_error("assertion failed: not R.is_dead");

	for (const auto& [_, C] : Pairs("scripts/room.lua:245", T(Get(LEVEL, "conns"))))
		if (C["R1"] == Value(R) || C["R2"] == Value(R)) throw std::runtime_error("Killed a connected room!");

	KillElem(T(Get(LEVEL, "rooms")), R);

	// remove from the trunk object
	KillElem(T(Get(R, "trunk")["rooms"]), R);

	for (const auto& [_, A] : Pairs("scripts/room.lua:256", T(Get(R, "areas"))))
		Area_kill_it(c, T(A), LEVEL, false, SEEDS);

	R->Set("name", "DEAD_" + Get(R, "name").AsString());
	R->Set("is_dead", B(true));

	R->Set("areas", Value{});
	R->Set("trunk", Value{});

	R->Set("sx1", Value{});
	R->Set("areas", Value{});
}

// room.lua:272
void Room_try_collect_seed(Table* R, const Value& S)
{
	if (!S["area"]) return;
	if (S["area"]["room"] != Value(R)) return;

	T(S)->Set("room", R);
	T(Get(R, "seeds"))->Insert(S);

	const auto or_value = [&](const char* key, double fallback) { const Value v = Get(R, key); return v ? N(v) : fallback; };
	R->Set("sx1", std::min(or_value("sx1", 999), N(S["sx"])));
	R->Set("sy1", std::min(or_value("sy1", 999), N(S["sy"])));
	R->Set("sx2", std::max(or_value("sx2", -999), N(S["sx"])));
	R->Set("sy2", std::max(or_value("sy2", -999), N(S["sy"])));
}

// room.lua:289
void Room_collect_seeds(Context& c, Table* R, const Value& SEEDS)
{
	for (double sx = 1; sx <= SEED_W(c); ++sx)
		for (double sy = 1; sy <= SEED_H(c); ++sy)
		{
			const Value S = SeedAt(SEEDS, sx, sy);
			const Value S2 = S["top"];
			Room_try_collect_seed(R, S);
			if (S2) Room_try_collect_seed(R, S2);
		}

	if (!Get(R, "sx1")) throw std::runtime_error("Room with no seeds!");

	R->Set("sw", N(Get(R, "sx2")) - N(Get(R, "sx1")) + 1);
	R->Set("sh", N(Get(R, "sy2")) - N(Get(R, "sy1")) + 1);
}

// room.lua:2053
void Room_set_kind(Context& c, Table* R, bool is_hallway, bool is_outdoor, bool is_cave, Table* LEVEL)
{
	Table* STYLE = T(c.Global("STYLE"));
	R->Set("is_hallway", B(is_hallway));
	R->Set("is_outdoor", B(is_outdoor));
	R->Set("is_cave", B(is_cave));

	if (is_hallway) R->Set("name", "HALLWAY_" + Num(N(Get(R, "id"))));

	// determine if outdoor room should be a park
	if (is_outdoor && !(is_hallway || is_cave || Get(R, "is_street").Truthy()) && N(Get(R, "id")) != 1)
	{
		double park_prob = StyleSel(STYLE, "parks", 0, 22, 45, 90);
		if (Get(LEVEL, "is_nature")) park_prob = 100;
		if (Odds(c, park_prob)) R->Set("is_park", B(true));
	}

	if (Get(R, "is_park"))
	{
		double nature_park_prob = StyleSel(STYLE, "natural_parks", 0, 33, 66, 90);
		if (Get(LEVEL, "is_nature")) nature_park_prob = Clamp(50, nature_park_prob * 2, 100);

		if (Odds(c, nature_park_prob))
		{
			R->Set("is_natural_park", B(true));
			for (const auto& [_, A] : Pairs("scripts/room.lua:2083", T(Get(R, "areas"))))
				T(A)->Set("is_natural_park", B(true));
		}
	}

	if (Get(LEVEL, "is_nature") && !Get(R, "is_outdoor") && !is_hallway) R->Set("is_cave", B(true));

	for (const auto& [_, A] : Pairs("scripts/room.lua:2093", T(Get(R, "areas"))))
		T(A)->Set("is_outdoor", Get(R, "is_outdoor"));
}

// room.lua:2100
bool Room_choose_kind(Context& c, Table* R, const Value& last_R, Table* LEVEL)
{
	Table* STYLE = T(c.Global("STYLE"));
	double out_prob;
	if (!last_R) out_prob = StyleSel(STYLE, "outdoors", 0, 30, 60, 100);
	else if (last_R["is_outdoor"]) out_prob = StyleSel(STYLE, "outdoors", 0, 15, 35, 80);
	else out_prob = StyleSel(STYLE, "outdoors", 0, 30, 60, 100);

	// alternating outdoors
	if (Get(LEVEL, "alternating_outdoors") && last_R) out_prob = last_R["is_outdoor"] ? 0 : 100;

	if (!Get(LEVEL, "has_outdoors")) out_prob = 0;

	if (last_R && last_R["is_street"]) out_prob = out_prob * 0.25;

	const bool is_outdoor = Odds(c, out_prob);

	if (Get(LEVEL, "is_nature") && is_outdoor) R->Set("is_park", B(true));

	return is_outdoor;
}

namespace
{
// rand.key_by_probs on a numeric-key table literal, in source order.
Value KeyByProbsLiteral(Context& c, std::initializer_list<std::pair<double, double>> entries)
{
	Table* t = c.New();
	for (const auto& [key, prob] : entries) t->Set(key, prob);
	return KeyByProbs(c, t);
}
}

// room.lua:2147
void Room_choose_size(Context& c, Table* LEVEL, Table* R, bool not_big)
{
	Table* STYLE = T(c.Global("STYLE"));
	const Value PARAM = c.Global("PARAM");
	double prob;
	if (not_big) prob = 0;
	else if (Get(R, "is_cave")) prob = 100;
	else if (Get(R, "is_start") || Get(R, "is_exit")) prob = 0;
	else if (Get(R, "is_outdoor")) prob = StyleSel(STYLE, "big_outdoor_rooms", 0, 50, 75, 90);
	else prob = StyleSel(STYLE, "big_rooms", 0, 15, 35, 75);

	if (Odds(c, prob)) R->Set("is_big", B(true));

	const double map_W = N(Get(LEVEL, "map_W"));
	double sum = map_W * 2 / 3 + Range(c, 10, 50);

	if (!Get(R, "is_start") || !Get(R, "is_secret"))
	{
		if (Get(LEVEL, "size_multiplier")) sum = sum * N(Get(LEVEL, "size_multiplier"));

		if (Is(Get(LEVEL, "size_consistency"), "strict"))
		{
			if (!Get(LEVEL, "strict_size")) LEVEL->Set("strict_size", sum);
			sum = N(Get(LEVEL, "strict_size"));
		}

		if (Is(Get(LEVEL, "size_consistency"), "bounded"))
		{
			const Value parent = Get(R, "grow_parent");
			if (!parent || (parent && parent["is_start"])) R->Set("size_bounded_sum", sum);
			else R->Set("size_bounded_sum", sum * Range(c, 0.75, 1.5));
			sum = N(Get(R, "size_bounded_sum"));
		}
	}

	R->Set("floor_limit", KeyByProbsLiteral(c, { {1, 3}, {2, 4}, {3, 5}, {4, 2}, {5, 1} }));
	R->Set("size_limit", sum * Range(c, 0.75, 1.5));
	if (!Get(R, "floor_limit")) throw std::runtime_error("assertion failed: R.floor_limit");

	if (Get(R, "is_cave"))
	{
		R->Set("size_limit", sum * Range(c, 1.7, 3));
		R->Set("floor_limit", KeyByProbsLiteral(c, { {6, 3}, {7, 2}, {8, 2}, {9, 1}, {10, 1} }));
	}
	else if (Get(R, "is_secret"))
	{
		R->Set("size_limit", sum * Range(c, 0.6, 1.25));
		R->Set("floor_limit", KeyByProbsLiteral(c, { {1, 3}, {2, 2}, {3, 1} }));
	}
	else if (Get(R, "is_big"))
	{
		R->Set("size_limit", sum * Range(c, 2, 2.7));
		const double factor = N(KeyByProbsLiteral(c, { {1, 1}, {1.5, 2}, {2, 3}, {2.5, 4}, {3, 2}, {4, 2},
			{5, 1}, {6, 1}, {8, 1}, {10, 1}, {14, 1}, {18, 1} }));
		R->Set("floor_limit", Round(N(Get(R, "floor_limit")) * factor));
	}
	else if (Get(R, "is_park"))
		R->Set("size_limit", sum * N(KeyByProbsLiteral(c, { {2, 2}, {3, 2}, {4, 1.5}, {6, 1}, {8, 1} })));

	if (!Get(R, "is_start") || !Get(R, "is_secret"))
	{
		if (Get(LEVEL, "area_multiplier"))
			R->Set("floor_limit", Int(N(Get(R, "floor_limit")) * N(Get(LEVEL, "area_multiplier"))));
		if (Get(LEVEL, "has_absurd_new_area_rules"))
			R->Set("floor_limit", N(Get(R, "floor_limit")) * 4);
	}

	// Special instructions for procedural gotcha rooms
	if (Get(LEVEL, "is_procedural_gotcha"))
	{
		if (!Get(R, "is_start"))
		{
			R->Set("size_limit", map_W * 20);
			R->Set("floor_limit", Irange(c, 20, 80));
			R->Set("is_big", B(true));
		}
		else
		{
			R->Set("size_limit", map_W * 5);
			R->Set("floor_limit", N(Get(R, "floor_limit")) * 2);
			R->Set("is_big", B(true));
			if (PARAM["bool_boss_gen"] == Value(1)) R->Set("size_limit", map_W * 20);
		}
	}
	else if (Get(R, "is_start"))
	{
		R->Set("size_limit", Int(N(Get(R, "size_limit")) / 3));
		R->Set("floor_limit", Int(N(Get(R, "floor_limit")) / 2));
	}

	if (Get(R, "is_street"))
	{
		const double area = map_W * N(Get(LEVEL, "map_H"));
		R->Set("size_limit", area * 1.3);
		R->Set("floor_limit", area * 0.3);
		R->Set("is_big", B(true));
		R->Set("is_outdoor", B(true));
	}

	// tame teleporter trunks and hallway exits
	const Value parent = Get(R, "grow_parent");
	if ((!parent && !Get(R, "is_start")) || (parent && parent["is_hallway"]))
	{
		R->Set("size_limit", Int(N(Get(R, "size_limit")) / 5));
		R->Set("floor_limit", Int(N(Get(R, "floor_limit")) / 2));
		R->Set("is_big", B(false));
	}
}

// room.lua:359
double Room_prelim_conn_num(Table* R, Table* LEVEL)
{
	double count = 0;
	for (const auto& [_, PC] : Pairs("scripts/room.lua:362", T(Get(LEVEL, "prelim_conns"))))
		if (PC["R1"] == Value(R) || PC["R2"] == Value(R)) count = count + 1;
	return count;
}

// room.lua:372
double Room_calc_walk_vol(Table* R)
{
	double vol = 0;
	for (const auto& [_, A] : Pairs("scripts/room.lua:375", T(Get(R, "areas"))))
	{
		if ((Is(A["mode"], "floor") || Is(A["mode"], "nature")) || (A["chunk"] && Is(A["chunk"]["kind"], "stair")))
		{
			Area_calc_volume(T(A));
			vol = vol + N(A["svolume"]);
		}
	}
	if (vol < 1) vol = 1;
	return vol;
}

// area.lua:374
Value Area_get_height(Table* A)
{
	if (!Get(A, "floor_h")) return {};
	if (!Get(A, "ceil_h")) return {};
	return N(Get(A, "ceil_h")) - N(Get(A, "floor_h"));
}

// seed.lua:1313
Table* Chunk_base_reqs(Context& c, Table* chunk, const Value& dir)
{
	Table* reqs = c.New();
	reqs->Set("where", "seeds");
	reqs->Set("seed_w", Get(chunk, "sw"));
	reqs->Set("seed_h", Get(chunk, "sh"));

	if (dir.IsNumber() && Geom::IsHoriz(int(N(dir))))
	{
		reqs->Set("seed_w", Get(chunk, "sh"));
		reqs->Set("seed_h", Get(chunk, "sw"));
	}

	Value h1, h2;
	if (Get(chunk, "from_area")) h1 = Area_get_height(T(Get(chunk, "from_area")));
	if (Get(chunk, "dest_area")) h2 = Area_get_height(T(Get(chunk, "dest_area")));

	if (h1 && h2) reqs->Set("height", std::min(N(h1), N(h2)));
	else reqs->Set("height", Or(h1, h2));
	return reqs;
}

// area.lua:551
Table* Symmetry_new(Context& c, const Value& kind)
{
	Table* SYM = c.New();
	SYM->Set("kind", kind);
	SYM->Set("transform", Value::Function("scripts/area.lua:440"));
	SYM->Set("conv_dir", Value::Function("scripts/area.lua:512"));
	SYM->Set("on_axis", Value::Function("scripts/area.lua:525"));
	return SYM;
}

// area.lua:525
bool Symmetry_on_axis(Table* sym, double x, double y)
{
	// no axis for 180-degree rotational symmetry
	if (Is(Get(sym, "kind"), "rotate")) return false;
	// on the "wide" version, axis is the line between two seeds
	if (Get(sym, "wide")) return false;

	const double dir = N(Get(sym, "dir"));
	if (dir == 2 || dir == 8) return x == N(Get(sym, "x"));
	if (dir == 4 || dir == 6) return y == N(Get(sym, "y"));

	double dx = N(Get(sym, "x")) - x;
	const double dy = N(Get(sym, "y")) - y;
	if (dir == 3 || dir == 7) dx = -dx;
	return dx == dy;
}

// area.lua:440
Value Symmetry_transform(Context& c, Table* sym, Table* S, const Value& SEEDS)
{
	double x = N(Get(S, "sx")), y = N(Get(S, "sy"));
	const double sx = N(Get(sym, "x")), sy = N(Get(sym, "y"));

	if (Is(Get(sym, "kind"), "rotate"))
	{
		x = N(Get(sym, "x2")) - (x - sx);
		y = N(Get(sym, "y2")) - (y - sy);
		if (!Seed_valid(c, x, y)) return {};
		Value N_ = SeedAt(SEEDS, x, y);
		if (Get(S, "top")) N_ = Or(N_["top"], N_);
		return N_;
	}

	const double dir = N(Get(sym, "dir"));
	const double wide = Get(sym, "wide") ? 1 : 0;
	if (dir == 2 || dir == 8) x = sx * 2 + wide - x;
	if (dir == 4 || dir == 6) y = sy * 2 + wide - y;
	if (dir == 1 || dir == 9) { x = sx + (y - sy); y = sy + (x - sx); }
	if (dir == 3 || dir == 7) { x = sx - (y - sy); y = sy - (x - sx); }

	if (!Seed_valid(c, x, y)) return {};
	Value N_ = SeedAt(SEEDS, x, y);

	if (dir == 2 || dir == 8) return N_;
	if (dir == 4 || dir == 6)
	{
		if (Get(S, "top")) N_ = Or(N_["top"], N_);
		return N_;
	}
	const Value diagonal = Get(S, "diagonal");
	if (dir == 1 || dir == 9)
	{
		if (diagonal == Value(1) || diagonal == Value(9)) { if (Get(S, "top")) N_ = Or(N_["top"], N_); }
		else if (Get(S, "bottom")) N_ = Or(N_["top"], N_);
		return N_;
	}
	if (dir == 3 || dir == 7)
	{
		if (diagonal == Value(3) || diagonal == Value(7)) { if (Get(S, "top")) N_ = Or(N_["top"], N_); }
		else if (Get(S, "bottom")) N_ = Or(N_["top"], N_);
		return N_;
	}
	throw std::runtime_error("Symmetry_conv_dir: weird dir");
}

// area.lua:512
int Symmetry_conv_dir(Table* sym, int dir)
{
	if (Is(Get(sym, "kind"), "rotate")) return 10 - dir;
	const double sdir = N(Get(sym, "dir"));
	if (sdir == 2 || sdir == 8) return Geom::MirrorX(dir);
	if (sdir == 4 || sdir == 6) return Geom::MirrorY(dir);
	if (sdir == 1 || sdir == 9) return Geom::Transpose(dir);
	if (sdir == 3 || sdir == 7) return Geom::Trans37(dir);
	throw std::runtime_error("Symmetry_conv_dir: weird dir");
}
}
