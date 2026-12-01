// SPDX-License-Identifier: GPL-3.0-or-later
// Port of Obsidian v20 (cdb1b64d) scripts/brush.lua:116-1165. Copyright (C)
// 2006-2017 Andrew Apted, 2018-2022 MsrSgtShooterPerson and the Obsidian team.
// GPL-2.0-or-later, used under the GPLv3 option.
#include "v20_brush.h"

#include "v20_geom.h"
#include "v20_room.h"
#include "v20_trans.h"

#include <algorithm>
#include <cmath>

namespace BloomProc::Obsidian::V20
{
using namespace Lua;

namespace
{
const double PI = 3.14159265358979323846;

Table* Coord(Context& c, std::initializer_list<std::pair<const char*, Value>> fields)
{
	Table* t = c.New();
	for (const auto& [k, v] : fields) t->Set(k, v);
	return t;
}
}

// brush.lua:121
void Ambient_push(Context& c, const Value& value)
{
	if (value.IsNil()) throw std::runtime_error("Ambient_push : missing value");
	T(c.Global("AMBIENT_LIGHT"))->Insert(1, value);
}

// brush.lua:130
void Ambient_pop(Context& c)
{
	Table* stack = T(c.Global("AMBIENT_LIGHT"));
	if (Empty(stack)) throw std::runtime_error("Ambient_pop : stack is empty");
	stack->Remove(1);
}

// brush.lua:248
Value Trans_apply_slope(Context& c, const Value& slope)
{
	if (!slope) return {};
	const Value Tf = Trans_transform(c);
	Table* s = T(Copy(c, slope));
	if (Tf["mirror_x"]) s->Set("nx", -N(s->Get("nx")));
	if (Tf["mirror_y"]) s->Set("ny", -N(s->Get("ny")));
	if (Tf["rotate"])
	{
		const auto [nx, ny] = RotateVec(N(s->Get("nx")), N(s->Get("ny")), N(Tf["rotate"]));
		s->Set("nx", nx);
		s->Set("ny", ny);
	}
	return s;
}

// brush.lua:266
Value Trans_apply_angle(Context& c, const Value& angv)
{
	const Value Tf = Trans_transform(c);
	if (!(Tf["rotate"] || Tf["mirror_x"] || Tf["mirror_y"])) return angv;
	double ang = N(angv);
	if (Tf["mirror_x"] || Tf["mirror_y"])
	{
		double dx = std::cos(ang * PI / 180);
		double dy = std::sin(ang * PI / 180);
		if (Tf["mirror_x"]) dx = -dx;
		if (Tf["mirror_y"]) dy = -dy;
		// geom.calc_angle (util.lua:1179): LuaJIT's math.atan takes one
		// argument, so v20 computes atan(dy) and ignores dx.
		if (std::fabs(dx) < 0.001 && std::fabs(dy) < 0.001) throw std::runtime_error("attempt to perform arithmetic on a nil value (calc_angle)");
		double a = std::atan(dy) * 180 / PI;
		if (a < 0) a = a + 360;
		ang = Round(a);
	}
	if (Tf["rotate"]) ang = ang + N(Tf["rotate"]);
	if (ang >= 360) ang = ang - 360;
	if (ang < 0) ang = ang + 360;
	return ang;
}

// brush.lua:293
void Trans_brush(Context& c, Table* coords)
{
	coords = T(Copy(c, coords));
	// brush.lua:298 iterates a plain sequence
	for (size_t i = 1; i <= coords->Length(); ++i)
	{
		Table* C = T(coords->Get(double(i)));
		if (C->Get("x"))
		{
			const auto [x, y] = Trans_apply_xy(c, N(C->Get("x")), N(C->Get("y")));
			C->Set("x", x);
			C->Set("y", y);
		}
		else if (C->Get("b"))
			C->Set("b", Trans_apply_z(c, N(C->Get("b"))));
		else if (C->Get("t"))
			C->Set("t", Trans_apply_z(c, N(C->Get("t"))));
		if (C->Get("slope")) C->Set("slope", Trans_apply_slope(c, C->Get("slope")));
	}
	brushlib::collect_flags(c, coords);
	Raw_add_brush(c, coords);
}

// brush.lua:446
Table* Trans_box_transform(Context& c, double x1, double y1, double x2, double y2, const Value& z, int dir)
{
	if (dir == 0) dir = 2;
	Table* Tt = c.New();
	const double xs = (dir == 8 || dir == 6) ? x2 : x1;
	const double ys = (dir == 8 || dir == 4) ? y2 : y1;
	if (dir == 2 || dir == 4 || dir == 6 || dir == 8)
	{
		Tt->Set("add_x", xs);
		Tt->Set("add_y", ys);
	}
	Tt->Set("add_z", z);
	if (dir == 2 || dir == 4 || dir == 6 || dir == 8) Tt->Set("rotate", dir == 8 ? 180 : dir == 4 ? 270 : dir == 6 ? 90 : 0);
	if (Geom::IsVert(dir))
	{
		Tt->Set("fitted_x", x2 - x1);
		Tt->Set("fitted_y", y2 - y1);
	}
	else
	{
		Tt->Set("fitted_x", y2 - y1);
		Tt->Set("fitted_y", x2 - x1);
	}
	Tt->Set("bbox", Coord(c, { { "x1", x1 }, { "y1", y1 }, { "x2", x2 }, { "y2", y2 } }));
	return Tt;
}

// brush.lua:475
Table* Trans_edge_transform(Context& c, const Value& E, const Value& z, double ofs_L, double ofs_R, double deep, double over, bool flip_it)
{
	double x1 = N(E["S"]["x1"]), y1 = N(E["S"]["y1"]), x2 = N(E["S"]["x2"]), y2 = N(E["S"]["y2"]);
	if (flip_it)
	{
		std::swap(deep, over);
		std::swap(ofs_L, ofs_R);
	}
	const int dir = int(N(E["dir"]));
	const double SEED_SIZE = N(c.Global("SEED_SIZE"));
	const double lng = N(E["long"]);
	if (lng > 1)
	{
		if (dir == 8) x2 = x2 + (lng - 1) * SEED_SIZE;
		if (dir == 2) x1 = x1 - (lng - 1) * SEED_SIZE;
		if (dir == 4) y2 = y2 + (lng - 1) * SEED_SIZE;
		if (dir == 6) y1 = y1 - (lng - 1) * SEED_SIZE;
	}
	if (dir == 4)
	{
		x2 = x1 + deep;
		x1 = x1 - over;
	}
	if (dir == 6)
	{
		x1 = x2 - deep;
		x2 = x2 + over;
	}
	if (dir == 2)
	{
		y2 = y1 + deep;
		y1 = y1 - over;
	}
	if (dir == 8)
	{
		y1 = y2 - deep;
		y2 = y2 + over;
	}
	if (dir == 8)
	{
		x1 = x1 + ofs_L;
		x2 = x2 - ofs_R;
	}
	if (dir == 2)
	{
		x2 = x2 - ofs_L;
		x1 = x1 + ofs_R;
	}
	if (dir == 4)
	{
		y1 = y1 + ofs_L;
		y2 = y2 - ofs_R;
	}
	if (dir == 6)
	{
		y2 = y2 - ofs_L;
		y1 = y1 + ofs_R;
	}
	const int new_dir = flip_it ? dir : 10 - dir;
	return Trans_box_transform(c, x1, y1, x2, y2, z, new_dir);
}

// brush.lua:509
void Trans_set_fitted_z(Table* T_, double z1, double z2)
{
	T_->Set("add_z", z1);
	T_->Set("fitted_z", z2 - z1);
}

// brush.lua:547
Value Mat_lookup_tex(Context& c, Table* LEVEL, Value name, Table* missing_mats)
{
	if (!name || Is(name, "") || Is(name, "-")) name = "_ERROR";
	if (Get(LEVEL, "psychedelic") && Get(LEVEL, "psycho_map")[name]) name = Get(LEVEL, "psycho_map")[name];
	Table* MATERIALS = T(c.Global("GAME")["MATERIALS"]);
	Value mat = MATERIALS->Get(name);
	if (!mat && name.AsString().substr(0, 3) == "SW2")
	{
		const std::string sw1_name = "SW1" + name.AsString().substr(3);
		mat = MATERIALS->Get(sw1_name);
		if (mat && Is(mat["t"], sw1_name))
		{
			Table* m = c.New();
			m->Set("t", name);
			m->Set("f", mat["f"]);
			mat = m;
			MATERIALS->Set(name, mat);
		}
	}
	if (!mat)
	{
		if (missing_mats) AddUnique(missing_mats, name);
		const Value src_mat = MATERIALS->Get("_DEFAULT");
		if (!src_mat) throw std::runtime_error("assertion failed: _DEFAULT material");
		Table* m = c.New();
		m->Set("t", name);
		m->Set("f", src_mat["f"]);
		mat = m;
		MATERIALS->Set(name, mat);
	}
	return mat;
}

// brush.lua:581
Value Mat_lookup_flat(Context& c, Table* LEVEL, Value name, Table* missing_mats)
{
	if (!name || Is(name, "") || Is(name, "-")) name = "_ERROR";
	if (Get(LEVEL, "psychedelic") && Get(LEVEL, "psycho_map")[name]) name = Get(LEVEL, "psycho_map")[name];
	Table* MATERIALS = T(c.Global("GAME")["MATERIALS"]);
	Value mat = MATERIALS->Get(name);
	if (!mat)
	{
		c.Print("\nLACKING MATERIAL : " + ToString(name) + "\n\n");
		if (missing_mats) AddUnique(missing_mats, name);
		const Value src_mat = MATERIALS->Get("_DEFAULT");
		if (!src_mat) throw std::runtime_error("assertion failed: _DEFAULT material");
		Table* m = c.New();
		m->Set("f", name);
		m->Set("t", src_mat["t"]);
		mat = m;
		MATERIALS->Set(name, mat);
	}
	return mat;
}

namespace brushlib
{
// brush.lua:639
Table* quad(Context& c, double x1, double y1, double x2, double y2, const Value& b, const Value& t)
{
	Table* coords = c.New();
	coords->Insert(Coord(c, { { "x", x1 }, { "y", y1 } }));
	coords->Insert(Coord(c, { { "x", x2 }, { "y", y1 } }));
	coords->Insert(Coord(c, { { "x", x2 }, { "y", y2 } }));
	coords->Insert(Coord(c, { { "x", x1 }, { "y", y2 } }));
	if (b) coords->Insert(Coord(c, { { "b", b } }));
	if (t) coords->Insert(Coord(c, { { "t", t } }));
	return coords;
}

// brush.lua:655
Table* triangle(Context& c, double x1, double y1, double x2, double y2, double x3, double y3, const Value& b, const Value& t)
{
	Table* coords = c.New();
	coords->Insert(Coord(c, { { "x", x1 }, { "y", y1 } }));
	coords->Insert(Coord(c, { { "x", x2 }, { "y", y2 } }));
	coords->Insert(Coord(c, { { "x", x3 }, { "y", y3 } }));
	if (b) coords->Insert(Coord(c, { { "b", b } }));
	if (t) coords->Insert(Coord(c, { { "t", t } }));
	return coords;
}

// brush.lua:708
Table* copy(Context& c, Table* brush)
{
	Table* newb = c.New();
	for (size_t i = 1; i <= brush->Length(); ++i) newb->Insert(Copy(c, brush->Get(double(i))));
	return newb;
}

// brush.lua:740
std::array<double, 4> bbox(Table* brush)
{
	double x1 = 9e9, x2 = -9e9, y1 = 9e9, y2 = -9e9;
	for (size_t i = 1; i <= brush->Length(); ++i)
	{
		const Value C = brush->Get(double(i));
		if (C["x"])
		{
			x1 = std::min(x1, N(C["x"]));
			x2 = std::max(x2, N(C["x"]));
			y1 = std::min(y1, N(C["y"]));
			y2 = std::max(y2, N(C["y"]));
		}
	}
	if (!(x1 < x2)) throw std::runtime_error("assertion failed: x1 < x2");
	if (!(y1 < y2)) throw std::runtime_error("assertion failed: y1 < y2");
	return { x1, y1, x2, y2 };
}

// brush.lua:758
void set_kind(Context& c, Table* brush, const Value& kind, Table* props)
{
	for (size_t i = 1; i <= brush->Length(); ++i)
		if (brush->Get(double(i))["m"])
		{
			brush->Remove(i);
			break;
		}
	Table* C = c.New();
	C->Set("m", kind);
	if (props) Merge(c, C, props);
	brush->Insert(1, C);
}

// brush.lua:806
Value get_bottom_h(Table* brush)
{
	for (size_t i = 1; i <= brush->Length(); ++i)
		if (brush->Get(double(i))["b"]) return brush->Get(double(i))["b"];
	return {};
}

// brush.lua:815
Value get_top_h(Table* brush)
{
	for (size_t i = 1; i <= brush->Length(); ++i)
		if (brush->Get(double(i))["t"]) return brush->Get(double(i))["t"];
	return {};
}

// brush.lua:852
void set_tex(Table* brush, const Value& wall, const Value& flat)
{
	for (size_t i = 1; i <= brush->Length(); ++i)
	{
		Table* C = T(brush->Get(double(i)));
		if (wall && C->Get("x") && !C->Get("tex")) C->Set("tex", wall);
		if (flat && (C->Get("b") || C->Get("t")) && !C->Get("tex")) C->Set("tex", flat);
	}
}

// brush.lua:864
void set_mat(Context& c, Table* LEVEL, Table* brush, Value wall, Value flat)
{
	if (wall)
	{
		wall = Mat_lookup_tex(c, LEVEL, wall, nullptr)["t"];
		if (!wall) throw std::runtime_error("assertion failed: wall.t");
	}
	if (flat)
	{
		const Value liquid = Get(LEVEL, "liquid");
		if (Is(flat, "_LIQUID") && liquid)
			for (size_t i = 1; i <= brush->Length(); ++i)
			{
				Table* C = T(brush->Get(double(i)));
				if (C->Get("t"))
				{
					C->Set("special", Or(C->Get("special"), liquid["special"]));
					C->Set("light_add", Or(C->Get("light_add"), liquid["light_add"]));
				}
			}
		if (Is(flat, "_SKY")) set_kind(c, brush, "sky");
		const Value m = Mat_lookup_flat(c, LEVEL, flat, nullptr);
		flat = Or(m["f"], m["t"]);
		if (!flat) throw std::runtime_error("assertion failed: flat.f or flat.t");
	}
	set_tex(brush, wall, flat);
}

// brush.lua:894
void set_y_offset(Table* brush, const Value& y_offset)
{
	for (size_t i = 1; i <= brush->Length(); ++i)
	{
		Table* C = T(brush->Get(double(i)));
		if (C->Get("x")) C->Set("v1", y_offset);
	}
}

// brush.lua:917
Table* rail_brush(Context& c, double x1, double y1, double x2, double y2, double z, Table* side_props)
{
	double x3 = x2, y3 = y2, x4 = x1, y4 = y1;
	if (std::fabs(x2 - x1) >= std::fabs(y2 - y1))
	{
		if (x2 > x1)
		{
			y3 = std::max(y1, y2) + 8;
			y3 = std::ceil(y3 / 128) * 128;
		}
		else
		{
			y3 = std::min(y1, y2) - 8;
			y3 = std::floor(y3 / 128) * 128;
		}
		y4 = y3;
	}
	else
	{
		if (y2 > y1)
		{
			x3 = std::min(x1, x2) - 8;
			x3 = std::floor(x3 / 128) * 128;
		}
		else
		{
			x3 = std::max(x1, x2) + 8;
			x3 = std::ceil(x3 / 128) * 128;
		}
		x4 = x3;
	}
	Table* brush = c.New();
	brush->Insert(Coord(c, { { "x", x1 }, { "y", y1 } }));
	brush->Insert(Coord(c, { { "x", x2 }, { "y", y2 } }));
	brush->Insert(Coord(c, { { "x", x3 }, { "y", y3 } }));
	brush->Insert(Coord(c, { { "x", x4 }, { "y", y4 } }));
	if (side_props) Merge(c, T(brush->Get(1)), side_props);
	set_kind(c, brush, "rail");
	brush->Insert(Coord(c, { { "b", z } }));
	return brush;
}

// brush.lua:1066
void set_line_flag(Table* brush, const Value& key, const Value& value)
{
	for (size_t i = 1; i <= brush->Length(); ++i)
	{
		Table* C = T(brush->Get(double(i)));
		if (C->Get("x")) C->Set(key, value);
	}
}

// brush.lua:1075
void collect_flags(Context& c, Table* coords)
{
	const bool doom = Is(c.Global("GAME")["format"], "doom");
	for (size_t i = 1; i <= coords->Length(); ++i)
	{
		Table* C = T(coords->Get(double(i)));
		if (!C->Get("x")) continue;
		if (!doom) continue;
		double flags = N(Or(C->Get("flags"), 0));
		for (const auto& [name, value] : Pairs("scripts/brush.lua:1083", T(c.Global("DOOM_LINE_FLAGS"))))
			if (C->Get(name) && !(C->Get(name) == Value(0)))
			{
				flags = double(int64_t(flags) | int64_t(N(value)));
				C->Set(name, {});
			}
		if (flags != 0)
		{
			C->Set("flags", flags);
			if (!C->Get("special")) C->Set("special", 0);
		}
	}
}

// brush.lua:1111
bool is_quad(Table* brush)
{
	const auto [x1, y1, x2, y2] = bbox(brush);
	for (size_t i = 1; i <= brush->Length(); ++i)
	{
		const Value C = brush->Get(double(i));
		if (C["x"])
		{
			if (N(C["x"]) > x1 + 0.1 && N(C["x"]) < x2 - 0.1) return false;
			if (N(C["y"]) > y1 + 0.1 && N(C["y"]) < y2 - 0.1) return false;
		}
	}
	return true;
}

// brush.lua:1125
void reverse(Context& c, Table* brush)
{
	(void)c;
	struct XY
	{
		double idx, x, y;
	};
	std::vector<XY> xy_coords;
	for (size_t i = 1; i <= brush->Length(); ++i)
	{
		const Value C = brush->Get(double(i));
		if (C["x"]) xy_coords.push_back({ double(i), N(C["x"]), N(C["y"]) });
	}
	const size_t n = xy_coords.size();
	if (n < 2) return;
	for (size_t i = 0; i < n; ++i)
	{
		const size_t k = (i + 1) % n;
		Table* C = T(brush->Get(xy_coords[i].idx));
		C->Set("x", xy_coords[k].x);
		C->Set("y", xy_coords[k].y);
	}
	for (size_t i = 1; i <= n / 2; ++i)
	{
		const size_t k = n + 1 - i;
		const Value C1 = brush->Get(xy_coords[i - 1].idx);
		const Value C2 = brush->Get(xy_coords[k - 1].idx);
		brush->Set(xy_coords[i - 1].idx, C2);
		brush->Set(xy_coords[k - 1].idx, C1);
	}
}
}
}
