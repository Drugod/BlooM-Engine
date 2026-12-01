// SPDX-License-Identifier: GPL-3.0-or-later
// Port of Obsidian v20 (cdb1b64d) scripts/brush.lua:51-443 (raw_add_entity,
// Trans.*) and room.lua:507 (add_solid_ent). Copyright (C) 2006-2017 Andrew
// Apted, 2018-2022 MsrSgtShooterPerson and the Obsidian team.
// GPL-2.0-or-later, used under the GPLv3 option.
#include "v20_trans.h"

#include "v20_level.h"
#include "csg/csg_main.h"

#include <cmath>

namespace BloomProc::Obsidian::V20
{
using namespace Lua;

namespace
{
Table* TransTable(Context& c) { return T(c.Global("Trans")); }

// brush.lua:183
double RemapCoord(const Value& groups, double n)
{
	if (!groups) return n;
	const double Tn = double(T(groups)->Length());
	if (!(Tn >= 1)) throw std::runtime_error("assertion failed: T >= 1");
	const Value g1 = groups[1];
	const Value gT = groups[Tn];
	if (n <= N(g1["low"])) return n + (N(g1["low2"]) - N(g1["low"]));
	if (n >= N(gT["high"])) return n + (N(gT["high2"]) - N(gT["high"]));
	double idx = 1;
	while (idx < Tn && n > N(groups[idx]["high"])) idx = idx + 1;
	const Value G = groups[idx];
	return N(G["low2"]) + (n - N(G["low"])) * N(G["size2"]) / N(G["size"]);
}
}

Value Trans_transform(Context& c) { return TransTable(c)->Get("TRANSFORM"); }
void Trans_set(Context& c, const Value& T) { TransTable(c)->Set("TRANSFORM", T); }
void Trans_clear(Context& c) { TransTable(c)->Set("TRANSFORM", c.New()); }

// util.lua:1164
std::pair<double, double> RotateVec(double x, double y, double angle)
{
	if (angle < 0) angle = angle + 360;
	if (angle == 0) return { x, y };
	if (angle == 90) return { -y, x };
	if (angle == 180) return { -x, -y };
	if (angle == 270) return { y, -x };
	const double pi = 3.14159265358979323846;
	const double cos_R = std::cos(angle * pi / 180);
	const double sin_R = std::sin(angle * pi / 180);
	return { x * cos_R - y * sin_R, y * cos_R + x * sin_R };
}

// brush.lua:204
std::pair<double, double> Trans_apply_xy(Context& c, double x, double y)
{
	const Value Tf = Trans_transform(c);
	if (Tf["mirror_x"]) x = N(Tf["mirror_x"]) * 2 - x;
	if (Tf["mirror_y"]) y = N(Tf["mirror_y"]) * 2 - y;
	if (Tf["groups_x"]) x = RemapCoord(Tf["groups_x"], x);
	if (Tf["groups_y"]) y = RemapCoord(Tf["groups_y"], y);
	x = x * N(Or(Tf["scale_x"], 1));
	y = y * N(Or(Tf["scale_y"], 1));
	if (Tf["rotate"]) std::tie(x, y) = RotateVec(x, y, N(Tf["rotate"]));
	x = x + N(Or(Tf["add_x"], 0));
	y = y + N(Or(Tf["add_y"], 0));
	return { x, y };
}

// brush.lua:232
double Trans_apply_z(Context& c, double z)
{
	const Value Tf = Trans_transform(c);
	if (Tf["groups_z"]) z = RemapCoord(Tf["groups_z"], z);
	z = z * N(Or(Tf["scale_z"], 1));
	z = z + N(Or(Tf["add_z"], 0));
	return z;
}

// brush.lua:431
Table* Trans_spot_transform(Context& c, double x, double y, const Value& z, const Value& dir)
{
	const int d = dir ? int(N(dir)) : 2;
	const double ang = d == 8 ? 180 : d == 4 ? 270 : d == 6 ? 90 : 0;
	Table* t = c.New();
	t->Set("add_x", x);
	t->Set("add_y", y);
	t->Set("add_z", z);
	if (d == 2 || d == 4 || d == 6 || d == 8) t->Set("rotate", ang);
	return t;
}

// brush.lua:321
Value Trans_remap_entity(Context& c, const Value& name)
{
	const Value remap = c.Global("THEME")["entity_remap"];
	if (remap && !name.IsNil()) return Or(remap[name], name);
	return name;
}

// brush.lua:51
void Raw_add_entity(Context& c, Table* ent)
{
	const Value id = ent->Get("id");
	if (!id || id == Value(0)) return;
	const Value GAME = c.Global("GAME");
	if (Is(GAME["format"], "quake"))
	{
		ent->Set("mangle", ent->Get("angles"));
		ent->Set("angles", {});
	}
	if (Is(GAME["format"], "doom")) ent->Set("fs_name", c.Global("FRAGGLESCRIPT_THINGS")[id]);
	if (c.backendLog) c.backendLog->push_back("E " + BackendText(Value(ent)));
	c.outEntities.push_back(ent); // gui.add_entity(ent)
	Csg::CSG_add_entity(ent);
	if (GAME["add_entity_func"]) throw NotPorted("GAME.add_entity_func");
}

// brush.lua:331
void Trans_entity(Context& c, Value name, double x, double y, double z, Value props)
{
	if (!name) throw std::runtime_error("assertion failed: name");
	name = Trans_remap_entity(c, name);
	if (Is(name, "nothing")) return;
	if (!props) props = c.New();

	const Value GAME = c.Global("GAME");
	Value info = GAME["ENTITIES"][name];
	if (!info) info = GAME["MONSTERS"][name];
	if (!info) info = GAME["WEAPONS"][name];
	if (!info) info = GAME["PICKUPS"][name];
	if (!info) info = GAME["NICE_ITEMS"][name];
	if (!info)
	{
		c.Print("\nLACKING ENTITY : " + ToString(name) + "\n\n");
		return;
	}
	if (!info["id"]) throw std::runtime_error("assertion failed: info.id");

	std::tie(x, y) = Trans_apply_xy(c, x, y);
	z = Trans_apply_z(c, z);

	const Value PARAM = c.Global("PARAM");
	if (info["delta_z"]) z = z + N(info["delta_z"]);
	else if (PARAM["entity_delta_z"]) z = z + N(PARAM["entity_delta_z"]);

	if (info["spawnflags"]) T(props)->Set("spawnflags", N(Or(props["spawnflags"], 0)) + N(info["spawnflags"]));

	if (Is(c.Global("OB_CONFIG")["game"], "hexen"))
	{
		const double iid = N(info["id"]);
		if (iid == 7000 || iid == 7001 || iid == 7002 || iid == 7003 || iid == 7004) throw NotPorted("Trans.entity hexen class items");
	}

	Table* ent = T(Copy(c, props));
	ent->Set("id", info["id"]);
	ent->Set("x", x);
	ent->Set("y", y);
	ent->Set("z", z);
	Raw_add_entity(c, ent);
}

// room.lua:507
void Room_add_solid_ent(Context& c, const Value& R, const Value& id, double x, double y, double z)
{
	Value info;
	if (!id.IsNumber()) info = c.Global("GAME")["ENTITIES"][id];
	if (!info)
	{
		Table* t = c.New();
		t->Set("r", 32);
		t->Set("h", 96);
		info = t;
	}
	if (info["pass"]) return;
	Table* SOLID_ENT = c.New();
	SOLID_ENT->Set("id", id);
	SOLID_ENT->Set("x", x);
	SOLID_ENT->Set("y", y);
	SOLID_ENT->Set("z", z);
	SOLID_ENT->Set("r", info["r"]);
	SOLID_ENT->Set("h", info["h"]);
	T(R["solid_ents"])->Insert(SOLID_ENT);
}
}
