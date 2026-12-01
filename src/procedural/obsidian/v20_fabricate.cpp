// SPDX-License-Identifier: GPL-3.0-or-later
// Port of Obsidian v20 (cdb1b64d) scripts/prefab.lua:330-972 and 1111-2722
// (Fabricate and its phases). Copyright (C) 2006-2017 Andrew Apted, 2018-2022
// MsrSgtShooterPerson and the Obsidian team. GPL-2.0-or-later, used under the
// GPLv3 option.
#include "v20_fabricate.h"

#include "v20_brush.h"
#include "v20_level.h"
#include "v20_room.h"
#include "v20_trans.h"
#include "v20_wadfab.h"

#include <algorithm>
#include <cctype>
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

bool Hexen(Context& c) { return Is(c.Global("OB_CONFIG")["game"], "hexen"); }

Value ConvertOffset(const Value& raw_val)
{
	if (raw_val.IsNil()) return {};
	if (!raw_val.IsNumber()) throw std::runtime_error("assertion failed: type(raw_val) == number");
	if (N(raw_val) == 0) return {};
	if (N(raw_val) == 1) return 0;
	return raw_val;
}

Table* NewTable(Context& c, std::initializer_list<std::pair<const char*, Value>> fields)
{
	Table* t = c.New();
	for (const auto& [k, v] : fields) t->Set(k, v);
	return t;
}

bool StartsWith(const Value& v, std::string_view prefix) { return v.IsString() && v.AsString().rfind(prefix, 0) == 0; }

// util.lua:147
double ConvertBool(const Value& value)
{
	if (value.IsNil() || value == B(false) || value == Value(0) || Is(value, "") || Is(value, "0") || Is(value, "false") ||
		Is(value, "False") || Is(value, "FALSE"))
		return 0;
	return 1;
}
}

// prefab.lua:330
Value Fab_expansion_groups(Context& c, Value list, const std::string& axis_name, double fit_size, double pf_size, const Value& fabinfo)
{
	const double extra = fit_size - pf_size;
	if (std::fabs(extra) < 1) return {};

	if (extra < 0 && !Is(fabinfo["kind"], "beam"))
	{
		std::string problem = "\n\nPREFAB DOES NOT FIT!!!\n(on " + axis_name + " axis)\nFab info:\n";
		problem += Tostr(c, fabinfo) + "\n";
		problem += "Required: " + NumberText(fit_size) + " Prefab has: " + NumberText(pf_size) + "\n\n";
		c.Print(problem);
	}

	if (!list || Is(list, "stretch"))
	{
		Table* G = NewTable(c, { { "low", 0 }, { "high", pf_size }, { "low2", 0 }, { "high2", fit_size } });
		G->Set("size", N(G->Get("high")) - N(G->Get("low")));
		G->Set("size2", N(G->Get("high2")) - N(G->Get("low2")));
		return c.List({ G });
	}
	if (Is(list, "left") || Is(list, "bottom")) list = c.List({ 0, 1 });
	else if (Is(list, "right") || Is(list, "top")) list = c.List({ pf_size - 1, pf_size });
	else if (Is(list, "frame")) list = c.List({ 0, 1, pf_size - 1, pf_size });

	if (!list.IsTable()) throw std::runtime_error("Bad " + axis_name + "_fit field in prefab: " + ToString(list));
	Table* L = T(list);
	const size_t n = L->Length();
	for (size_t i = 1; i + 1 <= n; ++i)
		if (N(L->Get(double(i))) >= N(L->Get(double(i + 1)))) throw std::runtime_error("Bad ordering in " + axis_name + "_fit field in prefab");

	double total_weight = 0;
	for (size_t i = 1; i + 1 <= n; i += 2) total_weight = total_weight + (N(L->Get(double(i + 1))) - N(L->Get(double(i))));
	if (!(total_weight > 0)) throw std::runtime_error("assertion failed: total_weight > 0");

	Table* groups = c.New();
	double pos = N(L->Get(1));
	for (size_t i = 1; i + 1 <= n; ++i)
	{
		Table* G = NewTable(c, { { "low", L->Get(double(i)) }, { "high", L->Get(double(i + 1)) } });
		G->Set("size", N(G->Get("high")) - N(G->Get("low")));
		G->Set("size2", G->Get("size"));
		if (i % 2 == 1)
		{
			const double weight = N(L->Get(double(i + 1))) - N(L->Get(double(i)));
			G->Set("size2", N(G->Get("size2")) + extra * weight / total_weight);
		}
		G->Set("low2", pos);
		G->Set("high2", pos + N(G->Get("size2")));
		pos = pos + N(G->Get("size2"));
		groups->Insert(G);
	}
	return groups;
}

// prefab.lua:444
Value Fab_apply_substitute(Context& c, const Value& value, const Value& SKIN)
{
	// "(.)([%w_]*)(%p*)(%-?[%d.]*)"
	const std::string& s = value.AsString();
	size_t i = 0;
	const char neg = s[i++];
	std::string var_name, op, number;
	while (i < s.size() && (std::isalnum((unsigned char)s[i]) || s[i] == '_')) var_name += s[i++];
	while (i < s.size() && std::ispunct((unsigned char)s[i])) op += s[i++];
	{
		// %p* is greedy: give back a trailing '-' or '.' that the number needs
		size_t j = i;
		std::string num;
		if (j < s.size() && s[j] == '-') num += s[j++];
		while (j < s.size() && (std::isdigit((unsigned char)s[j]) || s[j] == '.')) num += s[j++];
		number = num;
		if (number.empty() && !op.empty() && (op.back() == '-' || op.back() == '.'))
		{
			// Lua backtracks %p* so that %-?[%d.]* can match; only relevant
			// for operators ending in '-'/'.', which v20 skins never use.
			throw NotPorted("Fab_apply_substitute backtracking: " + s);
		}
	}
	const bool has_var = !var_name.empty(), has_op = !op.empty(), has_num = !number.empty();
	if (!has_var || (has_op && !has_num) || (has_op && neg == '!')) throw std::runtime_error("bad substitution: " + s);

	Value v = SKIN[Value(var_name)];
	if (v.IsNil()) return {};
	if (v.IsString() && !v.AsString().empty() && (v.AsString()[0] == '!' || v.AsString()[0] == '?'))
	{
		if (has_op) throw std::runtime_error("subst op failed on recursive var: " + var_name);
		return v;
	}
	if (neg == '!') return 1 - ConvertBool(v);
	if (has_op)
	{
		const double a = v.IsNumber() ? N(v) : std::stod(v.AsString());
		const double b = std::stod(number);
		if (op == "+") return a + b;
		if (op == "-") return a - b;
		if (op == "==") return a == b ? 1 : 0;
		if (op == "!=") return a != b ? 1 : 0;
		throw std::runtime_error("bad subst operator: " + op);
	}
	return v;
}

bool Is_subst(const Value& value) { return value.IsString() && !value.AsString().empty() && (value.AsString()[0] == '!' || value.AsString()[0] == '?'); }

// prefab.lua:499
void Fab_determine_bbox(Context& c, Table* fab)
{
	Value x1, y1, z1, x2, y2, z2;
	Table* brushes = T(fab->Get("brushes"));
	for (size_t bi = 1; bi <= brushes->Length(); ++bi)
	{
		Table* Bt = T(brushes->Get(double(bi)));
		const Value B1 = Bt->Get(1);
		if (B1["outlier"]) continue;
		if (Is(B1["m"], "light") || Is(B1["m"], "rail") || Is(B1["m"], "spot")) continue;
		for (size_t ci = 1; ci <= Bt->Length(); ++ci)
		{
			const Value C = Bt->Get(double(ci));
			if (C["x"])
			{
				if (!x1)
				{
					x1 = C["x"];
					y1 = C["y"];
					x2 = C["x"];
					y2 = C["y"];
				}
				else
				{
					x1 = std::min(N(x1), N(C["x"]));
					y1 = std::min(N(y1), N(C["y"]));
					x2 = std::max(N(x2), N(C["x"]));
					y2 = std::max(N(y2), N(C["y"]));
				}
			}
			else if (C["b"] || C["t"])
			{
				const Value z = Or(C["b"], C["t"]);
				if (!z1)
				{
					z1 = z;
					z2 = z;
				}
				else
				{
					z1 = std::min(N(z1), N(z));
					z2 = std::max(N(z2), N(z));
				}
			}
		}
	}
	if (!(x1 && y1 && x2 && y2)) throw std::runtime_error("assertion failed: x1 and y1 and x2 and y2");
	Value dz;
	if (z1) dz = N(z2) - N(z1);
	Table* bbox = c.New();
	bbox->Set("x1", x1);
	bbox->Set("x2", x2);
	bbox->Set("dx", N(x2) - N(x1));
	bbox->Set("y1", y1);
	bbox->Set("y2", y2);
	bbox->Set("dy", N(y2) - N(y1));
	bbox->Set("z1", z1);
	bbox->Set("z2", z2);
	bbox->Set("dz", dz);
	fab->Set("bbox", bbox);
	Tostr(c, Value(bbox)); // gui.debugf argument
}

// prefab.lua:1111
Value Fab_load_wad(Context& c, const Value& def)
{
	if (Hexen(c)) throw NotPorted("Fab_load_wad (hexen)");
	Table* fab = nullptr;
	const Value PARAM = c.Global("PARAM");

	auto heights_are_same = [](const Value& sec, const Value& other, int pass) {
		if (!sec) return false;
		if (!other) return false;
		return pass == 1 ? sec["floor_h"] == other["floor_h"] : sec["ceil_h"] == other["ceil_h"];
	};

	auto decode_polygon_side = [&](const Value& sec, const Value& C, int pass) {
		Table* C2 = NewTable(c, { { "x", C["x"] }, { "y", C["y"] } });
		C2->Set("u1_along", C["along"]);
		Value side, line;
		if (C["side"]) side = Wadfab_get_side(c, int(N(C["side"])));
		if (C["line"]) line = Wadfab_get_line(c, int(N(C["line"])));
		Value other_sec;
		if (line && side && side["sector"]) other_sec = Wadfab_get_sector(c, int(N(side["sector"])));
		double flags = line && line["flags"] ? N(line["flags"]) : 0;
		const bool two_sided = line && line["left"] && line["right"];

		auto tex_of = [&](const char* k) -> Value {
			if (!side) return {};
			const Value t = side[k];
			if (Is(t, "-")) return {};
			return t;
		};
		const Value upper_tex = tex_of("upper_tex"), lower_tex = tex_of("lower_tex"), mid_tex = tex_of("mid_tex");
		Value tex;
		if (line && !two_sided) tex = mid_tex;
		else if (pass == 1) tex = Or(lower_tex, upper_tex);
		else tex = Or(upper_tex, lower_tex);
		if (tex) C2->Set("tex", tex);

		if (line && line["special"] && N(line["special"]) > 0) C2->Set("special", line["special"]);
		if (line && line["tag"] && N(line["tag"]) > 0) C2->Set("tag", line["tag"]);

		if (line)
		{
			flags = double(int64_t(flags) & 0x2E3);
			if (flags != 0)
			{
				C2->Set("flags", flags);
				if (!C2->Get("special")) C2->Set("special", 0);
			}
		}

		if (heights_are_same(sec, other_sec, pass))
		{
		}
		else if (side && line)
		{
			C2->Set("u1", ConvertOffset(side["x_offset"]));
			C2->Set("v1", ConvertOffset(side["y_offset"]));
		}
		if (side && side["sidedef_index"]) C2->Set("sidedef_index", side["sidedef_index"]);
		return C2;
	};

	auto add_sides = [&](Table* Bt, const Value& S, const Value& coords, int pass) {
		// prefab.lua coords loops iterate a plain sequence
		for (size_t i = 1; i <= T(coords)->Length(); ++i) Bt->Insert(decode_polygon_side(S, T(coords)->Get(double(i)), pass));
	};

	auto create_void_brush = [&](const Value& coords) {
		Table* Bt = c.New();
		Bt->Insert(NewTable(c, { { "m", "solid" } }));
		add_sides(Bt, {}, coords, 1);
		T(fab->Get("brushes"))->Insert(Bt);
	};

	auto decode_lighting = [&](const Value& S, Table* C) {
		const double light = N(S["light"]);
		if (light == 0) C->Set("shadow", 10000);
		else if (light < 80) C->Set("shadow", 64);
		else if (light < 144) C->Set("shadow", 144 - light);
		else if (light > 240) C->Set("light_add", 96);
		else if (light > 144) C->Set("light_add", light - 144);
		const Value delta = c.Global("WADFAB_FX_DELTAS")[Or(S["special"], 0)];
		if (delta) C->Set("fx_delta", delta);
	};

	auto create_light_brush = [&](const Value& S, const Value& coords) {
		T(S)->Set("special", S["tag"]);
		T(S)->Set("tag", 0);
		Table* Bt = c.New();
		Bt->Insert(NewTable(c, { { "m", "light" } }));
		decode_lighting(S, T(Bt->Get(1)));
		add_sides(Bt, S, coords, 1);
		T(fab->Get("brushes"))->Insert(Bt);
	};

	const double REACHABLE = N(c.Global("WADFAB_REACHABLE")), MOVER = N(c.Global("WADFAB_MOVER")),
				 DOOR = N(c.Global("WADFAB_DOOR")), DELTA_12 = N(c.Global("WADFAB_DELTA_12")),
				 LIGHT_BRUSH = N(c.Global("WADFAB_LIGHT_BRUSH"));

	auto create_brush = [&](const Value& S, const Value& coords, int pass) {
		if (pass == 1 && S["special"] == Value(LIGHT_BRUSH)) create_light_brush(S, coords);
		if (pass == 1 && Is(S["floor_tex"], "_NOTHING")) return;
		if (pass == 2 && Is(S["ceil_tex"], "_NOTHING")) return;

		Table* Bt = c.New();
		Bt->Insert(NewTable(c, { { "m", "solid" } }));
		const bool is_door = N(S["floor_h"]) >= N(S["ceil_h"]);
		if (pass == 1)
		{
			Table* C = NewTable(c, { { "t", S["floor_h"] }, { "tex", S["floor_tex"] } });
			const Value sp = S["special"];
			if (sp == Value(REACHABLE)) C->Set("reachable", B(true));
			else if (sp == Value(MOVER)) T(Bt->Get(1))->Set("mover", 1);
			else if (sp == Value(DOOR)) {}
			else if (sp == Value(DELTA_12))
			{
				if (def["delta"]) C->Set("delta_z", -N(def["delta"]));
				else C->Set("delta_z", -12);
			}
			else if (sp && N(sp) > 0)
				C->Set("special", sp);
			if (S["tag"] && N(S["tag"]) > 0) C->Set("tag", S["tag"]);
			if (Is(S["ceil_tex"], "_NOTHING") && N(S["floor_h"]) < N(S["ceil_h"])) decode_lighting(S, C);
			Bt->Insert(C);
		}
		else
		{
			Table* C = NewTable(c, { { "b", S["ceil_h"] }, { "tex", S["ceil_tex"] } });
			if (is_door)
			{
				C->Set("b", N(S["floor_h"]) + 1);
				C->Set("delta_z", -1);
			}
			if (S["special"] == Value(DOOR)) T(Bt->Get(1))->Set("mover", 1);
			if (N(S["floor_h"]) < N(S["ceil_h"])) decode_lighting(S, C);
			if (Is(S["floor_tex"], "_NOTHING"))
			{
				if (S["tag"] && N(S["tag"]) > 0) C->Set("tag", S["tag"]);
				if (N(S["special"]) > 0 && N(S["special"]) < 800) C->Set("special", S["special"]);
			}
			if (Is(C->Get("tex"), "_SKY")) T(Bt->Get(1))->Set("m", "sky");
			Bt->Insert(C);
		}
		add_sides(Bt, S, coords, pass);
		T(fab->Get("brushes"))->Insert(Bt);
	};

	auto create_3d_floor = [&](const Value& exfl, const Value& coords) {
		Table* Bt = c.New();
		Bt->Insert(NewTable(c, { { "m", "solid" } }));
		Bt->Insert(NewTable(c, { { "b", exfl["bottom_h"] }, { "tex", exfl["bottom_tex"] } }));
		Bt->Insert(NewTable(c, { { "t", exfl["top_h"] }, { "tex", exfl["top_tex"] } }));
		for (size_t i = 1; i <= T(coords)->Length(); ++i)
		{
			const Value C = T(coords)->Get(double(i));
			Table* C2 = NewTable(c, { { "x", C["x"] }, { "y", C["y"] } });
			C2->Set("tex", exfl["side_tex"]);
			Bt->Insert(C2);
		}
		T(fab->Get("brushes"))->Insert(Bt);
	};

	auto skill_to_rank = [](const Value& flags) -> double {
		if (!flags) return 2;
		const int64_t f = int64_t(N(flags));
		if (f & 2) return 2;
		if (f & 4) return 3;
		return 1;
	};

	auto angle_to_light = [](const Value& anglev) -> double {
		if (!anglev) return 160;
		double angle = N(anglev);
		if (angle < 0) angle = angle + 360;
		angle = Clamp(0, angle, 300);
		return 112 + Int(angle * 16 / 45);
	};

	auto handle_entity = [&](const Value& E) {
		const Value spot_info = c.Global("WADFAB_ENTITIES")[E["id"]];
		Table* entities = T(fab->Get("entities"));
		Table* e = T(E);
		if (!spot_info)
		{
			entities->Insert(E);
			return;
		}
		if (Is(spot_info["kind"], "light"))
		{
			e->Set("id", "light");
			e->Set("light", angle_to_light(E["angle"]));
			e->Set("angle", {});
			e->Set("factor", 1.0);
			e->Set("flags", {});
			entities->Insert(E);
			return;
		}
		if (Is(spot_info["kind"], "sound"))
		{
			if (PARAM["ambient_sounds"])
			{
				if (!fab->Get("sound")) throw std::runtime_error(ToString(fab->Get("name")) + " has a sound thing without a sound def.\nY U DO THIS?!?!?! Y HUH Y???!?!");
				Value picked_sound = 0;
				if (fab->Get("sound").IsTable()) picked_sound = KeyByProbs(c, T(fab->Get("sound")));
				else if (fab->Get("sound").IsString()) picked_sound = fab->Get("sound");
				e->Set("id", c.Global("ZDOOM_SOUND_DEFS")[picked_sound]["id"]);
				e->Set("flags", {});
				entities->Insert(E);
			}
			return;
		}
		if (Is(spot_info["kind"], "secret"))
		{
			e->Set("id", "oblige_secret");
			e->Set("flags", {});
			entities->Insert(E);
			return;
		}
		Table* Bt = c.New();
		Table* B1 = NewTable(c, { { "m", "spot" } });
		Bt->Insert(B1);
		B1->Set("spot_kind", spot_info["kind"]);
		B1->Set("angle", E["angle"]);
		B1->Set("rank", skill_to_rank(E["flags"]));
		const double r = N(spot_info["r"]);
		const double mon_height = N(Or(def["mon_height"], 128));
		const double x = N(E["x"]), y = N(E["y"]), z = N(E["z"]);
		Bt->Insert(NewTable(c, { { "x", x - r }, { "y", y - r } }));
		Bt->Insert(NewTable(c, { { "x", x + r }, { "y", y - r } }));
		Bt->Insert(NewTable(c, { { "x", x + r }, { "y", y + r } }));
		Bt->Insert(NewTable(c, { { "x", x - r }, { "y", y + r } }));
		Bt->Insert(NewTable(c, { { "b", z } }));
		Bt->Insert(NewTable(c, { { "t", z + mon_height } }));
		T(fab->Get("brushes"))->Insert(Bt);
	};

	auto handle_railing = [&](const Value& L) {
		if (!(L["left"] && L["right"])) return;
		double z;
		{
			const Value side1 = Wadfab_get_side(c, int(N(L["left"])));
			const Value side2 = Wadfab_get_side(c, int(N(L["right"])));
			if (!(side1 && side2)) throw std::runtime_error("assertion failed: side1 and side2");
			const Value S1 = Wadfab_get_sector(c, int(N(side1["sector"])));
			const Value S2 = Wadfab_get_sector(c, int(N(side2["sector"])));
			if (!(S1 && S2)) throw std::runtime_error("assertion failed: S1 and S2");
			double z1 = N(S1["floor_h"]), z2 = N(S2["floor_h"]);
			if (S1["special"] == Value(DELTA_12)) z1 = z1 - (def["delta"] ? N(def["delta"]) : 12);
			if (S2["special"] == Value(DELTA_12)) z2 = z2 - (def["delta"] ? N(def["delta"]) : 12);
			z = std::max(z1, z2);
		}
		for (int pass = 1; pass <= 2; ++pass)
		{
			const Value side = Need(Wadfab_get_side(c, int(N(pass == 1 ? L["right"] : L["left"]))));
			const Value tex = side["mid_tex"];
			if (tex.IsNil() || Is(tex, "") || Is(tex, "-")) continue;
			Need(Wadfab_get_sector(c, int(N(side["sector"]))));
			double x1 = N(L["x1"]), y1 = N(L["y1"]), x2 = N(L["x2"]), y2 = N(L["y2"]);
			if (pass == 2)
			{
				std::swap(x1, x2);
				std::swap(y1, y2);
			}
			Table* props = NewTable(c, { { "tex", tex } });
			const Value fo = def["forced_offsets"];
			if (!fo)
			{
				props->Set("u1", ConvertOffset(side["x_offset"]));
				props->Set("v1", ConvertOffset(side["y_offset"]));
			}
			else if (fo[side["sidedef_index"]])
			{
				const Value f = fo[side["sidedef_index"]];
				props->Set("u1", f["x"] ? f["x"] : ConvertOffset(side["x_offset"]));
				props->Set("v1", f["y"] ? f["y"] : ConvertOffset(side["y_offset"]));
			}
			T(fab->Get("brushes"))->Insert(brushlib::rail_brush(c, x1, y1, x2, y2, z, props));
		}
	};

	auto load_it = [&]() -> Value {
		fab = T(Copy(c, def));
		fab->Set("state", "raw");
		fab->Set("brushes", c.New());
		fab->Set("models", c.New());
		fab->Set("entities", c.New());

		Tostr(c, def); // gui.debugf("Processing " .. table.tostr(def))
		const std::string filename = Need(def["dir_name"]).AsString() + "/" + def["file"].AsString();
		Wadfab_load(c, filename, def["map"] ? def["map"].AsString() : "*");

		for (int thing_idx = 0; thing_idx <= 9999; ++thing_idx)
		{
			const Value E = Wadfab_get_thing(c, thing_idx);
			if (!E) break;
			handle_entity(E);
		}
		for (int poly_idx = 0; poly_idx <= 9999; ++poly_idx)
		{
			const auto [sec_idx, coords] = Wadfab_get_polygon(c, poly_idx);
			if (!sec_idx) break;
			if (N(sec_idx) < 0)
			{
				create_void_brush(coords);
				continue;
			}
			const Value S = Need(Wadfab_get_sector(c, int(N(sec_idx))));
			create_brush(S, coords, 1);
			create_brush(S, coords, 2);
			for (int fl_idx = 0; fl_idx <= 9; ++fl_idx)
			{
				const Value exfl = Wadfab_get_3d_floor(c, poly_idx, fl_idx);
				if (!exfl) break;
				create_3d_floor(exfl, coords);
			}
		}
		for (int line_idx = 0; line_idx <= 9999; ++line_idx)
		{
			const Value L = Wadfab_get_line(c, line_idx);
			if (!L) break;
			handle_railing(L);
		}
		Wadfab_free();
		Fab_determine_bbox(c, fab);
		return fab;
	};

	Table* GAME = T(c.Global("GAME"));
	if (!GAME->Get("cached_wads")) GAME->Set("cached_wads", c.New());
	Table* cache = T(GAME->Get("cached_wads"));
	if (!cache->Get(def)) cache->Set(def, load_it());
	const Value orig = Need(cache->Get(def));
	return DeepCopy(c, orig);
}

// prefab.lua:1907
void Fab_bound_it(Table* fab)
{
	Table* bbox = T(fab->Get("bbox"));
	for (const char* k : { "x1", "x2", "y1", "y2", "z1", "z2" })
	{
		const Value v = fab->Get(std::string("bound_") + k);
		if (v) bbox->Set(k, v);
	}
	if (bbox->Get("x1") && bbox->Get("x2")) bbox->Set("dx", N(bbox->Get("x2")) - N(bbox->Get("x1")));
	if (bbox->Get("y1") && bbox->Get("y2")) bbox->Set("dy", N(bbox->Get("y2")) - N(bbox->Get("y1")));
	if (bbox->Get("z1") && bbox->Get("z2")) bbox->Set("dz", N(bbox->Get("z2")) - N(bbox->Get("z1")));
}

// prefab.lua:1937
Table* Fab_merge_skins(Context& c, const Value& room, Table* list)
{
	Table* result = T(Copy(c, c.Global("GLOBAL_SKIN_DEFAULTS")));
	const Value GAME = c.Global("GAME"), THEME = c.Global("THEME");
	if (GAME["SKIN_DEFAULTS"]) Merge(c, result, T(GAME["SKIN_DEFAULTS"]));
	if (THEME["skin_defaults"]) Merge(c, result, T(THEME["skin_defaults"]));
	if (room && room["skin"]) Merge(c, result, T(room["skin"]));
	// prefab.lua:1957 iterates a plain sequence
	for (size_t i = 1; i <= list->Length(); ++i)
	{
		Merge(c, result, T(list->Get(double(i))));
		if (Hexen(c)) MergeMissing(result, T(list->Get(double(i))));
	}
	return result;
}

// prefab.lua:1969
void Fab_collect_fields(Context& c, Table* fab)
{
	auto match_prefix = [](const Value& name) {
		if (!name.IsString()) return false;
		for (const char* p : { "tex_", "flat_", "thing_", "line_", "sector_", "tag_", "offset_", "delta", "forced_offsets", "doom_line_to_hexen_" })
			if (StartsWith(name, p)) return true;
		return false;
	};
	Table* fields = c.New();
	fab->Set("fields", fields);
	Table* list = c.New();
	for (const auto& [k, v] : Pairs("scripts/prefab.lua:1999", fab))
		if (match_prefix(k)) list->Insert(k);
	for (size_t i = 1; i <= list->Length(); ++i)
	{
		const Value k = list->Get(double(i));
		fields->Set(k, fab->Get(k));
		fab->Set(k, {});
	}
	const Value THEME = c.Global("THEME"), GAME = c.Global("GAME");
	if (THEME["prefab_fields"]) MergeMissing(fields, T(THEME["prefab_fields"]));
	if (GAME["PREFAB_FIELDS"]) MergeMissing(fields, T(GAME["PREFAB_FIELDS"]));
	MergeMissing(fields, T(c.Global("GLOBAL_PREFAB_FIELDS")));
}

// prefab.lua:2031
void Fab_substitutions(Context& c, Table* fab, const Value& SKIN)
{
	Table* fields = T(fab->Get("fields"));
	auto do_substitution = [&](Value value) {
		std::vector<std::string> seen;
		while (Is_subst(value))
		{
			if (std::find(seen.begin(), seen.end(), value.AsString()) != seen.end())
				throw std::runtime_error("cyclic substitution ref: " + value.AsString());
			seen.push_back(value.AsString());
			const Value new_val = Fab_apply_substitute(c, value, SKIN);
			if (new_val.IsNil())
			{
				if (value.AsString().find("out_tag") != std::string::npos) c.SetGlobal("new_value", {}); // v20: global
				else throw std::runtime_error("unknown substitution ref: " + value.AsString());
			}
			value = new_val;
		}
		return value;
	};

	Table* keys = Keys(c, fields);
	// prefab.lua:2087 and 2042 iterate a plain sequence
	for (size_t i = 1; i <= keys->Length(); ++i)
	{
		const Value name = keys->Get(double(i));
		const Value value = fields->Get(name);
		if (Is_subst(value)) fields->Set(name, do_substitution(value));
	}
	for (size_t i = 1; i <= keys->Length(); ++i)
	{
		const Value name = keys->Get(double(i));
		const Value value = fields->Get(name);
		if (!value.IsTable() || StartsWith(name, "forced_offsets") || StartsWith(name, "doom_line_to_hexen")) continue;
		if (Size(T(value)) == 0) throw std::runtime_error("Fab_substitutions: random table is empty: " + ToString(name));
		fields->Set(name, KeyByProbs(c, T(value)));
	}
}

// prefab.lua:2115
void Fab_replacements(Context& c, Table* LEVEL, Table* fab)
{
	if (Hexen(c) || Is(c.Global("OB_CONFIG")["game"], "strife")) throw NotPorted("Fab_replacements (hexen/strife)");
	const Value THEME = c.Global("THEME"), GAME = c.Global("GAME"), PARAM = c.Global("PARAM");
	Table* fields = T(fab->Get("fields"));

	auto sanitize = [](const Value& v) {
		std::string name = v.IsString() ? v.AsString() : ToString(v);
		for (char& ch : name) ch = char(std::toupper((unsigned char)ch));
		std::string s;
		for (const char ch : name)
		{
			if (ch == ' ' || ch == '-' || ch == '_') s += '_';
			else if (std::isalnum((unsigned char)ch)) s += ch;
			else
			{
				int num = (signed char)ch;
				if (num < 0) num = -num;
				num = (num % 26) + 1;
				s += "abcdefghijklmnopqrstuvwxyz"[num - 1];
			}
		}
		if (s.empty()) return std::string("XXX");
		return s;
	};

	auto check = [&](const char* prefix, const Value& val) {
		const Value k(std::string(prefix) + "_" + ToString(val));
		if (fields->Get(k)) return fields->Get(k);
		return val;
	};

	auto check_tex = [&](const std::string& val0, Table* missing) {
		Value val = val0;
		const Value k("tex_" + val0);
		if (fields->Get(k)) val = fields->Get(k);
		if (Is(val, "_NOTHING")) val = "_DEFAULT";
		if (THEME["prefab_remap"]) val = Or(THEME["prefab_remap"][val], val);
		const Value mat = Mat_lookup_tex(c, LEVEL, val, missing);
		return Need(mat["t"]);
	};

	auto check_flat = [&](const std::string& val0, Table* C, Table* missing) {
		Value val = val0;
		const Value k("flat_" + val0);
		if (fields->Get(k)) val = fields->Get(k);
		const Value liquid = Get(LEVEL, "liquid");
		if (Is(val, "_LIQUID") && liquid)
		{
			C->Set("special", Or(C->Get("special"), liquid["special"]));
			C->Set("light_add", liquid["light_add"]);
		}
		if (THEME["prefab_remap"]) val = Or(THEME["prefab_remap"][val], val);
		const Value mat = Mat_lookup_flat(c, LEVEL, val, missing);
		return Need(Or(mat["f"], mat["t"]));
	};

	auto check_tag = [&](const Value& val) {
		const Value k("tag_" + ToString(val));
		if (!fields->Get(k)) fields->Set(k, AllocId(LEVEL, "tag"));
		return fields->Get(k);
	};

	auto get_entity_id = [&](const Value& name) -> Value {
		if (name.IsNumber()) return name;
		Value info = GAME["ENTITIES"][name];
		if (!info) info = GAME["MONSTERS"][name];
		if (!info) info = GAME["WEAPONS"][name];
		if (!info) info = GAME["PICKUPS"][name];
		if (!info) info = GAME["NICE_ITEMS"][name];
		if (info) return Need(info["id"]);
		return {};
	};

	auto check_thing = [&](Value val) -> Value {
		const Value k("thing_" + ToString(val));
		if (fields->Get(k))
		{
			const Value name = fields->Get(k);
			if (Is(name, "nothing")) return {};
			val = get_entity_id(name);
			if (val.IsNil() && !StartsWith(name, "player")) c.Print("\nLACKING ENTITY : " + ToString(name) + "\n\n");
		}
		const Value remapped = THEME["entity_remap_by_id"][val];
		return remapped ? remapped : val;
	};

	auto fixup_x_offsets = [&](Table* C) {
		if (C->Get("u1") && !Is(C->Get("u1"), "") && C->Get("u1_along"))
		{
			C->Set("u1", N(C->Get("u1")) + Int(N(C->Get("u1_along"))));
			C->Set("u1_along", {});
		}
	};

	auto forced_offset_check = [&](Table* C) {
		const Value fo = fields->Get("forced_offsets");
		if (C->Get("sidedef_index") && fo)
		{
			const Value f = fo[C->Get("sidedef_index")];
			if (f)
			{
				if (f["x"]) C->Set("u1", f["x"]);
				if (f["y"]) C->Set("v1", f["y"]);
			}
		}
	};

	// build_entity_remap_table
	if (!THEME["entity_remap_by_id"])
	{
		Table* by_id = c.New();
		T(THEME)->Set("entity_remap_by_id", by_id);
		if (THEME["entity_remap"])
			for (const auto& [name1, name2] : Pairs("scripts/prefab.lua:2290", T(THEME["entity_remap"])))
			{
				const Value id1 = get_entity_id(name1), id2 = get_entity_id(name2);
				if (id1 && id2 && !(id1 == id2)) by_id->Set(id1, id2);
			}
	}

	c.SetGlobal("current_tag", 0); // v20: global
	Table* materials_table = c.New();
	Table* missing_mats = c.New();
	Table* used_texes = c.New();
	Table* used_flats = c.New();
	const bool print_mats = PARAM["bool_print_fab_materials"] && PARAM["bool_print_fab_materials"] == Value(1);
	const bool check_missing = PARAM["missing_material_behavior"] && !Is(PARAM["missing_material_behavior"], "ignore");
	const bool non_vanilla = PARAM["bool_non_vanilla_as_missing"] && PARAM["bool_non_vanilla_as_missing"] == Value(1);

	Table* brushes = T(fab->Get("brushes"));
	for (size_t bi = 1; bi <= brushes->Length(); ++bi)
	{
		Table* Bt = T(brushes->Get(double(bi)));
		for (size_t ci = 1; ci <= Bt->Length(); ++ci)
		{
			Table* C = T(Bt->Get(double(ci)));
			if (C->Get("special") && C->Get("x")) C->Set("special", check("line", C->Get("special")));
			if (C->Get("special") && !C->Get("x")) C->Set("special", check("sector", C->Get("special")));
			if (C->Get("tag"))
			{
				C->Set("tag", check_tag(C->Get("tag")));
				c.SetGlobal("current_tag", C->Get("tag"));
			}
			if (C->Get("u1")) C->Set("u1", check("offset", C->Get("u1")));
			if (C->Get("v1")) C->Set("v1", check("offset", C->Get("v1")));
			if (C->Get("tex") && C->Get("x"))
			{
				if (print_mats) AddUnique(materials_table, C->Get("tex"));
				C->Set("tex", check_tex(sanitize(C->Get("tex")), missing_mats));
				if (check_missing && non_vanilla) AddUnique(used_texes, C->Get("tex"));
			}
			if (C->Get("tex") && !C->Get("x"))
			{
				if (print_mats) AddUnique(materials_table, C->Get("tex"));
				C->Set("tex", check_flat(sanitize(C->Get("tex")), C, missing_mats));
				if (check_missing && non_vanilla) AddUnique(used_flats, C->Get("tex"));
			}
			fixup_x_offsets(C);
			forced_offset_check(C);
		}
	}

	if (!Empty(materials_table)) Tostr(c, Value(materials_table)); // print() argument
	if (check_missing)
	{
		bool error_out = !Empty(missing_mats);
		for (Table* used : { used_flats, used_texes })
			if (!Empty(used))
			{
				Table* bad = c.New();
				for (size_t i = 1; i <= used->Length(); ++i)
					if (!HasElem(T(GAME["VANILLA_MATS"]), used->Get(double(i)))) AddUnique(bad, used->Get(double(i)));
				if (!Empty(bad)) error_out = true;
			}
		if (Is(PARAM["missing_material_behavior"], "abort") && error_out)
			throw std::runtime_error("\nFAB: " + ToString(fab->Get("name")) + "\nIN FILE: " + ToString(fab->Get("file")) + "\nHAS MATERIAL ERRORS! CHECK THE LOG FOR DETAILS!");
	}

	Table* entities = T(fab->Get("entities"));
	for (size_t i = 1; i <= entities->Length(); ++i)
	{
		Table* E = T(entities->Get(double(i)));
		E->Set("id", check_thing(E->Get("id")));
	}
}

// prefab.lua:559
void Fab_transform_XY(Context& c, Table* fab, Table* Tt)
{
	if (!Is(fab->Get("state"), "skinned")) throw std::runtime_error("assertion failed: fab.state == skinned");
	fab->Set("state", "transform_xy");
	Trans_set(c, Tt);
	const Value bbox = fab->Get("bbox");
	const std::string culprit = ToString(fab->Get("map")) + " from " + ToString(fab->Get("name"));

	if (fab->Get("x_fit") || Tt->Get("fitted_x"))
	{
		if (!Tt->Get("fitted_x")) throw std::runtime_error("Fitted prefab used without fitted X transform Culprit: " + culprit);
		if (Tt->Get("scale_x")) throw std::runtime_error("Fitted transform used with scale_x Culprit: " + culprit);
		if (std::fabs(N(bbox["x1"])) > 0.1) throw std::runtime_error("Fitted prefab must have lowest X coord at 0. Culprit: " + culprit);
		T(Trans_transform(c))->Set("groups_x", Fab_expansion_groups(c, fab->Get("x_fit"), "x", N(Tt->Get("fitted_x")), N(bbox["x2"]), fab));
	}
	if (fab->Get("y_fit") || Tt->Get("fitted_y"))
	{
		if (!Tt->Get("fitted_y")) throw std::runtime_error("Fitted prefab used without fitted Y transform. Culprit: " + culprit);
		if (Tt->Get("scale_y")) throw std::runtime_error("Fitted transform used with scale_y. Culprit: " + culprit);
		if (std::fabs(N(bbox["y1"])) > 0.1) throw std::runtime_error("Fitted prefab must have lowest Y coord at 0. Culprit: " + culprit);
		T(Trans_transform(c))->Set("groups_y", Fab_expansion_groups(c, fab->Get("y_fit"), "y", N(Tt->Get("fitted_y")), N(bbox["y2"]), fab));
	}

	const bool reverse = Tt->Get("mirror_x").Truthy() != Tt->Get("mirror_y").Truthy();
	Table* brushes = T(fab->Get("brushes"));
	for (size_t bi = 1; bi <= brushes->Length(); ++bi)
	{
		Table* brush = T(brushes->Get(double(bi)));
		for (size_t ci = 1; ci <= brush->Length(); ++ci)
		{
			Table* C = T(brush->Get(double(ci)));
			if (C->Get("x"))
			{
				const auto [x, y] = Trans_apply_xy(c, N(C->Get("x")), N(C->Get("y")));
				C->Set("x", x);
				C->Set("y", y);
			}
			if (C->Get("slope")) C->Set("slope", Trans_apply_slope(c, C->Get("slope")));
			if (C->Get("angle")) C->Set("angle", Trans_apply_angle(c, C->Get("angle")));
		}
		if (reverse) brushlib::reverse(c, brush);
	}
	Table* entities = T(fab->Get("entities"));
	for (size_t i = 1; i <= entities->Length(); ++i)
	{
		Table* E = T(entities->Get(double(i)));
		if (E->Get("x"))
		{
			const auto [x, y] = Trans_apply_xy(c, N(E->Get("x")), N(E->Get("y")));
			E->Set("x", x);
			E->Set("y", y);
		}
		if (E->Get("angle")) E->Set("angle", Trans_apply_angle(c, E->Get("angle")));
		if (E->Get("angles")) throw NotPorted("Trans.apply_angles_xy");
	}
	if (!Empty(T(fab->Get("models")))) throw NotPorted("Fab_transform_XY models");
	Trans_clear(c);
}

// prefab.lua:679
void Fab_transform_Z(Context& c, Table* fab, Table* Tt)
{
	if (!Is(fab->Get("state"), "transform_xy")) throw std::runtime_error("assertion failed: fab.state == transform_xy");
	fab->Set("state", "transform_z");
	Trans_set(c, Tt);
	const Value bbox = fab->Get("bbox");
	const std::string culprit = ToString(fab->Get("map")) + " from " + ToString(fab->Get("name"));

	if (fab->Get("z_fit") || Tt->Get("fitted_z"))
	{
		if (!Tt->Get("fitted_z")) throw std::runtime_error("Fitted prefab used without fitted Z transform. Culprit: " + culprit);
		if (Tt->Get("scale_z")) throw std::runtime_error("Fitted transform used with scale_z. Culprit: " + culprit);
		if (!(bbox["dz"] && N(bbox["dz"]) >= 1)) throw std::runtime_error("Fitted prefab has no vertical range! Culprit: " + culprit);
		if (std::fabs(N(bbox["z1"])) > 0.1) throw std::runtime_error("Fitted prefab must have lowest Z coord at 0. Culprit: " + culprit);
		T(Trans_transform(c))->Set("groups_z", Fab_expansion_groups(c, fab->Get("z_fit"), "z", N(Tt->Get("fitted_z")), N(bbox["z2"]), fab));
	}

	if (T(c.Global("Trans"))->Get("z1_cap") || T(c.Global("Trans"))->Get("z2_cap")) throw NotPorted("Trans z caps");

	Table* brushes = T(fab->Get("brushes"));
	for (size_t bi = 1; bi <= brushes->Length(); ++bi)
	{
		Table* brush = T(brushes->Get(double(bi)));
		for (size_t ci = 1; ci <= brush->Length(); ++ci)
		{
			Table* C = T(brush->Get(double(ci)));
			if (C->Get("b")) C->Set("b", Trans_apply_z(c, N(C->Get("b"))));
			if (C->Get("t")) C->Set("t", Trans_apply_z(c, N(C->Get("t"))));
		}
	}
	const Value PARAM = c.Global("PARAM");
	Table* entities = T(fab->Get("entities"));
	for (size_t i = 1; i <= entities->Length(); ++i)
	{
		Table* E = T(entities->Get(double(i)));
		if (!E->Get("z")) continue;
		E->Set("z", Trans_apply_z(c, N(E->Get("z"))));
		if (E->Get("delta_z"))
		{
			E->Set("z", N(E->Get("z")) + N(E->Get("delta_z")));
			E->Set("delta_z", {});
		}
		if (PARAM["entity_delta_z"]) E->Set("z", N(E->Get("z")) + N(PARAM["entity_delta_z"]));
		if (E->Get("angles")) throw NotPorted("Trans.apply_angles_z");
	}
	Trans_clear(c);
}

// prefab.lua:806
void Fab_render(Context& c, Table* fab)
{
	if (!Is(fab->Get("state"), "transform_z")) throw std::runtime_error("assertion failed: fab.state == transform_z");
	fab->Set("state", "rendered");
	Table* brushes = T(fab->Get("brushes"));
	for (size_t i = 1; i <= brushes->Length(); ++i)
	{
		Table* Bt = T(brushes->Get(double(i)));
		if (!Is(Bt->Get(1)["m"], "spot")) Raw_add_brush(c, Bt);
	}
	Table* entities = T(fab->Get("entities"));
	for (size_t i = 1; i <= entities->Length(); ++i)
	{
		Table* E = T(entities->Get(double(i)));
		if (E->Get("id")) Raw_add_entity(c, E);
	}
}

// prefab.lua:838
void Fab_solid_entities(Context& c, Table* fab, const Value& room)
{
	if (!room) return;
	if (!(fab->Get("solid_ents") == B(true))) return;
	Table* entities = T(fab->Get("entities"));
	for (size_t i = 1; i <= entities->Length(); ++i)
	{
		const Value E = entities->Get(double(i));
		if (E["id"]) Room_add_solid_ent(c, room, E["id"], N(E["x"]), N(E["y"]), N(E["z"]));
	}
}

// prefab.lua:856
void Fab_process_spots(Context& c, Table* fab, const Value& room)
{
	if (!room) return;
	Value cur_cage, cur_trap;
	Table* brushes = T(fab->Get("brushes"));
	for (size_t bi = 1; bi <= brushes->Length(); ++bi)
	{
		Table* Bt = T(brushes->Get(double(bi)));
		if (!Is(Bt->Get(1)["m"], "spot")) continue;
		if (!brushlib::is_quad(Bt)) throw std::runtime_error("Unimplemented: cage spots on rotated prefabs");
		const auto [x1, y1, x2, y2] = brushlib::bbox(Bt);
		Value z1, z2;
		for (size_t ci = 1; ci <= Bt->Length(); ++ci)
		{
			const Value C = Bt->Get(double(ci));
			if (C["b"]) z1 = C["b"];
			if (C["t"]) z2 = C["t"];
		}
		if (!z1 || !z2) throw std::runtime_error("monster spot brush is missing t/b coord");
		const Value B1 = Bt->Get(1);
		Table* spot = c.New();
		spot->Set("kind", B1["spot_kind"]);
		spot->Set("angle", B1["angle"]);
		spot->Set("rank", B1["rank"]);
		spot->Set("x1", x1);
		spot->Set("y1", y1);
		spot->Set("z1", z1);
		spot->Set("x2", x2);
		spot->Set("y2", y2);
		spot->Set("z2", z2);

		const Value kind = spot->Get("kind");
		if (Is(kind, "cage"))
		{
			if (!cur_cage) cur_cage = NewTable(c, { { "mon_spots", c.New() } });
			T(cur_cage["mon_spots"])->Insert(spot);
			continue;
		}
		if (Is(kind, "trap"))
		{
			if (!cur_trap) cur_trap = NewTable(c, { { "mon_spots", c.New() } });
			T(cur_trap["mon_spots"])->Insert(spot);
			continue;
		}
		if (Is(kind, "pickup") || Is(kind, "big_item")) T(room["item_spots"])->Insert(spot);
		else if (Is(kind, "important")) T(room["important_spots"])->Insert(spot);
		else T(room["mon_spots"])->Insert(spot);
	}
	if (cur_cage) T(room["cages"])->Insert(cur_cage);
	if (cur_trap) T(room["traps"])->Insert(cur_trap);
}

// prefab.lua:2609
void Fabricate(Context& c, Table* LEVEL, const Value& room, const Value& def, const Value& Tv, const Value& skins)
{
	if (!def["file"]) throw std::runtime_error("Expecting prefab def table, not string!");
	Tostr(c, Tv); // gui.debugf(table.tostr(T))

	Table* fab = T(Fab_load_wad(c, def));
	Fab_bound_it(fab);
	Table* SKIN = Fab_merge_skins(c, room, T(skins));
	Fab_collect_fields(c, fab);
	Fab_substitutions(c, fab, SKIN);
	Fab_replacements(c, LEVEL, fab);

	const Value PARAM = c.Global("PARAM");
	if (PARAM["marine_gen"] && PARAM["level_has_marine_closets"] && Is(fab->Get("group"), "marine_closet")) throw NotPorted("marine closets");

	fab->Set("state", "skinned");
	Fab_transform_XY(c, fab, T(Tv));
	Fab_transform_Z(c, fab, T(Tv));
	Fab_render(c, fab);
	if (fab->Get("add_sky")) throw NotPorted("Fab_render_sky (v20 calls set_mat without LEVEL)");
	Fab_solid_entities(c, fab, room);
	Fab_process_spots(c, fab, room);
}
}
