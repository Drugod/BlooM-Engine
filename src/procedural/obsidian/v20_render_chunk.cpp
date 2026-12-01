// SPDX-License-Identifier: GPL-3.0-or-later
// Port of Obsidian v20 (cdb1b64d) scripts/render.lua:23-84
// (Render_add_exit_sign), 1867-2884 (Render_chunk), 2928-2996
// (Render_all_chunks) and seed.lua:1165 (Edge_line_coords). Copyright (C)
// 2006-2017 Andrew Apted, 2018-2022 MsrSgtShooterPerson and the Obsidian team.
// GPL-2.0-or-later, used under the GPLv3 option.
#include "v20_area.h"
#include "v20_brush.h"
#include "v20_fabricate.h"
#include "v20_geom.h"
#include "v20_obsidian.h"
#include "v20_prefab.h"
#include "v20_render.h"
#include "v20_room.h"
#include "v20_seed.h"
#include "v20_trans.h"

#include <cmath>
#include <functional>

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

Table* Fields(Context& c, std::initializer_list<std::pair<const char*, Value>> fields)
{
	Table* t = c.New();
	for (const auto& [k, v] : fields) t->Set(k, v);
	return t;
}

// brush.lua:86
Value Action_lookup(Context& c, const Value& action)
{
	Need(action);
	const Value info = c.Global("GAME")["ACTIONS"][action];
	if (!info) throw std::runtime_error("Unknown action: " + ToString(action));
	return info["id"];
}
}

// seed.lua:1165
std::array<double, 4> Edge_line_coords(Context& c, const Value& E, const Value& SEEDS)
{
	const int dir = int(N(E["dir"]));
	const auto [x1, y1] = Seed_left_corner_coord(T(E["S"]), dir);
	Value Nv = E["S"];
	if (N(E["long"]) >= 2)
	{
		if (Nv["bottom"]) Nv = Nv["bottom"];
		Nv = Seed_raw_neighbor(c, T(Nv), Geom::Right(dir), N(E["long"]) - 1, SEEDS);
		Need(Nv);
	}
	const auto [x2, y2] = Seed_right_corner_coord(T(Nv), dir);
	return { x1, y1, x2, y2 };
}

// render.lua:23
void Render_add_exit_sign(Context& c, const Value& E, const Value& z, const Value& SEEDS, Table* LEVEL)
{
	const Value PARAM = c.Global("PARAM");
	if (!PARAM["bool_exit_signs"]) return;
	if (!(PARAM["bool_exit_signs"] == Value(1))) return;
	const Value OB_CONFIG = c.Global("OB_CONFIG");
	if (Is(OB_CONFIG["game"], "hexen")) return;
	{
		Table* games = c.New();
		games->Set("chex3", 1);
		games->Set("hacx", 1);
		games->Set("heretic", 1);
		Table* m = c.New();
		m->Set("game", games);
		if (ob_match_game(c, m))
		{
			Table* ports = c.New();
			ports->Set("edge", 1);
			ports->Set("eternity", 1);
			ports->Set("zdoom", 1);
			Table* p = c.New();
			p->Set("port", ports);
			if (!ob_match_port(c, p)) return;
		}
	}
	const Value PREFABS = c.Global("PREFABS");
	const Value def = Is(OB_CONFIG["game"], "strife") ? PREFABS["Decor_exit_sign_strife"] : PREFABS["Decor_exit_sign"];
	if (!def) return;
	Need(z);

	const auto [x1, y1, x2, y2] = Edge_line_coords(c, E, SEEDS);
	const double len = std::hypot(x1 - x2, y1 - y2);
	double ofs = Int(len / 6);
	if (len > 340) ofs = Int(len / 4);
	double ax = x1 + ofs * (x2 - x1) / len;
	double ay = y1 + ofs * (y2 - y1) / len;
	double bx = x2 + ofs * (x1 - x2) / len;
	double by = y2 + ofs * (y1 - y2) / len;
	const double dx = 32 * (y2 - y1) / len;
	const double dy = 32 * (x1 - x2) / len;
	const int dir = 10 - int(N(E["dir"]));
	ax = Round(ax + dx);
	ay = Round(ay + dy);
	bx = Round(bx + dx);
	by = Round(by + dy);
	Table* T1 = Trans_spot_transform(c, ax, ay, z, dir);
	Table* T2 = Trans_spot_transform(c, bx, by, z, dir);
	Fabricate(c, LEVEL, {}, def, T1, c.New());
	Fabricate(c, LEVEL, {}, def, T2, c.New());
}

// render.lua:1867
void Render_chunk(Context& c, Table* LEVEL, const Value& chunk, const Value& SEEDS)
{
	if (Is(chunk["kind"], "closet") && Is(chunk["content"], "void")) return;
	if (Is(chunk["kind"], "floor") || Is(chunk["kind"], "ceil"))
		if (chunk["content"].IsNil() || Is(chunk["content"], "NOTHING")) return;

	const Value PARAM = c.Global("PARAM");
	const Value OB_CONFIG = c.Global("OB_CONFIG");
	if (Is(OB_CONFIG["game"], "hexen")) throw NotPorted("Render_chunk (hexen)");

	const Value A = chunk["area"];
	const Value R = A["room"];
	const double z1 = N(Need(Or(chunk["floor_h"], A["floor_h"])));
	Value z2 = Or(chunk["ceil_h"], A["ceil_h"]);
	const Value floor_mat = Or(chunk["floor_mat"], A["floor_mat"]);
	const Value ceil_mat = Or(chunk["ceil_mat"], A["ceil_mat"]);
	Table* ck = T(chunk);

	int dir = 0;
	Table* reqs = nullptr;
	Table* skin = nullptr;
	Value goal;

	auto see_dist_from_seed = [&](const Value& Rm, double sx, double sy, int d) {
		double dist = 0;
		const auto [dx, dy] = Geom::Delta(d);
		while (dist < 20)
		{
			sx = sx + dx;
			sy = sy + dy;
			if (!Seed_valid(c, sx, sy)) break;
			Value Nv = SeedAt(SEEDS, sx, sy);
			Value NR = Nv && Nv["area"] ? Nv["area"]["room"] : Value{};
			if (Ne(NR, Rm)) break;
			if (Is(Nv["area"]["mode"], "void")) break;
			const Value ch = Is(Nv["area"]["mode"], "chunk") ? Nv["chunk"] : B(false);
			if (ch && Is(ch["kind"], "closet")) break;
			if (ch && Is(ch["kind"], "joiner")) break;
			if (Nv["top"])
			{
				Nv = Nv["top"];
				NR = Nv && Nv["area"] ? Nv["area"]["room"] : Value{};
				if (Ne(NR, Rm)) break;
				if (Is(Nv["area"]["mode"], "void")) break;
			}
			dist = dist + 1;
		}
		return dist;
	};

	auto calc_player_see_dist = [&](const Value& ch, int d) {
		const Value Rm = Need(ch["area"]["room"]);
		double avg = 0;
		if (Geom::IsVert(d))
		{
			const double sy = d == 2 ? N(ch["sy1"]) : N(ch["sy2"]);
			for (double sx = N(ch["sx1"]); sx <= N(ch["sx2"]); ++sx) avg = avg + see_dist_from_seed(Rm, sx, sy, d) / N(ch["sw"]);
		}
		else
		{
			const double sx = d == 4 ? N(ch["sx1"]) : N(ch["sx2"]);
			for (double sy = N(ch["sy1"]); sy <= N(ch["sy2"]); ++sy) avg = avg + see_dist_from_seed(Rm, sx, sy, d) / N(ch["sh"]);
		}
		return avg + c.Random() * 0.1;
	};

	auto player_face_dir = [&](const Value& ch) -> int {
		double D2 = calc_player_see_dist(ch, 2);
		double D4 = calc_player_see_dist(ch, 4);
		double D6 = calc_player_see_dist(ch, 6);
		double D8 = calc_player_see_dist(ch, 8);
		if (D2 <= 1 && D8 > 1) D8 = D8 * 1.8;
		if (D8 <= 1 && D2 > 1) D2 = D2 * 1.8;
		if (D4 <= 1 && D6 > 1) D6 = D6 * 1.8;
		if (D6 <= 1 && D4 > 1) D4 = D4 * 1.8;
		if (D2 > D4 && D2 > D6 && D2 > D8) return 2;
		if (D4 > D2 && D4 > D6 && D4 > D8) return 4;
		if (D6 > D2 && D6 > D4 && D6 > D8) return 6;
		if (D8 > D2 && D8 > D4 && D8 > D6) return 8;
		return int(Dir(c));
	};

	auto point_reqs = [&](const char* kind) {
		Table* r = Fields(c, { { "kind", kind }, { "where", "point" } });
		r->Set("size", Need(chunk["space"]));
		r->Set("height", N(z2) - z1);
		return r;
	};

	auto content_big_item = [&](const Value& item) {
		const int d = player_face_dir(chunk);
		Table* r = point_reqs("item");
		const Value Ar = Need(chunk["area"]);
		r->Set("env", Room_get_env(T(Ar["room"])));
		Table* sk = Fields(c, { { "object", item } });
		if (chunk["goal"] && Is(chunk["goal"]["kind"], "KEY")) r->Set("item_kind", "key");
		if (chunk["lock"])
		{
			r->Set("key", "barred");
			goal = chunk["lock"]["goals"][1];
			sk->Set("door_tag", Need(goal["tag"]));
		}
		const Value def = Fab_pick(c, LEVEL, r);
		Table* Tt = Trans_spot_transform(c, N(chunk["mx"]), N(chunk["my"]), z1, d);
		Fabricate(c, LEVEL, R, def, Tt, c.List({ sk }));
		if (goal && (Is(goal["kind"], "SWITCH") || Is(goal["kind"], "LOCAL_SWITCH"))) T(goal)->Set("action", Need(def["door_action"]));
	};

	auto content_start = [&]() {
		const int d = player_face_dir(chunk);
		if (R["player_set"])
		{
			static const double ANGLES[] = { 225, 270, 315, 180, 0, 0, 135, 90, 45 }; // geom.ANGLES
			const Value angle = ANGLES[d - 1];
			const auto [dx0, dy0] = Geom::Delta(d);
			const double dx = dx0 * 24, dy = dy0 * 24;
			const double mx = N(chunk["mx"]), my = N(chunk["my"]);
			Trans_entity(c, R["player_set"][1], mx - dy, my + dx, z1, Fields(c, { { "angle", angle } }));
			Trans_entity(c, R["player_set"][2], mx + dy, my - dx, z1, Fields(c, { { "angle", angle } }));
		}
		else
		{
			Table* r = point_reqs("start");
			const Value def = Fab_pick(c, LEVEL, r);
			Table* Tt = Trans_spot_transform(c, N(chunk["mx"]), N(chunk["my"]), z1, d);
			Fabricate(c, LEVEL, R, def, Tt, c.New());
		}
	};

	auto content_exit = [&](bool secret_exit) {
		if (Get(LEVEL, "is_procedural_gotcha") && PARAM["bool_boss_gen"] == Value(1)) return;
		const int d = player_face_dir(chunk);
		Table* r = point_reqs("exit");
		if (secret_exit) r->Set("kind", "secret_exit");
		const Value def = Fab_pick(c, LEVEL, r);
		Table* Tt = Trans_spot_transform(c, N(chunk["mx"]), N(chunk["my"]), z1, d);
		Fabricate(c, LEVEL, R, def, Tt, c.List({ c.New() }));
	};

	auto content_switch = [&]() {
		const int d = player_face_dir(chunk);
		Table* r = point_reqs("switch");
		r->Set("key", "sw_metal");
		T(chunk["goal"])->Set("action", "S1_OpenDoor");
		const Value def = Fab_pick(c, LEVEL, r);
		Table* skin1 = c.New();
		skin1->Set("switch_tag", Need(chunk["goal"]["tag"]));
		skin1->Set("switch_action", Action_lookup(c, chunk["goal"]["action"]));
		Table* Tt = Trans_spot_transform(c, N(chunk["mx"]), N(chunk["my"]), z1, d);
		Fabricate(c, LEVEL, R, def, Tt, c.List({ skin1 }));
	};

	auto content_item = [&]() {
		const Value item = Need(chunk["content_item"]);
		if ((R["is_start"] || R["is_hallway"]) && !chunk["lock"]) Trans_entity(c, item, N(chunk["mx"]), N(chunk["my"]), z1, {});
		else content_big_item(item);
	};

	auto content_teleporter = [&]() {
		const Value C = Need(chunk["conn"]);
		Table* r = point_reqs("teleporter");
		const Value def = Fab_pick(c, LEVEL, r);
		Table* skin1 = c.New();
		if (C["R1"] == R)
		{
			skin1->Set("in_tag", C["tele_tag2"]);
			skin1->Set("out_tag", C["tele_tag1"]);
		}
		else
		{
			skin1->Set("in_tag", C["tele_tag1"]);
			skin1->Set("out_tag", C["tele_tag2"]);
		}
		skin1->Set("in_target", "tele" + NumberText(Int(N(skin1->Get("in_tag")))));
		skin1->Set("out_target", "tele" + NumberText(Int(N(skin1->Get("out_tag")))));
		const int d = player_face_dir(chunk);
		Table* Tt = Trans_spot_transform(c, N(chunk["mx"]), N(chunk["my"]), z1, d);
		Fabricate(c, LEVEL, R, def, Tt, c.List({ skin1 }));
	};

	auto content_mon_teleport = [&]() {
		const double mx = N(chunk["mx"]), my = N(chunk["my"]), r = 8;
		Table* brush = brushlib::quad(c, mx - r, my - r, mx + r, my + r);
		for (size_t i = 1; i <= brush->Length(); ++i) T(brush->Get(double(i)))->Set("draw_never", 1);
		Table* top = Fields(c, { { "t", z1 + 1 }, { "delta_z", -1 } });
		top->Set("tag", Need(chunk["out_tag"]));
		brush->Insert(top);
		brushlib::set_mat(c, LEVEL, brush, floor_mat, floor_mat);
		Trans_brush(c, brush);
		Trans_entity(c, "teleport_spot", mx, my, N(top->Get("t")) + 1, {});
	};

	auto content_decoration = [&]() {
		const Value def = Need(chunk["prefab_def"]);
		const double floor_h = z1 + N(Or(chunk["floor_dz"], 0));
		Table* sk = Fields(c, { { "floor", floor_mat }, { "ceil", ceil_mat } });
		if (def["face_open"]) ck->Set("prefab_dir", player_face_dir(chunk));
		Table* Tt = Trans_spot_transform(c, N(chunk["mx"]), N(chunk["my"]), floor_h, Or(chunk["prefab_dir"], 2));
		if (def["z_fit"])
		{
			const double ceil_h = N(z2) + N(Or(chunk["ceil_dz"], 0));
			Trans_set_fitted_z(Tt, floor_h, ceil_h);
		}
		Fabricate(c, LEVEL, A["room"], def, Tt, c.List({ sk }));
	};

	auto build_important = [&]() {
		Ambient_push(c, chunk["area"]["lighting"]);
		const Value what = chunk["content"];
		if (Is(what, "START")) content_start();
		else if (Is(what, "EXIT")) content_exit(false);
		else if (Is(what, "SECRET_EXIT")) content_exit(true);
		else if (Is(what, "KEY")) content_big_item(Need(chunk["content_item"]));
		else if (Is(what, "SWITCH")) content_switch();
		else if (Is(what, "WEAPON") || Is(what, "ITEM")) content_item();
		else if (Is(what, "TELEPORTER")) content_teleporter();
		else if (Is(what, "MON_TELEPORT")) content_mon_teleport();
		else if (Is(what, "DECORATION") || Is(what, "CAGE")) content_decoration();
		else throw std::runtime_error("unknown important: " + ToString(what));
		Ambient_pop(c);
	};

	auto build_ceiling_thang = [&]() {
		if (!Is(chunk["content"], "DECORATION")) throw std::runtime_error("Unknown ceiling thang: " + ToString(chunk["content"]));
		Ambient_push(c, chunk["area"]["lighting"]);
		const Value def = Need(chunk["prefab_def"]);
		const double ceil_h = N(Need(A["ceil_h"])) + N(Or(chunk["ceil_dz"], 0));
		Table* sk = Fields(c, { { "ceil", ceil_mat } });
		Table* Tt = Trans_spot_transform(c, N(chunk["mx"]), N(chunk["my"]), ceil_h, Or(chunk["prefab_dir"], 2));
		if (PARAM["bool_dynamic_lights"] == Value(1))
			if (Is(def["kind"], "light") && !Is(def["light_color"], "none"))
			{
				Table* light_ent = Fields(c, { { "x", chunk["mx"] }, { "y", chunk["my"] }, { "z", ceil_h - N(def["bound_z1"]) - 8 } });
				if (def["light_color"])
				{
					const std::string col = ToString(def["light_color"]);
					const double id = col == "red" ? 14998 : col == "orange" ? 14997 : col == "yellow" ? 14996 : col == "blue" ? 14995 :
						col == "green" ? 14994 : col == "beige" ? 14993 : col == "purple" ? 14992 : col == "white" ? 14999 : -1;
					if (id >= 0) light_ent->Set("id", id);
				}
				Raw_add_entity(c, light_ent);
			}
		if (!def["z_fit"].IsNil()) throw std::runtime_error("assertion failed: def.z_fit == nil");
		Fabricate(c, LEVEL, A["room"], def, Tt, c.List({ sk }));
		Ambient_pop(c);
	};

	auto do_joiner = [&]() {
		Need(chunk["prefab_def"]);
		const Value C = Need(chunk["conn"]);
		if (C["lock"] && C["lock"]["goals"])
		{
			goal = C["lock"]["goals"][1];
			if (goal["tag"]) skin->Set("door_tag", goal["tag"]);
		}
		if (C["leads_to_exit"] && Geom::IsStraight(dir))
		{
			const Value E = N(C["R2"]["lev_along"]) > N(C["R1"]["lev_along"]) ? C["E1"] : C["E2"];
			if (E && !E["area"]["room"]["is_hallway"]) Render_add_exit_sign(c, E, E["area"]["floor_h"], SEEDS, LEVEL);
		}
	};

	auto do_local_switch = [&]() {
		reqs->Set("kind", "switch");
		const Value g = Need(chunk["goal"]);
		skin->Set("switch_tag", Need(g["tag"]));
		skin->Set("switch_action", Action_lookup(c, chunk["goal"]["action"]));
	};

	auto chunk_coords = [&](const Value& def) -> std::array<double, 4> {
		double x1 = N(chunk["x1"]), y1 = N(chunk["y1"]), x2 = N(chunk["x2"]), y2 = N(chunk["y2"]);
		const Value d = chunk["from_dir"];
		if (def["deep"])
		{
			const double deep = N(def["deep"]);
			if (d == Value(2)) y1 = y1 - deep;
			if (d == Value(8)) y2 = y2 + deep;
			if (d == Value(4)) x1 = x1 - deep;
			if (d == Value(6)) x2 = x2 + deep;
		}
		if (def["over"])
		{
			const double over = N(def["over"]);
			if (d == Value(2)) y2 = y2 + over;
			if (d == Value(8)) y1 = y1 - over;
			if (d == Value(4)) x2 = x2 + over;
			if (d == Value(6)) x1 = x1 - over;
		}
		return { x1, y1, x2, y2 };
	};

	// ---| Render_chunk |---
	dir = int(N(Or(Or(chunk["from_dir"], chunk["dir"]), 2)));
	reqs = Chunk_base_reqs(c, ck, dir);
	skin = c.New();

	if (chunk["next_highest"]) Render_chunk(c, LEVEL, chunk["next_highest"], SEEDS);

	if (Is(chunk["kind"], "floor"))
	{
		build_important();
		return;
	}
	if (Is(chunk["kind"], "ceil"))
	{
		build_ceiling_thang();
		return;
	}

	if (A["room"])
	{
		reqs->Set("env", Room_get_env(T(A["room"])));
		reqs->Set("open_to_sky", chunk["open_to_sky"]);
		reqs->Set("open_to_room", chunk["open_to_room"]);
		if (A["room"]["is_outdoor"]) z2 = A["zone"]["sky_h"];
		if (A["room"]["is_natural_park"]) reqs->Set("group", "natural_walls");
		if (A["room"]["theme"]["theme_override"]) reqs->Set("theme_override", A["room"]["theme"]["theme_override"]);
	}
	if (A["floor_group"] && A["floor_group"]["wall_group"]) reqs->Set("group", A["floor_group"]["wall_group"]);
	if (chunk["from_area"] && chunk["from_area"]["floor_group"] && chunk["from_area"]["floor_group"]["wall_group"])
		reqs->Set("group", chunk["from_area"]["floor_group"]["wall_group"]);
	if (z2)
	{
		reqs->Set("height", N(z2) - z1);
		if (!(N(reqs->Get("height")) > 0)) throw std::runtime_error("assertion failed: reqs.height > 0");
	}
	if (chunk["is_secret"]) reqs->Set("key", "secret");

	const Value what = chunk["content"];
	if (Is(chunk["kind"], "stair")) Need(chunk["prefab_def"]);
	else if (Is(chunk["kind"], "joiner")) do_joiner();
	else if (Is(chunk["kind"], "hallway"))
	{
		Need(chunk["prefab_def"]);
		if (chunk["is_terminator"]) do_joiner();
	}
	else if (Is(what, "START")) reqs->Set("kind", "start");
	else if (Is(what, "EXIT")) reqs->Set("kind", "exit");
	else if (Is(what, "SECRET_EXIT")) reqs->Set("kind", "secret_exit");
	else if (Is(what, "TELEPORTER"))
	{
		reqs->Set("kind", "teleporter");
		const Value C = Need(chunk["conn"]);
		if (C["R1"] == A["room"])
		{
			skin->Set("in_tag", C["tele_tag2"]);
			skin->Set("out_tag", C["tele_tag1"]);
		}
		else
		{
			skin->Set("in_tag", C["tele_tag1"]);
			skin->Set("out_tag", C["tele_tag2"]);
		}
		skin->Set("in_target", "tele" + NumberText(Int(N(skin->Get("in_tag")))));
		skin->Set("out_target", "tele" + NumberText(Int(N(skin->Get("out_tag")))));
	}
	else if (Is(what, "LOCAL_SWITCH")) do_local_switch();
	else if (Is(what, "SWITCH"))
	{
		reqs->Set("key", "sw_metal");
		T(chunk["goal"])->Set("action", "S1_OpenDoor");
		do_local_switch();
	}
	else if (Is(what, "KEY") || Is(what, "WEAPON") || Is(what, "ITEM"))
	{
		reqs->Set("kind", "item");
		if (Is(chunk["content"], "KEY")) reqs->Set("item_kind", "key");
		skin->Set("object", Need(chunk["content_item"]));
	}
	else if (Is(what, "CAGE")) reqs->Set("kind", "cage");
	else if (Is(what, "TRAP"))
	{
		reqs->Set("kind", "trap");
		reqs->Set("shape", "U");
		Need(chunk["trigger"]);
		skin->Set("trap_tag", Need(chunk["trigger"]["tag"]));
	}
	else if (Is(what, "DECORATION"))
	{
		Need(chunk["prefab_def"]);
		if (R["is_park"] && !R["is_natural_park"])
		{
			const double h_diff = N(R["zone"]["sky_h"]) - N(chunk["floor_h"]);
			if (chunk["prefab_def"]["height"] && N(chunk["prefab_def"]["height"]) > h_diff)
			{
				ck->Set("prefab_def", {});
				reqs->Set("kind", "picture");
				reqs->Set("height", h_diff);
			}
		}
	}
	else
		throw std::runtime_error("Unsupported chunk kind: " + ToString(chunk["kind"]) + " / " + ToString(what));

	Value def = chunk["prefab_def"] ? chunk["prefab_def"] : Fab_pick(c, LEVEL, reqs, true);
	if (!def)
	{
		reqs->Set("group", {});
		def = Fab_pick(c, LEVEL, reqs);
	}

	if (!PARAM["bool_dynamic_lights"])
		for (const char* k : { "thing_14998", "thing_14997", "thing_14996", "thing_14995", "thing_14994", "thing_14993", "thing_14999" })
			T(def)->Set(k, 0);

	if (Is(chunk["kind"], "hallway"))
	{
		Merge(c, skin, T(A["room"]["skin"]));
		if (A["room"]["theme"]["y_offsets"] && skin->Get("wall")) skin->Set("y_offset1", A["room"]["theme"]["y_offsets"][skin->Get("wall")]);
		else skin->Set("y_offset1", 0);
	}
	else if (chunk["from_area"])
	{
		skin->Set("wall", Junction_calc_wall_tex(chunk["from_area"], A));
		skin->Set("floor", Or(chunk["floor_mat"], chunk["from_area"]["floor_mat"]));
		skin->Set("ceil", chunk["from_area"]["ceil_mat"]);
	}

	if (chunk["is_terminator"])
	{
		const Value C = Need(chunk["conn"]);
		const Value A2 = C["R1"] == A["room"] ? C["A2"] : C["A1"];
		skin->Set("outer", Junction_calc_wall_tex(A2, A));
		skin->Set("floor2", A2["floor_mat"]);
		skin->Set("ceil2", A2["ceil_mat"]);
	}
	else if (chunk["dest_area"])
	{
		skin->Set("outer", Junction_calc_wall_tex(chunk["dest_area"], A));
		skin->Set("floor2", chunk["dest_area"]["floor_mat"]);
		skin->Set("ceil2", chunk["dest_area"]["ceil_mat"]);
	}

	if (def["open_to_sky"])
	{
		ck->Set("occupy", "floor");
		T(A)->Set("ceil_h", Need(A["zone"]["sky_h"]));
		T(A)->Set("ceil_mat", "_SKY");
		for (const auto& [_, Nb] : Pairs("scripts/render.lua:2798", T(A["neighbors"])))
			Junction_make_empty(c, Junction_lookup(c, LEVEL, A, Nb, false));
	}

	if (A["is_natural_park"])
	{
		if (Is(def["group"], "natural_walls") || Is(reqs->Get("key"), "secret"))
		{
			if (Is(chunk["kind"], "joiner"))
			{
				if (chunk["from_area"]["is_natural_park"]) skin->Set("wall", chunk["from_area"]["zone"]["nature_facade"]);
				if (chunk["dest_area"]["is_natural_park"]) skin->Set("outer", chunk["dest_area"]["zone"]["nature_facade"]);
			}
			else
				skin->Set("wall", A["zone"]["nature_facade"]);
		}
		else
			skin->Set("wall", A["zone"]["facade_mat"]);
	}

	const auto [x1, y1, x2, y2] = chunk_coords(def);
	Table* Tt = Trans_box_transform(c, x1, y1, x2, y2, z1, dir);

	if (def["z_fit"])
	{
		if (!z2 && chunk["from_area"]["ceil_h"]) z2 = chunk["from_area"]["ceil_h"];
		if (R["is_outdoor"]) z2 = N(z2) + 16;
		if (z2) Trans_set_fitted_z(Tt, z1, N(z2));
	}

	const double SEED_SIZE = N(c.Global("SEED_SIZE"));
	if ((Is(chunk["kind"], "stair") || Is(chunk["kind"], "joiner") || Is(chunk["kind"], "hallway")) && Is(chunk["shape"], "L") &&
		chunk["dest_dir"] == Value(Geom::Left(int(N(chunk["from_dir"])))))
		Tt->Set("mirror_x", N(chunk["sw"]) * SEED_SIZE / 2);
	if (chunk["hallway_flip"]) Tt->Set("mirror_y", N(chunk["sw"]) * SEED_SIZE / 2);
	if (chunk["hallway_mirror"]) Tt->Set("mirror_x", N(chunk["sw"]) * SEED_SIZE / 2);
	if (def["mirror_x"] && Odds(c, 50)) Tt->Set("mirror_x", N(chunk["sw"]) * SEED_SIZE / 2);

	Ambient_push(c, A["lighting"]);
	if (PARAM["bool_peered_exits"] && PARAM["bool_peered_exits"] == Value(1)) throw NotPorted("peered exits");
	Fabricate(c, LEVEL, A["room"], def, Tt, c.List({ skin }));
	Ambient_pop(c);

	if (goal && Is(goal["kind"], "LOCAL_SWITCH")) T(goal)->Set("action", Need(def["door_action"]));
	ck->Set("prefab_def", def);
}

// render.lua:2928
void Render_all_chunks(Context& c, Table* LEVEL, const Value& SEEDS)
{
	for (int pass = 1; pass <= 2; ++pass)
	{
		const bool SWITCHES_ONLY = pass == 2;
		auto visit_chunk = [&](const Value& chunk) {
			const bool is_switch = Is(chunk["content"], "SWITCH") || Is(chunk["content"], "LOCAL_SWITCH");
			if (is_switch != SWITCHES_ONLY) return;
			Render_chunk(c, LEVEL, chunk, SEEDS);
		};
		for (const auto& [_, R] : Pairs("scripts/render.lua:2984", T(Get(LEVEL, "rooms"))))
		{
			for (const auto& [_2, ch] : Pairs("scripts/render.lua:2985", T(R["floor_chunks"]))) visit_chunk(ch);
			for (const auto& [_2, ch] : Pairs("scripts/render.lua:2986", T(R["ceil_chunks"]))) visit_chunk(ch);
			for (const auto& [_2, ch] : Pairs("scripts/render.lua:2988", T(R["closets"]))) visit_chunk(ch);
			for (const auto& [_2, ch] : Pairs("scripts/render.lua:2989", T(R["stairs"]))) visit_chunk(ch);
			for (const auto& [_2, ch] : Pairs("scripts/render.lua:2990", T(R["joiners"]))) visit_chunk(ch);
			for (const auto& [_2, ch] : Pairs("scripts/render.lua:2991", T(R["pieces"]))) visit_chunk(ch);
		}
	}
}
}
