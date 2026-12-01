// SPDX-License-Identifier: GPL-3.0-or-later
// Port of Obsidian v20 (cdb1b64d) scripts/room.lua:711-971 and 2345-2474
// (skies, door textures, doors, joiners and hallway pieces), plus
// area.lua:677 (Junction_calc_wall_tex) and connect.lua:162 (get_lock_reqs).
// Copyright (C) 2006-2017 Andrew Apted, 2018-2022 MsrSgtShooterPerson and the
// Obsidian team. GPL-2.0-or-later, used under the GPLv3 option.
#include "v20_connect.h"
#include "v20_geom.h"
#include "v20_prefab.h"
#include "v20_quest.h"
#include "v20_room.h"
#include "v20_seed.h"

#include <functional>
#include <set>

namespace BloomProc::Obsidian::V20
{
using namespace Lua;

namespace
{
const Value& Need(const Value& v)
{
	if (!v) throw std::runtime_error("assertion failed!");
	return v;
}

// util.lua:1348
std::pair<const char*, int> CategorizeShape(bool d2, bool d4, bool d6, bool d8)
{
	std::string s;
	if (d2) s += '2';
	if (d4) s += '4';
	if (d6) s += '6';
	if (d8) s += '8';
	if (s.empty()) return { "N", 2 };
	if (s == "2") return { "U", 2 };
	if (s == "4") return { "U", 4 };
	if (s == "6") return { "U", 6 };
	if (s == "8") return { "U", 8 };
	if (s == "28") return { "I", 2 };
	if (s == "46") return { "I", 4 };
	if (s == "24") return { "L", 2 };
	if (s == "26") return { "L", 2 };
	if (s == "48") return { "L", 4 };
	if (s == "68") return { "L", 6 };
	if (s == "246") return { "T", 2 };
	if (s == "248") return { "T", 4 };
	if (s == "268") return { "T", 6 };
	if (s == "468") return { "T", 8 };
	return { "P", 2 };
}
}

// area.lua:677
Value Junction_calc_wall_tex(const Value& A1, const Value& A2)
{
	const bool A1edge = Is(A1, "map_edge");
	const bool A2edge = Is(A2, "map_edge");
	auto field = [](const Value& A, const char* k) { return A.IsTable() ? A[k] : Value{}; };

	if (field(A1, "room"))
		if (A1["room"]["exit_facade"])
			return field(A2, "facade_crap") ? A1["room"]["alt_exit_facade"] : A1["room"]["exit_facade"];

	if (field(A1, "is_natural_park")) return A1["zone"]["nature_facade"];

	if (A1edge || A2edge)
	{
		if (field(A1, "zone")) return A1["zone"]["facade_mat"];
		if (field(A2, "zone")) return A2["zone"]["facade_mat"];
	}

	if (!(field(A1, "zone") == field(A2, "zone")))
	{
		if (A1["room"] && !A1["is_outdoor"]) return Need(A1["room"]["main_tex"]);
		if (A1["is_boundary"] && A1["touches_edge"] && field(A2, "is_boundary")) return A1["zone"]["facade_mat"];
		if (A1["room"] && A1["room"]["is_natural_park"]) return Need(A1["room"]["main_tex"]);
		return Need(A1["zone"]["facade_mat"]);
	}

	if (A1["is_outdoor"] && Area_is_indoor(A2))
	{
		if (A1["room"] && A1["room"]["is_natural_park"]) return Need(A1["room"]["main_tex"]);
		if (A2["facade_crap"]) return A2["facade_crap"];
		return Need(A1["zone"]["facade_mat"]);
	}

	if (A1["room"])
	{
		if (A1["room"]["is_outdoor"] && A1["is_porch"]) return Need(A1["zone"]["facade_mat"]);
		return Need(A1["room"]["main_tex"]);
	}
	return Need(A1["zone"]["fence_mat"]);
}

// connect.lua:162
void Conn_get_lock_reqs(const Value& C, Table* reqs)
{
	if (C["is_secret"])
	{
		reqs->Set("key", "secret");
		return;
	}
	if (!C["lock"]) return;
	const Value lock = C["lock"];
	const auto goals = T(lock["goals"])->Length();
	if (Is(lock["kind"], "intraroom")) reqs->Set("key", "barred");
	else if (goals == 2) throw std::runtime_error("Locked double");
	else if (goals == 3) reqs->Set("key", "k_ALL");
	else reqs->Set("key", lock["goals"][1]["item"]);
}

// room.lua:711
void Room_prepare_skies(Context& c, Table* LEVEL)
{
	for (const auto& [_, Z] : Pairs("scripts/room.lua:727", T(Get(LEVEL, "zones"))))
	{
		double h = 144;
		if (Odds(c, 2)) h = 256;
		else if (Odds(c, 10)) h = 192;
		T(Z)->Set("sky_add_h", h);
	}
}

// room.lua:734
void Room_reckon_door_tex(Context& c, Table* LEVEL)
{
	(void)c;
	auto visit_conn = [](Value E1, Value E2) {
		if (E1.IsNil()) return;
		Need(E2);
		Value A1 = Need(E1["area"]);
		Value A2 = Need(E2["area"]);
		for (int pass = 1; pass <= 2; ++pass)
		{
			T(E1)->Set("wall_mat", Junction_calc_wall_tex(A1, A2));
			std::swap(A1, A2);
			std::swap(E1, E2);
		}
	};
	for (const auto& [_, C] : Pairs("scripts/room.lua:754", T(Get(LEVEL, "conns"))))
		if (Is(C["kind"], "edge"))
		{
			visit_conn(C["E1"], C["E2"]);
			visit_conn(C["F1"], C["F2"]);
		}
}

// room.lua:764
void Room_pick_joiner_prefab(Context& c, Table* LEVEL, const Value& C, const Value& chunk)
{
	Need(chunk);
	Table* reqs = Chunk_base_reqs(c, T(chunk), chunk["from_dir"]);
	bool none_ok = true; // v20: none_ok = "not_ok" is a truthy string

	reqs->Set("kind", C["kind"]);
	reqs->Set("shape", Need(chunk["shape"]));

	if (Is(C["kind"], "joiner"))
	{
		const Value A1 = chunk["from_area"];
		const Value A2 = chunk["dest_area"];
		reqs->Set("env", Room_get_env(T(A1["room"])));
		reqs->Set("neighbor", Room_get_env(T(A2["room"])));
		if (A1["floor_group"] && A1["floor_group"]["wall_group"]) reqs->Set("group", Need(A1["floor_group"]["wall_group"]));
		if (A2["floor_group"] && A2["floor_group"]["wall_group"]) reqs->Set("group", Need(A2["floor_group"]["wall_group"]));
	}
	else if (Is(C["kind"], "terminator"))
		reqs->Set("group", Need(chunk["area"]["room"]["hall_group"]));

	Conn_get_lock_reqs(C, reqs);

	if (Is(C["kind"], "terminator"))
	{
		none_ok = false;
		if (Is(reqs->Get("shape"), "N")) reqs->Set("shape", "I");
	}

	T(chunk)->Set("prefab_def", Fab_pick(c, LEVEL, reqs, none_ok));
	if (!chunk["prefab_def"])
	{
		reqs->Set("group", Value{});
		T(chunk)->Set("prefab_def", Fab_pick(c, LEVEL, reqs));
	}

	if (Is(C["kind"], "joiner") && Is(chunk["shape"], "I"))
	{
		bool flip_it = false;
		if (N(C["R1"]["lev_along"]) > N(C["R2"]["lev_along"])) flip_it = true;
		if (chunk["prefab_def"]["can_flip"] && Odds(c, 50)) flip_it = !flip_it;
		const Value force = chunk["prefab_def"]["force_flip"];
		if (!force.IsNil()) flip_it = force.Truthy();
		if (flip_it) Chunk_flip(T(chunk));
	}
}

// room.lua:842
void Room_pick_edge_prefab(Context& c, Table* LEVEL, const Value& C)
{
	auto make_fence = [&](const Value& E) {
		T(E)->Set("kind", "fence");
		T(E)->Set("fence_mat", Need(E["area"]["zone"]["fence_mat"]));
		T(E["area"]["room"]["locked_fences"])->Insert(E);
	};

	if (c.Global("THEME")["no_doors"]) return;

	Table* STYLE = T(c.Global("STYLE"));
	const double indoor_prob = StyleSel(STYLE, "doors", 0, 15, 35, 65);
	const double outdoor_prob = StyleSel(STYLE, "doors", 0, 70, 90, 100);

	Value E = C["E1"];
	if (!Is(E["kind"], "doorway")) E = C["E2"];
	if (!Is(E["kind"], "doorway")) throw std::runtime_error("assertion failed: E.kind == doorway");

	Value R1 = C["R1"];
	Value R2 = C["R2"];
	if (!(R1 == E["area"]["room"])) std::swap(R1, R2);
	if (N(R1["lev_along"]) > N(R2["lev_along"])) T(E)->Set("flip_it", B(true));

	Table* reqs = c.New();
	reqs->Set("kind", "arch");
	reqs->Set("seed_w", Need(E["long"]));

	Value goal;
	if (Geom::IsCorner(int(N(E["dir"]))))
	{
		reqs->Set("where", "diagonal");
		reqs->Set("seed_h", reqs->Get("seed_w"));
	}
	else
		reqs->Set("where", "edge");

	reqs->Set("env", Room_get_env(T(R1)));
	reqs->Set("neighbor", Room_get_env(T(R2)));

	Conn_get_lock_reqs(C, reqs);

	if (C["lock"])
	{
		reqs->Set("kind", "door");
		goal = C["lock"]["goals"][1];
		T(E)->Set("door_tag", goal["tag"]);
		T(C)->Set("is_door", B(true));
		T(C)->Set("fresh_floor", B(true));
		if (R1["is_outdoor"] && R2["is_outdoor"] && Is(goal["kind"], "LOCAL_SWITCH") && Odds(c, 80 + 20))
		{
			reqs->Set("kind", "fence");
			make_fence(E);
		}
	}
	else if (C["is_secret"])
	{
		reqs->Set("kind", "door");
		T(C)->Set("is_door", B(true));
		if (R1["is_outdoor"] && R2["is_outdoor"])
		{
			reqs->Set("kind", "fence");
			make_fence(E);
		}
	}
	else
	{
		double prob = indoor_prob;
		if (R1["is_outdoor"] || R2["is_outdoor"]) prob = outdoor_prob;
		if (Odds(c, prob)) T(C)->Set("is_door", B(true));
	}

	T(E)->Set("prefab_def", Fab_pick(c, LEVEL, reqs));
	if (goal) T(goal)->Set("action", E["prefab_def"]["door_action"]);
}

// room.lua:968
void Room_reckon_doors(Context& c, Table* LEVEL)
{
	for (const auto& [_, C] : Pairs("scripts/room.lua:969", T(Get(LEVEL, "conns"))))
	{
		if (Is(C["kind"], "edge")) Room_pick_edge_prefab(c, LEVEL, C);
		else if (Is(C["kind"], "joiner")) Room_pick_joiner_prefab(c, LEVEL, C, C["joiner_chunk"]);
	}
}

// room.lua:2345
void Room_prepare_hallways(Context& c, Table* LEVEL)
{
	auto pick_hallway_fab = [&](const Value& chunk) {
		Need(chunk["from_dir"]);
		Need(chunk["shape"]);
		Table* reqs = Chunk_base_reqs(c, T(chunk), chunk["from_dir"]);
		reqs->Set("kind", "hall");
		reqs->Set("shape", chunk["shape"]);
		reqs->Set("group", Need(chunk["area"]["room"]["hall_group"]));
		T(chunk)->Set("prefab_def", Fab_pick(c, LEVEL, reqs));
	};

	std::function<void(const Value&, const Value&, double, std::set<double>&)> flow =
		[&](const Value& R, const Value& piece, double h, std::set<double>& seen) {
			seen.insert(N(piece["id"]));
			T(R["pieces"])->Insert(piece);

			const Value A = piece["area"];
			if (!(A && A["room"] == R))
				throw std::runtime_error("CONGRATULATIONS! You have encountered a very rare error that is caused by the shape grammars! Sorry! This is error is still being looked into!");

			T(A)->Set("prelim_h", h);

			const Value hj = piece["h_join"];
			const auto [shape, cat_dir] = CategorizeShape(hj[2].Truthy(), hj[4].Truthy(), hj[6].Truthy(), hj[8].Truthy());
			Table* P = T(piece);
			P->Set("shape", shape);

			if (piece["is_terminator"] && Is(piece["shape"], "U")) P->Set("shape", "I");

			if (Is(piece["shape"], "L"))
				for (int dir = 2; dir <= 8; dir += 2)
					if (hj[dir] && !(piece["from_dir"] == Value(dir))) P->Set("dest_dir", dir);

			const Value old_dir = piece["from_dir"];
			if (Is(piece["shape"], "T")) P->Set("from_dir", cat_dir);

			if (piece["is_terminator"])
				Room_pick_joiner_prefab(c, LEVEL, Need(piece["conn"]), piece);
			else
			{
				pick_hallway_fab(piece);
				if (piece["prefab_def"]["can_flip"] && Is(piece["shape"], "I"))
					if (Odds(c, 50)) P->Set("hallway_mirror", B(true));
			}

			const double delta_h = N(Or(piece["prefab_def"]["delta_h"], 0));

			for (const auto& [dir, Pn] : Pairs("scripts/room.lua:2433", T(hj)))
			{
				if (seen.count(N(Pn["id"]))) continue;
				double new_h = h;
				if (Is(piece["shape"], "T") && !(piece["from_dir"] == old_dir))
				{
					if (dir == piece["from_dir"])
					{
						if (delta_h != 0) T(A)->Set("prelim_h", N(A["prelim_h"]) - delta_h);
						new_h = new_h - delta_h;
					}
				}
				else
				{
					if (piece["prefab_def"]["can_flip"] && N(R["stair_z_dir"]) == -1)
					{
						new_h = new_h - delta_h;
						T(A)->Set("prelim_h", N(A["prelim_h"]) - delta_h);
						P->Set("hallway_flip", B(true));
					}
					else
						new_h = new_h + delta_h;
				}
				flow(R, Pn, new_h, seen);
			}
		};

	for (const auto& [_, R] : Pairs("scripts/room.lua:2470", T(Get(LEVEL, "rooms"))))
		if (R["is_hallway"])
		{
			T(R)->Set("stair_z_dir", Pick(c, c.List({ -1, 1 })));
			std::set<double> seen;
			flow(R, R["first_piece"], 0, seen);
		}
}
}
