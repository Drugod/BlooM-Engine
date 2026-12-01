// SPDX-License-Identifier: GPL-3.0-or-later
// Port of Obsidian v20 (cdb1b64d) scripts/prefab.lua:2722-3110 (prefab
// selection). Copyright (C) 2006-2017 Andrew Apted, 2018-2022
// MsrSgtShooterPerson and the Obsidian team. GPL-2.0-or-later, used under the
// GPLv3 option.
#include "v20_prefab.h"

#include "v20_obsidian.h"

#include <cmath>
#include <functional>

namespace BloomProc::Obsidian::V20
{
using namespace Lua;

// prefab.lua:2722
Table* Fab_find_matches(Context& c, Table* LEVEL, Table* reqs, Table* match_state)
{
	const Value PARAM = c.Global("PARAM");
	Table* STYLE = T(c.Global("STYLE"));
	auto req = [&](const char* key) { return reqs->Get(key); };

	auto match_size = [&](Table* def) {
		// "point" prefabs match the real size (a square)
		if (Is(def->Get("where"), "point"))
			return N(Or(def->Get("size"), 0)) <= N(Or(req("size"), 0));

		const double sw = Int(N(Or(def->Get("seed_w"), 1)));
		const double sh = Int(N(Or(def->Get("seed_h"), 1)));
		const double req_w = Int(N(Or(req("seed_w"), 1)));
		const double req_h = Int(N(Or(req("seed_h"), 1)));

		// "diagonal" prefabs need an exact same square
		if (Is(def->Get("where"), "diagonal")) return sw == sh && sw == req_w && sh == req_h;

		if (!(sw == req_w || (def->Get("x_fit") && sw < req_w))) return false;
		// "edge" prefabs only check width
		if (Is(def->Get("where"), "edge")) return true;
		if (!(sh == req_h || (def->Get("y_fit") && sh < req_h))) return false;
		return true;
	};

	auto match_height = [&](Table* def) {
		if (def->Get("delta_h") && req("max_delta_h") && std::fabs(N(def->Get("delta_h"))) > N(req("max_delta_h")))
			return false;
		const Value height = def->Get("height");
		if (height.IsTable())
		{
			const Value req_h = req("height");
			if (req_h.IsNil()) return false;
			return N(At(height, 1)) <= N(req_h) && N(req_h) <= N(At(height, 2));
		}
		return N(Or(height, 0)) <= N(Or(req("height"), 0));
	};

	std::function<bool(const Value&, Value)> match_environment = [&](const Value& req_k, Value def_k) -> bool {
		// for this, the prefab definition says the *required* thing
		if (def_k.IsNil() || Is(def_k, "any")) return true;
		if (req_k.IsNil()) return false;
		if (Is(def_k, "nature"))
		{
			if (match_environment(req_k, "park")) return true;
			if (match_environment(req_k, "cave")) return true;
		}
		if (Is(def_k, "outdoor"))
		{
			if (match_environment(req_k, "park")) return true;
			if (match_environment(req_k, "courtyard")) return true;
		}
		// negated check?
		if (def_k.AsString().starts_with('!'))
		{
			def_k = Value(std::string_view(def_k.AsString()).substr(1));
			return !match_environment(def_k, req_k);
		}
		return def_k == req_k;
	};

	// prefab.lua:2805. The table<-table branch tests the undefined global
	// 'ref_k' in v20, so it is never taken.
	std::function<bool(const Value&, const Value&)> match_word_or_table = [&](const Value& req_k, const Value& def_k) -> bool {
		if (req_k.IsTable() && def_k)
		{
			for (const auto& [r2, _] : Pairs("scripts/prefab.lua:2808", req_k.AsTable()))
				if (match_word_or_table(r2, def_k)) return true;
			return false;
		}
		return def_k == req_k;
	};

	auto match_requirements = [&](Table* def) -> double {
		const Value kind = def->Get("kind");
		if (!kind) throw std::runtime_error("assertion failed: def.kind");

		if (def->Get("jump_crouch") && def->Get("jump_crouch") == B(true))
		{
			if (!PARAM["bool_jump_crouch"]) { def->Set("use_prob", 0); return 0; }
			if (PARAM["bool_jump_crouch"] == Value(0)) { def->Set("use_prob", 0); return 0; }
		}

		if (req("kind") != kind) return 0;

		// placement check
		if (!def->Get("where")) return 0;
		if (!match_word_or_table(req("where"), def->Get("where"))) return 0;

		if (!match_size(def)) return 0;
		if (!match_height(def)) return 0;

		if (!match_word_or_table(req("group"), def->Get("group"))) return 0;
		if (!match_word_or_table(req("shape"), def->Get("shape"))) return 0;
		if (!match_word_or_table(req("key"), def->Get("key"))) return 0;

		if (def->Get("item_kind") && req("item_kind") != def->Get("item_kind")) return 0;

		if (!match_environment(req("env"), def->Get("env"))) return 0;
		if (!match_environment(req("neighbor"), def->Get("neighbor"))) return 0;

		if (def->Get("open_to_sky") && !req("open_to_sky")) return 0;

		// hallway stuff
		if (req("door") != def->Get("door")) return 0;
		if (req("secret") != def->Get("secret")) return 0;

		if (def->Get("no_door") && req("has_door")) return 0;

		// liquid check
		if (def->Get("liquid"))
		{
			const Value liquid = Get(LEVEL, "liquid");
			if (!liquid) { def->Set("use_prob", 0); return 0; }
			if (Is(def->Get("liquid"), "harmless") && liquid["damage"]) return 0;
			if (Is(def->Get("liquid"), "harmful") && !liquid["damage"]) return 0;
		}

		if (Is(def->Get("on_liquids"), "never") && Is(req("on_liquids"), "liquid")) return 0;
		if (Is(def->Get("on_liquids"), "only") && !Is(req("on_liquids"), "liquid")) return 0;

		// sink check
		if (req("is_sink") && Is(def->Get("sink_mode"), "never")) return 0;
		if (Is(req("is_sink"), "liquid") && Is(def->Get("sink_mode"), "never_liquids")) return 0;
		if (Is(req("is_sink"), "sky") && Is(def->Get("sink_mode"), "never_sky")) return 0;

		// darkness check
		if (def->Get("dark_map") && !Get(LEVEL, "is_dark")) { def->Set("use_prob", 0); return 0; }

		if (req("is_road") && !def->Get("can_be_on_roads")) return 0;

		if (req("scenic") && Is(def->Get("scenic_mode"), "never")) return 0;
		if (!req("scenic") && Is(def->Get("scenic_mode"), "only")) return 0;

		if (req("on_stairs") && Is(def->Get("on_stairs"), "never")) return 0;

		if (def->Get("has_teleporter") && Is(PARAM["teleporters"], "none")) return 0;

		if (req("group") && Is(req("group"), "natural_park") && Is(def->Get("park_mode"), "no_nature")) return 0;

		if (req("deep") && def->Get("deep") && N(def->Get("deep")) > N(req("deep"))) return 0;

		if (def->Get("need_solid_depth") && !req("solid_depth")) return 0;
		if (req("solid_depth") && def->Get("need_solid_depth") && N(def->Get("need_solid_depth")) > N(req("solid_depth")))
			return 0;

		if (req("no_top_fit") && Is(def->Get("z_fit"), "top")) return 0;
		if (req("filled_ceiling") && def->Get("plain_ceiling")) return 0;
		if (req("porch") && Is(def->Get("in_porches"), "never")) return 0;

		if (req("light_color") && def->Get("light_color") != req("light_color")) return 0;

		// climate-theme fabs
		const Value outdoor_theme = req("outdoor_theme");
		const Value def_theme = def->Get("outdoor_theme");
		if (!outdoor_theme)
		{
			if (def_theme && !Is(def_theme, "temperate")) return 0;
		}
		else
		{
			for (const char* climate : { "temperate", "snow", "desert" })
				if (Is(outdoor_theme, climate) && def_theme && !Is(def_theme, climate)) return 0;
		}
		return 1;
	};

	auto style_factor = [&](Table* def) {
		if (!def->Get("style")) return 1.0;
		Value style_tab = def->Get("style");
		if (!style_tab.IsTable())
		{
			Table* wrapped = c.New();
			wrapped->Insert(def->Get("style"));
			style_tab = wrapped;
			def->Set("style", style_tab);
		}
		double factor = 1.0;
		for (const auto& [_, name] : Pairs("scripts/prefab.lua:2986", T(style_tab)))
		{
			if (Index(STYLE, name).IsNil()) throw std::runtime_error("Unknown style name in prefab def: " + name.AsString());
			factor = factor * StyleSel(STYLE, name.AsString(), 0, 0.28, 1.0, 3.5);
		}
		return factor;
	};

	auto prob_for_match = [&](Table* def, const Value& theme_override) -> double {
		if (!def->Get("use_prob")) throw std::runtime_error("assertion failed: def.use_prob");
		double prob = N(def->Get("use_prob"));
		if (prob <= 0) return 0;

		const double factor = style_factor(def);

		if (!ob_match_level_theme(c, LEVEL, def, theme_override)) return 0;
		if (!ob_match_feature(c, def)) return 0;
		if (factor <= 0)
		{
			def->Set("use_prob", 0);
			return 0;
		}

		if (N(Or(def->Get("rank"), 0)) < N(match_state->Get("rank"))) return 0;

		prob = prob * match_requirements(def);
		prob = prob * factor;
		return prob;
	};

	if (!req("kind")) throw std::runtime_error("assertion failed: reqs.kind");

	Table* tab = c.New();
	for (const auto& [name, def] : Pairs("scripts/prefab.lua:3027", T(Get(LEVEL, "PREFABS"))))
	{
		const double prob = prob_for_match(T(def), req("theme_override"));
		if (prob > 0)
		{
			// a higher rank overrides anything lower
			if (N(Or(def["rank"], 0)) > N(match_state->Get("rank")))
			{
				match_state->Set("rank", def["rank"]);
				tab = c.New();
			}
			tab->Set(name, prob);
		}
	}
	return tab;
}

// prefab.lua:3048
Value Fab_pick(Context& c, Table* LEVEL, Table* reqs, bool allow_none)
{
	Table* tab = c.New();
	Table* match_state = c.New();
	match_state->Set("rank", 0);

	Value cur_req = reqs;
	reqs->Set("game", c.Global("OB_CONFIG")["game"]);

	const Value GAME = c.Global("GAME");
	while (cur_req)
	{
		// keep the earliest matches (they override later matches)
		MergeMissing(tab, Fab_find_matches(c, LEVEL, T(cur_req), match_state));

		if (cur_req["key"])
		{
			if (GAME["GENERIC_REQS"])
			{
				for (const auto& [_, v] : Pairs("scripts/prefab.lua:3065", T(GAME["GENERIC_REQS"])))
					if (cur_req["key"] == v["rkind"])
					{
						T(cur_req)->Set("key", v["kind"]);
						break;
					}
				MergeMissing(tab, Fab_find_matches(c, LEVEL, T(cur_req), match_state));
			}
		}
		cur_req = cur_req["alt_req"];
	}

	if (Empty(tab))
	{
		if (allow_none) return {};
		throw std::runtime_error("No matching prefabs for: " + reqs->Get("kind").AsString());
	}

	if (reqs->Get("NONE_prob")) tab->Set("NONE", reqs->Get("NONE_prob"));

	Value name;
	const Value want_fab = reqs->Get("want_fab");
	if (want_fab && N(Or(tab->Get(want_fab), 0)) > 0) name = want_fab;
	else name = KeyByProbs(c, tab);

	if (Is(name, "NONE")) return {};

	const Value def = c.Global("PREFABS")[name];
	if (!def) throw std::runtime_error("assertion failed: PREFABS[name]");
	return def;
}
}
