// SPDX-License-Identifier: GPL-3.0-or-later
// Port of Obsidian v20 (cdb1b64d) scripts/layout.lua:23-740 (distances,
// important spots, hub gates) and room.lua:562 (add_exclusion).
// Copyright (C) 2006-2017 Andrew Apted, 2018-2022 MsrSgtShooterPerson and the
// Obsidian team. GPL-2.0-or-later, used under the GPLv3 option.
#include "v20_room.h"

#include "v20_connect.h"
#include "v20_geom.h"
#include "v20_seed.h"

#include <cmath>

namespace BloomProc::Obsidian::V20
{
using namespace Lua;

// room.lua:562
void Room_add_exclusion(Context& c, Table* R, const Value& kind, double x1, double y1, double r, const Value& x2v, const Value& y2v)
{
	const double x2 = x2v ? N(x2v) : x1;
	const double y2 = y2v ? N(y2v) : y1;
	Table* area = c.New();
	area->Set("kind", kind);
	area->Set("x1", x1 - r);
	area->Set("y1", y1 - r);
	area->Set("x2", x2 + r);
	area->Set("y2", y2 + r);
	T(Get(R, "exclusions"))->Insert(area);
}

// layout.lua:23
void Layout_compute_dists(Context& c, Table* R, const Value& SEEDS)
{
	auto mark_chunk = [&](const Value& chunk) {
		for (double sx = N(chunk["sx1"]); sx <= N(chunk["sx2"]); ++sx)
			for (double sy = N(chunk["sy1"]); sy <= N(chunk["sy2"]); ++sy)
				T(SeedAt(SEEDS, sx, sy))->Set("sig_dist", 0);
	};

	auto init_sig_dists = [&]() {
		for (const auto& [_, S] : Pairs("scripts/layout.lua:48", T(Get(R, "seeds"))))
		{
			T(S)->Set("sig_dist", Value{});
			for (const int dir : Geom::ALL_DIRS) // layout.lua:51
			{
				const Value E = S["edge"][Value(dir)];
				if (E && E["conn"]) T(S)->Set("sig_dist", 0.7);
			}
		}
		for (const auto& [_, chunk] : Pairs("scripts/layout.lua:63", T(Get(R, "floor_chunks"))))
			if (Is(chunk["content"], "TELEPORTER") || chunk["is_bossy"]) mark_chunk(chunk);
		for (const auto& [_, chunk] : Pairs("scripts/layout.lua:69", T(Get(R, "closets"))))
			if (Is(chunk["content"], "TELEPORTER")) mark_chunk(chunk);
		for (const auto& [_, goal] : Pairs("scripts/layout.lua:76", T(Get(R, "goals"))))
			if (goal["chunk"]) mark_chunk(goal["chunk"]);
	};

	auto collect_fillable_seeds = [&]() {
		Table* list = c.New();
		for (const auto& [_, S] : Pairs("scripts/layout.lua:87", T(Get(R, "seeds"))))
		{
			if (S["sig_dist"]) continue;
			for (const int dir : Geom::ALL_DIRS) // layout.lua:90
			{
				const Value N_ = Seed_neighbor(c, T(S), dir, {}, SEEDS);
				if (N_ && N_["room"] == Value(R) && N_["sig_dist"])
				{
					list->Insert(S);
					break;
				}
			}
		}
		return list;
	};

	auto spread_sig_dists = [&]() {
		Table* list = collect_fillable_seeds();
		if (Empty(list)) return false;
		for (const auto& [_, S] : Pairs("scripts/layout.lua:112", list))
		{
			for (const int dir : Geom::ALL_DIRS) // layout.lua:113
			{
				const Value N_ = Seed_neighbor(c, T(S), dir, {}, SEEDS);
				if (N_ && N_["room"] == Value(R) && N_["sig_dist"])
					T(S)->Set("sig_dist", std::min(N(N_["sig_dist"]) + 1, N(Or(S["sig_dist"], 999))));
			}
			if (!S["sig_dist"]) throw std::runtime_error("assertion failed: S.sig_dist");
		}
		return true;
	};

	auto visit_chunks = [&](const Value& list) {
		for (const auto& [_, chunk] : Pairs("scripts/layout.lua:153", T(list)))
		{
			double sum = 0, total = 0;
			for (double sx = N(chunk["sx1"]); sx <= N(chunk["sx2"]); ++sx)
				for (double sy = N(chunk["sy1"]); sy <= N(chunk["sy2"]); ++sy)
				{
					const Value dist = SeedAt(SEEDS, sx, sy)["sig_dist"];
					if (dist)
					{
						sum = sum + N(dist);
						total = total + 1;
					}
				}
			if (total > 0) T(chunk)->Set("sig_dist", sum / total);
		}
	};

	init_sig_dists();
	for (int loop = 1; loop <= 999; ++loop)
		if (!spread_sig_dists()) break;
	visit_chunks(Get(R, "floor_chunks"));
	visit_chunks(Get(R, "closets"));
}

// layout.lua:219
Value Layout_spot_for_wotsit(Context& c, Table* LEVEL, Table* R, const Value& kind, const Value& SEEDS)
{
	const Value PARAM = c.Global("PARAM");

	auto eval_spot = [&](const Value& chunk) -> double {
		if (chunk["content"]) return -1;

		if (Get(LEVEL, "is_procedural_gotcha") == B(true) && PARAM["bool_boss_gen"] == Value(1))
		{
			if (Is(chunk["kind"], "closet")) return -1;
			if (Is(kind, "WEAPON") && Is(PARAM["boss_gen_weap"], "close"))
				for (const auto& [_, goal] : Pairs("scripts/layout.lua:237", T(Get(R, "goals"))))
				{
					if (goal["chunk"] && Is(goal["kind"], "START"))
					{
						const double dx = N(chunk["mx"]) - N(goal["chunk"]["mx"]);
						const double dy = N(chunk["my"]) - N(goal["chunk"]["my"]);
						if (std::sqrt(dx * dx + dy * dy) > 726) return -1;
					}
				}
		}

		if (chunk["area"] && chunk["area"]["is_road"]) return -1;
		if (Is(kind, "LOCAL_SWITCH") && !Is(chunk["kind"], "closet")) return -1;
		if (Is(kind, "START") && Get(R, "player_set") && Is(chunk["kind"], "closet")) return -1;

		// handle symmetrical room
		if (chunk["peer"] && chunk["peer"]["content"] == kind) return 700 + c.Random();

		if (Is(chunk["kind"], "floor") && Chunk_is_must_walk(T(chunk), SEEDS)) return 1.0 + c.Random();
		if (chunk["is_bossy"]) return 2.0 + c.Random();

		double score = N(Or(chunk["sig_dist"], 0)) * 10 + 10;
		score = score + std::pow(c.Random(), 2);

		if (Is(kind, "EXIT") && Is(chunk["prefer_usage"], "exit")) score = score + 200;
		if ((Is(kind, "START") || Is(kind, "TELEPORTER")) && Is(chunk["prefer_usage"], "start")) score = score + 200;
		if (Is(kind, "SECRET_EXIT") && Is(chunk["kind"], "closet")) score = score + 600;
		if (Is(chunk["kind"], "closet")) score = score + 22;
		if (N(chunk["sw"]) >= 2 || N(chunk["sh"]) >= 2) score = score + 9;
		if (chunk["is_straddler"] && (Is(kind, "EXIT") || Is(kind, "START") || Is(kind, "KEY") || Is(kind, "SWITCH")))
			score = score + 41;
		if (chunk["prefer_usage"] && chunk["prefer_usage"] == kind) score = score * 2;
		return score;
	};

	Layout_compute_dists(c, R, SEEDS);

	Value best;
	double best_score = 0;
	for (const auto& [_, chunk] : Pairs("scripts/layout.lua:341", T(Get(R, "floor_chunks"))))
	{
		const double score = eval_spot(chunk);
		if (score > best_score) { best = chunk; best_score = score; }
	}
	for (const auto& [_, chunk] : Pairs("scripts/layout.lua:351", T(Get(R, "closets"))))
	{
		const double score = eval_spot(chunk);
		if (score > best_score) { best = chunk; best_score = score; }
	}

	if (best)
	{
		T(best)->Set("content", kind);
		if (Is(best["kind"], "floor")) T(best["area"])->Set("podium_h", 24);
		if (Is(best["kind"], "closet"))
			for (const auto& [_, E] : Pairs("scripts/layout.lua:374", T(best["edges"]))) Edge_mark_walk(c, T(E), SEEDS);
		return best;
	}
	return {};
}

// layout.lua:390
void Layout_place_importants(Context& c, Table* LEVEL, Table* R, int imp_pass, const Value& SEEDS)
{
	const Value PARAM = c.Global("PARAM"), GAME = c.Global("GAME");

	auto point_in_front_of_closet = [&](const Value& chunk, double r) -> std::pair<double, double> {
		const double mx = N(chunk["mx"]), my = N(chunk["my"]);
		const Value dir = chunk["from_dir"];
		if (dir == Value(2)) return { mx, N(chunk["y1"]) - r };
		if (dir == Value(8)) return { mx, N(chunk["y2"]) + r };
		if (dir == Value(4)) return { N(chunk["x1"]) - r, my };
		if (dir == Value(6)) return { N(chunk["x2"]) + r, my };
		throw std::runtime_error("point_in_front_of_closet : unknown dir");
	};

	auto add_goal = [&](const Value& goal) {
		const Value chunk = Layout_spot_for_wotsit(c, LEVEL, R, goal["kind"], SEEDS);
		if (!chunk)
		{
			c.Print(NumberText(N(Get(R, "id"))) + ": " + Tostr(c, R) + "\n");
			throw std::runtime_error("No spot in room for " + ToString(goal["kind"]) + " in ROOM_" + NumberText(N(Get(R, "id"))));
		}
		T(chunk)->Set("content_item", goal["item"]);
		T(chunk)->Set("goal", goal);
		T(goal)->Set("chunk", chunk);
		if (!Is(goal["kind"], "START")) R->Set("guard_chunk", chunk);

		if (Is(goal["kind"], "START"))
		{
			double mx = N(chunk["mx"]), my = N(chunk["my"]);
			if (Is(chunk["kind"], "closet")) std::tie(mx, my) = point_in_front_of_closet(chunk, 96);
			if (Get(LEVEL, "is_procedural_gotcha") && PARAM["bool_boss_gen"] == Value(1))
				Room_add_exclusion(c, R, "keep_empty", mx, my, 100, {}, {});
			else
				Room_add_exclusion(c, R, "keep_empty", mx, my, 640, {}, {});
			Room_add_exclusion(c, R, "non_facing", mx, my, 1280, {}, {});
		}
	};

	auto add_teleporter = [&](const Value& conn) {
		const Value chunk = Layout_spot_for_wotsit(c, LEVEL, R, "TELEPORTER", SEEDS);
		if (!chunk)
		{
			c.Print("Ouch oof owiee b0rkity b0rk:\n");
			c.Print(NumberText(N(Get(R, "id"))) + ": " + Tostr(c, R) + "\n");
			throw std::runtime_error("No spot in room for teleporter!");
		}
		T(chunk)->Set("conn", conn);
		double mx = N(chunk["mx"]), my = N(chunk["my"]);
		if (Is(chunk["kind"], "closet")) std::tie(mx, my) = point_in_front_of_closet(chunk, 96);
		Room_add_exclusion(c, R, "keep_empty", mx, my, 192, {}, {});
		Room_add_exclusion(c, R, "non_facing", mx, my, 384, {}, {});
	};

	// v20: "R.guard_chunk = spot" assigns the undefined global 'spot' (nil)
	auto add_weapon = [&](const Value& weapon) {
		const Value chunk = Layout_spot_for_wotsit(c, LEVEL, R, "WEAPON", SEEDS);
		if (!chunk)
		{
			T(Get(LEVEL, "unplaced_weapons"))->Insert(weapon);
			return;
		}
		T(chunk)->Set("content_item", weapon);
	};

	auto add_item = [&](const Value& item) {
		const Value chunk = Layout_spot_for_wotsit(c, LEVEL, R, "ITEM", SEEDS);
		if (!chunk)
		{
			c.Print("WARNING: unable to place nice item: " + ToString(item) + "\n");
			return;
		}
		T(chunk)->Set("content_item", item);
	};

	auto rank_for_weapon = [&](const Value& name) {
		const Value info = GAME["WEAPONS"][name];
		if (!info) throw std::runtime_error("assertion failed: GAME.WEAPONS[name]");
		return N(info["level"]) * 1000 + N(info["damage"]) * N(info["rate"]) + N(info["pref"]) / 100;
	};

	if (imp_pass == 1)
	{
		for (const auto& [_, tel] : Pairs("scripts/layout.lua:532", T(Get(R, "teleporters")))) add_teleporter(tel);
		for (const auto& [_, goal] : Pairs("scripts/layout.lua:536", T(Get(R, "goals")))) add_goal(goal);
	}
	else if (imp_pass == 2)
	{
		if (!Empty(T(Get(LEVEL, "unplaced_weapons"))))
		{
			Append(T(Get(R, "weapons")), T(Get(LEVEL, "unplaced_weapons")));
			LEVEL->Set("unplaced_weapons", c.New());
		}
		LuaSort(T(Get(R, "weapons")), [&](const Value& A, const Value& B) { return rank_for_weapon(A) > rank_for_weapon(B); });
		for (const auto& [_, name] : Pairs("scripts/layout.lua:549", T(Get(R, "weapons")))) add_weapon(name);
		for (const auto& [_, name] : Pairs("scripts/layout.lua:553", T(Get(R, "items")))) add_item(name);
	}
	else throw std::runtime_error("bad imp_pass");
}

// layout.lua:564
void Layout_place_hub_gates(Context& c, Table* LEVEL, const Value& SEEDS)
{
	auto num_free_chunks = [&](const Value& list) {
		double count = 0;
		for (const auto& [_, chunk] : Pairs("scripts/layout.lua:570", T(list)))
			if (chunk["content"].IsNil() || Is(chunk["content"], "DECORATION")) count = count + 1;
		return count;
	};

	auto eval_closet_room = [&](const Value& R) -> double {
		const double free_spots = num_free_chunks(R["closets"]);
		if (free_spots == 0) return -1;
		double score = 0;
		if (R["is_secret"]) score = 300;
		else if (!(R["is_start"] || R["is_exit"])) score = 200;
		if (N(R["lev_along"]) > 0.7) score = score + 50;
		else if (N(R["lev_along"]) > 0.4) score = score + 20;
		score = score + Clamp(1, free_spots, 7);
		return score + c.Random() * 0.5;
	};

	auto eval_free_standing_room = [&](const Value& R) -> double {
		const double free_spots = num_free_chunks(R["floor_chunks"]);
		if (free_spots == 0) return -1;
		double score = 0;
		if (R["is_secret"]) score = 300;
		else if (!(R["is_start"] || R["is_exit"])) score = 200;
		else if (T(R["goals"])->Length() == 0) score = 100;
		double need_spots = double(T(R["goals"])->Length()) + double(T(R["teleporters"])->Length());
		if (R["is_start"]) need_spots = need_spots + 1;
		if (free_spots > need_spots) score = score + 50;
		if (N(R["lev_along"]) > 0.7) score = score + 20;
		else if (N(R["lev_along"]) > 0.4) score = score + 10;
		score = score + Clamp(1, free_spots, 7);
		return score + c.Random() * 0.5;
	};

	auto make_secret_exit = [&](const Value& R) {
		c.Print("Secret Exit: " + R["name"].AsString() + " (in a closet)\n");
		const Value chunk = Layout_spot_for_wotsit(c, LEVEL, T(R), "SECRET_EXIT", SEEDS);
		T(chunk)->Set("content", "SECRET_EXIT");
		T(chunk)->Set("is_secret", B(true));
	};

	auto pick_best = [&](const char* site, auto eval) -> Value {
		Value best_R;
		double best_score = 0;
		for (const auto& [_, R] : Pairs(site, T(Get(LEVEL, "rooms"))))
		{
			const double score = eval(R);
			if (score > best_score) { best_R = R; best_score = score; }
		}
		return best_R;
	};

	if (Get(LEVEL, "need_secret_exit"))
	{
		const Value R = pick_best("scripts/layout.lua:666", eval_closet_room);
		if (R) make_secret_exit(R);
		else
		{
			const Value R2 = pick_best("scripts/layout.lua:688", eval_free_standing_room);
			if (!R2) c.Print("WARNING: could not add a secret exit to the map!\n");
			else make_secret_exit(R2);
		}
	}
}

// layout.lua:718
void Layout_place_all_importants(Context& c, Table* LEVEL, const Value& SEEDS)
{
	Layout_place_hub_gates(c, LEVEL, SEEDS);
	for (const auto& [_, R] : Pairs("scripts/layout.lua:724", T(Get(LEVEL, "rooms"))))
		if (!R["is_hallway"]) Layout_place_importants(c, LEVEL, T(R), 1, SEEDS);
	for (const auto& [_, R] : Pairs("scripts/layout.lua:730", T(Get(LEVEL, "rooms"))))
		if (!R["is_hallway"]) Layout_place_importants(c, LEVEL, T(R), 2, SEEDS);
	for (const auto& [_, weapon] : Pairs("scripts/layout.lua:737", T(Get(LEVEL, "unplaced_weapons"))))
		c.Print("WARNING: unable to place weapon: " + ToString(weapon) + "!\n");
}
}
