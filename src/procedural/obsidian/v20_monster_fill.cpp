// SPDX-License-Identifier: GPL-3.0-or-later
// Port of Obsidian v20 (cdb1b64d) scripts/monster.lua:556-2608
// (spot helpers, Monster_collect_big_spots, Monster_visibility,
// Monster_fill_room). Copyright (C) 2006-2017 Andrew Apted, 2018-2022
// MsrSgtShooterPerson and the Obsidian team. GPL-2.0-or-later, used under the
// GPLv3 option.
#include "v20_battle.h"

#include "v20_geom.h"
#include "v20_quest.h"
#include "v20_trans.h"

#include <algorithm>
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

// Lua arithmetic on a value that may be a numeric string
double Num(const Value& v)
{
	if (v.IsString()) return std::stod(v.AsString());
	return N(v);
}

// geom.box_mid (util.lua:1229) uses int()
std::pair<double, double> BoxMid(double x1, double y1, double x2, double y2) { return { Int((x1 + x2) / 2), Int((y1 + y2) / 2) }; }

// geom.calc_angle (util.lua:1179). v20: LuaJIT's math.atan takes one argument.
Value CalcAngle(double dx, double dy)
{
	if (std::fabs(dx) < 0.001 && std::fabs(dy) < 0.001) return {};
	double angle = std::atan(dy) * 180 / 3.14159265358979323846;
	if (angle < 0) angle = angle + 360;
	return angle;
}

double AngleAdd(double A, double Bv)
{
	double D = A + Bv;
	while (D < 0) D = D + 360;
	while (D >= 360) D = D - 360;
	return D;
}

// table.pick_best (util.lua:462)
Value PickBest(Table* list, const std::function<bool(const Value&, const Value&)>& comp, bool remove_it)
{
	const size_t n = list->Length();
	if (n == 0) return {};
	size_t best = 1;
	for (size_t idx = 2; idx <= n; ++idx)
		if (!comp(list->Get(double(best)), list->Get(double(idx)))) best = idx;
	const Value result = list->Get(double(best));
	if (remove_it) list->Remove(best);
	return result;
}
}

// monster.lua:556
double Monster_dist_between_spots(const Value& A, const Value& Bv, double z_penalty)
{
	double dist_x = 0, dist_y = 0;
	if (N(A["x1"]) > N(Bv["x2"])) dist_x = N(A["x1"]) - N(Bv["x2"]);
	else if (N(A["x2"]) < N(Bv["x1"])) dist_x = N(Bv["x1"]) - N(A["x2"]);
	if (N(A["y1"]) > N(Bv["y2"])) dist_y = N(A["y1"]) - N(Bv["y2"]);
	else if (N(A["y2"]) < N(Bv["y1"])) dist_y = N(Bv["y1"]) - N(A["y2"]);
	double dist = std::max(dist_x, dist_y);
	if (Bv["z1"] && !(A["z1"] == Bv["z1"])) dist = dist + z_penalty;
	return dist;
}

// monster.lua:580
Table* Monster_split_spots(Context& c, const Value& list, double max_size)
{
	Table* new_list = c.New();
	for (const auto& [_, spot] : Pairs("scripts/monster.lua:584", T(list)))
	{
		const double w = N(spot["x2"]) - N(spot["x1"]), h = N(spot["y2"]) - N(spot["y1"]);
		const double XN = Int(w / max_size), YN = Int(h / max_size);
		if (XN < 2 && YN < 2)
		{
			new_list->Insert(spot);
			continue;
		}
		for (double x = 1; x <= XN; ++x)
			for (double y = 1; y <= YN; ++y)
			{
				const double x1 = N(spot["x1"]) + (x - 1) * w / XN, x2 = N(spot["x1"]) + x * w / XN;
				const double y1 = N(spot["y1"]) + (y - 1) * h / YN, y2 = N(spot["y1"]) + y * h / YN;
				Table* ns = T(Copy(c, spot));
				ns->Set("x1", Int(x1));
				ns->Set("y1", Int(y1));
				ns->Set("x2", Int(x2));
				ns->Set("y2", Int(y2));
				ns->Set("marked", {});
				new_list->Insert(ns);
			}
	}
	return new_list;
}

// monster.lua:620
void Monster_collect_big_spots(Context& c, const Value& R)
{
	for (const auto& [_, spot] : Pairs("scripts/monster.lua:623", T(R["mon_spots"])))
	{
		const double w = N(spot["x2"]) - N(spot["x1"]), h = N(spot["y2"]) - N(spot["y1"]);
		if (w >= 220 && h >= 220)
		{
			Table* ns = T(Copy(c, spot));
			ns->Set("score", Range(c, 1, 10));
			T(R["big_spots"])->Insert(ns);
		}
	}
	Table* item_spots = T(R["item_spots"]);
	for (size_t i = item_spots->Length(); i >= 1; --i)
	{
		const Value spot = item_spots->Get(double(i));
		if (Is(spot["kind"], "big_item"))
		{
			item_spots->Remove(i);
			T(R["big_spots"])->Insert(spot);
			T(spot)->Set("score", N(Or(spot["rank"], 1)) * 5 + 7 * std::pow(c.Random(), 3));
		}
	}
}

// monster.lua:661
void Monster_visibility(Context& c, const Value& R)
{
	const double LARGE = 128;
	Table* spot_list = c.New();
	auto is_large = [&](const Value& s) { return (N(s["x2"]) - N(s["x1"])) + (N(s["y2"]) - N(s["y1"])) > LARGE * 2; };

	Table* small_list = c.New();
	Table* large_list = c.New();
	for (const auto& [_, spot] : Pairs("scripts/monster.lua:689", T(R["mon_spots"])))
		(is_large(spot) ? large_list : small_list)->Insert(spot);
	Shuffle(c, small_list);
	Shuffle(c, large_list);
	for (double i = 1; i <= 20; ++i)
		if (small_list->Get(i)) spot_list->Insert(small_list->Get(i));
	for (double i = 1; i <= 10; ++i)
		if (large_list->Get(i)) spot_list->Insert(large_list->Get(i));

	auto check_spot_to_spot = [&](const Value& A, const Value& Bv) {
		const double ax1 = N(A["x1"]) - 40, ay1 = N(A["y1"]) - 40, ax2 = N(A["x2"]) + 40, ay2 = N(A["y2"]) + 40;
		const double bx1 = N(Bv["x1"]) - 40, by1 = N(Bv["y1"]) - 40, bx2 = N(Bv["x2"]) + 40, by2 = N(Bv["y2"]) + 40;
		if (!(ax1 < ax2 && ay1 < ay2) || !(bx1 < bx2 && by1 < by2)) throw std::runtime_error("assertion failed: boxes_overlap");
		if (!(bx1 >= ax2 || bx2 <= ax1) && !(by1 >= ay2 || by2 <= ay1)) return true;
		// v20: check_point_to_point traces from undefined globals (mx, my,
		// mz, pdx, pdy) and errors
		throw NotPorted("Monster_visibility ray checks (v20 uses nil globals)");
	};

	for (const auto& [_, A] : Pairs("scripts/monster.lua:793", T(R["entry_spots"])))
		for (const auto& [_2, Bv] : Pairs("scripts/monster.lua:794", spot_list))
			if (check_spot_to_spot(A, Bv)) T(Bv)->Set("vis", 0);

	for (const auto& [_, A] : Pairs("scripts/monster.lua:776", spot_list))
	{
		if (!(A["vis"] == Value(0))) continue;
		for (const auto& [_2, Bv] : Pairs("scripts/monster.lua:779", spot_list))
			if (!Bv["vis"] && check_spot_to_spot(A, Bv)) T(Bv)->Set("vis", 1);
	}
	for (const auto& [_, Bv] : Pairs("scripts/monster.lua:803", spot_list))
		if (!Bv["vis"]) T(Bv)->Set("vis", 2);
}

// monster.lua:812
void Monster_fill_room(Context& c, Table* LEVEL, const Value& R, const Value& SEEDS)
{
	(void)SEEDS;
	const Value GAME = c.Global("GAME");
	const Value PARAM = c.Global("PARAM");
	const Value THEME = c.Global("THEME");
	const Value OB_CONFIG = c.Global("OB_CONFIG");
	Table* STYLE = T(c.Global("STYLE"));
	const Value MONSTERS = GAME["MONSTERS"];
	const double EXTREME_H = N(c.Global("EXTREME_H"));
	const double SEED_SIZE = N(c.Global("SEED_SIZE"));
	Table* r = T(R);
	double fodder_tally = 0;
	const bool boss_gen = PARAM["bool_boss_gen"] == Value(1) && Get(LEVEL, "is_procedural_gotcha");
	if (Get(LEVEL, "is_procedural_gotcha") || Is(OB_CONFIG["game"], "hexen") || Is(OB_CONFIG["game"], "strife"))
		throw NotPorted("Monster_fill_room (procedural gotcha / hexen / strife)");
	if (R["entry_coord"]) throw NotPorted("Monster_fill_room with entry_coord");
	if (PARAM["marine_gen"] && PARAM["level_has_marine_closets"]) throw NotPorted("marine closets");

	auto is_big = [&](const Value& mon) { return N(MONSTERS[mon]["r"]) > 30; };

	auto number_of_kinds = [&]() -> double {
		if (R["is_hallway"]) return N(Sel(c, 66, 1, 2));
		double base_num = std::sqrt(fodder_tally) / 5.0;
		base_num = base_num + 1.5 * std::pow(c.Random(), 2);
		const Value fv = PARAM["float_mons"];
		const double l_factor = N(c.Global("MONSTER_KIND_TAB")["few"]);
		const double u_factor = N(c.Global("MONSTER_KIND_TAB")["heaps"]);
		Need(fv);
		double factor;
		if (Is(fv, "Mix It Up")) factor = Range(c, l_factor, u_factor);
		else if (Is(fv, "Progressive")) factor = l_factor + (u_factor * N(Get(LEVEL, "game_along")));
		else factor = Num(fv);
		factor = factor * StyleSel(STYLE, "mon_variety", 0, 0.5, 1.0, 2.1);
		(void)factor; // v20: computed, but the result only uses base_num
		double num = Int(base_num);
		num = Clamp(1, num, 5);
		return num;
	};

	auto calc_quantity = [&]() -> double {
		for (const auto& [_, v] : Pairs("scripts/monster.lua:889", T(c.Global("OB_MODULES")["ui_mons"]["options"])))
			for (const auto& [k, v2] : Pairs("scripts/monster.lua:890", T(v))) (void)v2;
		Value qty = PARAM["float_mons"];
		const Value u_range = PARAM["float_mix_it_up_upper_range"];
		const Value l_range = PARAM["float_mix_it_up_lower_range"];
		if (qty.IsNumber() || (qty.IsString() && !Is(qty, "Mix It Up") && !Is(qty, "Progressive")))
		{
			try
			{
				qty = Num(qty);
			}
			catch (...)
			{
			}
		}
		double q;
		if (Is(qty, "Mix It Up")) q = Range(c, Num(l_range), Num(u_range));
		else if (Is(qty, "Progressive"))
		{
			if (Num(l_range) > Num(u_range)) q = Num(u_range) + Num(l_range) * N(Get(LEVEL, "game_along"));
			else q = Num(l_range) + Num(u_range) * N(Get(LEVEL, "game_along"));
		}
		else
			q = Num(qty);

		if (R["is_hallway"]) return q * N(Pick(c, c.List({ 3, 5, 10, 12, 15, 20, 22, 25, 30 })));

		if (R["is_secret"])
		{
			if (Is(OB_CONFIG["secret_monsters"], "yes")) q = q * 2;
			else if (Is(OB_CONFIG["secret_monsters"], "yesyes")) q = q * 8;
		}
		else
			q = q * 8;
		q = q * N(Or(PARAM["monster_factor"], 1));
		q = q * N(Or(THEME["monster_factor"], 1));
		if (Is(R["pressure"], "none")) q = -EXTREME_H;
		if (Is(R["pressure"], "low")) q = q / 2.5;
		if (Is(R["pressure"], "high")) q = q * 1.5;
		q = q * (0.9 + N(Get(LEVEL, "game_along")) * 0.2);

		double stair_score = 1 + double(T(R["stairs"])->Length()) * 0.05;
		stair_score = Clamp(1, stair_score, 1.5);
		double height_score = 0;
		for (const auto& [_, stair] : Pairs("scripts/monster.lua:986", T(R["stairs"])))
			if (stair["prefab_def"]["delta_h"]) height_score = height_score + N(stair["prefab_def"]["delta_h"]);
		height_score = 1 + ((height_score / 128) * 0.05);
		height_score = Clamp(1, height_score, 1.5);
		double tightness_score = Clamp(0, 1 - N(R["openness"]) - 0.4, 0.5);
		tightness_score = 1 + (tightness_score * 1.5);
		const double complexity_score = (stair_score + height_score + tightness_score) / 3;
		q = q * Clamp(1, complexity_score, 2);

		const Value gp = R["grow_parent"];
		if ((!gp && !R["is_start"]) || (gp && gp["is_hallway"]))
			if (N(R["svolume"]) <= 48) q = q * Range(c, 0.3, 0.5);
		q = q * Range(c, 0.9, 1.1);
		if (gp && Room_has_teleporter(T(gp))) q = q * Range(c, 0.5, 0.8);
		return q;
	};

	auto categorize_room_size = [&]() {
		if (R["is_hallway"]) return;
		if (R["is_exit"]) return;
		if (Odds(c, 6)) return;
		if (R["is_cave"] && Odds(c, 27)) return;
		double area = 0;
		for (const auto& [_, spot] : Pairs("scripts/monster.lua:1046", T(R["mon_spots"])))
			area = area + (N(spot["x2"]) - N(spot["x1"])) * (N(spot["y2"]) - N(spot["y1"]));
		area = area / (SEED_SIZE * SEED_SIZE);
		area = area * Range(c, 0.80, 1.25);
		if (R["is_cave"]) area = area * 0.7 - 8;
		r->Set("room_size", area < 4 ? "small" : area < 12 ? "medium" : "large");
	};

	auto room_size_factor = [&](const Value& mon) -> double {
		const Value info = MONSTERS[mon];
		if (!R["room_size"]) return 1;
		if (!info["room_size"]) return 1;
		// v20: compares the nil global room_size with "any"
		if (info["room_size"] == R["room_size"]) return 1;
		if (Is(info["room_size"], "medium") || Is(R["room_size"], "medium")) return 1.0 / 3;
		return 1.0 / 10;
	};

	auto time_to_kill_factor = [&](const Value& mon) -> double {
		double time = N(MONSTERS[mon]["health"]) / N(R["firepower"]);
		if (PARAM["time_factor"]) time = time * N(PARAM["time_factor"]);
		const double max_time = 10;
		if (time > max_time * 2) return 0.25;
		if (time > max_time) return 0.5;
		return 1.0;
	};

	auto tally_spots = [&](const Value& spot_list, const char* site) {
		double count = 0;
		for (const auto& [_, spot] : Pairs(site, T(spot_list)))
		{
			double w = N(spot["x2"]) - N(spot["x1"]), h = N(spot["y2"]) - N(spot["y1"]);
			w = Int(w / 64);
			if (w < 1) w = 1;
			h = Int(h / 64);
			if (h < 1) h = 1;
			count = count + w * h;
		}
		return count;
	};

	auto mark_ambush_spots = [&]() {
		if (R["is_hallway"]) return;
		if (R["is_cave"] || R["is_park"]) return;
		for (const auto& [_, spot] : Pairs("scripts/monster.lua:1168", T(R["mon_spots"])))
		{
			if (spot["marked"]) continue;
			T(spot)->Set("marked", B(true));
			const auto [mx, my] = BoxMid(N(spot["x1"]), N(spot["y1"]), N(spot["x2"]), N(spot["y2"]));
			// calc_central_dist (monster.lua:1145)
			const Value S1 = SeedAt(SEEDS, N(R["sx1"]), N(R["sy1"]));
			const Value S2 = SeedAt(SEEDS, N(R["sx2"]), N(R["sy2"]));
			const auto [cx, cy] = BoxMid(N(S1["x1"]), N(S1["y1"]), N(S2["x2"]), N(S2["y2"]));
			T(spot)->Set("central_dist", std::hypot(cx - mx, cy - my) / (SEED_SIZE * 4));
			if (R["ambush_focus"]) throw NotPorted("ambush_focus");
		}
	};

	auto default_level = [](const Value& info) -> double {
		const double hp = N(info["health"]);
		if (hp < 45) return 1;
		if (hp < 130) return 3;
		if (hp < 450) return 5;
		return 7;
	};

	auto calc_strength_factor = [&](const Value& info) -> double {
		if (R["is_secret"] && Is(OB_CONFIG["secret_monsters"], "yes")) return 1 / N(info["damage"]);
		const double factor = default_level(info);
		const double mon_strength = Num(PARAM["float_strength"]);
		if (mon_strength < 1.0) return 1 / std::pow(1 + mon_strength, factor);
		if (mon_strength > 1.0) return std::pow(mon_strength, factor);
		return 1.0;
	};

	auto prob_for_mon = [&](const Value& mon, const Value& spot_kind) -> double {
		const Value info = MONSTERS[mon];
		Value prob = info["prob"]; // may be nil: v20 only fails when it does arithmetic on it
		if (!Get(LEVEL, "global_pal")[mon]) return 0;
		if (R["avoid_mons"][mon]) return 0;
		if (info["weap_min_damage"] && N(info["weap_min_damage"]) > Player_max_damage(c, LEVEL)) return 0;
		if (info["weap_needed"] && !Player_has_weapon(c, LEVEL, info["weap_needed"])) return 0;
		if (THEME["monster_prefs"]) prob = N(prob) * N(Or(THEME["monster_prefs"][mon], 1));
		if (R["theme"]["monster_prefs"]) prob = N(prob) * N(Or(R["theme"]["monster_prefs"][mon], 1));
		if (Is(spot_kind, "cage"))
		{
			if (Is(info["attack"], "melee")) return 0;
			if (info["float"]) prob = N(prob) * 0.5;
		}
		if (R["is_outdoor"]) prob = N(prob) * N(Or(info["outdoor_factor"], 1));
		if (prob == Value(0)) return 0;
		double p = N(prob) * calc_strength_factor(info);
		Need(info["level"]);
		if (!(T(R["goals"])->Length() > 0 || R["is_exit"] || Is(spot_kind, "trap")))
		{
			double max_level = N(Get(LEVEL, "monster_level")) * (0.5 + N(R["lev_along"]) / 2);
			if (max_level < 2) max_level = 2;
			if (N(info["level"]) > max_level) p = p / 20;
		}
		return p;
	};

	auto density_for_mon = [&](const Value& mon) -> double {
		const Value info = MONSTERS[mon];
		double d = N(Or(info["density"], 1));
		const double float_strength = Num(PARAM["float_strength"]);
		if (float_strength < 12 || Get(LEVEL, "is_procedural_gotcha") == B(false))
		{
			double max_level = N(Get(LEVEL, "monster_level")) * N(R["lev_along"]);
			if (max_level < 2) max_level = 2;
			if (N(info["level"]) > max_level) d = d / 4;
		}
		if (Is(STYLE->Get("mon_variety"), "none")) d = (d + 1) / 2;
		d = d * N(Or(R["zone"]["mon_palette"][mon], 1));
		d = d * std::sqrt(room_size_factor(mon));
		d = d * time_to_kill_factor(mon);
		d = d * Range(c, 0.8, 1.2);
		return d;
	};

	auto crazy_palette = [&]() -> Table* {
		double num_kinds;
		if (R["is_hallway"]) num_kinds = double(IndexByProbs(c, std::vector<double>{ 20, 40, 60 }));
		else num_kinds = Int(std::sqrt(N(R["svolume"])) / 1.2);
		Table* list = c.New();
		for (const auto& [mon, info] : Pairs("scripts/monster.lua:1369", T(MONSTERS)))
		{
			double prob = N(Or(info["crazy_prob"], 50));
			if (!Get(LEVEL, "global_pal")[mon]) prob = 0;
			if (info["weap_needed"] && !Player_has_weapon(c, LEVEL, info["weap_needed"])) prob = 0;
			if (R["is_secret"] && Is(OB_CONFIG["secret_monsters"], "yes")) prob = prob / N(info["damage"]);
			if (prob > 0) list->Set(mon, prob);
		}
		Table* palette = c.New();
		Size(list); // gui.debugf argument
		for (double i = 1; i <= num_kinds; ++i)
		{
			if (Empty(list)) break;
			const Value mon = KeyByProbs(c, list);
			palette->Set(mon, list->Get(mon));
			Table* stats = T(Get(LEVEL, "mon_stats"));
			stats->Set(mon, N(Or(stats->Get(mon), 0)) + 1);
			list->Set(mon, {});
		}
		return palette;
	};

	auto room_palette = [&]() -> Table* {
		Table* list = c.New();
		for (const auto& [mon, qty] : Pairs("scripts/monster.lua:1410", T(R["zone"]["mon_palette"])))
		{
			// v20: passes the nil global 'info' as the spot kind
			double prob = prob_for_mon(mon, c.Global("info"));
			prob = prob * N(qty);
			prob = prob * room_size_factor(mon);
			if (prob > 0) list->Set(mon, prob);
		}
		const double num_kinds = number_of_kinds();
		Table* palette = c.New();
		Size(list); // gui.debugf argument
		for (double i = 1; i <= num_kinds; ++i)
		{
			if (Empty(list)) break;
			Value mon = KeyByProbs(c, list);
			const Value prob = list->Get(mon);
			list->Set(mon, {});
			if (Odds(c, 25) && Get(LEVEL, "mon_replacement")[mon]) mon = KeyByProbs(c, T(Get(LEVEL, "mon_replacement")[mon]));
			palette->Set(mon, prob);
			Table* stats = T(Get(LEVEL, "mon_stats"));
			stats->Set(mon, N(Or(stats->Get(mon), 0)) + 1);
		}
		return palette;
	};

	auto quantize_angle = [&](double a) -> double {
		if (PARAM["fine_angles"]) return a;
		const double a1 = std::floor(a / 45), a2 = std::ceil(a / 45);
		a = N(Sel(c, 50, a1, a2));
		return double(int64_t(a) & 7) * 45;
	};

	auto monster_angle = [&](const Value& spot, double x, double y, Value focus) -> double {
		bool away = false;
		if (spot["face_away"])
		{
			focus = spot["face_away"];
			away = true;
		}
		else if (spot["face"])
			focus = spot["face"];
		if (R["force_mon_angle"] && !spot["face"] && !spot["bossgen"]) return N(R["force_mon_angle"]);
		if (Odds(c, N(R["random_face_prob"])) && !away && !spot["face"]) focus = {};
		if (focus)
		{
			double ang = N(CalcAngle(N(focus["mx"]) - x, N(focus["my"]) - y));
			ang = ang + 50 * Skew(c);
			ang = quantize_angle(ang);
			if (away) ang = AngleAdd(ang, 180);
			return ang;
		}
		return Irange(c, 0, 7) * 45;
	};

	auto calc_min_skill = [&](bool all_skills) -> double {
		if (all_skills) return 1;
		const double dither = AllocId(LEVEL, "mon_dither");
		if (Odds(c, 60)) return 1;
		if (LuaMod(dither, 2) == 0) return 2;
		return 3;
	};

	auto place_monster = [&](Value mon, const Value& spot, double x, double y, double z, bool all_skills, const Value& mode) {
		Value info = MONSTERS[mon];
		if (Get(LEVEL, "mon_replacement")[mon] && !R["no_replacement"])
		{
			mon = KeyByProbs(c, T(Get(LEVEL, "mon_replacement")[mon]));
			info = Need(MONSTERS[mon]);
		}
		Table* entry = c.New();
		entry->Set("info", info);
		entry->Set("is_cage", B(Is(mode, "cage")));
		T(R["monster_list"])->Insert(entry);

		bool spot_in_water = false;
		for (const auto& [_, chunk] : Pairs("scripts/monster.lua:1589", T(R["liquid_chunks"])))
			if (N(spot["x1"]) >= N(chunk["x1"]) && N(spot["x2"]) <= N(chunk["x2"]) && N(spot["y1"]) >= N(chunk["y1"]) && N(spot["y2"]) <= N(chunk["y2"]))
				spot_in_water = true;

		const Value theme_prefs = Get(LEVEL, "theme")["monster_prefs"];
		auto pref_ok = [&](const Value& k) { return !theme_prefs || !theme_prefs[k] || N(theme_prefs[k]) > 0; };

		if (spot_in_water)
		{
			if (!info["liquid_only"])
				for (const auto& [_, v] : Pairs("scripts/monster.lua:1599", T(R["monster_list"])))
					if (v["info"] == info)
					{
						Table* liquid_mon_list = c.New();
						for (const auto& [k, _2] : Pairs("scripts/monster.lua:1602", T(Get(LEVEL, "global_pal"))))
							if (MONSTERS[k]["liquid_only"] && pref_ok(k)) liquid_mon_list->Insert(k);
						if (!Empty(liquid_mon_list))
						{
							mon = Pick(c, liquid_mon_list);
							info = Need(MONSTERS[mon]);
							T(v)->Set("info", info);
						}
						break;
					}
		}
		else if (info["liquid_only"])
		{
			for (const auto& [_, v] : Pairs("scripts/monster.lua:1616", T(R["monster_list"])))
				if (v["info"] == info)
				{
					Value new_mon;
					for (;;)
					{
						new_mon = KeyByProbs(c, T(Get(LEVEL, "global_pal")));
						if (new_mon == mon || MONSTERS[new_mon]["liquid_only"] ||
							(theme_prefs && theme_prefs[new_mon] && theme_prefs[new_mon] == Value(0)))
							continue;
						break;
					}
					mon = new_mon;
					info = Need(MONSTERS[mon]);
					T(v)->Set("info", info);
					break;
				}
		}

		if (R["is_outdoor"] == B(true) && info["indoor_only"])
			for (const auto& [_, v] : Pairs("scripts/monster.lua:1638", T(R["monster_list"])))
				if (v["info"] == info)
				{
					Table* outdoor_mon_list = c.New();
					for (const auto& [k, _2] : Pairs("scripts/monster.lua:1641", T(Get(LEVEL, "global_pal"))))
						if (!MONSTERS[k]["indoor_only"] && pref_ok(k)) outdoor_mon_list->Insert(k);
					if (!Empty(outdoor_mon_list))
					{
						mon = Pick(c, outdoor_mon_list);
						info = Need(MONSTERS[mon]);
						T(v)->Set("info", info);
					}
					break;
				}

		bool deaf;
		Value focus;
		if (mode) deaf = false;
		else if (spot["ambush"] || info["boss_type"] || R["is_hallway"])
		{
			deaf = Odds(c, 95);
			focus = spot["ambush"];
		}
		else if (R["is_cave"] || info["float"])
			deaf = Odds(c, 65);
		else
			deaf = Odds(c, 35);
		if (!focus) focus = R["entry_coord"];

		double angle;
		if ((mode || R["is_hallway"]) && spot["angle"]) angle = N(spot["angle"]);
		else angle = monster_angle(spot, x, y, focus);

		const double skill = calc_min_skill(all_skills);
		Table* props = c.New();
		props->Set("angle", angle);
		if (PARAM["use_spawnflags"]) throw NotPorted("spawnflags (Quake)");
		const Value DOOM_FLAGS = c.Global("DOOM_FLAGS");
		double flags = N(DOOM_FLAGS["HARD"]);
		if (deaf) flags = flags + N(DOOM_FLAGS["DEAF"]);
		if (skill <= 1) flags = flags + N(DOOM_FLAGS["EASY"]);
		if (skill <= 2) flags = flags + N(DOOM_FLAGS["MEDIUM"]);
		props->Set("flags", flags);
		LEVEL->Set("mon_count", N(Get(LEVEL, "mon_count")) + 1);
		Trans_entity(c, mon, x, y, z, props);
	};

	auto mon_fits = [&](const Value& mon, const Value& spot, const Value& fat) -> double {
		const Value info = Or(MONSTERS[mon], GAME["ENTITIES"][mon]);
		double rr = N(info["r"]);
		if (fat)
		{
			if (N(fat) == 1 && N(info["health"]) < 2000) rr = N(info["r"]) < 48 ? N(info["r"]) * 2 : N(info["r"]) * 1.5;
			else if (N(fat) > 1) rr = 64 * N(fat);
		}
		if (N(info["h"]) >= N(spot["z2"]) - N(spot["z1"])) return 0;
		const double w = Int((N(spot["x2"]) - N(spot["x1"])) / rr / 2);
		const double h = Int((N(spot["y2"]) - N(spot["y1"])) / rr / 2);
		return w * h;
	};

	auto place_in_spot = [&](const Value& mon, const Value& spot, bool all_skills) {
		const auto [x, y] = BoxMid(N(spot["x1"]), N(spot["y1"]), N(spot["x2"]), N(spot["y2"]));
		const double z = N(spot["z1"]);
		place_monster(mon, spot, x, y, z, all_skills, {});
		if (!Get(LEVEL, "has_depot_thing") && GAME["ENTITIES"]["depot_ref"])
		{
			Trans_entity(c, "depot_ref", x, y, z + 1, {});
			LEVEL->Set("has_depot_thing", B(true));
		}
	};

	auto place_decor_in_spot = [&](const Value& ent_name, const Value& spot) {
		if (!GAME["ENTITIES"][ent_name]) throw std::runtime_error("Unknown decoration: " + ToString(ent_name));
		const auto [x, y] = BoxMid(N(spot["x1"]), N(spot["y1"]), N(spot["x2"]), N(spot["y2"]));
		Trans_entity(c, ent_name, x, y, N(spot["z1"]), c.New());
	};

	auto spot_compare = [](const Value& A, const Value& Bv) {
		if (!(A["find_score"] == Bv["find_score"])) return N(A["find_score"]) > N(Bv["find_score"]);
		return N(A["find_cost"]) < N(Bv["find_cost"]);
	};

	auto grab_monster_spot = [&](const Value& mon, const Value& near_to, Table* reqs) -> Value {
		double total = 0;
		for (const auto& [_, spot] : Pairs("scripts/monster.lua:1823", T(R["mon_spots"])))
		{
			Table* sp = T(spot);
			const double fit_num = mon_fits(mon, spot, reqs->Get("fatness"));
			if (fit_num <= 0)
			{
				sp->Set("find_score", -1);
				sp->Set("find_cost", 9e9);
				continue;
			}
			total = total + 1;
			double score = 0;
			if (reqs->Get("ambush"))
			{
				const double am = N(reqs->Get("ambush"));
				if (am < 0 && !spot["ambush"]) score = score + 2;
				if (am > 0 && spot["ambush"]) score = score + 2;
			}
			if (reqs->Get("central"))
			{
				const double ce = N(reqs->Get("central"));
				if (ce < 0 && spot["central_dist"] && N(spot["central_dist"]) < 0.3) score = score + 1;
				if (ce > 0 && spot["central_dist"] && N(spot["central_dist"]) > 0.3) score = score + 1;
			}
			sp->Set("find_score", score);
			if (near_to) sp->Set("find_cost", Monster_dist_between_spots(spot, near_to) / 16);
			else
			{
				sp->Set("find_cost", 0);
				if (reqs->Get("baddie_far") && R["entry_coord"] && R["baddie_dists"][mon]) throw NotPorted("baddie_far with entry_coord");
			}
			sp->Set("find_cost", N(sp->Get("find_cost")) + c.Random());
		}
		if (total == 0) return {};
		const Value spot = PickBest(T(R["mon_spots"]), spot_compare, true);
		if (!near_to) r->Set("last_spot_section", spot["section"]);
		return spot;
	};

	auto try_add_mon_group = [&](const Value& mon, double count, bool all_skills) -> double {
		const Value info = MONSTERS[mon];
		double actual = 0;
		Value last_spot;
		Table* reqs = c.New();
		if (Is(info["attack"], "melee")) reqs->Set("central", 1);
		if (info["float"]) reqs->Set("central", -1);
		if (Odds(c, N(R["sneakiness"])) || info["nasty"]) reqs->Set("ambush", 1);
		else reqs->Set("ambush", -1);
		if (Odds(c, N(R["baddie_far_prob"]))) reqs->Set("baddie_far", 1);
		for (double i = 1; i <= count; ++i)
		{
			const Value spot = grab_monster_spot(mon, last_spot, reqs);
			if (!spot) break;
			place_in_spot(mon, spot, all_skills);
			last_spot = spot;
			actual = actual + 1;
		}
		return actual;
	};

	auto try_add_decor_group = [&](const Value& ent_tab, double count) {
		Table* reqs = c.New();
		Value last_spot;
		for (double i = 1; i <= count; ++i)
		{
			const Value ent_name = KeyByProbs(c, T(ent_tab));
			const Value spot = grab_monster_spot(ent_name, last_spot, reqs);
			if (!spot) break;
			place_decor_in_spot(ent_name, spot);
			last_spot = spot;
		}
	};

	auto how_many_dudes = [&](Table* palette, double want_total) -> Table* {
		Table* densities = c.New();
		densities->Set("NONE", 0.3);
		double total_density = 0.3;
		for (const auto& [mon, _] : Pairs("scripts/monster.lua:1957", palette))
		{
			densities->Set(mon, density_for_mon(mon));
			total_density = total_density + N(densities->Get(mon));
		}
		Tostr(c, Value(densities), 1); // gui.debugf argument
		Table* wants = c.New();
		double total = 0;
		for (const auto& [mon, d] : Pairs("scripts/monster.lua:1969", densities))
			if (!Is(mon, "NONE"))
			{
				const double num = want_total * N(d) / total_density;
				wants->Set(mon, RandInt(c, num));
				total = total + N(wants->Get(mon));
			}
		if (total == 0 && !R["is_secret"])
		{
			Table* keys = Keys(c, wants);
			for (size_t i = 1; i <= keys->Length(); ++i)
				if (wants->Get(keys->Get(double(i))) == Value(0)) wants->Set(keys->Get(double(i)), 1);
		}
		Tostr(c, Value(wants)); // gui.debugf argument
		return wants;
	};

	auto calc_baddie_dists = [&](Table* palette) {
		Table* dists = c.New();
		r->Set("baddie_dists", dists);
		if (!R["furthest_dist"]) return;
		throw NotPorted("calc_baddie_dists with furthest_dist");
	};

	auto calc_horde_size = [&](const Value& info) -> double {
		if (info["nasty"]) return 1;
		if (R["is_hallway"]) return N(Sel(c, 50, 1, 2));
		if (N(info["health"]) <= 100) return double(IndexByProbs(c, std::vector<double>{ 90, 30, 10, 2 }));
		if (N(info["health"]) <= 500 && Odds(c, 30)) return 2;
		return 1;
	};

	auto fill_sized_monsters = [&](Table* wants, double r_min, double r_max) {
		r->Set("mon_spots", Monster_split_spots(c, R["mon_spots"], r_max * 2));
		if (r_max < 100) mark_ambush_spots();
		Table* want2 = c.New();
		for (const auto& [mon, qty] : Pairs("scripts/monster.lua:2059", wants))
			if (N(qty) > 0)
			{
				const double rr = N(MONSTERS[mon]["r"]);
				if (r_min < rr && rr <= r_max) want2->Set(mon, qty);
			}
		while (!Empty(want2) && !Empty(T(R["mon_spots"])))
		{
			const Value mon = KeyByProbs(c, want2);
			const Value info = MONSTERS[mon];
			double horde = calc_horde_size(info);
			horde = std::min(horde, N(want2->Get(mon)));
			const double actual = try_add_mon_group(mon, horde, false);
			if (actual > 0 && actual < N(want2->Get(mon))) want2->Set(mon, N(want2->Get(mon)) - actual);
			else
			{
				want2->Set(mon, {});
				wants->Set(mon, {});
			}
		}
	};

	auto fill_monster_map = [&](Table* palette) {
		const double qty = calc_quantity();
		const double tally = 3 * (1 + std::pow(fodder_tally, 0.7));
		const double want_total = Int(tally * qty / 100 + c.Random());
		c.SetGlobal("want_total", want_total); // v20: global
		Table* wants = how_many_dudes(palette, want_total);
		calc_baddie_dists(palette);
		fill_sized_monsters(wants, 64, 128);
		fill_sized_monsters(wants, 32, 64);
		fill_sized_monsters(wants, 0, 32);
	};

	auto cage_palette = [&](const char* what, double num_kinds, Table* room_pal) -> Table* {
		Table* list = c.New();
		for (const auto& [mon, info] : Pairs("scripts/monster.lua:2129", T(MONSTERS)))
		{
			double prob = prob_for_mon(mon, what);
			if (std::string_view(what) == "cage") prob = prob * N(Or(info["cage_factor"], 1));
			if (std::string_view(what) == "trap") prob = prob * N(Or(info["trap_factor"], 1));
			if (room_pal->Get(mon)) prob = prob / 10;
			if (MONSTERS[mon]["skip_prob"])
				if (Odds(c, N(MONSTERS[mon]["skip_prob"]))) prob = 0;
			if (prob > 0) list->Set(mon, prob);
		}
		Table* palette = c.New();
		bool has_small = false;
		for (double i = 1; i <= num_kinds; ++i)
		{
			if (Empty(list)) break;
			const Value mon = KeyByProbs(c, list);
			palette->Set(mon, list->Get(mon));
			list->Set(mon, {});
			if (!is_big(mon)) has_small = true;
		}
		if (!has_small)
			while (!Empty(list))
			{
				const Value mon = KeyByProbs(c, list);
				if (!is_big(mon))
				{
					palette->Set(mon, N(list->Get(mon)) / 50);
					break;
				}
				list->Set(mon, {});
			}
		return palette;
	};

	auto fill_cage_area = [&](const Value& mon, const Value& what, const Value& spot) {
		const Value info = Need(MONSTERS[mon]);
		double w = N(spot["x2"]) - N(spot["x1"]), h = N(spot["y2"]) - N(spot["y1"]);
		w = Int(w / N(info["r"]) / 2);
		h = Int(h / N(info["r"]) / 2);
		if (!(w >= 1 && h >= 1)) throw std::runtime_error("assertion failed: w >= 1 and h >= 1");
		const double total = w * h;
		Table* list = c.New();
		for (double mx = 1; mx <= w; ++mx)
			for (double my = 1; my <= h; ++my)
			{
				Table* loc = c.New();
				loc->Set("x", N(spot["x1"]) + N(info["r"]) * 2 * (mx - 0.5));
				loc->Set("y", N(spot["y1"]) + N(info["r"]) * 2 * (my - 0.5));
				loc->Set("z", spot["z1"]);
				list->Insert(loc);
			}
		Shuffle(c, list);
		const double qty = calc_quantity() + 30;
		const double f = c.Random();
		double want = total * qty / 250 + f * f * 0;
		if (spot["use_factor"]) want = want * N(spot["use_factor"]);

		// handle_minimum
		const double spot_total = double(list->Length());
		const Value choice = Is(what, "cage") ? OB_CONFIG["cage_qty"] : Is(what, "trap") ? OB_CONFIG["trap_qty"] : Value{};
		double min_val = 1;
		if (Is(choice, "weaker")) min_val = 0;
		else if (Is(choice, "easier")) min_val = Odds(c, 50) ? 0 : 1;
		else if (Is(choice, "default")) min_val = 1;
		else if (Is(choice, "crazy")) min_val = spot_total;
		else
		{
			const std::string ch = ToString(choice);
			const double t = ch == "tricky" ? 0.15 : ch == "treacherous" ? 0.25 : ch == "dangerous" ? 0.50 : ch == "deadly" ? 0.66 : ch == "lethal" ? 0.85 : -1;
			if (t < 0) throw std::runtime_error("attempt to perform arithmetic on a nil value (cage quantity)");
			min_val = Int(min_val + spot_total * t);
		}

		want = Clamp(min_val, RandInt(c, want), total);
		for (double i = 1; i <= want; ++i)
		{
			const Value loc = list->Get(i);
			place_monster(mon, spot, N(loc["x"]), N(loc["y"]), N(loc["z"]), i == 1, what);
		}
	};

	auto fill_a_cage = [&](const Value& cage, Table* palette) {
		const Value what = Need(cage["kind"]);
		Tostr(c, Value(palette)); // gui.debugf argument
		for (const auto& [_, spot] : Pairs("scripts/monster.lua:2299", T(cage["mon_spots"])))
		{
			Table* pal2 = c.New();
			for (const auto& [mon, prob] : Pairs("scripts/monster.lua:2186", palette))
				if (mon_fits(mon, spot, {}) > 0) pal2->Set(mon, prob);
			if (Empty(pal2)) continue;
			const Value mon = KeyByProbs(c, pal2);
			fill_cage_area(mon, what, spot);
		}
	};

	auto add_bosses = [&]() {
		const Value bf = R["boss_fight"];
		if (!bf) return;
		Table* reqs = c.New();
		for (double i = 1; i <= N(bf["count"]); ++i)
		{
			Value mon = bf["mon"];
			Value spot = grab_monster_spot(mon, R["guard_chunk"], reqs);
			if (!spot)
			{
				if (Is(bf["boss_type"], "tough") && i > 1) break;
				mon = MONSTERS[mon]["boss_replacement"];
				if (mon)
				{
					const Value info = MONSTERS[mon];
					if (!info || N(Or(info["prob"], 0)) == 0) mon = {};
				}
				if (mon)
				{
					c.Print("Warning: Using replacement boss: " + ToString(bf["mon"]) + " --> " + ToString(mon) + "\n");
					spot = grab_monster_spot(mon, R["guard_chunk"], reqs);
				}
			}
			if (!spot)
			{
				c.Print("WARNING!! Cannot place boss monster: \n" + ToString(bf["mon"]) + "\n");
				break;
			}
			place_in_spot(mon, spot, i <= 2);
		}
	};

	auto add_monsters = [&]() {
		const double mon_strength = Num(PARAM["float_strength"]);
		if (Odds(c, 40) || mon_strength == 12) r->Set("no_replacement", B(true));
		Table* palette = mon_strength == 12 ? crazy_palette() : room_palette();
		fill_monster_map(palette);
		Table* cage_pal = cage_palette("cage", 2, palette);
		Table* trap_pal = cage_palette("trap", 3, palette);
		for (const auto& [_, cage] : Pairs("scripts/monster.lua:2425", T(R["cages"])))
		{
			T(cage)->Set("kind", "cage");
			fill_a_cage(cage, cage_pal);
		}
		for (const auto& [_, trap] : Pairs("scripts/monster.lua:2431", T(R["traps"])))
		{
			T(trap)->Set("kind", "trap");
			fill_a_cage(trap, trap_pal);
		}
	};

	auto add_decor = [&](const Value& tab, double room_prob, double each_prob, double base_qty, std::vector<double> group_probs) {
		if (!Odds(c, room_prob)) return;
		double qty = base_qty;
		if (Odds(c, 10)) qty = qty * 2;
		if (Odds(c, 10)) qty = qty / 2;
		const double tally = (1 + std::pow(fodder_tally, 0.7)) * qty / 100;
		const double want_num = RandInt(c, tally);
		for (double i = 1; i <= want_num; ++i)
			if (Odds(c, each_prob))
			{
				const double group_size = double(IndexByProbs(c, group_probs));
				try_add_decor_group(tab, group_size);
			}
	};

	// prepare_room
	r->Set("monster_list", c.New());
	r->Set("firepower", Player_firepower(c, LEVEL));
	categorize_room_size();
	r->Set("sneakiness", Sel(c, 30, 95, 25));
	r->Set("baddie_far_prob", Pick(c, c.List({ 20, 40, 60, 80 })));
	if (Odds(c, 2)) r->Set("force_mon_angle", Irange(c, 0, 7) * 45);
	r->Set("random_face_prob", Sel(c, 20, 90, 10));

	fodder_tally = tally_spots(R["mon_spots"], "scripts/monster.lua:1121");
	// cage_tally (unused)
	for (const auto& [_, cage] : Pairs("scripts/monster.lua:1137", T(R["cages"]))) tally_spots(cage["mon_spots"], "scripts/monster.lua:1121");

	// should_add_monsters
	bool add_mons = true;
	if (PARAM["float_mons"] == Value(0)) add_mons = false;
	else if (R["is_secret"] && Is(OB_CONFIG["secret_monsters"], "no")) add_mons = false;
	else if (R["is_start"] && PARAM["bool_quiet_start"] == Value(1) && !boss_gen) add_mons = false;
	if (add_mons)
	{
		add_bosses();
		add_monsters();
	}
	if (!R["is_secret"])
	{
		if (THEME["barrels"])
			add_decor(THEME["barrels"], StyleSel(STYLE, "barrels", 0, 25, 50, 75), StyleSel(STYLE, "barrels", 0, 10, 30, 80), 15, { 20, 40, 20, 5, 1 });
		if (THEME["passable_decor"]) add_decor(THEME["passable_decor"], 80, 25, 24, { 64, 8, 1 });
	}
}

}
