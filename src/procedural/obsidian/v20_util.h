// SPDX-License-Identifier: GPL-3.0-or-later
// C++ port of the helpers in Obsidian v20 scripts/util.lua (rand.*, table.*,
// style_sel). Copyright (C) 2006-2017 Andrew Apted and the Obsidian team,
// GPL-2.0-or-later, used under the GPLv3 option. Each pairs() call names its
// original line so that verification can replay the v20 iteration order.
#pragma once

#include "v20_data.h"
#include "v20_gfx.h"
#include "v20_random.h"
#include "v20_sky.h"

#include <atomic>
#include <cmath>
#include <functional>
#include <initializer_list>
#include <optional>
#include <span>
#include <string>
#include <vector>

namespace BloomProc::Obsidian::V20
{
// Generation context: the single xoshiro256+ stream of a v20 build, the arena
// that owns every table created while generating, and the gui.printf log.
struct Context
{
	explicit Context(uint64_t seed) : random(seed) {}
	V20Random random;
	Store arena;
	Table* globals = nullptr; // _G: GAME, PARAM, THEME, STYLE, EPISODE, ...
	// Verification cut: Reached(stmt) throws StopStage after the original
	// statement equal to stopAfter (see export_obsidian_v20_data.ps1 -StopAfter).
	std::string stopAfter;
	struct StopStage {};
	// the cut happens at the stopAfterCount-th execution of the statement
	int stopAfterCount = 1;
	mutable int stopSeen = 0;
	void Reached(std::string_view statement) const { if (!stopAfter.empty() && statement == stopAfter && ++stopSeen >= stopAfterCount) throw StopStage{}; }
	std::vector<std::string> log; // gui.printf output, for comparison with the v20 log
	std::vector<std::string> trace; // BLOOM_GROWER decisions when traceGrower is set
	bool traceGrower = false;
	Table* inheritMeta = nullptr; // table.INHERIT_META (util.lua:650)
	// Map output, as sent to the v20 C++ backend (gui.add_entity, ...).
	// Directory holding the v20 resources (games/doom/fabs, ...).
	std::string resourceRoot;
	std::vector<Table*> outEntities;
	std::vector<Table*> outBrushes;
	// verification: text of every gui.add_brush / gui.add_entity argument
	std::vector<std::string>* backendLog = nullptr;
	// Other output calls of the generator, in order, for the backend:
	// gui.fsky_* (sky generator), gui.set_colormap, gui.property, ...
	std::vector<std::pair<std::string, Value>> guiOps;
	// procedural sky painter (gui.fsky_*, gui.set_colormap) and its patches
	Sky::State sky;
	// generated graphics (gui.wad_logo_gfx, gui.title_write, ...), in output order
	std::vector<Gfx::Lump> gfxLumps;
	// rasterise TITLEPIC / INTERPIC (the decisions run either way)
	bool drawTitles = true;
	// UZBloom: reads a resource by its path relative to resourceRoot
	// (games/doom/fabs/...) from the engine file system; when unset, the files
	// are read from resourceRoot on disk
	std::function<bool(const std::string&, std::vector<uint8_t>&)> loadResource;
	// UZBloom episode extension (not in v20): plan an episode of episodeMaps
	// levels as length "few" does and build only level buildLevel (1-based),
	// with a random stream of its own derived from seed
	int episodeMaps = 0, buildLevel = 0;
	uint64_t seed = 0;
	// UZBloom Advanced: attempt of the level (a rejected map is built again
	// from another stream); always 0 with the classic profile
	int attempt = 0;
	// UZBloom: the stage of the generation (GenerationStage), for a loading
	// screen in another thread
	std::atomic<int>* progress = nullptr;
	// UZBloom Advanced Level Design Director (v20_director.h); null with the
	// classic profile, which then runs v20 unchanged
	struct DirectorState* director = nullptr;
	void Stage(int stage) { if (progress) progress->store(stage, std::memory_order_relaxed); }

	Table* New() { return arena.NewTable(); }
	Value Global(std::string_view name) const { return globals->Get(Value(name)); }
	void SetGlobal(std::string_view name, const Value& value) { globals->Set(Value(name), value); }
	void Print(std::string text) { log.push_back(std::move(text)); }
	// A table literal with sequence values, as { a, b, c } in Lua.
	Table* List(std::initializer_list<Value> values)
	{
		Table* t = New();
		for (const Value& v : values) t->Insert(v);
		return t;
	}
	// gui.random() and gui.random_int().
	std::vector<double>* randomLog = nullptr; // verification: every value drawn
	double Random() { const double v = random.Unit(); if (randomLog) randomLog->push_back(v); return v; }
	double RandomInt() { const double v = double(int64_t(random.Unsigned())); if (randomLog) randomLog->push_back(v); return v; }
};

// --- rand.* (util.lua 672-797) ---
bool Odds(Context& c, double chance);
bool DualOdds(Context& c, bool test, double trueChance, double falseChance);
double Range(Context& c, double low, double high);
double Irange(Context& c, double low, double high);
double RandInt(Context& c, double value);
double Skew(Context& c, double mid = 0, double dist = 1);
double Dir(Context& c);
Value Sel(Context& c, double chance, const Value& yes, const Value& no);
Value Pick(Context& c, const Table* list);
Table* Shuffle(Context& c, Table* list);
// 1-based, as rand.index_by_probs.
size_t IndexByProbs(Context& c, std::span<const double> probs);
size_t IndexByProbs(Context& c, const Table* probs);
Value KeyByProbs(Context& c, const Table* tab);
std::pair<Value, Value> TablePair(Context& c, const Table* tab);

// --- table.* (util.lua 270-665) ---
size_t Size(const Table* t);
bool Empty(const Table* t);
Value Last(const Table* t);
bool HasElem(const Table* t, const Value& v);
bool KillElem(Table* t, const Value& v);
void AddUnique(Table* t, const Value& v);
Table* Append(Table* t1, const Table* t2);
void Reverse(Table* t);
Table* Keys(Context& c, const Table* t);
Table* Merge(Context& c, Table* dest, const Table* src);
Value Copy(Context& c, const Value& t);
Table* MergeMissing(Table* dest, const Table* src);
Table* DeepMerge(Context& c, Table* dest, const Table* src, int depth = 1);
Value DeepCopy(Context& c, const Value& t);
Table* MergeWithCopy(Context& c, Table* dest, const Table* src);
void NameUp(const Table* t);
void IndexUp(const Table* t);
// table.sort (LuaJIT lib_table.c auxsort): same comparisons and swaps, so
// ties end in the same order as in v20.
void LuaSort(Table* t, const std::function<bool(const Value&, const Value&)>& less);
// tostring() as used by the v20 log helpers.
std::string ToString(const Value& v);
// table.tostr (util.lua:418): its table.keys traversals are part of the run.
std::string Tostr(Context& c, const Value& t, int depth = 1, const std::string& prefix = "");

// --- misc (util.lua) ---
double Int(double value); // int(): math.floor
// Lua a % b: a - floor(a / b) * b.
inline double LuaMod(double a, double b) { return a - std::floor(a / b) * b; }
double Clamp(double low, double x, double high);
double StyleSel(const Table* style, std::string_view name, double none, double few, double some, double heaps);

// Lua number to string as tostring()/.. for log messages.
std::string NumberText(double value);
// Tree text of a backend argument, as BLOOM_RECORD_BACKEND writes it.
std::string BackendText(const Value& v);
}
