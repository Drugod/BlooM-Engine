// SPDX-License-Identifier: GPL-3.0-or-later
// Port of Obsidian v20 (cdb1b64d) scripts/layout.lua:1348-2537
// (Layout_decorate_rooms). Copyright (C) 2006-2017 Andrew Apted, 2018-2022
// MsrSgtShooterPerson and the Obsidian team. GPL-2.0-or-later, used under the
// GPLv3 option.
#include "v20_area.h"
#include "v20_connect.h"
#include "v20_obsidian.h"
#include "v20_prefab.h"
#include "v20_quest.h"
#include "v20_room.h"
#include "v20_seed.h"

#include <cmath>

namespace BloomProc::Obsidian::V20
{
using namespace Lua;

namespace
{
bool Ne(const Value& a, const Value& b) { return !(a == b); }

struct Decor
{
	Context& c;
	Table* LEVEL;
	int pass;
	Value SEEDS;
	Value THEME = c.Global("THEME");
	Value PARAM = c.Global("PARAM");
	Table* STYLE = T(c.Global("STYLE"));

	void make_cage(const Value& chunk)
	{
		const Value A = chunk["area"];
		Table* reqs;
		if (Is(chunk["kind"], "closet"))
		{
			reqs = Chunk_base_reqs(c, T(chunk), chunk["from_dir"]);
			reqs->Set("kind", "cage");
			reqs->Set("shape", "U");
			T(chunk)->Set("prefab_dir", chunk["from_dir"]);
		}
		else
		{
			reqs = c.New();
			reqs->Set("kind", "cage");
			reqs->Set("where", "point");
			if (!chunk["space"]) throw std::runtime_error("assertion failed: chunk.space");
			reqs->Set("size", chunk["space"]);
			if (A["room"]["is_cave"]) reqs->Set("height", A["room"]["walkway_height"]);
			else if (A["room"]["is_park"]) reqs->Set("height", A["zone"]["sky_h"]);
			else reqs->Set("height", N(A["ceil_h"]) - N(A["floor_h"]));
		}

		if (chunk["ceil_above"]) reqs->Set("filled_ceiling", B(true));

		if (A["room"])
		{
			reqs->Set("env", Room_get_env(T(A["room"])));
			if (A["room"]["theme"]["theme_override"]) reqs->Set("theme_override", A["room"]["theme"]["theme_override"]);
		}

		const Value prefab_def = Fab_pick(c, LEVEL, reqs, true);
		if (!prefab_def) return;

		T(chunk)->Set("content", "CAGE");
		T(chunk)->Set("prefab_def", prefab_def);
		if (prefab_def["plain_ceiling"]) T(chunk)->Set("floor_below", B(true));

		if (chunk["peer"] && !chunk["peer"]["content"])
		{
			Table* peer = T(chunk["peer"]);
			peer->Set("content", chunk["content"]);
			peer->Set("prefab_def", chunk["prefab_def"]);
			if (prefab_def["plain_ceiling"]) peer->Set("floor_below", B(true));
			if (!Is(chunk["kind"], "closet") && chunk["prefab_dir"])
			{
				if (!A["room"]["symmetry"]) throw std::runtime_error("assertion failed: A.room.symmetry");
				peer->Set("prefab_dir", Symmetry_conv_dir(T(A["room"]["symmetry"]), int(N(chunk["prefab_dir"]))));
			}
		}
	}

	void make_secret_closet(const Value& chunk, const Value& item)
	{
		T(chunk)->Set("content", "ITEM");
		T(chunk)->Set("content_item", item);
		T(chunk)->Set("is_secret", B(true));
	}

	void kill_closet(const Value& chunk)
	{
		T(chunk["area"])->Set("mode", "void");
		T(chunk)->Set("content", "void");
		for (const auto& [_, E] : Pairs("scripts/layout.lua:1448", T(chunk["edges"]))) T(E)->Set("kind", "ignore");
	}

	static bool joiner_not_large(const Value& C)
	{
		if (!C["joiner_chunk"]) return true;
		return N(C["joiner_chunk"]["sw"]) * N(C["joiner_chunk"]["sh"]) < 4;
	}

	void try_intraroom_lock(const Value& R)
	{
		if (R["is_start"]) return;
		if (R["is_exit"]) return;

		const Value alt_start = Get(LEVEL, "alt_start");
		if (alt_start && (R["zone"] == Get(LEVEL, "start_room")["zone"] || R["zone"] == alt_start["zone"])) return;

		Table* conn_list = c.New();
		for (const auto& [_, C] : Pairs("scripts/layout.lua:1484", T(R["conns"])))
		{
			const Value N_ = Conn_other_room(C, R);
			// UZBloom: the director's loops (never present with the classic
			// profile) are not locked by a local switch
			if ((Is(C["kind"], "edge") || Is(C["kind"], "joiner") || Is(C["kind"], "terminator")) && !C["lock"] && !C["uzb_cycle"] &&
				!(N_["is_secret"] || R["is_secret"]) && !N_["is_start"] && N(N_["lev_along"]) > N(R["lev_along"]) &&
				joiner_not_large(C))
				conn_list->Insert(C);
		}
		if (Empty(conn_list)) return;

		const Value chunk = Layout_spot_for_wotsit(c, LEVEL, T(R), "LOCAL_SWITCH", SEEDS);
		if (!chunk) return;

		const Value C = Pick(c, conn_list);
		Table* goal = Goal_new(c, LEVEL, "LOCAL_SWITCH");
		goal->Set("item", "sw_metal");
		goal->Set("room", R);
		goal->Set("tag", AllocId(LEVEL, "tag"));
		T(chunk)->Set("goal", goal);

		Table* lock = Lock_new(c, LEVEL, "intraroom", C);
		lock->Set("conn", C);
		lock->Set("goals", c.List({ goal }));
	}

	void try_lock_item(const Value& R)
	{
		Value item;
		for (const auto& [_, chunk] : Pairs("scripts/layout.lua:1529", T(R["floor_chunks"])))
			if (Is(chunk["kind"], "floor") && Is(chunk["content"], "KEY") && !chunk["lock"])
			{
				item = chunk;
				break;
			}
		if (!item) return;

		const Value chunk = Layout_spot_for_wotsit(c, LEVEL, T(R), "LOCAL_SWITCH", SEEDS);
		if (!chunk) return;

		Table* goal = Goal_new(c, LEVEL, "LOCAL_SWITCH");
		goal->Set("item", "sw_metal");
		goal->Set("room", R);
		goal->Set("tag", AllocId(LEVEL, "tag"));
		T(chunk)->Set("goal", goal);

		Table* lock = Lock_new(c, LEVEL, "itemlock", {});
		lock->Set("goals", c.List({ goal }));
		lock->Set("item", item);
		T(item)->Set("lock", lock);
	}

	std::string analyse_chunk_sinkage(const Value& chunk, const std::string& where)
	{
		const std::string area_field = where + "_group";
		const std::string corner_field = where + "_inner";
		const Value group = chunk["area"][Value(area_field)];
		if (!group) return "000";
		if (!group["sink"]) return "000";

		double mid_count = 0, mid_total = 0, side_count = 0, side_total = 0, corn_count = 0, corn_total = 0;
		const double cx1 = N(chunk["sx1"]), cy1 = N(chunk["sy1"]);
		const double cx2 = N(chunk["sx2"]) + 1, cy2 = N(chunk["sy2"]) + 1;
		for (double cx = cx1; cx <= cx2; ++cx)
			for (double cy = cy1; cy <= cy2; ++cy)
			{
				Table* corner = Corner_lookup(LEVEL, cx, cy);
				const bool A = corner->Get(Value(corner_field)).Truthy();
				const bool ox = cx == cx1 || cx == cx2;
				const bool oy = cy == cy1 || cy == cy2;
				if (ox && oy) { corn_count += A ? 1 : 0; corn_total += 1; }
				else if (ox || oy) { side_count += A ? 1 : 0; side_total += 1; }
				else { mid_count += A ? 1 : 0; mid_total += 1; }
			}

		auto part = [](double count, double total) { return count == 0 ? '0' : count == total ? '2' : '1'; };
		return { part(mid_count, mid_total), part(side_count, side_total), part(corn_count, corn_total) };
	}

	void try_decoration_in_chunk(const Value& chunk, bool is_cave)
	{
		if (N(chunk["sw"]) < 2) return;
		if (N(chunk["sh"]) < 2) return;
		if (Chunk_is_slave(T(chunk))) return;
		if (Chunk_is_must_walk(T(chunk), SEEDS)) return;
		if (chunk["peer"] && Chunk_is_must_walk(T(chunk["peer"]), SEEDS)) return;

		const Value A = chunk["area"];
		Table* reqs = c.New();
		reqs->Set("kind", "decor");
		reqs->Set("where", "point");
		if (!chunk["space"]) throw std::runtime_error("assertion failed: chunk.space");
		reqs->Set("size", chunk["space"]);

		if (PARAM["environment_themes"] && A["is_outdoor"]) reqs->Set("outdoor_theme", Get(LEVEL, "outdoor_theme"));

		if (is_cave) reqs->Set("height", A["room"]["walkway_height"]);
		else
		{
			reqs->Set("height", N(A["ceil_h"]) - N(A["floor_h"]));
			if (A["ceil_group"] && A["ceil_group"]["sink"])
			{
				const Value sink = A["ceil_group"]["sink"];
				double diff = std::min(N(Or(sink["dz"], 0)), N(Or(sink["trim_dz"], 0)));
				if (diff > 0) diff = 1;
				reqs->Set("height", N(reqs->Get("height")) - std::fabs(diff) - 1);
			}
		}

		if (A["room"])
		{
			reqs->Set("env", Room_get_env(T(A["room"])));
			if (A["room"]["theme"]["theme_override"]) reqs->Set("theme_override", A["room"]["theme"]["theme_override"]);
		}

		if (A["is_porch"]) reqs->Set("env", "building");
		if (A["is_road"]) return;

		const std::string sinkstat = analyse_chunk_sinkage(chunk, "floor");
		if (sinkstat != "000")
		{
			if (sinkstat[0] != '2') return;
			reqs->Set("is_sink", "plain");
			const Value sink = A["floor_group"] ? A["floor_group"]["sink"] : Value{};
			if (sink)
			{
				if (Is(sink["mat"], "_LIQUID")) reqs->Set("is_sink", "liquid");
				if (Is(sink["mat"], "_SKY")) reqs->Set("is_sink", "sky");
				if (c.Global("GAME")["LIQUIDS"][sink["mat"]]) reqs->Set("is_sink", "liquid");
			}
			if (sinkstat != "222") reqs->Set("size", 64);
		}

		if (A["floor_group"] && A["floor_group"]["wall_group"]) reqs->Set("group", A["floor_group"]["wall_group"]);

		Value def = Fab_pick(c, LEVEL, reqs, true);
		if (!def)
		{
			reqs->Set("group", Value{});
			def = Fab_pick(c, LEVEL, reqs, true);
		}
		if (!def) return;

		if (def["z_fit"] && chunk["ceil_above"] && chunk["ceil_above"]["content"]) return;

		if (reqs->Get("is_sink") && chunk["area"]["floor_group"]["sink"])
			T(chunk)->Set("floor_dz", chunk["area"]["floor_group"]["sink"]["dz"]);

		T(chunk)->Set("content", "DECORATION");
		T(chunk)->Set("prefab_def", def);
		T(chunk)->Set("prefab_dir", Dir(c));

		if (def["z_fit"] && chunk["ceil_above"]) T(chunk["ceil_above"])->Set("content", "NOTHING");

		if (chunk["peer"] && !chunk["peer"]["content"])
		{
			if (!A["room"]["symmetry"]) throw std::runtime_error("assertion failed: A.room.symmetry");
			Table* peer = T(chunk["peer"]);
			peer->Set("content", chunk["content"]);
			peer->Set("prefab_def", chunk["prefab_def"]);
			peer->Set("prefab_dir", Symmetry_conv_dir(T(A["room"]["symmetry"]), int(N(chunk["prefab_dir"]))));
			if (def["z_fit"] && peer->Get("ceil_above")) T(peer->Get("ceil_above"))->Set("content", "NOTHING");
		}
	}

	void switch_up_room(const Value& R)
	{
		if (THEME["no_switches"]) return;
		const double switch_prob = StyleSel(STYLE, "local_switches", 0, 20, 40, 80);
		for (int loop = 1; loop <= 2; ++loop)
			if (Odds(c, switch_prob))
			{
				try_lock_item(R);
				try_intraroom_lock(R);
			}
	}

	double extra_cage_prob(const Value& R, Table* locs)
	{
		if (locs->Length() == 0) return 0;
		double cage_vol = 0;
		for (const auto& [_, A] : Pairs("scripts/layout.lua:1825", T(R["areas"])))
			if (Is(A["mode"], "cage")) cage_vol = cage_vol + N(A["svolume"]);
		cage_vol = cage_vol / Room_calc_walk_vol(T(R));

		double any_prob = StyleSel(STYLE, "cages", 0, 40, 70, 90);
		if (Is(R["pressure"], "high") || Odds(c, 20)) any_prob = any_prob * 1.5;
		if (Is(R["pressure"], "low") || Odds(c, 10)) any_prob = any_prob / 2.5;
		if (!Odds(c, any_prob)) return 0;

		if (R["is_cave"]) return 10;

		double per_prob = StyleSel(STYLE, "cages", 0, 15, 30, 60);
		per_prob = per_prob * (1 - cage_vol * 4);
		per_prob = per_prob * N(Pick(c, c.List({ 0.7, 0.9, 1.1, 1.4 })));
		return Clamp(1, per_prob, 99);
	}

	void try_extra_cages(const Value& R)
	{
		if (R["is_start"]) return;
		if (R["is_secret"]) return;

		Table* locs = c.New();
		for (const auto& [_, chunk] : Pairs("scripts/layout.lua:1872", T(R["floor_chunks"])))
		{
			const Value A = chunk["area"];
			if (!chunk["content"] && !chunk["is_bossy"] && !Chunk_is_slave(T(chunk)) &&
				!Chunk_is_must_walk(T(chunk), SEEDS) &&
				(!chunk["peer"] || !Chunk_is_must_walk(T(chunk["peer"]), SEEDS)) &&
				N(chunk["sw"]) >= 2 && N(chunk["sh"]) >= 2 && !chunk["content"] &&
				!(A["floor_group"] && A["floor_group"]["sink"]) && Odds(c, 35))
				locs->Insert(chunk);
		}
		for (const auto& [_, chunk] : Pairs("scripts/layout.lua:1888", T(R["closets"])))
			if (!chunk["content"] && !Chunk_is_slave(T(chunk))) locs->Insert(chunk);

		const double prob = extra_cage_prob(R, locs);
		for (const auto& [_, chunk] : Pairs("scripts/layout.lua:1899", locs))
			if (Odds(c, prob)) make_cage(chunk);
	}

	void try_secret_closets(const Value& R)
	{
		if (Empty(T(R["closet_items"]))) return;
		Table* locs = c.New();
		for (const auto& [_, chunk] : Pairs("scripts/layout.lua:1912", T(R["closets"])))
			if (!chunk["content"]) locs->Insert(chunk);
		Shuffle(c, locs);
		for (const auto& [_, item] : Pairs("scripts/layout.lua:1922", T(R["closet_items"])))
		{
			if (Empty(locs)) break;
			make_secret_closet(locs->Remove(1), item);
		}
	}

	void try_make_decor_closet(const Value& R, const Value& chunk)
	{
		Table* reqs = Chunk_base_reqs(c, T(chunk), chunk["from_dir"]);
		reqs->Set("kind", "picture");
		reqs->Set("env", Room_get_env(T(R)));
		if (R["theme"]["theme_override"]) reqs->Set("theme_override", R["theme"]["theme_override"]);

		const Value from_area = chunk["from_area"];
		if (from_area["floor_group"] && from_area["floor_group"]["wall_group"]) reqs->Set("group", from_area["floor_group"]["wall_group"]);
		if (from_area["is_porch"] || from_area["is_porch_neighbor"])
		{
			reqs->Set("porch", B(true));
			reqs->Set("height", N(from_area["ceil_h"]) - N(from_area["floor_h"]));
		}
		if (R["is_cave"]) reqs->Set("height", R["walkway_height"]);
		if (R["is_park"])
		{
			reqs->Set("height", c.Global("EXTREME_H"));
			if (R["is_natural_park"]) reqs->Set("group", "natural_walls");
		}

		T(chunk)->Set("prefab_def", Fab_pick(c, LEVEL, reqs, true));
		if (!chunk["prefab_def"])
		{
			reqs->Set("group", Value{});
			T(chunk)->Set("prefab_def", Fab_pick(c, LEVEL, reqs, true));
		}
		if (!chunk["prefab_def"]) return;

		T(chunk)->Set("content", "DECORATION");
		if (chunk["peer"] && !chunk["peer"]["content"])
		{
			T(chunk["peer"])->Set("content", chunk["content"]);
			T(chunk["peer"])->Set("prefab_def", chunk["prefab_def"]);
		}
	}

	void try_decor_closets(const Value& R)
	{
		Table* locs = c.New();
		if (!R["closet_mode"])
		{
			if (!Odds(c, StyleSel(STYLE, "pictures", 0, 45, 75, 100)) && !R["no_decor_closets"])
				T(R)->Set("closet_mode", "no_closets");
			else
				T(R)->Set("closet_mode", "has_closets");
		}
		if (R["closet_mode"] && Is(R["closet_mode"], "no_closets")) return;

		for (const auto& [_, chunk] : Pairs("scripts/layout.lua:2011", T(R["closets"])))
			if (!chunk["content"]) locs->Insert(chunk);
		Shuffle(c, locs);
		const double use_prob = 100;
		for (const auto& [_, chunk] : Pairs("scripts/layout.lua:2021", locs))
			if (Odds(c, use_prob)) try_make_decor_closet(R, chunk);
	}

	void try_secondary_importants(const Value& R)
	{
		if (!R["secondary_important"]) return;
		c.Print(ToString(R["secondary_important"]["kind"]) + " placed in ROOM_" + NumberText(N(R["id"])) + "\n");

		Table* usable_chunks = c.New();
		for (const auto& [_, chunk] : Pairs("scripts/layout.lua:2038", T(R["closets"])))
			if ((!chunk["content"] || Is(chunk["content"], "DECORATION")) && !Chunk_is_slave(T(chunk)))
				usable_chunks->Insert(chunk);
		if (Empty(usable_chunks)) return;

		const Value preferred_chunk = Pick(c, usable_chunks);
		Table* reqs = Chunk_base_reqs(c, T(preferred_chunk), preferred_chunk["from_dir"]);
		c.SetGlobal("reqs", reqs); // v20: assigned as a global
		reqs->Set("kind", "sec_quest");
		reqs->Set("group", R["secondary_important"]["kind"]);
		reqs->Set("shape", "U");
		const Value def = Fab_pick(c, LEVEL, reqs);
		if (def) T(preferred_chunk)->Set("prefab_def", def);
	}

	void pick_cavey_bling(const Value& R)
	{
		const double decor_prob = N(Pick(c, c.List({ 2, 6, 12, 24 })));
		for (const auto& [_, chunk] : Pairs("scripts/layout.lua:2331", T(R["floor_chunks"])))
			if (chunk["content"].IsNil() && !chunk["is_bossy"] && Odds(c, decor_prob)) try_decoration_in_chunk(chunk, true);
	}

	void tizzy_all_closets(const Value& R)
	{
		try_secret_closets(R);
		try_extra_cages(R);
		try_decor_closets(R);
		try_secondary_importants(R);
		for (const auto& [_, CL] : Pairs("scripts/layout.lua:2495", T(R["closets"])))
			if (!CL["content"]) kill_closet(CL);
	}

	void decor_early_pass(const Value& R)
	{
		switch_up_room(R);
		if (R["is_cave"] || R["is_park"])
		{
			pick_cavey_bling(R);
			tizzy_all_closets(R);
		}
	}

	void pick_wall_detail(const Value& R)
	{
		if (R["is_cave"]) return;
		if (R["is_outdoor"]) return;
		Value tab = Or(R["theme"]["wall_groups"], THEME["wall_groups"]);
		if (!R["theme"]["wall_groups"] && R["theme"]["theme_override"])
			tab = c.Global("GAME")["THEMES"][ob_resolve_theme_keyword(c, R["theme"]["theme_override"])]["wall_groups"];
		if (R["forced_wall_groups"]) tab = R["forced_wall_groups"];
		if (!tab) return;

		double prob = N(Or(THEME["wall_group_prob"], 35));
		if (Get(LEVEL, "autodetail_group_walls_factor"))
			prob = prob - Clamp(0, N(Get(LEVEL, "autodetail_group_walls_factor")), 35);
		if (PARAM["group_wall_prob"] && !Is(PARAM["group_wall_prob"], "fab_default"))
		{
			Table* m = c.New();
			m->Set("game", "doomish");
			const char* control = ob_match_game(c, m) ? "PREFAB_CONTROL" : "PREFAB_CONTROL_GENERIC";
			prob = prob * N(Or(c.Global(control)["WALL_GROUP_ODDS"][PARAM["group_wall_prob"]], 1));
		}
		prob = Clamp(0, prob, 100);

		for (const auto& [_, fg] : Pairs("scripts/layout.lua:2094", T(R["floor_groups"])))
			if (Odds(c, prob)) T(fg)->Set("wall_group", KeyByProbs(c, T(tab)));
	}

	Value grab_usable_sinks(const Value& R, const std::string& where)
	{
		const Value GAME = c.Global("GAME");
		Value theme = Get(LEVEL, "theme_name");
		if (R["theme"]["theme_override"]) theme = ob_resolve_theme_keyword(c, R["theme"]["theme_override"]);
		Value tab;
		if (where == "floor") tab = Or(R["theme"]["floor_sinks"], GAME["THEMES"][theme]["floor_sinks"]);
		else tab = Or(R["theme"]["ceiling_sinks"], GAME["THEMES"][theme]["ceiling_sinks"]);
		tab = Copy(c, tab);
		if (!tab)
		{
			c.Print("WARNING!! " + ToString(Get(LEVEL, "theme_name")) + " has no usable sinks!");
			return {};
		}
		const Value liquid = Get(LEVEL, "liquid");
		Table* keys = Keys(c, T(tab));
		// layout.lua:2129 iterates a plain sequence
		for (size_t i = 1; i <= keys->Length(); ++i)
		{
			const Value name = keys->Get(double(i));
			if (Is(name, "PLAIN")) continue;
			const Value sink = GAME["SINKS"][name];
			if (!sink) throw std::runtime_error("Unknown sink: " + ToString(name));
			if (Is(sink["mat"], "_LIQUID") || Is(sink["trim_mat"], "_LIQUID"))
			{
				if (!liquid) T(tab)->Set(name, 0);
				if (PARAM["liquid_sinks"])
				{
					if (Is(PARAM["liquid_sinks"], "no")) T(tab)->Set(name, 0);
					if (liquid)
					{
						if (liquid["damage"] && Is(PARAM["liquid_sinks"], "not_damaging")) T(tab)->Set(name, 0);
						if (liquid["damage"] && Get(LEVEL, "is_procedural_gotcha")) T(tab)->Set(name, 0);
					}
				}
			}
			if (sink["trim_mat"] && sink["trim_mat"] == R["main_tex"]) T(tab)->Set(name, {});
		}
		return tab;
	}

	void pick_floor_sinks(const Value& R)
	{
		if (R["is_cave"] || (R["is_outdoor"] && !R["is_street"])) return;
		const Value GAME = c.Global("GAME");
		for (const auto& [_, fg] : Pairs("scripts/layout.lua:2176", T(R["floor_groups"])))
		{
			if (N(fg["openness"]) < 0.4) continue;
			const Value tab = grab_usable_sinks(R, "floor");
			if (tab.IsNil()) return;
			Value name = KeyByProbs(c, T(tab));
			if (Odds(c, 75)) name = "PLAIN";
			if (!Is(name, "PLAIN"))
			{
				T(fg)->Set("sink", GAME["SINKS"][name]);
				if (!fg["sink"]) throw std::runtime_error("assertion failed: fg.sink");
			}
			if (fg["is_road"])
			{
				const Value street = GAME["THEMES"][Get(LEVEL, "theme_name")]["street_sinks"];
				if (!street)
				{
					c.Print("WARNING! No street sinks for theme " + ToString(Get(LEVEL, "theme_name")) + ".\n");
					return;
				}
				T(fg)->Set("sink", GAME["SINKS"][KeyByProbs(c, T(street))]);
			}
		}
	}

	void pick_ceiling_sinks(const Value& R)
	{
		if (R["is_cave"] || R["is_outdoor"]) return;
		for (const auto& [_, cg] : Pairs("scripts/layout.lua:2209", T(R["ceil_groups"])))
		{
			if (N(cg["openness"]) < 0.4) continue;
			const double height = N(cg["h"]) - N(cg["max_floor_h"]);
			if (height < 128) continue;
			const Value tab = grab_usable_sinks(R, "ceiling");
			if (tab.IsNil()) return;
			Value name = KeyByProbs(c, T(tab));
			if (Odds(c, 75)) name = "PLAIN";
			if (!Is(name, "PLAIN"))
			{
				T(cg)->Set("sink", c.Global("GAME")["SINKS"][name]);
				if (!cg["sink"]) throw std::runtime_error("assertion failed: cg.sink");
				for (const auto& [_2, chunk] : Pairs("scripts/layout.lua:2229", T(R["ceil_chunks"])))
					if (chunk["area"]["ceil_group"] == cg && !chunk["content"]) T(chunk)->Set("content", "NOTHING");
			}
		}
	}

	Value pick_lamp(Table* reqs, const Value& theme_override, bool porch)
	{
		const Value light_group = Get(LEVEL, "light_group");
		if (light_group && !Empty(T(light_group))) reqs->Set("light_color", KeyByProbs(c, T(light_group)));
		if (theme_override) reqs->Set("theme_override", theme_override);
		Value def = Fab_pick(c, LEVEL, reqs, true);
		if (!def)
		{
			reqs->Set("light_color", {});
			def = Fab_pick(c, LEVEL, reqs, true);
		}
		// v20: select_lamp_for_porch returns a third pick
		if (porch) return Fab_pick(c, LEVEL, reqs, true);
		return def;
	}

	Value select_lamp_for_group(const Value& R, const Value& cg)
	{
		Table* reqs = c.New();
		reqs->Set("kind", "light");
		reqs->Set("where", "point");
		reqs->Set("size", 80);
		reqs->Set("height", N(cg["h"]) - N(cg["max_floor_h"]));
		reqs->Set("env", Room_get_env(T(R)));
		return pick_lamp(reqs, R["theme"]["theme_override"], false);
	}

	Value select_lamp_for_porch(const Value& A)
	{
		Table* reqs = c.New();
		reqs->Set("kind", "light");
		reqs->Set("where", "point");
		reqs->Set("size", 80);
		reqs->Set("height", N(A["ceil_h"]) - N(A["floor_h"]));
		reqs->Set("env", "building");
		return pick_lamp(reqs, A["room"]["theme"]["theme_override"], true);
	}

	void pick_decorative_bling(const Value& R)
	{
		double decor_prob = N(Pick(c, c.List({ 20, 55, 90 })));
		if (PARAM["point_prob"] && !Is(PARAM["point_prob"], "fab_default"))
		{
			const Value p = PARAM["point_prob"];
			if (Is(p, "fab_heaps")) decor_prob = 90;
			else if (Is(p, "fab_more")) decor_prob = 75;
			else if (Is(p, "fab_few")) decor_prob = 35;
			else if (Is(p, "fab_rare")) decor_prob = 15;
			else if (Is(p, "fab_none")) decor_prob = 0;
			else throw std::runtime_error("attempt to perform arithmetic on local 'decor_prob' (a nil value)");
		}
		decor_prob = Clamp(0, decor_prob / (N(Get(LEVEL, "autodetail_group_walls_factor")) / 2), 100);
		for (const auto& [_, chunk] : Pairs("scripts/layout.lua:2320", T(R["floor_chunks"])))
			if (chunk["content"].IsNil() && !chunk["is_bossy"] && Odds(c, decor_prob)) try_decoration_in_chunk(chunk, false);
	}

	void pick_ceiling_lights(const Value& R)
	{
		if (R["is_cave"] || R["is_park"]) return;
		const double prob = N(Or(Or(R["theme"]["ceil_light_prob"], THEME["ceil_light_prob"]), 50));

		for (const auto& [_, cg] : Pairs("scripts/layout.lua:2346", T(R["ceil_groups"])))
		{
			if (!Odds(c, prob)) continue;
			const Value def = select_lamp_for_group(R, cg);
			if (!def) continue;
			for (const auto& [_2, chunk] : Pairs("scripts/layout.lua:2352", T(R["ceil_chunks"])))
			{
				if (Ne(chunk["area"]["ceil_group"], cg)) continue;
				if (chunk["content"]) continue;
				if (chunk["floor_below"] && chunk["floor_below"]["content"]) continue;
				if (N(def["height"]) > N(chunk["area"]["ceil_h"]) - N(chunk["area"]["floor_h"])) continue;
				Table* ck = T(chunk);
				ck->Set("content", "DECORATION");
				ck->Set("prefab_def", def);
				ck->Set("prefab_dir", 2);
				T(chunk["area"])->Set("bump_light", 16);
				ck->Set("ceil_above", B(true));
			}
		}

		if (R["is_outdoor"])
		{
			for (const auto& [_, A] : Pairs("scripts/layout.lua:2375", T(R["areas"])))
				if (A["is_porch"])
				{
					if (!Odds(c, prob)) continue;
					T(A)->Set("lamp_def", select_lamp_for_porch(A));
				}
			for (const auto& [_, chunk] : Pairs("scripts/layout.lua:2385", T(R["floor_chunks"])))
				if (chunk["area"]["lamp_def"])
				{
					if (chunk["content"]) continue;
					if (chunk["floor_below"] && chunk["floor_below"]["content"]) continue;
					if (N(chunk["area"]["lamp_def"]["height"]) > N(chunk["area"]["ceil_h"]) - N(chunk["area"]["floor_h"])) continue;
					Table* ck = T(chunk);
					ck->Set("content", "DECORATION");
					ck->Set("kind", "ceil");
					ck->Set("prefab_def", chunk["area"]["lamp_def"]);
					ck->Set("prefab_dir", 2);
					T(chunk["area"])->Set("bump_light", 16);
					ck->Set("ceil_above", B(true));
				}
		}
	}

	void unsink_chunk(const Value& chunk, const std::string& where)
	{
		const Value corner_field(where + "_inner");
		for (double cx = N(chunk["sx1"]); cx <= N(chunk["sx2"]) + 1; ++cx)
			for (double cy = N(chunk["sy1"]); cy <= N(chunk["sy2"]) + 1; ++cy)
			{
				Table* corner = Corner_lookup(LEVEL, cx, cy);
				if (!corner) throw std::runtime_error("assertion failed: corner");
				corner->Set(corner_field, {});
			}
	}

	void unsink_importants(const Value& R)
	{
		for (const auto& [_, chunk] : Pairs("scripts/layout.lua:2433", T(R["floor_chunks"])))
			if ((chunk["content"] && !Is(chunk["content"], "NOTHING")) || chunk["is_bossy"])
			{
				unsink_chunk(chunk, "floor");
				if (chunk["peer"]) unsink_chunk(chunk["peer"], "floor");
			}
	}

	void fix_stair_lighting(const Value& R)
	{
		for (const auto& [_, chunk] : Pairs("scripts/layout.lua:2446", T(R["stairs"])))
			if (chunk["from_area"]["bump_light"] && chunk["dest_area"]["bump_light"])
				T(chunk["area"])->Set("bump_light", chunk["from_area"]["bump_light"]);
	}

	void pick_posts(const Value& R)
	{
		if (!R["is_outdoor"]) return;
		if (R["is_cave"]) return;
		if (!THEME["fence_posts"]) c.Print("WARNING!!! No fence_posts table for theme: " + ToString(Get(LEVEL, "theme_name")) + "\n");
	}

	void decor_later_pass(const Value& R)
	{
		if (R["is_cave"] || R["is_park"]) return;
		// tizzy_up_normal_room
		pick_posts(R);
		pick_wall_detail(R);
		pick_floor_sinks(R);
		pick_ceiling_sinks(R);
		unsink_importants(R);
		pick_decorative_bling(R);
		pick_ceiling_lights(R);
		fix_stair_lighting(R);
		tizzy_all_closets(R);
	}
};
}

// layout.lua:1348
void Layout_decorate_rooms(Context& c, Table* LEVEL, int pass, const Value& SEEDS)
{
	Decor decor{ c, LEVEL, pass, SEEDS };
	for (const auto& [_, R] : Pairs("scripts/layout.lua:2525", T(Get(LEVEL, "rooms"))))
	{
		if (pass == 1) decor.decor_early_pass(R);
		else decor.decor_later_pass(R);
	}
}
}
