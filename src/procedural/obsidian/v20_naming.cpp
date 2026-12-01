// SPDX-License-Identifier: GPL-3.0-or-later
// Port of Obsidian v20 (cdb1b64d) scripts/naming.lua:8634-8959 (namelib
// generator and Naming_grab_one). The word tables (namelib.NAMES, SYLLABLES,
// ...) are data. Copyright (C) 2006-2017 Andrew Apted, 2018-2022 the
// Obsidian team. GPL-2.0-or-later, used under the GPLv3 option.
#include "v20_prepare.h"

#include "v20_luastr.h"

#include <stdexcept>
#include <tuple>

namespace BloomProc::Obsidian::V20
{
namespace
{
Table* T(const Value& v) { return v.AsTable(); }

std::string Text(const Value& v) { return v.AsString(); }

// naming.lua:8634
std::string generate_unique_noun(Context& c, std::string_view mode)
{
	const Value namelib = c.Global("namelib");

	auto make_placelike_syllable = [&](std::string_view style) -> std::string {
		if (style == "anglican") return Text(KeyByProbs(c, T(namelib["SYLLABLES"]["a"])));
		if (style == "exotic") return Text(KeyByProbs(c, T(namelib["SYLLABLES"]["e"])));
		return {}; // v20 returns nil, never reached
	};

	auto make_random_hashes = [&](double a, double) -> std::string {
		std::string hash_string;
		Table* number_list = c.List({ "0", "1", "2", "3", "4", "5", "6", "7", "8", "9" });
		Table* alphabet_list = c.List({ "A", "B", "C", "D", "E", "F", "G", "H", "I", "J", "K", "L", "M", "N", "O", "P", "Q", "R", "S",
										"T", "U", "V", "W", "X", "Y", "Z" });
		auto fetch_a_digit = [&]() -> std::string {
			if (Odds(c, 75)) return Text(Pick(c, number_list));
			return Text(Pick(c, alphabet_list));
		};
		if (a == 0)
			hash_string = fetch_a_digit();
		else
		{
			if (Odds(c, 20)) hash_string = "-";
			hash_string = hash_string + fetch_a_digit();
		}
		return hash_string;
	};

	std::string name;
	double syllable_count = 0;
	if (mode == "anglican")
		syllable_count = 2;
	else if (mode == "exotic")
		syllable_count = Pick(c, c.List({ 2, 2, 2, 2, 3, 3, 3, 3, 3, 3, 4 })).AsNumber();

	double i = 1;
	if (mode == "anglican" || mode == "exotic")
	{
		do
		{
			name = name + make_placelike_syllable(mode);
			i = i + 1;
		} while (!(i > syllable_count));
	}

	name = LuaStr::Gsub(name, "^%l", [](const std::vector<LuaStr::Capture>& cap) -> std::optional<std::string> { return LuaStr::Upper(cap[0].text); });

	if (mode == "community_members")
	{
		Table* probs = c.New();
		probs->Set("c", 6);
		probs->Set("r", 2);
		probs->Set("o", 2);
		const std::string choice = Text(KeyByProbs(c, probs));
		const Value members = namelib["COMMUNITY_MEMBERS"];
		if (choice == "c")
			name = Text(Pick(c, T(members["contributors"])));
		else if (choice == "r")
			name = Text(Pick(c, T(members["regulars"])));
		else if (choice == "o")
			name = Text(Pick(c, T(members["oblige_folks"])));
	}

	double x = 0;
	std::string num_string;
	if (mode == "number")
	{
		// pick numbers
		const double num_length = Pick(c, c.List({ 1, 2, 3, 3, 4, 4, 5, 6 })).AsNumber();
		while (x < num_length)
		{
			// don't accept 0's for the first one
			if (num_string.empty())
				num_string = NumberText(Irange(c, 1, 9));
			else
				num_string = num_string + NumberText(Irange(c, 0, 9));
			x = x + 1;
		}
		name = num_string;
	}
	else if (mode == "serial")
	{
		const double num_length = Pick(c, c.List({ 3, 4, 4, 5, 5, 5, 6, 7, 8 })).AsNumber();
		while (x < num_length)
		{
			num_string = num_string + make_random_hashes(x, num_length);
			x = x + 1;
		}
		name = num_string;
	}

	return name;
}

// naming.lua:8742
std::string fix_up(Context& c, std::string name)
{
	// convert "_" to "-",
	name = LuaStr::Gsub(name, "_ ", "-");
	name = LuaStr::Gsub(name, "_", "-");

	// convert "A" to "AN" where necessary
	name = LuaStr::Gsub(name, "^[aA] ([aAeEiIoOuU])", "An %1");

	// the "+s" means to add "S" to a word (pluralize it)
	name = LuaStr::Gsub(name, "s%+s", "s");
	name = LuaStr::Gsub(name, "x%+s", "xes");
	name = LuaStr::Gsub(name, "z%+s", "zes");
	name = LuaStr::Gsub(name, "ay%+s", "ays");
	name = LuaStr::Gsub(name, "oy%+s", "ays");
	name = LuaStr::Gsub(name, "y%+s", "ies");
	name = LuaStr::Gsub(name, "%+s", "s");

	// the "/s" means to remove a trailing "S" from a word
	name = LuaStr::Gsub(name, "ies/s", "y");
	name = LuaStr::Gsub(name, "s/s", "");
	name = LuaStr::Gsub(name, "/s", "");

	// the replacement is evaluated (and the RNG used) even without a match
	name = LuaStr::Gsub(name, "NOUNGENANGLICAN", generate_unique_noun(c, "anglican"));
	name = LuaStr::Gsub(name, "NOUNGENEXOTIC", generate_unique_noun(c, "exotic"));
	name = LuaStr::Gsub(name, "NOUNMEMBERS", generate_unique_noun(c, "community_members"));

	name = LuaStr::Gsub(name, "NOUNNUMBER", generate_unique_noun(c, "number"));
	name = LuaStr::Gsub(name, "NOUNSERIAL", generate_unique_noun(c, "serial"));
	return name;
}

std::string LowerWord(const std::string& w)
{
	std::string low = LuaStr::Lower(w);
	// truncate to 4 letters
	if (low.size() > 4) low = LuaStr::Sub(low, 1, 4);
	return low;
}

// naming.lua:8774
void split_word(Context& c, Table* tab, const std::string& word)
{
	const Value IGNORE_WORDS = c.Global("namelib")["IGNORE_WORDS"];
	for (const auto& caps : LuaStr::Gmatch(word, "%a+"))
	{
		const std::string low0 = LuaStr::Lower(caps[0].text);
		if (!IGNORE_WORDS[Value(low0)])
		{
			const std::string low = LowerWord(caps[0].text);
			const Value old = tab->Get(Value(low));
			tab->Set(Value(low), (old ? old.AsNumber() : 0) + 1);
		}
	}
}

// naming.lua:8790
bool match_parts(const std::string& word, const Table* parts)
{
	const auto words = LuaStr::Gmatch(word, "%a+");
	for (const auto& [p, _] : Pairs("scripts/naming.lua:8791", parts))
	{
		for (const auto& caps : words)
			if (p == Value(LowerWord(caps[0].text))) return true;
	}
	return false;
}

// naming.lua:8810
std::pair<std::string, Table*> one_from_pattern(Context& c, const Value& DEF)
{
	std::string name;
	Table* words = c.New();

	const std::string pattern = Text(KeyByProbs(c, T(DEF["patterns"])));
	size_t pos = 1;

	while (pos <= pattern.size())
	{
		char ch = pattern[pos - 1];
		pos = pos + 1;

		if (ch != '%')
			name += ch;
		else
		{
			if (!(pos <= pattern.size())) throw std::runtime_error("assertion failed!");
			ch = pattern[pos - 1];
			pos = pos + 1;

			if (!LuaStr::Match(std::string(1, ch), "%a")) throw std::runtime_error("Bad naming pattern: expected letter after %");

			const Value lex = DEF["lexicon"][Value(std::string(1, ch))];
			if (!lex) throw std::runtime_error("Naming theme is missing letter: " + std::string(1, ch));

			const std::string w = Text(KeyByProbs(c, T(lex)));
			name = name + w;

			split_word(c, words, w);
		}
	}

	return { name, words };
}

// naming.lua:8849
std::string choose_one(Context& c, const Value& DEF, double max_len)
{
	const Value PARAM = c.Global("PARAM");
	if (PARAM["bool_whole_names_only"] && !(PARAM["bool_whole_names_only"] == Value(0)))
		return Text(KeyByProbs(c, T(DEF["lexicon"]["s"])));

	std::string name;
	Table* parts = nullptr;

	do
	{
		std::tie(name, parts) = one_from_pattern(c, DEF);
	} while (!(double(name.size()) <= max_len));

	// adjust probabilities
	for (const auto& [ch, word_tab] : Pairs("scripts/naming.lua:8861", T(DEF["lexicon"])))
	{
		const Value d = DEF["divisors"][ch];
		const double divisor = d ? d.AsNumber() : 10;

		for (const auto& [w, prob] : Pairs("scripts/naming.lua:8864", T(word_tab)))
		{
			if (match_parts(Text(w), parts)) T(DEF["lexicon"][ch])->Set(w, prob.AsNumber() / divisor);
		}
	}

	return fix_up(c, name);
}

// naming.lua:8875
Table* merge_theme(Context& c, const std::string& theme_name)
{
	const Value namelib = c.Global("namelib");
	// verify the theme name
	if (!namelib["NAMES"][Value(theme_name)]) throw std::runtime_error("namelib.generate: unknown theme: " + theme_name);

	Table* theme = c.New();

	const Value game_names = c.Global("GAME")["NAMES"];
	Table* sources = c.List({ namelib["NAMES"], game_names ? game_names : Value(c.New()) });

	// always merge in the "COMMON" theme before the main one
	for (const auto& [_, S] : Pairs("scripts/naming.lua:8886", sources))
	{
		if (S["COMMON"]) DeepMerge(c, theme, T(S["COMMON"]));
	}

	// now merge in the actual specific theme
	for (const auto& [_, S] : Pairs("scripts/naming.lua:8893", sources))
	{
		if (S[Value(theme_name)]) DeepMerge(c, theme, T(S[Value(theme_name)]));
	}

	return theme;
}

// naming.lua:8903
Table* generate(Context& c, const std::string& theme_name, double count, double max_len)
{
	const Value DEF = merge_theme(c, theme_name);

	Table* list = c.New();

	for (double i = 1; i <= count; ++i)
	{
		std::string name;
		do
			name = choose_one(c, DEF, max_len);
		while (HasElem(list, Value(name)));

		list->Insert(Value(name));
	}

	return list;
}
}

// naming.lua:8946
void Naming_init(Context& c)
{
	T(c.Global("namelib"))->Set("cache", c.New());
}

// naming.lua:8951
Value Naming_grab_one(Context& c, const std::string& theme)
{
	Table* cache = T(c.Global("namelib")["cache"]);
	if (!cache) throw std::runtime_error("assertion failed!");

	if (!cache->Get(Value(theme)) || Empty(T(cache->Get(Value(theme))))) cache->Set(Value(theme), generate(c, theme, 30, 40));

	return T(cache->Get(Value(theme)))->Remove(1);
}
}
