// SPDX-License-Identifier: GPL-3.0-or-later
// Port of Obsidian v20 (cdb1b64d): Edge_is_wallish (seed.lua:1193),
// Autodetail_plain_walls/report (autodetail.lua:67-118), Room_add_cage_rails
// (room.lua:3757), Corner_touches_wall/get_env/is_at_area_corner
// (area.lua:1216-1324), Layout_handle_corners (layout.lua:2558),
// Layout_outdoor_shadows (layout.lua:2904), raw_add_brush (brush.lua:29) and
// ob_invoke_hook_with_table (obsidian.lua:2029). Copyright (C) 2006-2017
// Andrew Apted, 2018-2022 MsrSgtShooterPerson and the Obsidian team.
// GPL-2.0-or-later, used under the GPLv3 option.
#include "v20_area.h"
#include "v20_geom.h"
#include "v20_room.h"
#include "v20_seed.h"
#include "v20_trans.h"
#include "v20_prepare.h"
#include "csg/csg_main.h"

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

bool AutodetailOff(Context& c)
{
	const Value PARAM = c.Global("PARAM");
	if (PARAM["bool_autodetail"] == Value(0)) return true;
	const Value OB_CONFIG = c.Global("OB_CONFIG");
	if (!PARAM["bool_autodetail"] && OB_CONFIG["map_format"] && Is(OB_CONFIG["map_format"], "udmf")) return true;
	return false;
}
}

// seed.lua:1193
bool Edge_is_wallish(const Value& E)
{
	if (E["is_wallish"]) return true;
	if (Is(E["kind"], "wall") || Is(E["kind"], "window") || Is(E["kind"], "doorway")) return true;
	if (E["peer"] && Is(E["kind"], "nothing"))
	{
		const Value kind2 = E["peer"]["kind"];
		if (Is(kind2, "window") || Is(kind2, "doorway")) return true;
	}
	return false;
}

// brush.lua:29
void Raw_add_brush(Context& c, Table* brush)
{
	// brush.lua:31 iterates a plain sequence
	for (size_t i = 1; i <= brush->Length(); ++i)
	{
		const Value C = brush->Get(double(i));
		if (C["x_offset"] || C["y_offset"]) throw std::runtime_error("assertion failed: obsolete brush offsets");
	}
	if (brush->Get(1)["m"].IsNil())
	{
		brush = T(Copy(c, brush));
		Table* m = c.New();
		m->Set("m", "solid");
		brush->Insert(1, m);
	}
	T(brush->Get(1))->Set("ambient", c.Global("AMBIENT_LIGHT")[1]);
	if (c.backendLog) c.backendLog->push_back("B " + BackendText(Value(brush)));
	c.outBrushes.push_back(brush); // gui.add_brush(brush)
	Csg::CSG_add_brush(brush);
	if (c.Global("GAME")["add_brush_func"]) throw NotPorted("GAME.add_brush_func");
}

// obsidian.lua:2029
void ob_invoke_hook_with_table(Context& c, const std::string& name, const Value& local_table)
{
	for (const auto& [_, mod] : Pairs("scripts/obsidian.lua:2030", T(c.Global("GAME")["modules"])))
		if (mod["hooks"] && mod["hooks"][Value(name)]) CallModuleHook(c, mod["hooks"][Value(name)], mod, local_table);
	for (const auto& [_, mod] : Pairs("scripts/obsidian.lua:2037", T(c.Global("OB_MODULES"))))
		if (mod["name"].IsString() && mod["name"].AsString().rfind("ui", 0) == 0)
			if (mod["hooks"] && mod["hooks"][Value(name)]) CallModuleHook(c, mod["hooks"][Value(name)], mod, local_table);
}

// autodetail.lua:67
void Autodetail_plain_walls(Context& c, Table* LEVEL)
{
	LEVEL->Set("autodetail_plain_walls_factor", 0);
	if (AutodetailOff(c)) return;
	const double KICKIN = N(c.Global("LEVEL_PERIMETER_COUNT_KICKIN"));
	const double EXP = N(c.Global("UNGROUPED_WALL_TONE_DOWN_EXP"));

	double total_perimeter = 0;
	for (const auto& [_, junc] : Pairs("scripts/autodetail.lua:74", T(Get(LEVEL, "junctions"))))
		if (junc["E1"] && Edge_is_wallish(junc["E1"])) total_perimeter = total_perimeter + N(junc["perimeter"]);
	LEVEL->Set("total_perimeter", total_perimeter);

	double tone_down_factor = 0;
	if (total_perimeter >= KICKIN)
	{
		tone_down_factor = (1 - (KICKIN / total_perimeter)) * 100;
		tone_down_factor = tone_down_factor * EXP;
	}
	LEVEL->Set("autodetail_plain_walls_factor", Clamp(0, tone_down_factor * 1.25, 100));
	const double factor = N(Get(LEVEL, "autodetail_plain_walls_factor"));

	for (const auto& [_, junc] : Pairs("scripts/autodetail.lua:91", T(Get(LEVEL, "junctions"))))
	{
		if (junc["E1"] && Is(junc["E1"]["kind"], "wall"))
			if (Odds(c, factor)) T(junc["E1"])->Set("plain", B(true));
		if (junc["E2"] && Is(junc["E2"]["kind"], "wall"))
			if (Odds(c, factor)) T(junc["E2"])->Set("plain", B(true));
	}
}

// autodetail.lua:107
void Autodetail_report(Context& c, Table* LEVEL)
{
	if (AutodetailOff(c)) return;
	c.Print("\n--==| Auto Detail Report |==--\n\n");
	c.Print("Total walkable volume: " + ToString(Get(LEVEL, "total_svolume")) + "\n");
	c.Print("Group walls tone down multiplier: " + ToString(Get(LEVEL, "autodetail_group_walls_factor")) + "\n");
	c.Print("Total perimeter: " + ToString(Get(LEVEL, "total_perimeter")) + "\n");
	c.Print("Plain walls tone down multiplier: " + ToString(Get(LEVEL, "autodetail_plain_walls_factor")) + "\n");
}

// room.lua:3757
void Room_add_cage_rails(Context& c, Table* LEVEL)
{
	for (const auto& [_, R] : Pairs("scripts/room.lua:3781", T(Get(LEVEL, "rooms"))))
	{
		if (!R["cage_rail_areas"]) continue;
		for (const auto& [_2, A] : Pairs("scripts/room.lua:3783", T(R["cage_rail_areas"])))
			for (const auto& [_3, N_] : Pairs("scripts/room.lua:3762", T(A["neighbors"])))
			{
				if (Ne(N_["zone"], A["zone"])) continue;
				const Value junc = Junction_lookup(c, LEVEL, A, N_, false);
				if (junc["E1"] && !Is(junc["E1"]["kind"], "nothing")) continue;
				if (junc["E2"] && !Is(junc["E2"]["kind"], "nothing")) continue;
				if (N_["floor_h"] && N(N_["floor_h"]) > N(A["floor_h"])) continue;
				Junction_make_railing(c, LEVEL, junc);
			}
	}
}

// area.lua:1216
bool Corner_touches_wall(const Value& corner)
{
	for (const auto& [_, E] : Pairs("scripts/area.lua:1217", T(corner["edges"])))
		if (Edge_is_wallish(E)) return true;
	for (const auto& [_, junc] : Pairs("scripts/area.lua:1221", T(corner["junctions"])))
	{
		if (junc["E1"] && Edge_is_wallish(junc["E1"])) return true;
		if (junc["E2"] && Edge_is_wallish(junc["E2"])) return true;
	}
	return false;
}

// area.lua:1231
std::string Corner_get_env(const Value& corner)
{
	double outdoor_score = 0, building_score = 0;
	for (const auto& [_, A] : Pairs("scripts/area.lua:1235", T(corner["areas"])))
		if (A["room"])
		{
			if (A["room"]["is_outdoor"]) outdoor_score = outdoor_score + 1;
			else building_score = building_score + 1;
		}
	return outdoor_score > building_score ? "outdoor" : "building";
}

// area.lua:1254
bool Corner_is_at_area_corner(const Value& corner)
{
	double wall_count = 0;
	for (const auto& [_, junc] : Pairs("scripts/area.lua:1258", T(corner["junctions"])))
	{
		if (junc["E1"] && Edge_is_wallish(junc["E1"])) wall_count = wall_count + 1;
		if (wall_count >= 2) return false;
	}
	double beam_count = 0;
	const double njunc = double(T(corner["junctions"])->Length());
	for (const auto& [_, junc] : Pairs("scripts/area.lua:1269", T(corner["junctions"])))
	{
		if (junc["E1"] && (Is(junc["E1"]["kind"], "beams") || Edge_is_wallish(junc["E1"]))) beam_count = beam_count + 1;
		if (beam_count == njunc) return false;
	}
	if (T(corner["areas"])->Length() > 2) return true;

	const Value seeds = corner["seeds"];
	if (T(seeds)->Length() == 4)
	{
		auto a = [&](int i) { return seeds[i]["area"]; };
		if (Ne(a(1), a(2)) && Ne(a(1), a(3)) && Ne(a(1), a(4))) return true;
		if (Ne(a(2), a(1)) && Ne(a(2), a(3)) && Ne(a(2), a(4))) return true;
		// v20: compares seeds[3] with itself, so this test never passes
		if (Ne(a(4), a(1)) && Ne(a(4), a(2)) && Ne(a(4), a(3))) return true;
	}

	if (T(corner["areas"])->Length() > 1)
	{
		double diagonal_score = 0;
		for (const auto& [_, S] : Pairs("scripts/area.lua:1317", T(seeds)))
			if (S["top"]) diagonal_score = diagonal_score + 1;
		if (diagonal_score == 1) return true;
	}
	return false;
}

// layout.lua:2558
void Layout_handle_corners(Context& c, Table* LEVEL)
{
	const double EXTREME_H = N(c.Global("EXTREME_H"));

	auto near_porch = [&](const Value& corner) {
		const Value diff = corner["areas"][1]["ceil_h"];
		bool near = false;
		for (const auto& [_, A] : Pairs("scripts/layout.lua:2576", T(corner["areas"])))
		{
			if (A["is_porch"] || A["is_porch_neighbor"]) near = true;
			if (near && Ne(A["ceil_h"], diff)) return true;
		}
		return false;
	};

	auto near_indoor_fence = [&](const Value& junc) {
		auto building = [&](const Value& A) { return A["room"] && Is(Room_get_env(T(A["room"])), "building"); };
		if (building(junc["A1"]) || building(junc["A2"]))
		{
			if (junc["E1"] && Is(junc["E1"]["kind"], "fence")) return true;
			if (junc["E2"] && Is(junc["E2"]["kind"], "fence")) return true;
		}
		return false;
	};

	auto fetch_good_pillar_material = [&](const Value& corner) -> Value {
		const std::string env = Corner_get_env(corner);
		if (env == "outdoor")
		{
			for (const auto& [_, A] : Pairs("scripts/layout.lua:2607", T(corner["areas"])))
				if (A["room"]) return A["room"]["zone"]["facade_mat"];
		}
		else if (env == "building")
		{
			for (const auto& [_, A] : Pairs("scripts/layout.lua:2611", T(corner["areas"])))
				if (A["room"]) return A["room"]["main_tex"];
		}
		return "_DEFAULT";
	};

	auto check_need_fencepost = [&](const Value& corner) {
		if (corner["kind"]) return;
		Table* co = T(corner);
		double post_top_z = 0;
		co->Set("post_top_h", -EXTREME_H);
		for (const auto& [_, junc] : Pairs("scripts/layout.lua:2628", T(corner["junctions"])))
		{
			if (Is(junc["A2"], "map_edge")) return;
			if (!junc["E1"]) continue;
			if (Is(junc["E1"]["kind"], "fence") && junc["E1"]["area"]["is_outdoor"])
			{
				if (Corner_touches_wall(corner)) return;
				if (corner["posted"]) return;
				double tallest_h = -EXTREME_H;
				for (const auto& [_2, xjunc] : Pairs("scripts/layout.lua:2639", T(corner["junctions"])))
					if (xjunc["E1"] && xjunc["E1"]["fence_top_z"]) tallest_h = std::max(tallest_h, N(xjunc["E1"]["fence_top_z"]));
				if (Corner_is_at_area_corner(corner))
				{
					co->Set("post_mat", corner["areas"][1]["zone"]["fence_mat"]);
					co->Set("kind", "post");
					co->Set("post_type", Need(corner["areas"][1]["zone"]["post_type"]));
					if (N(corner["post_top_h"]) < tallest_h) co->Set("post_top_h", tallest_h + 32);
				}
			}
			else if (Is(junc["E1"]["kind"], "railing"))
			{
				if (Corner_touches_wall(corner)) return;
				if (!Corner_is_at_area_corner(corner)) return;
				const std::string env = Corner_get_env(corner);
				double tallest_h = -EXTREME_H;
				if (env == "building") post_top_z = EXTREME_H;
				else
				{
					for (const auto& [_2, A] : Pairs("scripts/layout.lua:2675", T(corner["areas"])))
					{
						if (A["is_porch"] || A["is_porch_neighbor"])
						{
							tallest_h = EXTREME_H;
							continue;
						}
						tallest_h = std::max(tallest_h, N(A["floor_h"]) + N(Need(junc["E1"]["rail_offset"])));
						if (A["floor_h"]) tallest_h = std::max(tallest_h, N(A["floor_h"]));
					}
					post_top_z = tallest_h;
				}
				co->Set("kind", "post");
				if (N(corner["post_top_h"]) < post_top_z) co->Set("post_top_h", post_top_z);
			}
		}
	};

	auto check_need_pillar = [&](const Value& corner) {
		if (corner["kind"]) return;
		bool pillar_it = false;
		for (const auto& [_, junc] : Pairs("scripts/layout.lua:2713", T(corner["junctions"])))
		{
			if (Is(junc["A2"], "map_edge")) return;
			if (!Corner_is_at_area_corner(corner)) return;
			for (const auto& [_2, S] : Pairs("scripts/layout.lua:2719", T(corner["seeds"])))
				if (S["chunk"] && (Is(S["chunk"]["kind"], "joiner") || Is(S["chunk"]["kind"], "closet"))) return;
			if (near_porch(corner) || near_indoor_fence(junc)) pillar_it = true;
		}
		if (pillar_it)
		{
			T(corner)->Set("kind", "pillar");
			T(corner)->Set("mat", fetch_good_pillar_material(corner));
		}
	};

	const double SEED_W = N(c.Global("SEED_W")), SEED_H = N(c.Global("SEED_H"));
	for (double cx = 1; cx <= SEED_W + 1; ++cx)
		for (double cy = 1; cy <= SEED_H + 1; ++cy)
		{
			const Value corner = Corner_lookup(LEVEL, cx, cy);
			check_need_fencepost(corner);
			check_need_pillar(corner);
		}
}

// layout.lua:2904
void Layout_outdoor_shadows(Context& c, Table* LEVEL, const Value& SEEDS)
{
	const Value OB_CONFIG = c.Global("OB_CONFIG");
	const Value PARAM = c.Global("PARAM");

	auto need_shadow = [&](const Value& S, int dir) {
		if (Is(OB_CONFIG["game"], "quake") || Is(OB_CONFIG["game"], "nukem") ||
			(PARAM["bool_outdoor_shadows"] && PARAM["bool_outdoor_shadows"] == Value(0)))
			return false;
		if (!S["area"]) return false;
		const Value N_ = Seed_neighbor(c, T(S), dir, {}, SEEDS);
		if (!(N_ && N_["area"])) return false;
		const Value SA = S["area"], NA = N_["area"];
		if (!NA["is_outdoor"] || Is(NA["mode"], "void") || NA["is_porch"]) return false;
		if (!SA["is_outdoor"] || Is(SA["mode"], "void") || SA["is_porch"]) return true;
		if (SA == NA) return false;
		Value E1 = S["edge"][dir];
		Value E2 = N_["edge"][10 - dir];
		const Value junc = Junction_lookup(c, LEVEL, SA, NA, false);
		if (!E1) E1 = junc["E1"];
		if (!E2) E2 = junc["E2"];
		if (E1 && Edge_is_wallish(E1)) return true;
		if (E2 && Edge_is_wallish(E2)) return true;
		return false;
	};

	auto point = [&](double x, double y) {
		Table* p = c.New();
		p->Set("x", x);
		p->Set("y", y);
		return p;
	};

	auto shadow_from_seed = [&](const Value& S, int dir) {
		const double dx = 64, dy = 96;
		const double x1 = N(S["x1"]), y1 = N(S["y1"]), x2 = N(S["x2"]), y2 = N(S["y2"]);
		Table* brush = c.New();
		Table* m = c.New();
		m->Set("m", "light");
		m->Set("sky_shadow", Get(LEVEL, "sky_shadow"));
		brush->Insert(m);
		if (dir == 2)
		{
			brush->Insert(point(x1, y1));
			brush->Insert(point(x1 - dx, y1 - dy));
			brush->Insert(point(x2 - dx, y1 - dy));
			brush->Insert(point(x2, y1 - 16));
			brush->Insert(point(x2, y1));
		}
		else if (dir == 4)
		{
			brush->Insert(point(x1, y1));
			brush->Insert(point(x1, y2));
			brush->Insert(point(x1 - 16, y2));
			brush->Insert(point(x1 - dx, y2 - dy));
			brush->Insert(point(x1 - dx, y1 - dy));
		}
		else if (dir == 1)
		{
			brush->Insert(point(x1, y2));
			brush->Insert(point(x1 - dx, y2 - dy));
			brush->Insert(point(x2 - dx, y1 - dy));
			brush->Insert(point(x2, y1));
		}
		else if (dir == 3)
		{
			brush->Insert(point(x1, y1));
			brush->Insert(point(x1 - dx, y1 - dy));
			brush->Insert(point(x2 - dx, y2 - dy));
			brush->Insert(point(x2, y2));
		}
		else
			return;
		Raw_add_brush(c, brush);
	};

	if (N(Get(LEVEL, "sky_shadow")) < 8) return;

	for (const auto& [_, A] : Pairs("scripts/layout.lua:2999", T(Get(LEVEL, "areas"))))
		for (const auto& [_2, S] : Pairs("scripts/layout.lua:3000", T(A["seeds"])))
			// layout.lua:3001 iterates geom.ALL_DIRS, a plain sequence
			for (const int dir : Geom::ALL_DIRS)
				if (need_shadow(S, dir)) shadow_from_seed(S, dir);
}
}
