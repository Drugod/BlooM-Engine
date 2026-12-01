// SPDX-License-Identifier: GPL-3.0-or-later
// Lua 5.1 string patterns, as used by the LuaJIT of Obsidian v20
// (string.find/match/gmatch/gsub). Port of the matcher in Lua 5.1 lstrlib.c,
// Copyright (C) 1994-2012 Lua.org, PUC-Rio (MIT licence).
#pragma once

#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace BloomProc::Obsidian::V20::LuaStr
{
// A capture: text, or a position capture "()" (1-based).
struct Capture
{
	std::string text;
	long long position = 0; // > 0 for a position capture
	bool IsPosition() const { return position > 0; }
};

struct MatchResult
{
	size_t start = 0; // 0-based index of the first matched character
	size_t end = 0;	  // one past the last matched character
	std::vector<Capture> captures; // explicit captures only
};

// string.find(s, pattern, init) with plain == false; init is 1-based and may be negative.
std::optional<MatchResult> Find(std::string_view s, std::string_view pattern, long long init = 1);

// string.match(s, pattern, init): the captures, or the whole match when the
// pattern has none.
std::optional<std::vector<Capture>> Match(std::string_view s, std::string_view pattern, long long init = 1);

// string.gmatch(s, pattern): every result in order.
std::vector<std::vector<Capture>> Gmatch(std::string_view s, std::string_view pattern);

// string.gsub(s, pattern, repl) with a replacement string (%0-%9, %%).
std::string Gsub(std::string_view s, std::string_view pattern, std::string_view repl, long long max_n = -1, int* count = nullptr);

// string.gsub with a function replacement: the function gets the captures
// (or the whole match) and returns the replacement, or nullopt to keep the
// original text (a false/nil result).
std::string Gsub(std::string_view s, std::string_view pattern, const std::function<std::optional<std::string>(const std::vector<Capture>&)>& repl,
				 long long max_n = -1, int* count = nullptr);

// string.upper / string.lower (C locale)
std::string Upper(std::string_view s);
std::string Lower(std::string_view s);

// string.sub(s, i, j) with Lua's index rules
std::string Sub(std::string_view s, long long i, long long j = -1);
}
