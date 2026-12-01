// SPDX-License-Identifier: GPL-3.0-or-later
// Port of Obsidian v20 (cdb1b64d) junction makers (area.lua:648-939),
// Room_make_windows (room.lua:1160), Room_border_up (room.lua:1475) and
// Cave_join_scenic_borders (cave.lua:5418). Copyright (C) 2006-2017 Andrew
// Apted, 2018-2022 MsrSgtShooterPerson and the Obsidian team.
// GPL-2.0-or-later, used under the GPLv3 option.
#include "v20_area.h"
#include "v20_cave.h"
#include "v20_connect.h"
#include "v20_geom.h"
#include "v20_obsidian.h"
#include "v20_room.h"
#include "v20_seed.h"

#include <algorithm>
#include <cmath>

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

Table* EdgeTable(Context& c, const char* kind, const Value& area)
{
	Table* E = c.New();
	E->Set("kind", kind);
	if (!area.IsNil()) E->Set("area", area);
	return E;
}

void Peer(Table* E1, Table* E2)
{
	E1->Set("peer", E2);
	E2->Set("peer", E1);
}
}

// area.lua:648
void Junction_make_empty(Context& c, const Value& junc)
{
	T(junc)->Set("E1", EdgeTable(c, "nothing", {}));
	T(junc)->Set("E2", EdgeTable(c, "nothing", {}));
}

// area.lua:654
void Junction_make_map_edge(Context& c, const Value& junc)
{
	const Value A = junc["A1"];
	Value mat;
	if (A["room"] && !A["is_outdoor"]) mat = A["room"]["main_tex"];
	else if (A["zone"]) mat = A["zone"]["facade_mat"];
	else mat = "_DEFAULT";
	Need(mat);
	Table* E1 = EdgeTable(c, "wall", A);
	E1->Set("wall_mat", mat);
	T(junc)->Set("E1", E1);
	T(junc)->Set("E2", EdgeTable(c, "nothing", {}));
	if (A["is_outdoor"] && A["floor_h"]) E1->Set("kind", "sky_edge");
}

// area.lua:744
void Junction_make_wall(Context& c, const Value& junc)
{
	const Value PARAM = c.Global("PARAM");
	for (int pass = 1; pass <= 2; ++pass)
	{
		const Value A1 = pass == 1 ? junc["A1"] : junc["A2"];
		const Value A2 = pass == 1 ? junc["A2"] : junc["A1"];
		if (Is(A1["mode"], "void")) continue;
		Table* E = EdgeTable(c, "wall", A1);
		E->Set("wall_mat", Junction_calc_wall_tex(A1, A2));
		double plain_wall_prob = 0;
		if (PARAM["wall_prob"] && !Is(PARAM["wall_prob"], "fab_default"))
		{
			Table* m = c.New();
			m->Set("game", "doomish");
			const char* control = ob_match_game(c, m) ? "PREFAB_CONTROL" : "PREFAB_CONTROL_GENERIC";
			plain_wall_prob = plain_wall_prob + N(Or(c.Global(control)["WALL_REDUCTION_ODDS"][PARAM["wall_prob"]], 0)) * 100;
			plain_wall_prob = Clamp(0, plain_wall_prob, 100);
		}
		if (Odds(c, plain_wall_prob)) E->Set("plain", B(true));
		T(junc)->Set(pass == 1 ? "E1" : "E2", E);
	}
}

// area.lua:842
double Junction_calc_beam_z(const Value& A1, const Value& A2)
{
	double z1 = N(A1["floor_h"]), z2 = N(A2["floor_h"]);
	if (A1["podium_h"]) z1 = z1 + N(A1["podium_h"]);
	if (A2["podium_h"]) z2 = z2 + N(A2["podium_h"]);
	return std::min(z1, z2);
}

// area.lua:855
void Junction_make_fence(Context& c, const Value& junc)
{
	Table* E1 = EdgeTable(c, "fence", {});
	E1->Set("fence_mat", Need(junc["A1"]["zone"]["fence_mat"]));
	E1->Set("fence_top_z", Junction_calc_fence_z(c, junc["A1"], junc["A2"]));
	E1->Set("area", junc["A1"]);
	T(junc)->Set("E1", E1);
	if (!junc["A1"]["room"]["is_outdoor"]) E1->Set("fence_mat", Need(junc["A1"]["room"]["main_tex"]));
	Table* E2 = EdgeTable(c, "nothing", junc["A2"]);
	T(junc)->Set("E2", E2);
	Peer(E1, E2);
}

// area.lua:878
void Junction_make_beams(Context& c, const Value& junc)
{
	Table* E1 = EdgeTable(c, "beams", {});
	E1->Set("fence_mat", Need(junc["A1"]["zone"]["fence_mat"]));
	E1->Set("beam_z", Junction_calc_beam_z(junc["A1"], junc["A2"]));
	E1->Set("area", junc["A1"]);
	T(junc)->Set("E1", E1);
	Table* E2 = EdgeTable(c, "nothing", junc["A2"]);
	T(junc)->Set("E2", E2);
	Peer(E1, E2);
}

// area.lua:896 (always called with "FENCE_MAT_FROM_THEME", "block")
void Junction_make_railing(Context& c, Table* LEVEL, const Value& junc)
{
	const Value A1 = junc["A1"], A2 = junc["A2"];
	const Value PARAM = c.Global("PARAM");
	const double EXTREME_H = N(c.Global("EXTREME_H"));

	const Value fence_mat = A1["room"]["scenic_fences"];
	Value rail_mat = fence_mat["t"];
	Value offset_h = fence_mat["rail_h"];
	if (A1["room"] && A1["room"]["is_exit"] && Get(LEVEL, "exit_scenic_fence_mat"))
	{
		rail_mat = Get(LEVEL, "exit_scenic_fence_mat")["t"];
		offset_h = Get(LEVEL, "exit_scenic_fence_mat")["rail_h"];
	}

	Table* E1 = EdgeTable(c, "railing", {});
	E1->Set("rail_mat", rail_mat);
	E1->Set("rail_block", 1);
	E1->Set("area", A1);
	T(junc)->Set("E1", E1);

	if (PARAM["passable_railings"])
	{
		if (Is(PARAM["passable_railings"], "on_occasion"))
		{
			if (A1["room"] && A2["room"] && !(Is(A1["mode"], "cage") || Is(A2["mode"], "cage")))
			{
				E1->Set("rail_3dmidtex", 1);
				E1->Set("rail_block", {});
			}
		}
		else if (Is(PARAM["passable_railings"], "always"))
		{
			E1->Set("rail_3dmidtex", 1);
			E1->Set("rail_block", {});
		}
	}

	const double z1 = N(Or(Or(A1["max_floor_h"], A1["floor_h"]), -EXTREME_H));
	const double z2 = N(Or(Or(A2["max_floor_h"], A2["floor_h"]), -EXTREME_H));
	E1->Set("rail_z", std::max(z1, z2));
	E1->Set("rail_offset", offset_h);

	Table* E2 = EdgeTable(c, "nothing", A2);
	T(junc)->Set("E2", E2);
	Peer(E1, E2);
}

// cave.lua:5418
void Cave_join_scenic_borders(Context& c, const Value& junc)
{
	const Value A = junc["A1"], Bv = junc["A2"];
	if (Is(A["border_type"], "simple_fence") && Is(Bv["border_type"], "simple_fence"))
	{
		const double diff_h = N(Bv["fence_FLOOR"]["floor_h"]) - N(A["fence_FLOOR"]["floor_h"]);
		if (std::fabs(diff_h) <= 32 && Odds(c, 65))
		{
			const double h = std::max(N(A["fence_FLOOR"]["floor_h"]), N(Bv["fence_FLOOR"]["floor_h"]));
			T(A["fence_FLOOR"])->Set("floor_h", h);
			T(Bv["fence_FLOOR"])->Set("floor_h", h);
		}
		return;
	}
	if (Is(A["border_type"], "ocean") && Is(Bv["border_type"], "ocean"))
	{
		const double h = std::min(N(A["fence_FLOOR"]["floor_h"]), N(Bv["fence_FLOOR"]["floor_h"]));
		T(A["fence_FLOOR"])->Set("floor_h", h);
		T(Bv["fence_FLOOR"])->Set("floor_h", h);
		return;
	}
	if (Is(A["border_type"], "bottomless_drop") && Is(Bv["border_type"], "bottomless_drop")) return;
	Junction_make_wall(c, junc);
}

// room.lua:1160
void Room_make_windows(Context& c, Table* LEVEL, const Value& A1, const Value& A2, const Value& SEEDS)
{
	struct Piece
	{
		Value S;
		int dir;
		double long_;
	};
	std::vector<Piece> edge_list;
	double total_len = 0;

	std::vector<std::string> WINDOW_PATTERNS{ "1", "2", "3", "22", "2-2", "33", "3-3" };
	if (Odds(c, 50)) WINDOW_PATTERNS[5] = "222";

	auto area_can_window = [&](const Value& A) {
		if (!A["room"]) return false;
		if (!A["floor_h"]) return false;
		if (A["room"] && A["room"]["is_cave"]) return false;
		if (Is(A["mode"], "void")) return false;
		if (Is(A["mode"], "scenic")) return false;
		// v20: "kind ~= floor or kind ~= stair" is true for any chunk
		if (A["chunk"]) return false;
		if (A["room"]["is_hallway"]) return false;
		return true;
	};

	auto decide_window_group = [&]() -> Value {
		const Value R1 = A1["room"], R2 = A2["room"];
		Value group1 = A1["zone"]["window_group"];
		Value group2 = A2["zone"]["window_group"];
		if (R1["is_exit"] && Get(LEVEL, "exit_windows"))
		{
			group1 = Get(LEVEL, "exit_windows");
			group2 = Get(LEVEL, "exit_windows");
		}
		if (group1.IsNil()) return group2;
		if (group2.IsNil()) return group1;
		if (!R2) return group1;
		if (N(R1["zone"]["along"]) <= N(R2["zone"]["along"])) return group1;
		return group2;
	};

	auto calc_vertical_space = [&]() -> std::pair<double, double> {
		const Value c1 = A1["ceil_h"], c2 = A2["ceil_h"];
		if (!c1 || !c2) return { -77, -99 };
		Value f1 = Or(A1["max_floor_h"], A1["floor_h"]);
		Value f2 = Or(A2["max_floor_h"], A2["floor_h"]);
		if (A1["room"] && A1["room"]["is_park"]) f1 = A1["room"]["max_floor_h"];
		if (A2["room"] && A2["room"]["is_park"]) f2 = A2["room"]["max_floor_h"];
		double max_f = std::max(N(f1), N(f2));
		const double min_c = std::min(N(c1), N(c2));
		for (const Value& A : { A1, A2 })
			if (A["chunk"] && Is(A["chunk"]["kind"], "stair"))
				max_f = std::max({ N(A["from_area"]["floor_h"]), N(A["dest_area"]["floor_h"]), max_f });
		return { max_f, min_c - max_f };
	};

	auto is_possible_at_seed = [&](const Value& S, int dir) {
		if (!S) return false;
		if (Ne(S["area"], A1)) return false;
		const Value N_ = Seed_neighbor(c, T(S), dir, {}, SEEDS);
		if (!N_) return false;
		if (Ne(N_["area"], A2)) return false;
		if (S["edge"][dir]) return false;
		if (N_["edge"][10 - dir]) return false;
		return true;
	};

	auto neighbor = [&](const Value& S, int dir) -> Value {
		if (!S.IsTable()) throw std::runtime_error("attempt to index a nil value (seed)");
		return Seed_neighbor(c, T(S), dir, {}, SEEDS);
	};

	auto check_for_edge = [&](Value S, int dir, std::vector<Value>& seed_list) {
		if (!is_possible_at_seed(S, dir)) return;
		const int L_dir = Geom::Left(dir), R_dir = Geom::Right(dir);
		Value LS = S, RS = S;
		double long_ = 1;
		auto kill_seed = [&](const Value& K) {
			for (Value& v : seed_list)
				if (v == K) v = "DEAD";
		};
		for (int pass = 1; pass <= 9; ++pass)
		{
			RS = neighbor(RS, R_dir);
			if (!is_possible_at_seed(RS, dir)) break;
			long_ = long_ + 1;
			kill_seed(RS);
		}
		for (int pass = 1; pass <= 9; ++pass)
		{
			LS = neighbor(LS, L_dir);
			if (!is_possible_at_seed(LS, dir)) break;
			S = LS;
			long_ = long_ + 1;
			kill_seed(LS);
		}
		while (long_ >= 9)
		{
			S = neighbor(S, R_dir);
			long_ = long_ - 2;
		}
		if (long_ >= 8) long_ = 7;
		const std::string pattern = WINDOW_PATTERNS.at(size_t(long_) - 1);
		for (const char ch : pattern)
		{
			if (ch == '-')
			{
				S = neighbor(S, R_dir);
				continue;
			}
			const double want_len = double(ch - '0');
			edge_list.push_back({ S, dir, want_len });
			total_len = total_len + want_len;
			for (double i = 1; i <= want_len; ++i) S = neighbor(S, R_dir);
		}
	};

	auto find_window_edges = [&]() {
		for (int dir = 2; dir <= 8; dir += 2)
		{
			Table* copy = T(Copy(c, A1["seeds"]));
			std::vector<Value> seed_list;
			for (size_t i = 1; i <= copy->Length(); ++i) seed_list.push_back(copy->Get(double(i)));
			for (size_t i = 0; i < seed_list.size(); ++i)
			{
				const Value S = seed_list[i];
				if (!Is(S, "DEAD")) check_for_edge(S, dir, seed_list);
			}
		}
	};

	if (!area_can_window(A1)) return;
	if (!Is(A2["mode"], "scenic"))
		if (!area_can_window(A2)) return;

	const Value PARAM = c.Global("PARAM");
	if (PARAM["bool_quiet_start"] == Value(1) && !Get(LEVEL, "is_procedural_gotcha"))
	{
		if (A1["room"] && A1["room"]["is_start"])
			if (A2["room"]) return;
		if (A2["room"] && A2["room"]["is_start"])
			if (A1["room"]) return;
	}

	if (Is(A1["border_type"], "simple_fence") || Is(A2["border_type"], "simple_fence")) return;
	if (Is(A1["border_type"], "no_vista") || Is(A2["border_type"], "no_vista")) return;

	const auto [z, height] = calc_vertical_space();
	if (height < 128) return;

	const Value group = decide_window_group();
	if (!group) return;

	find_window_edges();

	double prob = StyleSel(T(c.Global("STYLE")), "windows", 0, 35, 70, 140);
	if (!A1["is_outdoor"] && !A2["is_outdoor"]) prob = prob * 0.7;
	if (Ne(A1["zone"], A2["zone"])) prob = prob * 0.3;
	if (A1["is_porch"] || A2["is_porch"]) prob = 140;

	// install_windows (room.lua:1387 iterates a plain sequence)
	for (const Piece& E : edge_list)
	{
		double p = prob;
		if (E.long_ >= 2) p = std::min((p + 100) / 2, p * 2.5);
		if ((A1["room"] && A1["room"]["force_windows"]) || (A2["room"] && A2["room"]["force_windows"]) || Odds(c, p))
		{
			if (!E.S.IsTable()) throw std::runtime_error("attempt to index a nil value (window seed)");
			const auto [E1, E2] = Edge_new_pair(c, "window", "nothing", T(E.S), E.dir, E.long_, LEVEL, SEEDS);
			E1->Set("window_z", z);
			E1->Set("window_group", group);
			E1->Set("window_height", height);
			E1->Set("wall_mat", Junction_calc_wall_tex(A1, A2));
			E2->Set("wall_mat", Junction_calc_wall_tex(A2, A1));
		}
	}
}

// room.lua:1475
void Room_border_up(Context& c, Table* LEVEL, const Value& SEEDS)
{
	Table* STYLE = T(c.Global("STYLE"));
	const Value THEME = c.Global("THEME");
	const double omit_fence_prob = N(Pick(c, c.List({ 10, 50, 90 })));
	const double walls_factor = N(Get(LEVEL, "autodetail_group_walls_factor"));

	auto can_omit_fence = [&](const Value& A1, const Value& A2) {
		if (!(Is(A1["mode"], "floor") && A1["room"])) return false;
		if (!(Is(A2["mode"], "floor") && A2["room"])) return false;
		if ((A1["room"] && A1["room"]["is_start"]) || (A2["room"] && A2["room"]["is_start"]))
			if (Odds(c, 80)) return false;
		if (A1["room"]["is_secret"] || A2["room"]["is_secret"]) return false;
		if (N(A1["room"]["lev_along"]) > N(A2["room"]["lev_along"])) return N(A1["floor_h"]) > N(A2["floor_h"]) + 78;
		return N(A2["floor_h"]) > N(A1["floor_h"]) + 78;
	};

	auto can_beam = [&](const Value& A1, const Value& A2, const Value& junction) {
		if (!A1["room"] || !A2["room"]) return false;
		if (A1["ceil_group"] && A2["ceil_group"])
			if (A1["ceil_group"] == A2["ceil_group"])
				if (A1["ceil_group"]["sink"] && Is(A1["ceil_group"]["sink"]["mat"], "_SKY")) return false;
		if (junction["perimeter"] == Value(1)) return false;
		if (A1["dead_end"] && A2["dead_end"]) return false;
		if ((Is(A1["mode"], "floor") || Is(A1["mode"], "liquid")) && (Is(A2["mode"], "floor") || Is(A2["mode"], "liquid")))
			return true;
		return false;
	};

	auto can_fence = [&](const Value& A1, const Value& A2) {
		if (A1["chunk"] && Is(A1["chunk"]["kind"], "stair") && (A1["chunk"]["dest_area"] == A2 || A1["chunk"]["from_area"] == A2))
			return false;
		if (A2["chunk"] && Is(A2["chunk"]["kind"], "stair") && (A2["chunk"]["dest_area"] == A1 || A2["chunk"]["from_area"] == A1))
			return false;
		if (Is(A1["mode"], "liquid") || Is(A2["mode"], "liquid") || Is(A1["mode"], "cage") || Is(A2["mode"], "cage")) return false;
		return true;
	};

	auto rail_or_fence = [&](const Value& A1, const Value& A2) -> Value {
		if (A1["fence_up_type"] && A2["fence_up_type"])
		{
			if (A1["fence_up_type"] == A2["fence_up_type"]) return A1["fence_up_type"];
			if (N(A1["floor_h"]) > N(A2["floor_h"])) return A1["fence_up_type"];
			return A2["fence_up_type"];
		}
		if (A1["fence_up_type"] && !A2["fence_up_type"]) return A1["fence_up_type"];
		return A2["fence_up_type"];
	};

	auto can_porch_wall = [&](const Value& A1, const Value& A2) {
		if ((Is(A1["mode"], "floor") && !Is(A2["mode"], "floor")) || (!Is(A1["mode"], "floor") && Is(A2["mode"], "floor"))) return false;
		return true;
	};

	auto room_env_is = [&](const Value& A, const char* env) { return A["room"] && Is(Room_get_env(T(A["room"])), env); };

	auto visit_junction = [&](const Value& junc) {
		Value A1 = junc["A1"];
		Value A2 = junc["A2"];
		if (A1 == A2) throw std::runtime_error("assertion failed: A1 ~= A2");
		if (junc["E1"]) return;

		if (Is(A2, "map_edge"))
		{
			if (Is(A1["map_edge_type"], "edge")) Junction_make_map_edge(c, junc);
			else if (Is(A1["map_edge_type"], "wall")) Junction_make_wall(c, junc);
			return;
		}

		if (Ne(A1["zone"], A2["zone"]))
		{
			Room_make_windows(c, LEVEL, A1, A2, SEEDS);
			Junction_make_wall(c, junc);
			return;
		}

		const bool v1 = Is(A1["mode"], "void"), v2 = Is(A2["mode"], "void");
		if (v1 && v2)
		{
			Junction_make_empty(c, junc);
			return;
		}
		if (!v1 && v2)
		{
			Junction_make_wall(c, junc);
			return;
		}
		if (!v2 && v1)
		{
			Junction_make_wall(c, junc);
			return;
		}

		if (v1 && Is(A2["mode"], "scenic"))
		{
			Junction_make_wall(c, junc);
			return;
		}
		if (v2 && Is(A1["mode"], "scenic"))
		{
			Junction_make_wall(c, junc);
			return;
		}

		if ((Is(A1["mode"], "chunk") && Is(A1["chunk"]["occupy"], "whole")) ||
			(Is(A2["mode"], "chunk") && Is(A2["chunk"]["occupy"], "whole")))
		{
			Junction_make_wall(c, junc);
			return;
		}

		if (A2["room"] && !A1["room"]) std::swap(A1, A2);

		if (!A1["room"])
		{
			if (A1["is_outdoor"] || A2["is_outdoor"]) Cave_join_scenic_borders(c, junc);
			return;
		}

		// room to scenic
		if (!A2["room"])
		{
			if (Ne(A1["room"]["border"], A2) || Is(A2["border_type"], "no_vista"))
				Junction_make_wall(c, junc);
			else if (!A1["is_outdoor"] && !A1["is_cave"])
			{
				if (!Is(A2["border_type"], "simple_fence") || !Is(A1["border_type"], "no_vista") || A2["border_type"].IsNil())
					Room_make_windows(c, LEVEL, A1, A2, SEEDS);
				Junction_make_wall(c, junc);
			}
			else if (A1["is_outdoor"])
			{
				if (!Is(A2["border_type"], "no_vista"))
				{
					if (Is(A2["fence_type"], "fence")) Junction_make_fence(c, junc);
					else if (Is(A2["fence_type"], "railing")) Junction_make_railing(c, LEVEL, junc);
					else if (Is(A2["fence_type"], "wall"))
					{
						Room_make_windows(c, LEVEL, A1, A2, SEEDS);
						Junction_make_wall(c, junc);
					}
				}
			}
			else
				Junction_make_empty(c, junc);
			return;
		}

		// the same room
		if (A1["room"] == A2["room"])
		{
			if (Is(A1["mode"], "cage") && Is(A2["mode"], "cage") &&
				((!A1["cage_mode"] && A2["cage_mode"]) || (A1["cage_mode"] && !A2["cage_mode"])))
				Junction_make_railing(c, LEVEL, junc);

			if (!(A1["is_outdoor"] && A2["is_outdoor"]))
				if (N(A1["floor_h"]) > N(A2["ceil_h"]) || N(A2["floor_h"]) > N(A1["ceil_h"])) Junction_make_wall(c, junc);

			if (!A1["is_outdoor"] && !A2["is_outdoor"])
			{
				const double beam_prob = StyleSel(STYLE, "beams", 0, 10, 20, 30) / (walls_factor / 3);
				if (can_beam(A1, A2, junc) && Odds(c, beam_prob)) Junction_make_beams(c, junc);
			}

			if (A1["is_outdoor"] && A2["is_outdoor"])
				if (Ne(A1["floor_h"], A2["floor_h"]) && (A1["fence_up"] || A2["fence_up"]))
					if (can_fence(A1, A2))
					{
						const Value t = rail_or_fence(A1, A2);
						if (Is(t, "fence")) Junction_make_fence(c, junc);
						else if (Is(t, "rail")) Junction_make_railing(c, LEVEL, junc);
					}

			if (A1["is_porch_neighbor"] || A2["is_porch_neighbor"])
			{
				// v20 precedence: X or (Y and outdoor)
				if ((Is(A1["mode"], "floor") && Is(A2["mode"], "liquid")) ||
					(Is(A1["mode"], "liquid") && Is(A2["mode"], "floor") && A1["room"]["is_outdoor"]))
				{
					if (A1["is_porch"] || A2["is_porch"])
					{
						Junction_make_empty(c, junc);
						return;
					}
					else if (!A1["is_porch"] || !A2["is_porch"])
					{
						Junction_make_beams(c, junc);
						return;
					}
				}
			}

			if ((A1["is_porch"] && !A2["is_porch"]) || (!A1["is_porch"] && A2["is_porch"]))
			{
				if (A1["dead_end"] || A2["dead_end"])
					if (room_env_is(A1, "building") || room_env_is(A2, "building"))
					{
						Junction_make_empty(c, junc);
						return;
					}

				if (Is(A1["mode"], "cage") || Is(A2["mode"], "cage"))
				{
					if (Is(A1["cage_mode"], "fancy") || Is(A2["cage_mode"], "fancy")) Junction_make_railing(c, LEVEL, junc);
					else Junction_make_empty(c, junc);
					return;
				}

				if (A1["floor_h"] == A2["floor_h"] || Is(A1["mode"], "liquid") || Is(A2["mode"], "liquid"))
				{
					if (can_beam(A1, A2, junc))
						if (A1["room"]["is_outdoor"] && Odds(c, StyleSel(STYLE, "beams", 0, 25, 50, 75))) Junction_make_beams(c, junc);
					return;
				}
				if (A1["is_outdoor"])
				{
					Room_make_windows(c, LEVEL, A1, A2, SEEDS);
					if (can_porch_wall(A1, A2)) Junction_make_wall(c, junc);
				}
				else if (can_porch_wall(A1, A2))
				{
					const Value pft = A1["room"]["porch_fence_type"];
					if (Is(pft, "fence")) Junction_make_fence(c, junc);
					else if (Is(pft, "railing")) Junction_make_railing(c, LEVEL, junc);
					else if (Is(pft, "wall"))
					{
						Room_make_windows(c, LEVEL, A1, A2, SEEDS);
						Junction_make_wall(c, junc);
					}
				}
			}
			return;
		}

		if (A1["is_porch_neighbor"] || A2["is_porch_neighbor"])
		{
			if (((Is(A1["mode"], "liquid") && Is(A2["mode"], "floor")) || (Is(A1["mode"], "floor") && Is(A2["mode"], "liquid"))) &&
				A1["room"] == A2["room"] && Odds(c, StyleSel(STYLE, "beams", 0, 25, 50, 75)))
				Junction_make_beams(c, junc);
			// v20 precedence: cage1 or (cage2 and same room)
			if (Is(A1["mode"], "cage") || (Is(A2["mode"], "cage") && A1["room"] == A2["room"])) Junction_make_railing(c, LEVEL, junc);
			if (Ne(A1["room"], A2["room"]))
			{
				Room_make_windows(c, LEVEL, A1, A2, SEEDS);
				Junction_make_wall(c, junc);
			}
			return;
		}

		if (A1["is_outdoor"] && A2["is_outdoor"])
		{
			if (can_omit_fence(A1, A2) && Odds(c, omit_fence_prob)) Junction_make_railing(c, LEVEL, junc);
			else Junction_make_fence(c, junc);
			return;
		}

		Room_make_windows(c, LEVEL, A1, A2, SEEDS);
		Junction_make_wall(c, junc);
	};

	// assign_window_groups
	if (THEME["window_groups"])
	{
		Table* tab = T(Copy(c, THEME["window_groups"]));
		for (const auto& [_, Z] : Pairs("scripts/room.lua:1920", T(Get(LEVEL, "zones"))))
		{
			T(Z)->Set("window_group", KeyByProbs(c, tab));
			tab->Set(Z["window_group"], N(tab->Get(Z["window_group"])) / 2);
		}
	}

	// decide_window_boosts
	for (const auto& [_, R] : Pairs("scripts/room.lua:1929", T(Get(LEVEL, "rooms"))))
	{
		if (R["is_outdoor"]) continue;
		if (R["is_cave"]) continue;
		double prob = StyleSel(STYLE, "windows", 0, 2, 5, 8);
		if (R["is_secret"]) prob = prob * 2;
		if (R["symmetry"]) prob = prob * 2;
		if (Odds(c, prob)) T(R)->Set("force_windows", B(true));
	}

	// decide_fenced_rooms
	for (const auto& [_, A] : Pairs("scripts/room.lua:1979", T(Get(LEVEL, "areas"))))
	{
		bool can = false;
		if (A["room"] && A["room"]["is_outdoor"] && !A["is_porch"] && Is(A["mode"], "floor"))
		{
			const double fence_prob = StyleSel(STYLE, "fences", 0, 30, 60, 90) / (walls_factor / 2);
			can = Odds(c, fence_prob);
		}
		if (can)
		{
			T(A)->Set("fence_up", B(true));
			T(A)->Set("fence_up_type", Odds(c, 50) ? "fence" : "rail");
		}
	}
	for (const auto& [_, A] : Pairs("scripts/room.lua:1993", T(Get(LEVEL, "areas"))))
		if (A["fence_up"])
			for (const auto& [_2, N_] : Pairs("scripts/room.lua:1995", T(Get(LEVEL, "areas"))))
				if (N_["room"] && A["floor_h"] == N_["floor_h"] && A["room"] == N_["room"] && Is(N_["mode"], "floor") && !N_["fence_up"])
				{
					T(N_)->Set("fence_up", B(true));
					T(N_)->Set("fence_up_type", A["fence_up_type"]);
				}

	// assign_beam_density
	for (const auto& [_, R] : Pairs("scripts/room.lua:1945", T(Get(LEVEL, "rooms"))))
	{
		if (Odds(c, 75)) T(R)->Set("beam_density", Odds(c, 50) ? "sparse-even" : "sparse-odd");
		else T(R)->Set("beam_density", "dense");
	}

	// check_sky_closets
	for (const auto& [_, A] : Pairs("scripts/room.lua:2013", T(Get(LEVEL, "areas"))))
	{
		if (!Is(A["mode"], "chunk")) continue;
		if (!A["room"]) continue;
		if (!A["room"]["is_outdoor"]) continue;
		if (Is(A["room"]["border_type"], "no_vista")) continue;
		const Value Tc = A["chunk"];
		if (!Is(Tc["kind"], "closet")) continue;
		if (Chunk_is_open_to_sky(c, T(Tc), T(A["room"]), SEEDS)) T(Tc)->Set("open_to_sky", B(true));
	}

	for (const auto& [_, junc] : Pairs("scripts/room.lua:2042", T(Get(LEVEL, "junctions"))))
		if (junc["E1"].IsNil()) visit_junction(junc);
}
}
