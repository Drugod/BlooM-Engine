// SPDX-License-Identifier: GPL-3.0-or-later
// Port of Obsidian v20 (cdb1b64d) scripts/layout.lua:779-1347
// (Layout_add_traps). Copyright (C) 2006-2017 Andrew Apted, 2018-2022
// MsrSgtShooterPerson and the Obsidian team. GPL-2.0-or-later, used under the
// GPLv3 option.
#include "v20_quest.h"
#include "v20_room.h"
#include "v20_seed.h"

#include <cmath>

namespace BloomProc::Obsidian::V20
{
using namespace Lua;

// layout.lua:779
void Layout_add_traps(Context& c, Table* LEVEL)
{
	Table* STYLE = T(c.Global("STYLE"));
	const Value OB_CONFIG = c.Global("OB_CONFIG");
	const double SEED_SIZE = N(c.Global("SEED_SIZE"));

	auto eval_trap_distance = [&](const Value& R, const Value& chunk) {
		double dist = 0;
		if (R["guard_chunk"])
		{
			const double dx = std::fabs(N(R["guard_chunk"]["mx"]) - N(chunk["mx"]));
			const double dy = std::fabs(N(R["guard_chunk"]["my"]) - N(chunk["my"]));
			dist = (dx + dy) / SEED_SIZE;
		}
		T(chunk)->Set("trap_dist", dist + std::pow(c.Random(), 2) * 16);
	};

	auto locs_for_room = [&](const Value& R, const char* kind) -> Value {
		if (R["is_secret"]) return {};
		Table* locs = c.New();
		if (std::string_view(kind) == "closet")
		{
			for (const auto& [_, chunk] : Pairs("scripts/layout.lua:810", T(R["closets"])))
				if (!chunk["content"] && !Chunk_is_slave(T(chunk)))
				{
					eval_trap_distance(R, chunk);
					locs->Insert(chunk);
				}
			LuaSort(locs, [](const Value& A, const Value& B) { return N(A["trap_dist"]) < N(B["trap_dist"]); });
		}
		else
		{
			Table* locs2 = c.New();
			for (const auto& [_, chunk] : Pairs("scripts/layout.lua:825", T(R["floor_chunks"])))
			{
				if (!chunk["content"] && !chunk["area"]["is_road"])
				{
					eval_trap_distance(R, chunk);
					if (N(chunk["sw"]) >= 2 && N(chunk["sh"]) >= 2) locs->Insert(chunk);
					else locs2->Insert(chunk);
				}
			}
			LuaSort(locs, [](const Value& A, const Value& B) { return N(A["trap_dist"]) > N(B["trap_dist"]); });
			LuaSort(locs2, [](const Value& A, const Value& B) { return N(A["trap_dist"]) > N(B["trap_dist"]); });
			Append(locs, locs2);
		}
		if (Empty(locs)) return {};
		if (std::string_view(kind) == "teleport" && locs->Length() < 3) return {};
		return locs;
	};

	auto fake_backtrack = [&](const Value& R) {
		Table* result = c.New();
		if (T(R["conns"])->Length() == 1) result->Insert(Conn_other_room(At(R["conns"], 1), R));
		return result;
	};

	auto closet_dice = [&](const Value& R, bool is_same) {
		double prob;
		if (R["is_cave"]) prob = StyleSel(STYLE, "traps", 0, 2, 5, 15);
		else if (is_same) prob = StyleSel(STYLE, "traps", 0, 20, 40, 70);
		else prob = StyleSel(STYLE, "traps", 0, 10, 25, 55);
		return Odds(c, prob);
	};

	auto teleport_dice = [&](const Value& R, bool is_same) {
		double prob;
		if (is_same && !R["is_cave"]) prob = StyleSel(STYLE, "traps", 0, 3, 12, 25);
		else prob = StyleSel(STYLE, "traps", 0, 10, 33, 66);
		return Odds(c, prob);
	};

	auto places_for_backtracking = [&](const Value& R, const Value& backtrack) {
		Table* places = c.New();
		if (!R["is_start"])
		{
			Table* info = c.New();
			info->Set("room", R);
			places->Insert(info);
		}
		if (!backtrack.IsTable()) throw std::runtime_error("bad argument #1 to 'pairs' (table expected, got nil)");
		for (const auto& [_, N_] : Pairs("scripts/layout.lua:931", T(backtrack)))
		{
			Table* info = c.New();
			info->Set("room", N_);
			places->Insert(info);
		}

		Table* result = c.New();
		const Value trap_style = OB_CONFIG["trap_style"];
		for (const auto& [_, info] : Pairs("scripts/layout.lua:938", places))
		{
			Value closet_locs, telep_locs;
			const Value room = info["room"];
			const bool is_same = room == R;

			if (Is(trap_style, "default") || trap_style.IsNil())
			{
				if (closet_dice(room, is_same)) closet_locs = locs_for_room(room, "closet");
				if (teleport_dice(room, is_same)) telep_locs = locs_for_room(room, "teleport");
			}

			if (!Is(trap_style, "default"))
			{
				// prob_tab: closets=0, "80"=20, "60"=40, "40"=60, "20"=80, teleports=100
				double prob = -1;
				const std::string style = trap_style.IsString() ? trap_style.AsString() : std::string();
				if (style == "closets") prob = 0;
				else if (style == "80") prob = 20;
				else if (style == "60") prob = 40;
				else if (style == "40") prob = 60;
				else if (style == "20") prob = 80;
				else if (style == "teleports") prob = 100;
				if (prob < 0) throw std::runtime_error("attempt to compare nil with number");
				if (Odds(c, prob))
				{
					if (teleport_dice(room, is_same)) telep_locs = locs_for_room(room, "teleport");
				}
				else if (closet_dice(room, is_same)) closet_locs = locs_for_room(room, "closet");
			}

			// break ties [ but in caves, prefer teleporting in ]
			if (closet_locs && telep_locs)
			{
				if (room["is_cave"] || Odds(c, 40)) closet_locs = {};
				else telep_locs = {};
			}

			if (closet_locs)
			{
				T(info)->Set("kind", "closet");
				T(info)->Set("locs", closet_locs);
			}
			else if (telep_locs)
			{
				T(info)->Set("kind", "teleport");
				T(info)->Set("locs", telep_locs);
			}

			if (info["locs"]) result->Insert(info);
		}
		return result;
	};

	auto make_closet_trap = [&](Value closet, const Value& trig) {
		T(closet)->Set("content", "TRAP");
		T(closet)->Set("trigger", trig);
		if (closet["peer"] && !closet["peer"]["content"])
		{
			closet = closet["peer"];
			T(closet)->Set("content", "TRAP");
			T(closet)->Set("trigger", trig);
		}
	};

	auto make_teleport_trap = [&](const Value& chunk, const Value& trig) {
		T(chunk)->Set("content", "MON_TELEPORT");
		T(chunk)->Set("trigger", trig);
		T(chunk)->Set("out_tag", AllocId(LEVEL, "tag"));
	};

	auto fix_mirrored_trap = [&](Value chunk, const Value& trig) {
		if (chunk["peer"] && !chunk["peer"]["content"])
		{
			chunk = chunk["peer"];
			T(chunk)->Set("content", "MON_TELEPORT");
			T(chunk)->Set("trigger", trig);
			T(chunk)->Set("out_tag", 9999);
		}
	};

	auto install_a_closet_trap = [&](const Value& info, const Value& trig) {
		Table* locs = T(info["locs"]);
		Shuffle(c, locs);
		double qty = double(IndexByProbs(c, c.List({ 40, 40, 20, 5 })));
		// v20: the "few" branch computes int((qty + 1) / 2) without assigning it
		if (Is(Index(STYLE, "traps"), "more")) qty = qty + 1;
		if (Is(Index(STYLE, "traps"), "heaps")) qty = qty + 2;
		for (double i = 1; i <= qty; ++i)
			if (locs->Get(i)) make_closet_trap(locs->Get(i), trig);
	};

	auto install_a_teleport_trap = [&](const Value& info, const Value& trig) {
		const Value R = info["room"];
		Table* locs = T(info["locs"]);
		const double total_exits = N(Pick(c, c.List({ 2, 3, 4 })));

		const Value DEPOT = Seed_alloc_depot(c, LEVEL, R);
		if (!DEPOT) return;

		T(DEPOT["skin"])->Set("trap_tag", trig["tag"]);

		Table* triggers = T(R["triggers"]);
		if (triggers->Length() > 0)
		{
			for (size_t n = 1; n <= triggers->Length(); ++n)
			{
				if (!triggers->Get(double(n))) continue;
				size_t o = 1;
				while (locs->Get(double(o)))
				{
					if (double(locs->Length()) < total_exits) break;
					const Value spot = triggers->Get(double(n))["spot"];
					const Value loc = locs->Get(double(o));
					const double dx = N(spot["mx"]) - N(loc["mx"]), dy = N(spot["my"]) - N(loc["my"]);
					if (std::sqrt(dx * dx + dy * dy) <= 1024) locs->Remove(o);
					else ++o;
				}
			}
		}

		// re-use some chunks if there are less than three
		if (locs->Length() < 2) locs->Insert(locs->Get(1));
		if (locs->Length() < 3) locs->Insert(locs->Get(2));

		for (int n = 1; n <= 3; ++n)
			if (N(locs->Get(n)["sw"]) < 2 || N(locs->Get(n)["sh"]) < 2) T(DEPOT)->Set("max_spot_size", 64);

		Value chunk1 = locs->Remove(1);
		Value chunk2 = locs->Remove(1);
		Value chunk3 = locs->Remove(1);
		const Value chunk4 = locs->Remove(1);

		// in a symmetrical room, try to use a peered chunk
		if (chunk1["peer"] && !chunk1["peer"]["content"]) chunk3 = chunk1["peer"];
		else if (chunk2["peer"] && !chunk2["peer"]["content"]) chunk3 = chunk2["peer"];
		else if (chunk3["peer"] && !chunk3["peer"]["content"]) chunk2 = chunk3["peer"];
		else if (chunk4 && chunk4["peer"] && !chunk4["peer"]["content"]) chunk3 = chunk4["peer"];

		make_teleport_trap(chunk1, trig);
		make_teleport_trap(chunk2, trig);
		make_teleport_trap(chunk3, trig);
		if (chunk4) make_teleport_trap(chunk4, trig);

		Table* skin = T(DEPOT["skin"]);
		skin->Set("out_tag1", chunk1["out_tag"]);
		skin->Set("out_tag2", chunk2["out_tag"]);
		skin->Set("out_tag3", chunk3["out_tag"]);
		if (chunk4) skin->Set("out_tag4", chunk4["out_tag"]);

		fix_mirrored_trap(chunk1, trig);
		fix_mirrored_trap(chunk2, trig);
		fix_mirrored_trap(chunk3, trig);
		if (chunk4) fix_mirrored_trap(chunk4, trig);
	};

	auto install_a_trap = [&](Table* places, const Value& trig) {
		T(trig)->Set("action", "W1_OpenDoorFast");
		T(trig)->Set("tag", AllocId(LEVEL, "tag"));
		for (const auto& [_, info] : Pairs("scripts/layout.lua:1167", places))
		{
			if (Is(info["kind"], "teleport")) install_a_teleport_trap(info, trig);
			else install_a_closet_trap(info, trig);
		}
	};

	auto trigger_for_chunk = [&](const Value& R, const Value& chunk) -> Value {
		Table* TRIG = c.New();
		if (Is(chunk["kind"], "closet"))
		{
			if (!chunk["edges"]) return {};
			TRIG->Set("kind", "edge");
			TRIG->Set("edges", chunk["edges"]);
			TRIG->Set("spot", chunk);
		}
		else
		{
			TRIG->Set("kind", "spot");
			TRIG->Set("spot", chunk);
		}
		T(R["triggers"])->Insert(TRIG);
		return TRIG;
	};

	auto trap_up_goal = [&](const Value& R) {
		if (Empty(T(R["goals"]))) return;
		const Value goal = Pick(c, T(R["goals"]));
		if (Is(goal["kind"], "START") || Is(goal["kind"], "EXIT") || Is(goal["kind"], "SECRET_EXIT")) return;
		Table* places = places_for_backtracking(R, goal["backtrack"]);
		if (Empty(places)) return;
		if (!goal["chunk"]) throw std::runtime_error("assertion failed: goal.chunk");
		const Value trig = trigger_for_chunk(R, goal["chunk"]);
		if (!trig) return;
		install_a_trap(places, trig);
	};

	auto eval_item_for_trap = [&](const Value& chunk) -> double {
		if (!(Is(chunk["content"], "WEAPON") || Is(chunk["content"], "ITEM"))) return -1;
		const Value item = chunk["content_item"];
		if (!item) throw std::runtime_error("assertion failed: chunk.content_item");
		double prob;
		if (HasElem(T(Get(LEVEL, "new_weapons")), item)) prob = 99;
		else if (Is(chunk["content"], "WEAPON")) prob = 1;
		else prob = 60;
		if (!Odds(c, prob)) return -2;
		return 1 + c.Random();
	};

	auto trap_up_item = [&](const Value& R) {
		if (R["is_start"]) return;
		if (R["is_secret"]) return;
		Table* ch_list = T(Copy(c, R["floor_chunks"]));
		Append(ch_list, T(R["closets"]));

		Value best;
		double best_score = -1;
		for (const auto& [_, chunk] : Pairs("scripts/layout.lua:1302", ch_list))
		{
			const double score = eval_item_for_trap(chunk);
			if (score > best_score) { best = chunk; best_score = score; }
		}
		if (!best) return;

		Table* places = places_for_backtracking(R, fake_backtrack(R));
		if (Empty(places)) return;
		const Value trig = trigger_for_chunk(R, best);
		if (!trig) return;
		install_a_trap(places, trig);
	};

	if (Is(Index(STYLE, "traps"), "none")) return;

	for (const auto& [_, R] : Pairs("scripts/layout.lua:1333", T(Get(LEVEL, "rooms"))))
		if (!R["is_sub_room"]) trap_up_goal(R);
	for (const auto& [_, R] : Pairs("scripts/layout.lua:1339", T(Get(LEVEL, "rooms"))))
		if (!R["is_sub_room"]) trap_up_item(R);
}
}
