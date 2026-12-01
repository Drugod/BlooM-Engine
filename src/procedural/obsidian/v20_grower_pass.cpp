// SPDX-License-Identifier: GPL-3.0-or-later
// Port of Obsidian v20 (cdb1b64d) scripts/grower.lua:1624-3757,
// Grower_grammatical_pass and its local functions. Copyright (C) 2015-2017
// Andrew Apted, 2018-2022 MsrSgtShooterPerson and the Obsidian team.
// GPL-2.0-or-later, used under the GPLv3 option.
//
// Every local function of the original is a method of Pass, which holds the
// variables of the Lua closure. Original quirks are kept on purpose and are
// marked "v20:" where they change the result.
#include "v20_grower.h"

#include "v20_geom.h"
#include "v20_obsidian.h"
#include "v20_prefab.h"
#include "v20_seed.h"

#include <algorithm>
#include <array>
#include <cmath>

namespace BloomProc::Obsidian::V20
{
using namespace Lua;

namespace
{
// The transform table T of the original (a local, never stored).
struct Transform
{
	bool flip_x = false, flip_y = false, transpose = false;
	double x = 0, y = 0;
	bool is_first = false, is_second = false, is_straddling = false;
};

struct Pass
{
	Context& c;
	Value SEEDS;
	Table* LEVEL;
	Table* R;
	std::string pass;
	double apply_num, stop_prob;
	Value parent_rule;
	bool is_create, is_emergency;

	Table* grammar = nullptr;
	Table* cur_rule = nullptr;
	std::array<Value, 4> area_map{}; // [1..3]
	Value link_chunk;
	struct Best { double score = -1; Transform T; std::array<Value, 4> areas{}; Value link_chunk; } best;
	Value new_room, new_conn, new_area, new_intconn;
	double sym_token = 0;
	Value new_chunks, old_chunks;
	bool hit_floor_limit = false;

	double SEED_W() const { return N(c.Global("SEED_W")); }
	double SEED_H() const { return N(c.Global("SEED_H")); }
	Table* PARAM() const { return T(c.Global("PARAM")); }
	Table* STYLE() const { return T(c.Global("STYLE")); }

	// --- seeds ------------------------------------------------------------

	void unset_seed(Table* S)
	{
		const Value A = Get(S, "area");
		if (!A) throw std::runtime_error("assertion failed: S.area");
		if (!A["room"]) throw std::runtime_error("assertion failed: A.room");
		S->Set("area", Value{});
		KillElem(T(A["seeds"]), S);
	}

	void set_seed(Table* S, const Value& A)
	{
		if (!A["room"]) throw std::runtime_error("assertion failed: A.room");
		if (Get(S, "area") == A) return;
		if (Get(S, "area"))
		{
			if (Get(S, "area")["room"] != Value(R)) throw std::runtime_error("assertion failed: S.area.room == R");
			unset_seed(S);
		}
		S->Set("area", A);
		T(A["seeds"])->Insert(S);

		// update the room's growth bbox
		if (A["room"])
		{
			Table* AR = T(A["room"]);
			const double sx = N(Get(S, "sx")), sy = N(Get(S, "sy"));
			if (!Get(AR, "gx1") || sx < N(Get(AR, "gx1"))) AR->Set("gx1", sx);
			if (!Get(AR, "gy1") || sy < N(Get(AR, "gy1"))) AR->Set("gy1", sy);
			if (!Get(AR, "gx2") || sx > N(Get(AR, "gx2"))) AR->Set("gx2", sx);
			if (!Get(AR, "gy2") || sy > N(Get(AR, "gy2"))) AR->Set("gy2", sy);
		}
	}

	void set_dummy(Table* S, const char* field, bool fancy)
	{
		if (!Get(R, field))
		{
			Table* A = Area_new(c, LEVEL, fancy ? "cage" : (std::string_view(field) == "dummy_liquid" ? "liquid" : "cage"));
			R->Set(field, A);
			if (fancy) A->Set("cage_mode", "fancy");
			Room_add_area(R, A);
		}
		set_seed(S, Get(R, field));
	}
	void set_liquid(Table* S) { set_dummy(S, "dummy_liquid", false); }
	void set_cage(Table* S) { set_dummy(S, "dummy_cage", false); }
	void set_cage_fancy(Table* S) { set_dummy(S, "fancy_cage", true); }

	// table.has_elem(t, v) where t may be nil: Lua raises in ipairs.
	static bool HasStyle(const Value& styles, std::string_view name)
	{
		if (!styles.IsTable()) throw std::runtime_error("bad argument #1 to 'ipairs' (table expected, got nil)");
		return HasElem(styles.AsTable(), Value(name));
	}

	// --- rule probabilities ----------------------------------------------

	double prob_for_rule(Table* rule)
	{
		double prob = N(Or(rule->Get("use_prob"), 0));
		if (prob <= 0) return 0;

		if (rule->Get("emergency") && !is_emergency) return 0;

		// hallways cannot be used for teleporter breaks in Linear Mode
		if (Get(LEVEL, "is_linear") && is_emergency && Has(rule->Get("name"), "hallway")) return 0;

		if (!ob_match_level_theme(c, LEVEL, rule)) return 0;
		if (!ob_match_feature(c, rule)) return 0;

		// aversion check (less chance if used before)
		const Value aversion = Get(R, "aversions")[rule->Get("name")];
		if (aversion) prob = prob * N(aversion);

		// don't exceed trunk quota
		if (!is_emergency && rule->Get("teleporter") &&
			double(T(Get(LEVEL, "trunks"))->Length()) >= N(Get(LEVEL, "max_trunks")))
			return 0;

		if (rule->Get("teleporter") && Get(R, "is_exit")) prob = prob / 4;

		// stair direction check
		const double stair_z_dir = N(Get(R, "trunk")["stair_z_dir"]);
		if (Is(rule->Get("z_dir"), "up") && stair_z_dir < 0) return 0;
		if (Is(rule->Get("z_dir"), "down") && stair_z_dir > 0) return 0;

		// no cages in start rooms
		if (Get(R, "is_start") && HasStyle(rule->Get("styles"), "cages")) return 0;

		// environment checks...
		const Value env = rule->Get("env");
		if (!Is(Or(env, "any"), "any"))
		{
			if (Is(env, "!cave")) { if (Is(Room_get_env(R), "cave")) return 0; }
			else if (env != Room_get_env(R)) return 0;
		}

		// hallways and caves are more restrictive than normal
		if (Get(R, "is_hallway") && !Is(env, "hallway")) return 0;

		if (pass == "root" || pass == "grow")
		{
			if (Get(R, "is_cave") && !Is(env, "cave")) return 0;
			if (Get(R, "is_park") && !Is(env, "park")) return 0;
		}

		if (pass == "sprout" || pass == "decorate")
		{
			const Value styles = rule->Get("styles");
			if (Get(R, "is_park") && HasStyle(styles, "steepness")) return 0;
			if (Get(R, "is_park") && HasStyle(styles, "liquids")) return 0;
			if (Get(R, "is_cave") && HasStyle(styles, "steepness")) return 0;
			if (Get(R, "is_cave") && HasStyle(styles, "liquids")) return 0;
			if (Get(R, "is_cave") && HasStyle(styles, "cages")) return 0;
		}

		const Value new_room_info = rule->Get("new_room");
		if (new_room_info && Is(new_room_info["env"], "cave"))
			prob = Get(R, "is_cave") ? prob * N(Get(LEVEL, "cave_extend_factor")) : prob * N(Get(LEVEL, "cave_new_factor"));

		return prob;
	}

	double prob_for_symmetry(Table* room)
	{
		if (Get(room, "is_hallway")) return 0;
		if (Get(room, "is_cave")) return 0;
		if (Get(room, "is_street")) return 0;
		if (Get(LEVEL, "has_linear_start") || Get(LEVEL, "is_linear"))
		{
			if (Get(room, "is_start")) return 0;
			if (!Get(room, "grow_parent") && !Get(room, "is_start")) return 0;
		}
		if (Get(room, "is_outdoor")) return StyleSel(STYLE(), "symmetry", 0, 5, 15, 50);
		return StyleSel(STYLE(), "symmetry", 0, 20, 50, 90);
	}

	Table* collect_matching_rules(const std::string& want_pass, double stop, bool no_new_areas)
	{
		Table* tab = c.New();
		for (const auto& [name, ruleValue] : Pairs("scripts/grower.lua:1862", grammar))
		{
			Table* rule = T(ruleValue);
			if (!Is(rule->Get("pass"), want_pass)) continue;
			if (no_new_areas && rule->Get("new_area")) continue;
			const double prob = prob_for_rule(rule);
			if (prob > 0) tab->Set(name, prob);
		}
		if (stop > 0) tab->Set("STOP", stop);
		return tab;
	}

	// --- transforms --------------------------------------------------------

	static Transform calc_transform(double transpose, double flip_x, double flip_y)
	{
		Transform T_;
		T_.flip_x = flip_x > 0;
		T_.flip_y = flip_y > 0;
		T_.transpose = transpose > 0;
		return T_;
	}

	static std::pair<double, double> transform_coord(const Transform& T_, double px, double py)
	{
		px = px - 1;
		py = py - 1;
		if (T_.flip_x) px = -px;
		if (T_.flip_y) py = -py;
		if (T_.transpose) std::swap(px, py);
		return { T_.x + px, T_.y + py };
	}

	static int transform_dir(const Transform& T_, int dir)
	{
		if (T_.flip_x) dir = Geom::MirrorX(dir);
		if (T_.flip_y) dir = Geom::MirrorY(dir);
		if (T_.transpose) dir = Geom::Transpose(dir);
		return dir;
	}

	static bool transform_is_flippy(const Transform& T_)
	{
		bool res = false;
		if (T_.flip_x) res = !res;
		if (T_.flip_y) res = !res;
		if (T_.transpose) res = !res;
		return res;
	}

	struct Diagonal { int dir; Value bottom, top; };
	static Diagonal transform_diagonal(const Transform& T_, int dir, Value bottom, Value top)
	{
		if (T_.flip_x) dir = Geom::MirrorX(dir);
		if (T_.flip_y)
		{
			dir = Geom::MirrorY(dir);
			std::swap(top, bottom);
		}
		if (T_.transpose && (dir == 3 || dir == 7))
		{
			dir = 10 - dir;
			std::swap(top, bottom);
		}
		return { dir, bottom, top };
	}

	static std::array<double, 4> transform_rect(const Transform& T_, const Value& rect)
	{
		auto [x1, y1] = transform_coord(T_, N(rect["x1"]), N(rect["y1"]));
		auto [x2, y2] = transform_coord(T_, N(rect["x2"]), N(rect["y2"]));
		if (x1 > x2) std::swap(x1, x2);
		if (y1 > y2) std::swap(y1, y2);
		return { x1, y1, x2, y2 };
	}

	Value transform_symmetry(const Transform& T_)
	{
		const Value new_room_info = cur_rule->Get("new_room");
		if (!new_room_info) return {};

		Table* symmetry_choices = c.New();
		for (const auto& [key, SYM] : Pairs("scripts/grower.lua:1974", T(new_room_info)))
		{
			// v20: string.gmatch(key, "symmetry") returns an iterator, which is
			// always true, so every key of new_room is examined here. Indexing
			// a string yields nil; a number or boolean raises.
			Value kind;
			if (SYM.IsTable()) kind = SYM.AsTable()->Get("kind");
			else if (!SYM.IsString()) throw std::runtime_error("attempt to index a non-table new_room field");
			if (kind && (!Is(kind, "rotate") || Odds(c, 20))) symmetry_choices->Insert(key);
		}

		if (Empty(symmetry_choices)) return {};

		const Value info = new_room_info[Pick(c, symmetry_choices)];

		Table* sym = Symmetry_new(c, Or(info["kind"], "mirror"));

		const auto [sx, sy] = transform_coord(T_, N(info["x"]), N(info["y"]));
		sym->Set("x", sx);
		sym->Set("y", sy);

		if (info["x2"])
		{
			const auto [sx2, sy2] = transform_coord(T_, N(info["x2"]), N(info["y2"]));
			sym->Set("x2", sx2);
			sym->Set("y2", sy2);
			if (N(sym->Get("x")) > N(sym->Get("x2"))) { const Value t = sym->Get("x"); sym->Set("x", sym->Get("x2")); sym->Set("x2", t); }
			if (N(sym->Get("y")) > N(sym->Get("y2"))) { const Value t = sym->Get("y"); sym->Set("y", sym->Get("y2")); sym->Set("y2", t); }
		}

		if (info["dir"]) sym->Set("dir", transform_dir(T_, int(N(info["dir"]))));

		sym->Set("wide", B(info["w"] == Value(2)));

		// wide mode requires X and Y coord to be the lowest of the pair
		if (sym->Get("wide").Truthy())
		{
			auto [x2, y2] = Geom::Nudge(N(info["x"]), N(info["y"]), Geom::Right(int(N(info["dir"]))));
			std::tie(x2, y2) = transform_coord(T_, x2, y2);
			sym->Set("x", std::min(N(sym->Get("x")), x2));
			sym->Set("y", std::min(N(sym->Get("y")), y2));
		}
		return sym;
	}

	void transform_connection(const Transform& T_, const Value& info, Table* c_out)
	{
		const auto [sx, sy] = transform_coord(T_, N(info["x"]), N(info["y"]));
		if (!Seed_valid(c, sx, sy)) throw std::runtime_error("assertion failed: Seed_valid(sx, sy)");

		Value S = SeedAt(SEEDS, sx, sy);
		const int dir2 = transform_dir(T_, int(N(info["dir"])));

		if (dir2 == 1 || dir2 == 3)
		{
			S = S["top"];
			if (!S) throw std::runtime_error("assertion failed: S.top");
		}

		const double long_ = N(Or(info["w"], 1));
		if (long_ > 1 && Geom::IsStraight(int(N(info["dir"]))) && transform_is_flippy(T_))
		{
			const int across_dir = transform_dir(T_, Geom::Right(int(N(info["dir"]))));
			S = Seed_raw_neighbor(c, T(S), across_dir, long_ - 1, SEEDS);
		}

		c_out->Set("S", S);
		c_out->Set("dir", dir2);
		c_out->Set("long", long_);
	}

	void mark_connection_used(const Value& conn)
	{
		Value S = conn["S"];
		// FIXME : handle joiners
		if (!S) return;

		const int dir = int(N(conn["dir"]));
		for (double i = 1; i <= N(conn["long"]); ++i)
		{
			const Value N_ = Seed_neighbor(c, T(S), dir, {}, SEEDS);
			if (!N_) throw std::runtime_error("assertion failed: N");
			T(S)->Set("no_assignment", B(true));
			T(N_)->Set("no_assignment", B(true));
			if (Geom::IsStraight(dir))
			{
				S = Seed_raw_neighbor(c, T(S), Geom::Right(dir), 0, SEEDS);
				if (!S) throw std::runtime_error("assertion failed: S");
			}
		}
	}

	std::array<double, 4> get_iteration_range(Transform& T_)
	{
		if (is_create)
		{
			double dx = std::min(10.0, Int(SEED_W() / 4));
			double dy = std::min(10.0, Int(SEED_H() / 4));
			double mx = Int(SEED_W() / 2);
			double my = Int(SEED_H() / 2);

			const Value absolute_pos = cur_rule->Get("absolute_pos");
			// the exit room is alway placed near top of map
			if (Is(absolute_pos, "top") || Is(absolute_pos, "corner"))
			{
				my = N(Get(LEVEL, "sprout_y2")) + 2;
				dy = 8;
			}
			if (Is(absolute_pos, "right") || Is(absolute_pos, "corner"))
			{
				mx = N(Get(LEVEL, "sprout_x2")) + 2;
				dx = 8;
			}
			return { mx - dx, my - dy, mx + dx, my + dy };
		}

		T_.x = 0;
		T_.y = 0;

		double W = N(cur_rule->Get("input")["w"]);
		double H = N(cur_rule->Get("input")["h"]);

		auto [dx1, dy1] = transform_coord(T_, 1, 1);
		auto [dx2, dy2] = transform_coord(T_, W, H);
		if (dx1 > dx2) std::swap(dx1, dx2);
		if (dy1 > dy2) std::swap(dy1, dy2);

		if (T_.transpose) std::swap(W, H);

		double x1 = N(Get(R, "gx1")) - W;
		double y1 = N(Get(R, "gy1")) - H;
		double x2 = N(Get(R, "gx2")) + W;
		double y2 = N(Get(R, "gy2")) + H;

		x1 = std::max(x1, 1.0);
		y1 = std::max(y1, 1.0);
		x2 = std::min(x2, SEED_W());
		y2 = std::min(y2, SEED_H());

		x1 = x1 - dx1; y1 = y1 - dy1;
		x2 = x2 - dx2; y2 = y2 - dy2;

		if (!(x2 >= x1) || !(y2 >= y1)) throw std::runtime_error("assertion failed: iteration range");
		return { x1, y1, x2, y2 };
	}

	static Transform convert_symmetrical_transform(Table* sym, const Transform& T_)
	{
		SkipPairs("scripts/util.lua:491"); // table.copy(T)
		Transform T2 = T_;
		const double sx = N(Get(sym, "x")), sy = N(Get(sym, "y"));

		if (Is(Get(sym, "kind"), "rotate"))
		{
			T2.x = sx * 2 + (N(Get(sym, "x2")) - sx) - T_.x;
			T2.y = sy * 2 + (N(Get(sym, "y2")) - sy) - T_.y;
			T2.flip_x = !T2.flip_x;
			T2.flip_y = !T2.flip_y;
			return T2;
		}

		const double dir = N(Get(sym, "dir"));
		const double wide = Get(sym, "wide").Truthy() ? 1 : 0;
		if (dir == 2 || dir == 8)
		{
			T2.x = sx * 2 + wide - T_.x;
			if (T_.transpose) T2.flip_y = !T_.flip_y;
			else T2.flip_x = !T_.flip_x;
			return T2;
		}
		if (dir == 4 || dir == 6)
		{
			T2.y = sy * 2 + wide - T_.y;
			if (T_.transpose) T2.flip_x = !T_.flip_x;
			else T2.flip_y = !T_.flip_y;
			return T2;
		}
		if (dir == 1 || dir == 9)
		{
			T2.x = sx + (T_.y - sy);
			T2.y = sy + (T_.x - sx);
			T2.transpose = !T_.transpose;
			return T2;
		}
		if (dir == 3 || dir == 7)
		{
			T2.x = sx - (T_.y - sy);
			T2.y = sy - (T_.x - sx);
			T2.transpose = !T_.transpose;
			T2.flip_x = !T_.flip_x;
			T2.flip_y = !T_.flip_y;
			return T2;
		}
		throw std::runtime_error("convert_mirrored_transform: weird sym.dir");
	}

	// --- matching ----------------------------------------------------------

	static bool is_element_a_chunk(const Value& E)
	{
		const Value kind = E["kind"];
		return Is(kind, "closet") || Is(kind, "joiner") || Is(kind, "stair") || Is(kind, "hallway") || Is(kind, "link");
	}

	Value find_chunk(double sx, double sy)
	{
		if (new_chunks)
			for (const auto& [_, K] : Pairs("scripts/grower.lua:2231", T(new_chunks)))
				if (N(K["sx1"]) <= sx && sx <= N(K["sx2"]) && N(K["sy1"]) <= sy && sy <= N(K["sy2"])) return K;
		return {};
	}

	Value AreaMap(const Value& index) const
	{
		if (!index.IsNumber()) return {};
		const double i = N(index);
		return (i >= 1 && i <= 3 && i == std::floor(i)) ? area_map[size_t(i)] : Value{};
	}

	bool match_floor(const Value& E1, const Value& A) { return AreaMap(E1["area"]) == A; }

	bool match_link(const Value& A)
	{
		if (!Is(A["mode"], "chunk")) return false;
		return link_chunk == A["chunk"];
	}

	bool match_a_magic_element(Table* S, const Value& E1)
	{
		const Value A = Get(S, "area");
		const Value what = E1["what"];
		if (Is(what, "all")) return true;

		if (Is(what, "closed"))
		{
			if (!A) return true;
			if (A["room"] != Value(R)) return true;
			if (Get(S, "disabled_R") == Value(R)) return true;
			if (A["chunk"] && Is(A["chunk"]["kind"], "closet")) return true;
			if (A["chunk"] && Is(A["chunk"]["kind"], "joiner")) return true;
			return false;
		}

		if (!A) return false;
		if (A["room"] != Value(R)) return false;
		if (Get(S, "disabled_R") == Value(R)) return false;

		if (Is(what, "room")) return A && A["room"] == Value(R);
		if (Is(what, "floor")) return Is(A["mode"], "floor");
		if (Is(what, "open"))
		{
			if (A["chunk"] && Is(A["chunk"]["kind"], "closet")) return false;
			if (A["chunk"] && Is(A["chunk"]["kind"], "joiner")) return false;
			return true;
		}
		throw std::runtime_error("Unknown element kind: magic/" + (what.IsString() ? what.AsString() : std::string("nil")));
	}

	bool match_an_element(Table* S, const Value& E1, const Value& E2, const Transform& T_)
	{
		const Value kind1 = E1["kind"], kind2 = E2["kind"], assignment = E2["assignment"];

		if (Is(kind1, "magic"))
		{
			if (assignment) throw std::runtime_error("assertion failed: not E2.assignment");
			return match_a_magic_element(S, E1);
		}

		// new rooms must not be placed in boundary spaces
		if ((Is(kind2, "new_room") || Is(kind2, "hallway")) &&
			!Seed_inside_sprout_box(LEVEL, N(Get(S, "sx")), N(Get(S, "sy"))))
			return false;

		// symmetry handling
		if (T_.is_first && assignment)
		{
			if (Is(kind2, "new_room") || Is(kind2, "hallway") || is_element_a_chunk(E2) ||
				!Symmetry_on_axis(T(Get(R, "symmetry")), N(Get(S, "sx")), N(Get(S, "sy"))))
			{
				if (!sym_token) throw std::runtime_error("assertion failed: sym_token");
				S->Set("sym_token", sym_token);
			}
		}

		if (T_.is_second && assignment)
		{
			if (!sym_token) throw std::runtime_error("assertion failed: sym_token");
			if (Get(S, "sym_token") == Value(sym_token)) return false;
		}

		// don't allow staircase to touch
		if (Is(kind2, "stair") && assignment && Get(S, "no_stair_R") == Value(R)) return false;

		// for "!", require nothing there at all
		if (Is(kind1, "free") && E1["utterly"])
		{
			if (Get(S, "area")) return false;
			if (Get(S, "disabled_R") == Value(R)) return false;
			if (!Seed_inside_boundary(LEVEL, N(Get(S, "sx")), N(Get(S, "sy")))) return false;
			return true;
		}

		if (Is(kind1, "disable")) return Get(S, "disabled_R") == Value(R);

		// seed is locked out of further changes?
		if (assignment && (Get(S, "no_assignment") || Get(S, "disabled_R") == Value(R))) return false;

		// do we have an area in current room?
		Value A = Get(S, "area");
		if (A && A["room"] != Value(R)) A = {};

		if (Is(kind1, "free")) return !A;

		// everything else requires an area of the current room
		if (!A) return false;

		if (Is(kind1, "area")) return match_floor(E1, A);
		if (Is(kind1, "link")) return match_link(A);
		if (Is(kind1, "liquid") || Is(kind1, "cage")) return A["mode"] == kind1;

		const Value chunk = Get(S, "chunk");
		if (Is(kind1, "stair")) return chunk && Is(chunk["kind"], "stair");
		if (Is(kind1, "closet")) return chunk && Is(chunk["kind"], "closet");

		throw std::runtime_error("Element kind not testable: " + (kind1.IsString() ? kind1.AsString() : std::string("nil")));
	}

	bool match_a_focal_point(const Value& area_num, const Transform& T_, double px, double py)
	{
		const auto [sx, sy] = transform_coord(T_, px, py);
		if (sx <= 1 || sx >= SEED_W() || sy <= 1 || sy >= SEED_H()) return false;

		const Value S = SeedAt(SEEDS, sx, sy);
		const Value A = S["area"];

		if (!A) return false;
		if (S["diagonal"] && S["top"]["area"] != A) return false;
		if (A["room"] != Value(R)) return false;

		// logic for hallway links
		if (Is(area_num, "link"))
		{
			if (!Is(A["mode"], "chunk")) return false;
			if (!Is(A["chunk"]["kind"], "link")) return false;
			if (link_chunk && link_chunk != A["chunk"]) return false;
			link_chunk = A["chunk"];
			return true;
		}

		if (Get(R, "is_hallway"))
		{
			if (!Is(A["mode"], "chunk")) return false;
			if (!Is(A["chunk"]["kind"], "hallway")) return false;
		}
		else if (!Is(A["mode"], "floor")) return false;

		// check the area is NOT assigned to a different area_num
		if (area_map[1] == A) return area_num == Value(1);
		if (area_map[2] == A) return area_num == Value(2);
		if (area_map[3] == A) return area_num == Value(3);

		if (AreaMap(area_num)) return false;

		// check if area is inhibiting further growth or sprouts
		if (pass == "grow" && A["no_grow"]) return false;
		if (pass == "sprout" && A["no_sprout"]) return false;

		// check if the area would grow too big
		const double growth = N(Or(cur_rule->Get("area_growths")[area_num], 0));
		if (growth > 0 && double(T(A["seeds"])->Length()) + growth > N(A["max_size"]) && !is_emergency) return false;

		// don't create a brand new area when existing area is tiny
		if (!Get(R, "is_hallway") && cur_rule->Get("new_area") && pass != "sprout")
		{
			Area_calc_volume(T(A));
			const double area_min_size = Get(R, "symmetry") ? 8 : 4;
			if (N(A["svolume"]) < area_min_size) return false;
		}

		area_map[size_t(N(area_num))] = A;
		return true;
	}

	// --- installation ------------------------------------------------------

	void install_an_element(Table* S, const Value& E1, const Value& E2, const Transform& T_)
	{
		(void)E1; (void)T_;
		if (!E2["assignment"]) throw std::runtime_error("assertion failed: E2.assignment");
		const Value kind = E2["kind"];

		if (Is(kind, "disable"))
		{
			// prevent the seed being used by THIS room ever again
			S->Set("disabled_R", R);
			return;
		}

		if (Is(kind, "free"))
		{
			if (Get(S, "area")) unset_seed(S);
			return;
		}

		// handle special rectangles (stairs, cages, traps)
		const Value chunk = find_chunk(N(Get(S, "sx")), N(Get(S, "sy")));
		if (chunk)
		{
			if (!chunk["area"]) throw std::runtime_error("assertion failed: chunk.area");
			set_seed(S, chunk["area"]);
			S->Set("chunk", chunk);
			return;
		}

		if (Is(kind, "area"))
		{
			const Value A = AreaMap(E2["area"]);
			if (!A) throw std::runtime_error("assertion failed: area_map[E2.area]");
			set_seed(S, A);
			return;
		}

		if (Is(kind, "new_area"))
		{
			if (!new_area) throw std::runtime_error("assertion failed: new_area");
			set_seed(S, new_area);
			return;
		}

		if (Is(kind, "new_room"))
		{
			if (!new_room) throw std::runtime_error("assertion failed: new_room");
			set_seed(S, At(new_room["areas"], 1));
			return;
		}

		if (Is(kind, "liquid")) { set_liquid(S); return; }

		// this is for LARGE (free-range) cages
		if (Is(kind, "cage"))
		{
			if (cur_rule->Get("cage_mode")) set_cage_fancy(S);
			else set_cage(S);
			return;
		}

		throw std::runtime_error("INSTALL : unsupported kind: " + (kind.IsString() ? kind.AsString() : std::string("nil")));
	}

	bool match_or_install_B(bool test, Table* S, const Value& E1, const Value& E2, const Transform& T_)
	{
		if (test) return match_an_element(S, E1, E2, T_);
		if (E2["assignment"])
		{
			install_an_element(S, E1, E2, T_);
			return true; // v20 returns nil here; the value is unused in INSTALL
		}
		return true;
	}

	bool match_or_install_element(bool test, const Value& E1, const Value& E2, const Transform& T_, double px, double py)
	{
		const auto [sx, sy] = transform_coord(T_, px, py);

		// never allow patterns to touch edge of map
		if (sx <= 1 || sx >= SEED_W() || sy <= 1 || sy >= SEED_H()) return false;

		Table* S = T(SeedAt(SEEDS, sx, sy));
		Value S2 = Or(Get(S, "top"), S);

		// simplest case : square on square
		if (!E1["diagonal"] && !Get(S, "diagonal")) return match_or_install_B(test, S, E1, E2, T_);

		// fairly simple : square on diagonal
		if (!E1["diagonal"])
		{
			if (test) return match_an_element(S, E1, E2, T_) && match_an_element(T(S2), E1, E2, T_);

			if (E2["assignment"])
			{
				if (Get(S, "area")) unset_seed(S);
				if (S2["area"]) unset_seed(T(S2));
				Seed_join_halves(S);
				install_an_element(S, E1, E2, T_);
			}
			return true;
		}

		if (!E2["diagonal"]) throw std::runtime_error("assertion failed: E2.diagonal");

		// in symmetrical rooms, forbid diagonals on axis of symmetry
		if ((T_.is_first || T_.is_second) && Symmetry_on_axis(T(Get(R, "symmetry")), sx, sy)) return false;

		const Diagonal d1 = transform_diagonal(T_, int(N(E1["diagonal"])), E1["bottom"], E1["top"]);
		const Diagonal d2 = transform_diagonal(T_, int(N(E2["diagonal"])), E2["bottom"], E2["top"]);
		const int dir = d1.dir;

		// diagonal on square
		if (!Get(S, "diagonal"))
		{
			if (test) return match_an_element(S, d1.bottom, d2.bottom, T_) && match_an_element(S, d1.top, d2.top, T_);

			if (d2.bottom["assignment"] || d2.top["assignment"])
			{
				// split the seed
				const Value A = Get(S, "area");
				if (A) unset_seed(S);

				Seed_split(c, S, std::min(dir, 10 - dir));
				S2 = Get(S, "top");

				if (A)
				{
					set_seed(S, A);
					set_seed(T(S2), A);
				}

				if (d2.bottom["assignment"]) install_an_element(S, d1.bottom, d2.bottom, T_);
				if (d2.top["assignment"]) install_an_element(T(S2), d1.top, d2.top, T_);
			}
			return true;
		}

		// final case : diagonal on diagonal
		if (!Geom::IsParallel(int(N(Get(S, "diagonal"))), dir)) return false;

		const bool res1 = match_or_install_B(test, S, d1.bottom, d2.bottom, T_);
		const bool res2 = match_or_install_B(test, T(S2), d1.top, d2.top, T_);
		return res1 && res2;
	}

	Value add_internal_conn(const Value& A1, const Value& A2, const Value& kind = {})
	{
		Table* C = c.New();
		C->Set("kind", Or(kind, "direct"));
		C->Set("A1", A1);
		C->Set("A2", A2);
		if (cur_rule->Get("has_stair"))
		{
			if (cur_rule->Get("joiner")) throw std::runtime_error("assertion failed: not cur_rule.joiner");
			C->Set("kind", "stair");
		}
		T(Get(R, "internal_conns"))->Insert(C);
		return C;
	}

	Value pick_stair_prefab(Table* chunk)
	{
		const Value A = Get(chunk, "area");
		Table* room = T(A["room"]);
		const Value PREFABS = c.Global("PREFABS");

		if (!Get(room, "has_consistent_stairs_rolled"))
		{
			for (const auto& [_, P] : Pairs("scripts/grower.lua:2736", T(PREFABS)))
			{
				if (Is(P["kind"], "stairs"))
				{
					if (P["original_rank"] && P["original_rank"] != Value(0))
					{
						T(P)->Set("rank", P["original_rank"]);
						T(P)->Set("original_rank", Value{});
					}
					else T(P)->Set("rank", Value{});
				}
			}
		}

		// v20: the odds roll is always consumed
		if (Odds(c, N(Get(room, "trunk")["consistent_stairs"])) && !Get(room, "has_consistent_stairs_rolled"))
			room->Set("has_consistent_stairs", B(true));

		room->Set("has_consistent_stairs_rolled", B(true));

		Table* reqs = Chunk_base_reqs(c, chunk, Get(chunk, "from_dir"));
		reqs->Set("kind", "stairs");
		if (!Get(chunk, "shape")) throw std::runtime_error("assertion failed: chunk.shape");
		reqs->Set("shape", Get(chunk, "shape"));
		if (A["room"]) reqs->Set("env", Room_get_env(T(A["room"])));

		const Value def = Fab_pick(c, LEVEL, reqs);

		if (Get(room, "has_consistent_stairs"))
		{
			if (def)
			{
				Table* P = T(PREFABS[def["name"]]);
				P->Set("original_rank", def["rank"] ? def["rank"] : Value(0));
			}
			T(PREFABS[def["name"]])->Set("rank", 1);
		}
		return def;
	}

	void mark_stair_seeds(Table* chunk)
	{
		const double sx1 = Clamp(1, N(Get(chunk, "sx1")) - 2, SEED_W());
		const double sy1 = Clamp(1, N(Get(chunk, "sy1")) - 2, SEED_H());
		const double sx2 = Clamp(1, N(Get(chunk, "sx2")) + 2, SEED_W());
		const double sy2 = Clamp(1, N(Get(chunk, "sy2")) + 2, SEED_H());
		for (double sx = sx1; sx <= sx2; ++sx)
			for (double sy = sy1; sy <= sy2; ++sy)
				T(SeedAt(SEEDS, sx, sy))->Set("no_stair_R", R);
	}

	void install_create_chunks(const Transform& T_)
	{
		new_chunks = c.New();
		Value stair_prefab;
		Value link_info;

		// need to remove the existing link chunk
		if (link_chunk)
		{
			Table* info = c.New();
			if (!link_chunk["dest_dir"]) throw std::runtime_error("assertion failed: link_chunk.dest_dir");
			info->Set("dest_dir", link_chunk["dest_dir"]);
			link_info = info;

			KillElem(T(Get(R, "all_links")), link_chunk);

			// this kills the chunk too
			Area_kill_it(c, T(link_chunk["area"]), LEVEL, true, SEEDS);
			link_chunk = {};
		}

		for (const auto& [_, r] : Pairs("scripts/grower.lua:2829", T(cur_rule->Get("rects"))))
		{
			const auto [x1, y1, x2, y2] = transform_rect(T_, r);

			if (!r["kind"]) throw std::runtime_error("assertion failed: r.kind");
			Table* chunk = Chunk_new(c, SEEDS, LEVEL, r["kind"], x1, y1, x2, y2);

			if (r["from_dir"]) chunk->Set("from_dir", transform_dir(T_, int(N(r["from_dir"]))));
			if (r["dest_dir"]) chunk->Set("dest_dir", transform_dir(T_, int(N(r["dest_dir"]))));

			chunk->Set("shape", r["shape"]);
			chunk->Set("occupy", r["occupy"]);
			chunk->Set("prefer_usage", r["usage"]);

			if (T_.is_straddling) chunk->Set("is_straddler", B(true));

			if (Odds(c, N(Or(r["keep_shape_prob"], 0)))) chunk->Set("keep_shape", B(true));

			if (r["from_area"])
			{
				const Value from = AreaMap(r["from_area"]);
				if (!from) throw std::runtime_error("assertion failed: area_map[r.from_area]");
				chunk->Set("from_area", from);
			}

			T(new_chunks)->Insert(chunk);

			Table* R2 = R;
			if (new_room && new_room["is_hallway"]) R2 = T(new_room);

			Table* A = Area_new(c, LEVEL, "chunk");
			Room_add_area(R2, A);
			chunk->Set("area", A);
			A->Set("chunk", chunk);

			// symmetry handling : peer up mirrored chunks and their areas
			if (T_.is_second && old_chunks)
			{
				const Value old_chunk = At(old_chunks, double(T(new_chunks)->Length()));
				if (!old_chunk) throw std::runtime_error("assertion failed: old_chunk");
				if (old_chunk["kind"] != chunk->Get("kind")) throw std::runtime_error("assertion failed: old_chunk.kind");
				chunk->Set("peer", old_chunk);
				T(old_chunk)->Set("peer", chunk);
				A->Set("peer", old_chunk["area"]);
				T(old_chunk["area"])->Set("peer", A);
			}

			if (Is(r["kind"], "stair"))
			{
				if (!new_area) throw std::runtime_error("assertion failed: new_area");
				chunk->Set("dest_area", new_area);
				if (!new_intconn) throw std::runtime_error("assertion failed: new_intconn");
				T(new_intconn)->Set("stair_chunk", chunk);

				const Value from_area = chunk->Get("from_area");
				if (!from_area)
					throw std::runtime_error("Missing staircase area source.\nProblem shape rule: " + cur_rule->Get("name").AsString());
				if (!from_area["prelim_h"]) throw std::runtime_error("assertion failed: from_area.prelim_h");
				A->Set("prelim_h", from_area["prelim_h"]);

				// choose the stair prefab now
				if (!stair_prefab && chunk->Get("peer") && chunk->Get("peer")["prefab_def"])
					stair_prefab = chunk->Get("peer")["prefab_def"];

				if (!stair_prefab)
				{
					stair_prefab = pick_stair_prefab(chunk);
					if (!stair_prefab["delta_h"]) throw std::runtime_error("assertion failed: stair_prefab.delta_h");
					double h = N(stair_prefab["delta_h"]);
					if (N(Get(R, "trunk")["stair_z_dir"]) < 0) h = h * -1;
					if (Odds(c, N(Get(R, "trunk")["stair_z_dir_fudge_prob"]))) h = h * -1;
					T(new_area)->Set("prelim_h", N(from_area["prelim_h"]) + h);
				}

				if (N(new_area["prelim_h"]) < N(from_area["prelim_h"]))
				{
					A->Set("prelim_h", N(A->Get("prelim_h")) - N(stair_prefab["delta_h"]));
					Chunk_flip(chunk);
				}

				chunk->Set("prefab_def", stair_prefab);
				mark_stair_seeds(chunk);
			}
			else if (r["dest_area"])
			{
				const Value dest = AreaMap(r["dest_area"]);
				if (!dest) throw std::runtime_error("assertion failed: area_map[r.dest_area]");
				chunk->Set("dest_area", dest);
			}

			if (Is(r["kind"], "joiner"))
			{
				if (!new_room) throw std::runtime_error("assertion failed: new_room");
				chunk->Set("dest_area", At(new_room["areas"], 1));

				T(new_conn)->Set("kind", "joiner");
				T(new_conn)->Set("chunk", chunk);

				// connection goes from CURRENT ROOM --> NEW ROOM
				if (!chunk->Get("from_area")) throw std::runtime_error("assertion failed: chunk.from_area");
				T(new_conn)->Set("A1", chunk->Get("from_area"));
				if (!At(new_room["areas"], 1)) throw std::runtime_error("assertion failed: new_room.areas[1]");
				T(new_conn)->Set("A2", At(new_room["areas"], 1));
			}

			if (Is(r["kind"], "hallway"))
			{
				chunk->Set("h_join", c.New());

				if (new_conn)
				{
					T(new_conn)->Set("kind", "terminator");
					T(new_conn)->Set("chunk", chunk);
				}

				if (new_room)
				{
					chunk->Set("is_terminator", B(true));
					if (new_room["is_hallway"]) T(new_room)->Set("first_piece", chunk);
				}

				const Value prev_chunk = area_map[1]["chunk"];
				if (prev_chunk)
				{
					const double dir1 = N(link_info["dest_dir"]);
					const double dir2 = 10 - dir1;
					T(prev_chunk["h_join"])->Set(dir1, chunk);
					T(chunk->Get("h_join"))->Set(dir2, prev_chunk);
				}
			}

			if (Is(r["kind"], "link")) T(Get(R2, "all_links"))->Insert(chunk);

			if (Is(r["kind"], "closet")) T(Get(R, "closets"))->Insert(chunk);
			if (Is(r["kind"], "stair")) T(Get(R, "stairs"))->Insert(chunk);
			if (Is(r["kind"], "joiner")) T(Get(R, "joiners"))->Insert(chunk);
		}
	}

	void pre_install(const Transform& T_)
	{
		new_room = {};
		new_conn = {};

		old_chunks = new_chunks;
		new_chunks = {};

		if (is_create) new_room = R;
		else if (cur_rule->Get("new_room"))
		{
			const Value info = cur_rule->Get("new_room");
			new_room = Grower_add_room(c, LEVEL, R, T(info), nullptr, cur_rule);

			// create a preliminary connection (last room to this one).
			new_conn = Grower_new_prelim_conn(c, LEVEL, R, T(new_room), "edge");

			if (!new_room["is_hallway"])
			{
				Table* A = T(At(new_room["areas"], 1));
				A->Set("no_grow", info["no_grow"]);
				A->Set("no_sprout", info["no_sprout"]);
			}

			// this only for hallways (ATM)
			T(new_room)->Set("grow_pass", info["grow_pass"]);
		}

		if (cur_rule->Get("new_area") && !new_area)
		{
			const Value info = cur_rule->Get("new_area");
			Table* area = Area_new(c, LEVEL, "floor");
			new_area = area;

			if (Get(R, "svolume")) area->Set("max_size", (N(Get(R, "size_limit")) - N(Get(R, "svolume"))) * 1.25);

			area->Set("no_grow", info["no_grow"]);
			area->Set("no_sprout", info["no_sprout"]);

			Room_add_area(R, area);

			const Value from_area = AreaMap(Or(info["from_area"], 1));
			if (!from_area) throw std::runtime_error("assertion failed: area_map[from_area_idx]");
			if (!from_area["prelim_h"]) throw std::runtime_error("assertion failed: from_area.prelim_h");
			area->Set("prelim_h", from_area["prelim_h"]);

			new_intconn = add_internal_conn(from_area, area);
		}

		if (cur_rule->Get("rects")) install_create_chunks(T_);
	}

	void post_install(const Transform& T_)
	{
		Seed_squarify(c, LEVEL, SEEDS);

		if (cur_rule->Get("teleporter")) R->Set("need_teleports", N(Get(R, "need_teleports")) + 1);

		if (new_room)
		{
			if (!new_room["gx1"]) throw std::runtime_error("assertion failed: new_room.gx1");

			const double sym_prob = prob_for_symmetry(T(new_room));
			if (Odds(c, sym_prob)) T(new_room)->Set("symmetry", transform_symmetry(T_));

			if (!is_create)
			{
				// joiners connections are handled later
				const Value conn = cur_rule->Get("new_room")["conn"];
				if (conn) transform_connection(T_, conn, T(new_conn));
				mark_connection_used(new_conn);
			}
		}
	}

	bool match_or_install_pat_raw(bool test, const Transform& T_)
	{
		if (!test) pre_install(T_);

		const Value input = cur_rule->Get("input"), output = cur_rule->Get("output");
		const double w = N(input["w"]), h = N(input["h"]);
		for (double px = 1; px <= w; ++px)
			for (double py = 1; py <= h; ++py)
			{
				const Value E1 = input[Value(px)][Value(py)];
				const Value E2 = output[Value(px)][Value(py)];
				const bool res = match_or_install_element(test, E1, E2, T_, px, py);
				if (test && !res) return false;
			}

		if (!test) post_install(T_);
		return true;
	}

	bool try_straddling_pattern(bool test, Transform& T_)
	{
		if (is_create) return false;
		Table* sym = T(Get(R, "symmetry"));
		if (!Is(Get(sym, "kind"), "mirror")) return false;

		const int sdir = int(N(Get(sym, "dir")));
		if (Geom::IsVert(sdir)) { if (T_.transpose) return false; }
		else if (Geom::IsHoriz(sdir)) { if (!T_.transpose) return false; }
		else return false; // never for diagonal axis of symmetry

		if (!cur_rule->Get("x_symmetry")) return false;

		const double W = N(cur_rule->Get("input")["w"]);
		const double H = N(cur_rule->Get("input")["h"]);

		// width must be odd/even to match R.symmetry mode
		if (LuaMod(W, 2) != (Get(sym, "wide").Truthy() ? 0 : 1)) return false;

		auto [bx1, by1] = transform_coord(T_, 1, 1);
		auto [bx2, by2] = transform_coord(T_, W, H);
		if (bx1 > bx2) std::swap(bx1, bx2);
		if (by1 > by2) std::swap(by1, by2);

		if (T_.transpose) { if (by1 != N(Get(sym, "y")) - Int((W - 1) / 2)) return false; }
		else if (bx1 != N(Get(sym, "x")) - Int((W - 1) / 2)) return false;

		return match_or_install_pat_raw(test, T_);
	}

	bool match_or_install_pattern(bool test, Transform& T_)
	{
		if (!test)
		{
			new_area = {};
			new_intconn = {};
		}

		T_.is_first = false;
		T_.is_second = false;
		T_.is_straddling = false;

		if (Get(R, "symmetry"))
		{
			T_.is_straddling = true;
			if (try_straddling_pattern(test, T_)) return true;
			T_.is_straddling = false;
		}

		if (Get(R, "symmetry"))
		{
			Transform T2 = convert_symmetrical_transform(T(Get(R, "symmetry")), T_);
			T2.is_first = true;
			T_.is_second = true;

			if (test) sym_token = AllocId(LEVEL, "sym_token");

			// an exit room should only have a single connection
			if (!test && pass == "sprout" && Get(R, "is_exit") && !Get(LEVEL, "is_procedural_gotcha")) {}
			else if (!match_or_install_pat_raw(test, T2)) return false;
		}

		return match_or_install_pat_raw(test, T_);
	}

	bool match_all_focal_points(const Transform& T_)
	{
		area_map[1] = {};
		area_map[2] = {};
		area_map[3] = {};
		link_chunk = {};

		for (const auto& [area_num, loc] : Pairs("scripts/grower.lua:3238", T(cur_rule->Get("focal_points"))))
			if (!match_a_focal_point(area_num, T_, N(loc["gx"]), N(loc["gy"]))) return false;
		return true;
	}

	bool TryAt(Transform& T_)
	{
		if (!match_all_focal_points(T_)) return false;
		if (!match_or_install_pattern(true, T_)) return false;
		SkipPairs("scripts/util.lua:491"); // best.T = table.copy(T)
		best.T = T_;
		best.score = 1;
		best.areas[1] = area_map[1];
		best.areas[2] = area_map[2];
		best.areas[3] = area_map[3];
		best.link_chunk = link_chunk;
		return true;
	}

	bool try_apply_a_rule()
	{
		R->Set("shapes_tried", Get(R, "shapes_tried") ? N(Get(R, "shapes_tried")) + 1 : 1);

		Table* info = T(c.Global("GROWER_DEBUG_INFO")[cur_rule->Get("name")]);
		info->Set("trials", N(info->Get("trials")) + 1);

		best = Best{};
		bool found = false;

		// exit rooms (and auxiliary pieces) do not rotate or mirror
		if (cur_rule->Get("no_rotate"))
		{
			Transform T_ = calc_transform(0, 0, 0);
			const auto [x1, y1, x2, y2] = get_iteration_range(T_);
			for (double x = x1; x <= x2 && !found; ++x)
				for (double y = y1; y <= y2 && !found; ++y)
				{
					T_.x = x;
					T_.y = y;
					found = TryAt(T_);
				}
		}
		else
		{
			// v20: the shuffled list is also stored under the misspelt key
			if (Is(Get(LEVEL, "shape_transform_mode"), "random"))
				LEVEL->Set("shape_transform_possibilities", Shuffle(c, T(Get(LEVEL, "shape_transform_possiblities"))));

			for (const auto& [_, transform] : Pairs("scripts/grower.lua:3302", T(Get(LEVEL, "shape_transform_possiblities"))))
			{
				Transform T_ = calc_transform(N(At(transform, 1)), N(At(transform, 2)), N(At(transform, 3)));
				const auto [x1, y1, x2, y2] = get_iteration_range(T_);
				for (double x = x1; x <= x2 && !found; ++x)
					for (double y = y1; y <= y2 && !found; ++y)
					{
						T_.x = x;
						T_.y = y;
						found = TryAt(T_);
					}
				if (found) break;
			}
		}

		if (best.score < 0) return false;

		area_map[1] = best.areas[1];
		area_map[2] = best.areas[2];
		area_map[3] = best.areas[3];
		link_chunk = best.link_chunk;

		match_or_install_pattern(false, best.T);
		if (c.traceGrower)
			c.trace.push_back("BLOOM_GROWER apply " + NumberText(N(Get(R, "id"))) + " " + pass + " " + cur_rule->Get("name").AsString() + " " +
				NumberText(best.T.x) + " " + NumberText(best.T.y) + " " + (best.T.transpose ? "1" : "0") + " " +
				(best.T.flip_x ? "1" : "0") + " " + (best.T.flip_y ? "1" : "0"));
		return true;
	}

	void update_aversions(Table* rule)
	{
		if (!rule->Get("aversion")) return;
		Table* aversions = T(Get(R, "aversions"));
		const Value name = rule->Get("name");
		if (aversions->Get(name) == Value(0)) return;
		if (aversions->Get(name).IsNil()) aversions->Set(name, 1);
		if (N(aversions->Get(name)) < 0.002)
		{
			aversions->Set(name, 0);
			return;
		}
		aversions->Set(name, N(aversions->Get(name)) / N(rule->Get("aversion")));
	}

	void update_shape_groupings(Table* rule)
	{
		const Value THEME = c.Global("THEME");
		Table* P = PARAM();

		auto style_factor = [&](Table* r) {
			if (!r->Get("styles")) return 1.0;
			double factor = 1.0;
			for (const auto& [_, name] : Pairs("scripts/grower.lua:3384", T(r->Get("styles"))))
			{
				if (Index(STYLE(), name).IsNil()) throw std::runtime_error("Unknown style in grammar rule: " + name.AsString());
				factor = factor * StyleSel(STYLE(), name.AsString(), 0, 0.28, 1.0, 3.5);
			}
			return factor;
		};

		auto random_factor = [&](Table* r) {
			if (!r->Get("prob_skew")) return 1.0;
			const double prob_skew = N(r->Get("prob_skew"));
			const double half_skew = (1.0 + prob_skew) / 2.0;
			return N(Pick(c, c.List({ 1 / prob_skew, 1 / half_skew, 1.0, half_skew, prob_skew })));
		};

		auto empty_or_nil = [](const Value& t) { return !t.IsTable() || Empty(t.AsTable()); };

		// v20: the result is discarded by change_group_probs; only the
		// random rolls and the ob_match_game side effect remain.
		auto calc_prob_absurdity = [&](Table* r, double x_prob, const char* mode) -> double {
			if (r->Get("skip_prob") && Odds(c, N(r->Get("skip_prob")))) return 0;
			if (!ob_match_game(c, r)) return 0;
			if (!ob_match_port(c, r)) return 0;
			if (!Get(LEVEL, "liquid") && r->Get("styles") && HasElem(T(r->Get("styles")), "liquids")) return 0;
			const Value nr = r->Get("new_room");
			if (nr && Is(nr["hall_type"], "narrow") && empty_or_nil(THEME["narrow_halls"])) return 0;
			if (nr && Is(nr["hall_type"], "wide") && empty_or_nil(THEME["wide_halls"])) return 0;
			double prob = N(Or(r->Get("prob"), 0));
			prob = prob * style_factor(r);
			prob = prob * random_factor(r);
			if (std::string_view(mode) != "reset")
			{
				if (std::string_view(mode) == "multiply") prob = prob * x_prob;
				else if (std::string_view(mode) == "divide") prob = prob / x_prob;
			}
			return prob;
		};

		auto change_group_probs = [&](const char* mode) {
			for (const auto& [_, cur_def] : Pairs("scripts/grower.lua:3453", grammar))
			{
				if (rule->Get("group") == cur_def["group"] && !Is(rule->Get("group_pos"), "entry"))
				{
					if (std::string_view(mode) == "highlight") calc_prob_absurdity(T(cur_def), 1000000, "multiply");
					else if (std::string_view(mode) == "reduce") calc_prob_absurdity(T(cur_def), 1.2, "divide");
					else if (std::string_view(mode) == "reset") calc_prob_absurdity(T(cur_def), 0, "reset");
				}
			}
		};

		if (!rule->Get("group")) return;
		if (Get(LEVEL, "is_procedural_gotcha")) return;
		if (Get(LEVEL, "is_absurd")) return;

		// reset when rooms have changed
		if (P->Get("operated_room") != Get(R, "id") && P->Get("cur_shape_group"))
		{
			P->Set("operated_room", Get(R, "id"));
			change_group_probs("reset");
			P->Set("cur_shape_groop", ""); // v20: misspelt key
			P->Set("cur_shape_group_apply_count", 0);
		}

		P->Set("operated_room", Get(R, "id"));

		// start it up
		if ((rule->Get("group") && Is(P->Get("cur_shape_group"), "")) &&
			P->Get("cur_shape_group_apply_count") == Value(0) && Odds(c, 50))
		{
			P->Set("cur_shape_group", rule->Get("group"));
			change_group_probs("highlight");
			P->Set("cur_shape_group_apply_count", Irange(c, 6, 15));
		}

		// behavior for subsequent use of the same rules
		if (rule->Get("group") == P->Get("cur_shape_group"))
		{
			P->Set("cur_shape_group_apply_count", N(P->Get("cur_shape_group_apply_count")) - 1);
			if (N(P->Get("cur_shape_group_apply_count")) > 0) change_group_probs("reduce");
			else if (N(P->Get("cur_shape_group_apply_count")) <= 0)
			{
				change_group_probs("reset");
				P->Set("cur_shape_group", "");
			}
		}

		if (P->Get("cur_shape_group_apply_count") == Value(0)) P->Set("cur_shape_group", "");
	}

	void apply_auxiliary_rules()
	{
		for (int idx = 1; idx <= 9; ++idx)
		{
			const std::string aux_name = idx >= 2 ? "auxiliary" + std::to_string(idx) : "auxiliary";
			const Value aux = cur_rule->Get(aux_name);
			cur_rule->Set("is_auxiliary", B(true)); // v20: set on the rule data
			if (aux.IsNil()) continue;

			if (!aux["pass"]) throw std::runtime_error("assertion failed: aux.pass");

			// 'count' can be a number or a range of values: { low,high }
			Value num = Or(aux["count"], 1);
			if (num.IsTable()) num = Irange(c, N(At(num, 1)), N(At(num, 2)));

			Grower_grammatical_pass(c, SEEDS, LEVEL, R, aux["pass"].AsString(), N(num), N(Or(aux["stop_prob"], 0)),
				cur_rule, false, is_emergency);
		}
	}

	void apply_a_rule()
	{
		Table* rule_tab = collect_matching_rules(pass, stop_prob, hit_floor_limit);
		if (Empty(rule_tab)) return;

		Table* rules = T(Copy(c, rule_tab));

		// v20: #rules is 0 for a table with string keys, so only one rule
		// is tried per call.
		double tries = 20;
		if (tries > double(rules->Length())) tries = double(rules->Length());

		bool success = false;
		for (double x = tries; x >= 0; --x)
		{
			if (Empty(rules)) return;

			const Value name = KeyByProbs(c, rules);
			const std::string head = NumberText(N(Get(R, "id"))) + " " + pass + " " + name.AsString();
			if (c.traceGrower) c.trace.push_back("BLOOM_GROWER select " + head);
			if (Is(name, "STOP")) return;

			cur_rule = T(grammar->Get(name));
			if (!cur_rule) throw std::runtime_error("assertion failed: grammar[name]");

			// don't try this rule again
			rules->Set(name, Value{});

			if (try_apply_a_rule()) { success = true; break; }
			if (c.traceGrower) c.trace.push_back("BLOOM_GROWER miss " + head);

			// normalize absurd rule probability for each unsuccesful attempt
			Table* rule = T(grammar->Get(name));
			if (rule->Get("is_absurd"))
			{
				rule->Set("use_prob", N(rule->Get("use_prob")) / 5);
				if (LuaMod(tries, 2) == 0)
				{
					if (Odds(c, 50))
					{
						// 50% chance of shuffling transform matrix
						LEVEL->Set("shape_transform_possibilities", Shuffle(c, T(Get(LEVEL, "shape_transform_possiblities"))));
						R->Set("transform_changes", Get(R, "transform_changes") ? N(Get(R, "transform_changes")) + 1 : 1);
					}
					else
					{
						R->Set("base_set_increase", Get(R, "base_set_increase") ? N(Get(R, "base_set_increase")) + 1 : 1);
						for (const auto& [_, base] : Pairs("scripts/grower.lua:3614", T(Get(LEVEL, "base_set_rules"))))
						{
							Table* g = T(grammar->Get(base["name"]));
							g->Set("use_prob", N(g->Get("use_prob")) * 10);
						}
					}
				}
			}

			if (x == 0) return;
		}
		if (!success) return;

		// SUCCESS
		if (pass == "grow")
		{
			R->Set("shapes_applied", Get(R, "shapes_applied") ? N(Get(R, "shapes_applied")) + 1 : 1);
			if (cur_rule->Get("is_absurd"))
			{
				if (Get(R, "absurd_shapes")) AddUnique(T(Get(R, "absurd_shapes")), cur_rule->Get("name"));
				else R->Set("absurd_shapes", c.New());
			}
		}

		if (pass == "sprout") R->Set("sprout_succesful", B(true));

		if (cur_rule->Get("is_auxiliary")) R->Set("has_auxiliary", B(true));

		// round robin absurdity settings
		if (Get(LEVEL, "absurdity_round_robin"))
		{
			Table* tab = c.New();
			for (const auto& [_, r] : Pairs("scripts/grower.lua:3657", T(Get(LEVEL, "absurd_grammar_rules"))))
				tab->Set(r["name"], r["prob"]);
			for (const auto& [_, r] : Pairs("scripts/grower.lua:3661", T(Get(LEVEL, "absurd_grammar_rules"))))
				T(r)->Set("prob", r["next"] ? tab->Get(r["next"]) : Value{});
		}

		Table* info = T(c.Global("GROWER_DEBUG_INFO")[cur_rule->Get("name")]);
		info->Set("applied", N(info->Get("applied")) + 1);

		update_aversions(cur_rule);
		update_shape_groupings(cur_rule);

		// apply any auxiliary rules
		if (cur_rule->Get("auxiliary")) apply_auxiliary_rules();

		if (is_emergency)
			R->Set("emergency_sprout_attempts", Get(R, "emergency_sprout_attempts") ? N(Get(R, "emergency_sprout_attempts")) + 1 : 1);
	}

	void Run()
	{
		grammar = T(c.Global("SHAPE_GRAMMAR"));

		// reset absurdified rules
		for (const auto& [_, r] : Pairs("scripts/grower.lua:1633", T(Get(LEVEL, "absurd_grammar_rules"))))
			T(grammar->Get(r["name"]))->Set("use_prob", r["prob"]);
		for (const auto& [_, r] : Pairs("scripts/grower.lua:1636", T(Get(LEVEL, "base_set_rules"))))
			T(grammar->Get(r["name"]))->Set("use_prob", r["prob"]);

		// we should have a known bbox (unless creating a room)
		if (!is_create && !Get(R, "gx1")) throw std::runtime_error("assertion failed: R.gx1");

		for (double loop = 1; loop <= apply_num; ++loop)
		{
			if (pass == "grow" && Room_rough_size(R) >= N(Get(R, "size_limit"))) break;
			if (pass == "sprout" && double(T(Get(LEVEL, "rooms"))->Length()) >= N(Get(LEVEL, "max_rooms"))) break;
			if (pass == "sprout" && Get(R, "is_exit") && Room_prelim_conn_num(R, LEVEL) >= 1) break;

			if (Get(LEVEL, "is_linear") && pass == "sprout")
			{
				if (Room_prelim_conn_num(R, LEVEL) >= 2) break;
				if (Get(R, "is_start") && Room_prelim_conn_num(R, LEVEL) >= 1) break;
			}

			if (Get(LEVEL, "has_linear_start") && pass == "sprout")
				if (!Get(R, "is_street") && Room_prelim_conn_num(R, LEVEL) >= 1 && Get(R, "is_start")) break;

			apply_a_rule();

			// if we surpass the floor limit, remove rules which add new areas
			if (pass == "grow" && !hit_floor_limit && Room_num_floors(R) >= N(Get(R, "floor_limit")))
				hit_floor_limit = true;
		}
	}
};
}

// grower.lua:1624
void Grower_grammatical_pass(Context& c, const Value& SEEDS, Table* LEVEL, Table* R, const std::string& pass,
	double apply_num, double stop_prob, const Value& parent_rule, bool is_create, bool is_emergency)
{
	Pass state{ c, SEEDS, LEVEL, R, pass, apply_num, stop_prob, parent_rule, is_create, is_emergency };
	state.Run();
}
}
