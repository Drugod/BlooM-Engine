// SPDX-License-Identifier: GPL-3.0-or-later
// Port of Obsidian v20 scripts/obsidian.lua:123-256 (cdb1b64d).
// Copyright (C) 2006-2017 Andrew Apted and the Obsidian team.
// GPL-2.0-or-later, used under the GPLv3 option.
#include "v20_obsidian.h"

namespace BloomProc::Obsidian::V20
{
// obsidian.lua:123
bool ob_match_word_or_table(const Value& tab, const Value& conf)
{
	if (tab.IsTable())
	{
		const Value value = tab[conf];
		return value.Truthy() && value.AsNumber() > 0;
	}
	return tab == conf;
}

namespace
{
// Shared shape of ob_match_game/engine/port: plain or negated word, a table
// of words, and the "extends" chain of the current definition.
bool MatchExtended(Context& c, Value wanted, const char* configKey, const char* defsName)
{
	bool result = true;
	if (wanted.IsString() && !wanted.AsString().empty() && wanted.AsString()[0] == '!')
	{
		wanted = Value(std::string_view(wanted.AsString()).substr(1));
		result = !result;
	}
	const Value current = c.Global("OB_CONFIG")[configKey];
	if (ob_match_word_or_table(wanted, current)) return result;

	const Value defs = c.Global(defsName);
	Value def = defs[current];
	while (def)
	{
		if (!def["extends"]) break;
		if (ob_match_word_or_table(wanted, def["extends"])) return result;
		def = defs[def["extends"]];
	}
	return !result;
}
}

// obsidian.lua:133
bool ob_match_game(Context& c, Table* T)
{
	const Value game = T->Get("game");
	if (!game) return true;
	if (game == Value("any")) return true;

	// special check: if required game is "doomish" then allow any of the DOOM games
	if (game == Value("doomish"))
	{
		Table* doomish = c.New();
		doomish->Set("doom1", 1);
		doomish->Set("doom2", 1);
		T->Set("game", doomish);
	}
	return MatchExtended(c, T->Get("game"), "game", "OB_GAMES");
}

// obsidian.lua:176
bool ob_match_engine(Context& c, Table* T)
{
	Value engine = T->Get("engine");
	if (!engine) return true;
	if (engine == Value("any")) return true;
	// Compatibility stub for old "gzdoom" selection
	if (engine == Value("gzdoom")) engine = "zdoom";
	return MatchExtended(c, engine, "engine", "OB_ENGINES");
}

// obsidian.lua:218
bool ob_match_port(Context& c, Table* T)
{
	const Value port = T->Get("port");
	if (!port) return true;
	if (port == Value("any")) return true;
	return MatchExtended(c, port, "port", "OB_PORTS");
}

// obsidian.lua:373
bool ob_match_level_theme(Context& c, Table* LEVEL, Table* T, const Value& override)
{
	const Value wanted = T->Get("theme");
	if (!wanted) return true;
	if (wanted == Value("any")) return true;

	// if match theme toggle is disabled, everything qualifies
	if (c.Global("PARAM")["bool_fab_match_theme"] == Value(0)) return true;

	Value level_theme_name = Index(LEVEL, "theme_name");
	if (override) level_theme_name = override;

	Value theme = wanted;
	bool result = true;
	if (theme.IsString() && !theme.AsString().empty() && theme.AsString()[0] == '!')
	{
		theme = Value(std::string_view(theme.AsString()).substr(1));
		result = !result;
	}

	auto is = [](const Value& v, const char* s) { return v.IsString() && v.AsString() == s; };
	if (is(level_theme_name, "deimos") && (is(theme, "tech") || is(theme, "hell") || is(theme, "any") || !theme))
		return result;
	if (is(level_theme_name, "flesh") && (is(theme, "urban") || is(theme, "hell") || is(theme, "any") || !theme))
		return result;
	if (is(level_theme_name, "egypt") && (is(theme, "any") || is(theme, "hell") || !theme))
		return result;

	if (ob_match_word_or_table(theme, level_theme_name)) return result;
	return !result;
}

// obsidian.lua:456. The loop reads the VALUES of feat_tab: for a scalar
// T.feature the table is { [feature]=1 } and PARAM[1] is consulted.
bool ob_match_feature(Context& c, Table* T)
{
	const Value feature = T->Get("feature");
	if (!feature) return true;

	Value feat_tab = feature;
	if (!feat_tab.IsTable())
	{
		Table* wrapped = c.New();
		wrapped->Set(feature, 1);
		feat_tab = wrapped;
		T->Set("feature", feat_tab);
	}

	const Value PARAM = c.Global("PARAM");
	for (const auto& [_, name] : Pairs("scripts/obsidian.lua:468", feat_tab.AsTable()))
	{
		const Value param = PARAM[name];
		if (param.IsNil() || param == Value::Boolean(false)) return false;
	}
	return true;
}
}
