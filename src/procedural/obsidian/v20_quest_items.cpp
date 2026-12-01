// SPDX-License-Identifier: GPL-3.0-or-later
// Port of Obsidian v20 (cdb1b64d) scripts/quest.lua:1877-2717
// (Quest_add_weapons, Quest_nice_items). Copyright (C) 2006-2017 Andrew
// Apted, 2018-2022 MsrSgtShooterPerson and the Obsidian team.
// GPL-2.0-or-later, used under the GPLv3 option.
#include "v20_quest.h"

#include <cmath>

namespace BloomProc::Obsidian::V20
{
using namespace Lua;

// quest.lua:1877
void Quest_add_weapons(Context& c, Table* LEVEL)
{
	const Value GAME = c.Global("GAME");

	auto should_swap = [&](Value R1, Value R2, Value name1, Value name2) {
		if (R1 == R2) return false;
		if (N(R1["lev_along"]) > N(R2["lev_along"]))
		{
			std::swap(R1, R2);
			std::swap(name1, name2);
		}
		const Value info1 = GAME["WEAPONS"][name1];
		const Value info2 = GAME["WEAPONS"][name2];
		if (!info1 || !info2) throw std::runtime_error("assertion failed: GAME.WEAPONS[name]");
		if (info1["ammo"] != info2["ammo"]) return false;
		const double lev1 = N(Or(info1["level"], 1)), lev2 = N(Or(info2["level"], 1));
		if (lev1 != lev2) return lev1 > lev2;
		const double fp1 = N(info1["rate"]) * N(info1["damage"]);
		const double fp2 = N(info2["rate"]) * N(info2["damage"]);
		return fp1 > fp2;
	};

	auto reorder_weapons = [&](Table* room_list) {
		for (size_t idx1 = 1; idx1 <= room_list->Length(); ++idx1)
			for (size_t idx2 = idx1 + 1; idx2 <= room_list->Length(); ++idx2)
			{
				const Value R1 = room_list->Get(double(idx1)), R2 = room_list->Get(double(idx2));
				Table* w1s = T(R1["weapons"]);
				Table* w2s = T(R2["weapons"]);
				for (size_t w1 = 1; w1 <= w1s->Length(); ++w1)
					for (size_t w2 = 1; w2 <= w2s->Length(); ++w2)
					{
						const Value name1 = w1s->Get(double(w1)), name2 = w2s->Get(double(w2));
						if (should_swap(R1, R2, name1, name2))
						{
							w1s->Set(double(w1), name2);
							w2s->Set(double(w2), name1);
						}
					}
			}
	};

	auto do_start_weapons = [&](const Value& R) {
		if (!R) return;
		T(R)->Set("weapons", Copy(c, Get(LEVEL, "start_weapons")));
		T(R)->Set("used_chunks", N(R["used_chunks"]) + double(T(R["weapons"])->Length()));
	};

	auto eval_weapon_room = [&](const Value& R) -> double {
		if (R["is_hallway"]) return -200;
		if (R["is_secret"]) return -150;
		if (R["is_start"]) return -100;
		if (R["is_exit"]) return -50;
		if (T(R["weapons"])->Length() > 0) return -20;
		double score = Room_usable_chunks(T(R)) * 10 + 1;
		if (Room_total_conns(T(R), true) < 2) score = score + 45;
		if (T(R["goals"])->Length() == 0) score = score + 17;
		return score;
	};

	auto pick_room = [&](const Value& Z) -> Value {
		Table* list = Z ? T(Z["rooms"]) : T(Get(LEVEL, "rooms"));
		Value best_R;
		double best_score = 0;
		for (const auto& [_, R] : Pairs(Z ? "scripts/quest.lua:2005" : "scripts/quest.lua:2005", list))
		{
			double score = eval_weapon_room(R);
			if (Z && score < 0) continue;
			score = score + c.Random() * 4;
			if (!best_R || score > best_score)
			{
				best_R = R;
				best_score = score;
			}
		}
		return best_R;
	};

	auto do_other_weapons = [&]() {
		Table* list = T(Copy(c, Get(LEVEL, "other_weapons")));
		if (Empty(list)) return;
		Table* rooms = c.New();
		Table* zones = T(Get(LEVEL, "zones"));

		for (size_t idx = 2; idx <= zones->Length(); ++idx)
		{
			const Value R = pick_room(zones->Get(double(idx)));
			if (R)
			{
				T(R["weapons"])->Insert(list->Remove(1));
				rooms->Insert(R);
			}
			if (Empty(list)) break;
		}

		while (!Empty(list))
		{
			const Value weapon = list->Remove(1);
			const Value R = pick_room({});
			if (!R) throw std::runtime_error("assertion failed: R");
			T(R["weapons"])->Insert(weapon);
			rooms->Insert(R);
		}

		if (!Get(LEVEL, "alt_start")) rooms->Insert(1, Get(LEVEL, "start_room"));
		reorder_weapons(rooms);
	};

	auto do_the_secret_weapon = [&]() {
		Value best_R;
		double best_score = -1;
		for (const auto& [_, R] : Pairs("scripts/quest.lua:2076", T(Get(LEVEL, "rooms"))))
		{
			if (R["is_secret"] && !R["is_exit"] && !R["is_hallway"])
			{
				double score = Room_usable_chunks(T(R)) * 10;
				score = score + c.Random();
				if (score > best_score)
				{
					best_R = R;
					best_score = score;
				}
			}
		}
		if (best_R) T(best_R["weapons"])->Insert(Get(LEVEL, "secret_weapon"));
	};

	if (Is(c.Global("OB_CONFIG")["weapons"], "none")) return;

	do_start_weapons(Get(LEVEL, "start_room"));
	do_start_weapons(Get(LEVEL, "alt_start"));
	do_other_weapons();
	if (Get(LEVEL, "secret_weapon")) do_the_secret_weapon();

	// dump_weapons (debug output; its traversal remains)
	for (const auto& entry : Pairs("scripts/quest.lua:2097", T(Get(LEVEL, "rooms")))) (void)entry;
}

// quest.lua:2123
void Quest_nice_items(Context& c, Table* LEVEL)
{
	const Value GAME = c.Global("GAME"), OB_CONFIG = c.Global("OB_CONFIG"), PARAM = c.Global("PARAM");
	Table* STYLE = T(c.Global("STYLE"));

	double max_level = 0;
	Table* start_items = nullptr;
	Table* normal_items = nullptr;
	Table* closet_items = nullptr;
	Table* secret_items = nullptr;
	Table* storage_items = nullptr;

	Table* ALL_ITEMS = Merge(c, T(Copy(c, GAME["NICE_ITEMS"])), T(GAME["PICKUPS"]));

	auto pick_item = [&](Table* pal) -> Value {
		if (Empty(pal)) return {};
		const Value name = KeyByProbs(c, pal);
		const Value info = ALL_ITEMS->Get(name);
		if (!info) throw std::runtime_error("assertion failed: ALL_ITEMS[name]");
		if (info["once_only"])
		{
			start_items->Set(name, Value{});
			normal_items->Set(name, Value{});
			closet_items->Set(name, Value{});
			secret_items->Set(name, Value{});
		}
		return name;
	};

	auto pick_different_item = [&](Table* palette, Table* avoid_items) {
		Table* pal = T(Copy(c, palette));
		for (const auto& [_, name1] : Pairs("scripts/quest.lua:2173", avoid_items))
		{
			const Value info1 = ALL_ITEMS->Get(name1);
			if (!info1) throw std::runtime_error("assertion failed: ALL_ITEMS[name1]");
			for (const auto& [name2, val] : Pairs("scripts/quest.lua:2176", pal))
			{
				const Value info2 = ALL_ITEMS->Get(name2);
				if (!info2) throw std::runtime_error("assertion failed: ALL_ITEMS[name2]");
				if (info1["kind"] == info2["kind"]) pal->Set(name2, N(val) / 100);
			}
			pal->Set(name1, Value{});
		}
		return pick_item(pal);
	};

	auto secret_palette = [&](bool do_closet) {
		Table* pal = c.New();
		for (const auto& [name, info] : Pairs("scripts/quest.lua:2195", ALL_ITEMS))
		{
			if (N(Or(info["level"], 1)) > max_level) continue;
			const Value prob = do_closet ? info["closet_prob"] : info["secret_prob"];
			if (prob && N(prob) > 0) pal->Set(name, prob);
		}
		return pal;
	};

	auto normal_palette = [&]() {
		Table* pal = c.New();
		for (const auto& [name, info] : Pairs("scripts/quest.lua:2221", T(GAME["NICE_ITEMS"])))
		{
			if (N(Or(info["level"], 1)) > max_level) continue;
			const Value prob = info["add_prob"];
			if (prob && N(prob) > 0) pal->Set(name, info["add_prob"]);
		}
		return pal;
	};

	auto start_palette = [&]() {
		Table* pal = c.New();
		for (const auto& [name, info] : Pairs("scripts/quest.lua:2243", T(GAME["NICE_ITEMS"])))
		{
			if (N(Or(info["level"], 1)) > max_level) continue;
			if (Is(info["kind"], "powerup")) continue;
			const Value prob = Or(info["start_prob"], info["add_prob"]);
			if (prob && N(prob) > 0) pal->Set(name, prob);
		}
		return pal;
	};

	auto crazy_palette = [&]() {
		Table* pal = c.New();
		for (const auto& [name, info] : Pairs("scripts/quest.lua:2267", T(GAME["NICE_ITEMS"])))
		{
			if (!info["add_prob"]) continue;
			pal->Set(name, Or(info["crazy_prob"], 50));
		}
		return pal;
	};

	auto have_weapon_for_ammo = [&](const Value& ammo) {
		for (const auto& [name, info] : Pairs("scripts/quest.lua:2280", T(GAME["WEAPONS"])))
		{
			if (info["ammo"] != ammo) continue;
			// next(GAME.PLAYER_MODEL): v20 defines a single player model
			const auto models = T(GAME["PLAYER_MODEL"])->Pairs();
			if (models.empty() || !models.front().second) throw std::runtime_error("assertion failed: hmodel");
			const Value hmodel = models.front().second;
			if (hmodel["weapons"][name]) return true;
			if (HasElem(T(Get(LEVEL, "new_weapons")), name)) return true;
			if (Get(LEVEL, "secret_weapon") == name) return true;
			if (PARAM["bool_pistol_starts"] == Value(0) && c.Global("EPISODE")["seen_weapons"][name]) return true;
		}
		return false;
	};

	auto storage_palette = [&]() {
		Table* pal = c.New();
		for (const auto& [name, info] : Pairs("scripts/quest.lua:2307", ALL_ITEMS))
		{
			if (!info["storage_prob"]) continue;
			if (Is(info["kind"], "ammo") && !have_weapon_for_ammo(At(info["give"], 1)["ammo"])) continue;
			if (N(info["storage_prob"]) > 0) pal->Set(name, info["storage_prob"]);
		}
		return pal;
	};

	auto visit_secret_rooms = [&]() {
		Table* rooms = c.New();
		for (const auto& [_, R] : Pairs("scripts/quest.lua:2329", T(Get(LEVEL, "rooms"))))
			if (R["is_secret"] && !R["is_exit"] && !R["is_hallway"] && Empty(T(R["weapons"]))) rooms->Insert(R);
		Shuffle(c, rooms);
		for (const auto& [_, R] : Pairs("scripts/quest.lua:2339", rooms))
		{
			const Value item = pick_item(secret_items);
			if (!item) break;
			T(R["items"])->Insert(item);
		}
	};

	auto secret_closets_in_room = [&](const Value& R) {
		if (R["is_secret"]) return;
		const double any_prob = StyleSel(STYLE, "secrets", 0, 30, 60, 90);
		if (!Odds(c, any_prob)) return;

		double usable = double(T(R["closets"])->Length()) - double(T(R["items"])->Length()) - double(T(R["goals"])->Length());
		if (usable < 0) usable = 0;
		if (usable > 5) usable = 5;
		if (R["is_start"]) usable = usable * 0.3;
		usable = usable * StyleSel(STYLE, "secrets", 0, 0.2, 0.3, 0.4);
		usable = RandInt(c, usable);

		for (double loop = 1; loop <= usable; ++loop)
		{
			const Value item = pick_different_item(closet_items, T(R["items"]));
			if (!item) break;
			T(R["closet_items"])->Insert(item);
		}
	};

	auto handle_secret_closets = [&]() {
		Table* rooms = T(Copy(c, Get(LEVEL, "rooms")));
		Shuffle(c, rooms);
		for (const auto& [_, R] : Pairs("scripts/quest.lua:2389", rooms)) secret_closets_in_room(R);
	};

	auto visit_start_rooms = [&]() {
		Table* rooms = c.New();
		rooms->Insert(1, Get(LEVEL, "start_room"));
		if (Get(LEVEL, "alt_start")) rooms->Insert(1, Get(LEVEL, "alt_start"));

		double quota = 1;
		const Value items = OB_CONFIG["items"];
		if (Is(items, "rare") && Odds(c, 80)) return;
		if (Is(items, "less") && Odds(c, 50)) return;
		if (Is(items, "more") && Odds(c, 50)) quota = 2;
		if (Is(items, "heaps") && Odds(c, 80)) quota = 2;

		if (PARAM["bool_scale_items_with_map_size"] && PARAM["bool_scale_items_with_map_size"] == Value(1))
			quota = Round(quota * (1 + (N(Get(LEVEL, "map_W")) / 75)));

		if (quota >= 1)
			for (double loop = 1; loop <= quota; ++loop)
			{
				const Value item = pick_item(start_items);
				if (!item) break;
				for (const auto& [_, R] : Pairs("scripts/quest.lua:2425", rooms)) T(R["items"])->Insert(item);
			}
	};

	auto eval_other_room = [&](const Value& R) -> double {
		if (R["is_secret"]) return -1;
		if (R["is_start"]) return -1;
		if (R["is_exit"]) return -1;
		if (R["is_hallway"]) return -1;
		if (Room_usable_chunks(T(R)) < 2) return -1;
		if (Room_is_unused_leaf(T(R))) return 100 + c.Random();
		double score = 10;
		if (T(R["weapons"])->Length() > 0) return -1;
		if (T(R["items"])->Length() > 0) return -1;
		if (T(R["goals"])->Length() == 0) score = score + 50;
		if (Room_total_conns(T(R), true) < 2) score = score + 20;
		return score + c.Random();
	};

	auto collect_other_rooms = [&]() {
		Table* list = c.New();
		for (const auto& [_, R] : Pairs("scripts/quest.lua:2469", T(Get(LEVEL, "rooms"))))
		{
			const double score = eval_other_room(R);
			if (score > 0)
			{
				T(R)->Set("nice_item_score", score);
				list->Insert(R);
			}
		}
		LuaSort(list, [](const Value& A, const Value& B) { return N(A["nice_item_score"]) > N(B["nice_item_score"]); });
		return list;
	};

	auto visit_other_rooms = [&]() {
		double quota = (N(Get(LEVEL, "map_W")) + N(Get(LEVEL, "map_H")) + 45) / N(Pick(c, c.List({ 50, 70, 90 })));
		const Value items = OB_CONFIG["items"];
		if (Is(items, "rare")) quota = quota / 4.0;
		if (Is(items, "less")) quota = quota / 2.0;
		if (Is(items, "more")) quota = quota * 2.0;
		if (Is(items, "heaps")) quota = quota * 4.0;
		if (Is(items, "mixed")) quota = quota * N(Pick(c, c.List({ 0.5, 1.0, 2.0 })));
		quota = RandInt(c, quota);
		if (PARAM["bool_scale_items_with_map_size"] && PARAM["bool_scale_items_with_map_size"] == Value(1))
			quota = Round(quota * (1 + (N(Get(LEVEL, "map_W")) / 75)));

		Table* locs = collect_other_rooms();
		if (quota >= 1)
			for (double i = 1; i <= quota; ++i)
			{
				if (Empty(locs)) break;
				const Value R = locs->Remove(1);
				const Value item = pick_item(normal_items);
				if (!item) break;
				T(R["items"])->Insert(item);
			}
	};

	auto pick_storage_item = [&](const Value& R) {
		if (Empty(storage_items)) return;
		const Value name = KeyByProbs(c, storage_items);
		const Value info = ALL_ITEMS->Get(name);
		if (!info) throw std::runtime_error("assertion failed: ALL_ITEMS[name]");
		Table* list = c.New();
		T(R)->Set("storage_items", list);
		for (double i = 1; i <= N(Or(info["storage_qty"], 1)); ++i)
		{
			Table* pair = c.New();
			pair->Set("item", info);
			pair->Set("count", 1);
			pair->Set("is_storage", B(true));
			pair->Set("random", c.Random());
			list->Insert(pair);
		}
	};

	auto find_storage_rooms = [&]() {
		for (const auto& [_, R] : Pairs("scripts/quest.lua:2549", T(Get(LEVEL, "rooms"))))
			if (Room_is_unused_leaf(T(R)) && T(R["items"])->Length() == 0 && !R["rough_exit_dist"]) pick_storage_item(R);
	};

	auto assign_secondary_importants = [&]() {
		const Value simp = Get(LEVEL, "secondary_importants");
		if (!simp || Empty(T(simp))) return;
		Table* simp_tab = T(simp);
		Shuffle(c, simp_tab);
		Table* room_tab = c.New();

		auto pick_room_for_si = [&](const Value& info) {
			double max_along_room = 0, min_along_room = 1;
			double final_min_prog = N(info["min_prog"]);
			double final_max_prog = N(info["max_prog"]);
			const double avg_prog = (N(info["min_prog"]) + N(info["max_prog"])) / 2;

			for (const auto& [_, R] : Pairs("scripts/quest.lua:2595", T(Get(LEVEL, "rooms"))))
			{
				max_along_room = std::max(max_along_room, N(R["lev_along"]));
				min_along_room = std::min(min_along_room, N(R["lev_along"]));
				if (min_along_room > N(info["min_prog"])) min_along_room = 0;
				if (max_along_room < N(info["max_prog"])) max_along_room = 1;
			}

			final_min_prog = Clamp(min_along_room, final_min_prog, max_along_room);
			final_max_prog = Clamp(min_along_room, final_max_prog, max_along_room);
			const double final_distance = std::fabs(final_max_prog - final_min_prog);
			c.SetGlobal("final_distance", final_distance); // v20: assigned as a global

			for (const auto& [_, R] : Pairs("scripts/quest.lua:2612", T(Get(LEVEL, "rooms"))))
			{
				if (R["closets"] && !R["secondary_important"] && !R["is_hallway"])
				{
					bool do_it = true;
					if (N(R["lev_along"]) < final_min_prog) do_it = false;
					if (N(R["lev_along"]) > final_max_prog) do_it = false;
					if ((info["not_start"] && R["is_start"]) || (info["not_exit"] && R["is_exit"]) ||
						(info["not_secret"] && R["is_secret"]))
						do_it = false;
					if (do_it)
					{
						T(R)->Set("SI_score", std::fabs(N(R["lev_along"]) - avg_prog));
						room_tab->Insert(R);
					}
				}
			}

			for (double count = N(Or(info["min_count"], 1)); count <= N(info["max_count"]); ++count)
			{
				if (Empty(room_tab)) continue;
				Value best_room;
				double best_score = 10;
				for (const auto& [_, R] : Pairs("scripts/quest.lua:2647", room_tab))
				{
					if (N(R["SI_score"]) <= best_score)
					{
						best_room = R;
						best_score = N(R["SI_score"]) + Range(c, 0, final_distance);
					}
				}
				Table* si = c.New();
				si->Set("kind", info["kind"]);
				T(best_room)->Set("secondary_important", si);
				if (room_tab->Length() > 2) KillElem(room_tab, best_room);
			}
		};

		for (const auto& [_, SI] : Pairs("scripts/quest.lua:2669", simp_tab)) pick_room_for_si(SI);
	};

	max_level = 1 + N(Get(LEVEL, "ep_along")) * 9;

	start_items = start_palette();
	normal_items = PARAM["float_strength"] == Value(12) ? crazy_palette() : normal_palette();
	closet_items = secret_palette(true);
	secret_items = secret_palette(false);
	storage_items = storage_palette();

	visit_secret_rooms();

	if (Is(OB_CONFIG["items"], "none")) c.Print("Nice Items : disabled (user setting).\n");
	else
	{
		visit_start_rooms();
		visit_other_rooms();
	}

	handle_secret_closets();
	find_storage_rooms();
	assign_secondary_importants();
}
}
