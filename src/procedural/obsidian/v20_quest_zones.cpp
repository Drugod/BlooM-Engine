// SPDX-License-Identifier: GPL-3.0-or-later
// Port of Obsidian v20 (cdb1b64d) scripts/quest.lua:1132-1348, 2752-2868
// (zones, big secrets) and area.lua:1935-2006 (Area_spread_zones).
// Copyright (C) 2006-2017 Andrew Apted, 2018-2022 MsrSgtShooterPerson and the
// Obsidian team. GPL-2.0-or-later, used under the GPLv3 option.
#include "v20_quest.h"

namespace BloomProc::Obsidian::V20
{
using namespace Lua;

// area.lua:1935
void Area_spread_zones(Context& c, Table* LEVEL)
{
	auto setup_room_areas = [&]() {
		for (const auto& [_, A] : Pairs("scripts/area.lua:1942", T(Get(LEVEL, "areas"))))
			if (A["room"])
			{
				if (!A["room"]["zone"]) throw std::runtime_error("assertion failed: A.room.zone");
				T(A)->Set("zone", A["room"]["zone"]);
			}
	};

	auto try_set_area = [&](const Value& A) {
		Shuffle(c, T(A["neighbors"]));
		for (int pass = 1; pass <= 2; ++pass)
			for (const auto& [_, N_] : Pairs("scripts/area.lua:1954", T(A["neighbors"])))
			{
				if (!N_["zone"]) continue;
				// on first pass, require neighbor to be a real room
				if (pass == 1 && !N_["room"]) continue;
				T(A)->Set("zone", N_["zone"]);
				return; // v20: "if N then return end" always holds
			}
	};

	auto grow_pass = [&]() {
		bool all_done = true;
		Table* list = T(Copy(c, Get(LEVEL, "areas")));
		Shuffle(c, list);
		for (const auto& [_, A] : Pairs("scripts/area.lua:1978", list))
		{
			if (A["zone"]) continue;
			if (Is(A["mode"], "scenic")) continue;
			all_done = false;
			try_set_area(A);
		}
		return all_done;
	};

	setup_room_areas();
	for (int loop = 1; loop <= 99; ++loop)
		if (grow_pass()) return;
	throw std::runtime_error("Area_spread_zones failed.");
}

// quest.lua:1132
void Quest_create_zones(Context& c, Table* LEVEL)
{
	Table* zones = T(Get(LEVEL, "zones"));

	auto calc_quota = [&]() {
		double total_svol = 0;
		for (const auto& [_, A] : Pairs("scripts/quest.lua:1147", T(Get(LEVEL, "areas"))))
			if (A["room"]) total_svol = total_svol + N(A["svolume"]);
		double num = RandInt(c, total_svol / 240);
		num = Clamp(1, num, 5);
		c.Print("Zone quota: " + NumberText(num) + "\n");
		return num;
	};

	auto assign_area = [&](const Value& A, Table* zone) {
		if (A["zone"]) return;
		T(A)->Set("zone", zone);
		T(zone->Get("areas"))->Insert(A);
	};

	auto assign_room = [&](const Value& R, Table* zone) {
		if (R["zone"]) return;
		T(R)->Set("zone", zone);
		T(zone->Get("rooms"))->Insert(R);
		for (const auto& [_, A] : Pairs("scripts/quest.lua:1182", T(R["areas"]))) assign_area(A, zone);
	};

	auto other_zone = [&](const Value& unwanted_zone) -> Table* {
		Table* list = c.New();
		for (const auto& [_, Z] : Pairs("scripts/quest.lua:1191", zones))
			if (Z != unwanted_zone) list->Insert(Z);
		if (Empty(list)) return T(unwanted_zone);
		return T(Pick(c, list));
	};

	auto check_if_finished = [&]() {
		for (const auto& [_, R] : Pairs("scripts/quest.lua:1206", T(Get(LEVEL, "rooms"))))
			if (!R["zone"]) return false;
		return true;
	};

	auto spread_zones_via_conns = [&](bool do_locks) {
		Table* conn_list = T(Copy(c, Get(LEVEL, "conns")));
		Shuffle(c, conn_list);
		for (const auto& [_, C] : Pairs("scripts/quest.lua:1218", conn_list))
		{
			Value R = C["R1"], N_ = C["R2"];
			if (R["zone"] && N_["zone"]) continue;
			if (!R["zone"]) std::swap(R, N_);
			if (!R["zone"]) continue;

			// prefer not to cross quest boundaries
			if (C["lock"] && !do_locks) continue;

			if (C["is_secret"] || Is(C["kind"], "teleporter") || C["lock"])
			{
				assign_room(N_, other_zone(R["zone"]));
				// only do one locked connection per group
				if (C["lock"]) return;
				continue;
			}

			if (Odds(c, 50)) assign_room(N_, T(R["zone"]));
		}
	};

	auto sort_zones = [&]() {
		for (const auto& [_, Z] : Pairs("scripts/quest.lua:1252", zones))
		{
			T(Z)->Set("along", 99);
			for (const auto& [_2, R] : Pairs("scripts/quest.lua:1255", T(Z["rooms"])))
				T(Z)->Set("along", std::min(N(Z["along"]), N(R["lev_along"])));
		}
		LuaSort(zones, [](const Value& A, const Value& B) { return N(A["along"]) < N(B["along"]); });
	};

	double quota = calc_quota();
	if (quota > double(T(Get(LEVEL, "quests"))->Length())) quota = double(T(Get(LEVEL, "quests"))->Length());

	// handle exit room first
	Table* exit_zone = Zone_new(c, LEVEL);
	assign_room(Get(LEVEL, "exit_room"), exit_zone);

	// start room(s) are usually the 2nd zone
	Table* start_zone = exit_zone;
	if (quota >= 2) start_zone = Zone_new(c, LEVEL);

	for (const auto& [_, R] : Pairs("scripts/quest.lua:1296", T(Get(LEVEL, "rooms"))))
		if (R["is_start"]) assign_room(R, start_zone);

	// handle quest entry rooms
	Table* quest_list = T(Copy(c, Get(LEVEL, "quests")));
	Shuffle(c, quest_list);
	for (const auto& [_, Q] : Pairs("scripts/quest.lua:1307", quest_list))
	{
		if (double(zones->Length()) >= quota) break;
		const Value R = Q["entry"];
		if (!R || R["zone"]) continue;
		// v20: Q.rooms is keyed by room id; has_elem only scans 1..n
		if (HasElem(T(Q["rooms"]), Get(LEVEL, "exit_room"))) continue;
		assign_room(R, Zone_new(c, LEVEL));
	}

	// flow zones between room connections
	while (!check_if_finished())
		for (int loop = 1; loop <= 50; ++loop) spread_zones_via_conns(loop == 50);

	for (const auto& [_, R] : Pairs("scripts/quest.lua:1333", T(Get(LEVEL, "rooms"))))
		if (!R["zone"]) throw std::runtime_error("assertion failed: R.zone");

	sort_zones();
	Area_spread_zones(c, LEVEL);

	// dump_zones
	c.Print("Zone list:\n");
	for (const auto& [_, Z] : Pairs("scripts/quest.lua:1268", zones))
		c.Print("  " + Z["name"].AsString() + " : rooms:" + NumberText(double(T(Z["rooms"])->Length())) + " areas:" +
			NumberText(double(T(Z["areas"])->Length())) + "\n");
}

// quest.lua:2752
void Quest_big_secrets(Context& c, Table* LEVEL)
{
	const double max_size = 64;
	Table* STYLE = T(c.Global("STYLE"));

	auto eval_secret_room = [&](const Value& R) -> double {
		if (R["is_start"]) return -1;
		if (R["is_exit"]) return -1;
		if (R["is_hallway"]) return -1;
		if (T(R["goals"])->Length() > 0) return -1;
		if (T(R["conns"])->Length() > 1) return -1;

		const Value conn = At(R["conns"], 1);
		if (Is(conn["kind"], "teleporter")) return -1;
		if (Is(conn["kind"], "joiner") && !Is(conn["joiner_chunk"]["shape"], "I")) return -1;
		if (conn["F1"]) return -1;
		if (N(R["svolume"]) > max_size) return -1;

		double score = max_size - N(R["svolume"]) + 1;
		if (Is(conn["kind"], "edge")) score = score + 10;
		if (R["is_sub_room"]) score = score * 1.25;
		return score + c.Random() * 6;
	};

	auto collect_possible_secrets = [&]() {
		Table* list = c.New();
		for (const auto& [_, R] : Pairs("scripts/quest.lua:2804", T(Get(LEVEL, "rooms"))))
		{
			const double score = eval_secret_room(R);
			if (score > 0) list->Set(R["id"], score);
		}
		return list;
	};

	auto pick_room = [&](Table* list) -> Value {
		if (Empty(list)) throw std::runtime_error("assertion failed: not table.empty(list)");
		const Value id = KeyByProbs(c, list);
		list->Set(id, Value{});
		for (const auto& [_, R] : Pairs("scripts/quest.lua:2822", T(Get(LEVEL, "rooms"))))
			if (R["id"] == id) return R;
		throw std::runtime_error("pick secret room failed.");
	};

	if (Is(Index(STYLE, "secrets"), "none"))
	{
		c.Print("Secrets: NONE (by style)\n");
		return;
	}

	Table* poss_list = collect_possible_secrets();
	const double poss_count = double(Size(poss_list));

	const double first = StyleSel(STYLE, "secrets", 0, 0.40, 0.70, 0.90);
	const double rest = StyleSel(STYLE, "secrets", 0, 0.25, 0.50, 0.75);

	double quota = 0;
	if (poss_count >= 1) quota = RandInt(c, first + rest * (poss_count - 1));
	quota = Clamp(0, quota, poss_count);

	for (double i = 1; i <= quota; ++i)
	{
		const Value R = pick_room(poss_list);
		Quest_make_room_secret(T(R));
	}
}
}
