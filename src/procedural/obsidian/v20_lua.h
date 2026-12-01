// SPDX-License-Identifier: GPL-3.0-or-later
// Compact accessors used by the line-by-line C++ translation of the v20
// scripts. They keep Lua semantics: reads go through metatables (t.k), writes
// are raw (t.k = v), and missing numbers or tables raise as Lua would.
#pragma once

#include "v20_util.h"

#include <cmath>
#include <stdexcept>
#include <string>

namespace BloomProc::Obsidian::V20::Lua
{
inline Table* T(const Value& v) { return v.AsTable(); }
inline double N(const Value& v) { return v.AsNumber(); }
inline Value B(bool b) { return Value::Boolean(b); }
inline bool Is(const Value& v, std::string_view text) { return v.IsString() && v.AsString() == text; }
inline bool Has(const Value& v, std::string_view pattern) { return v.IsString() && v.AsString().find(pattern) != std::string::npos; }
// t.k through metatables
inline Value Get(const Table* t, const Value& k) { return Index(t, k); }
inline Value Get(const Value& t, const Value& k) { return t[k]; }
// t[i] for sequences
inline Value At(const Value& t, double i) { return t[Value(i)]; }
// SEEDS[sx][sy]
inline Value SeedAt(const Value& SEEDS, double sx, double sy) { return SEEDS[Value(sx)][Value(sy)]; }
// a or b
inline Value Or(const Value& a, const Value& b) { return a.Truthy() ? a : b; }
// util.lua:91 math.round, util.lua:99 math.mid
inline double Round(double x) { return x < 0 ? std::ceil(x - 0.5) : std::floor(x + 0.5); }
inline double Mid(double x, double y) { return (x + y) / 2.0; }
// table.set_class (util.lua:660)
void SetClass(Context& c, Table* child, const Value& parent);
// alloc_id (util.lua:44)
double AllocId(Table* LEVEL, std::string_view kind);
}
