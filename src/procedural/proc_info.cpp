// SPDX-License-Identifier: GPL-3.0-or-later
#include "proc_info.h"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <set>
#include <stdexcept>

namespace BloomProc
{
namespace
{
// Tokens: words (letters, digits, '_', '-', '.', '+'), quoted strings and the
// punctuation { } = , ; with // and /* */ comments.
struct Token
{
	enum Kind { End, Word, String, Punct } kind = End;
	std::string text;
	int line = 0;
};

class Lexer
{
public:
	Lexer(const std::string& text, const std::string& source) : text(text), source(source) {}

	Token Next()
	{
		SkipBlank();
		Token t;
		t.line = line;
		if (pos >= text.size()) return t;
		const char ch = text[pos];
		if (ch == '"')
		{
			t.kind = Token::String;
			++pos;
			while (pos < text.size() && text[pos] != '"')
			{
				if (text[pos] == '\n') Fail(line, "unterminated string");
				if (text[pos] == '\\' && pos + 1 < text.size()) ++pos;
				t.text += text[pos++];
			}
			if (pos >= text.size()) Fail(t.line, "unterminated string");
			++pos;
			return t;
		}
		if (ch == '{' || ch == '}' || ch == '=' || ch == ',' || ch == ';')
		{
			t.kind = Token::Punct;
			t.text = ch;
			++pos;
			return t;
		}
		if (IsWordChar(ch))
		{
			t.kind = Token::Word;
			while (pos < text.size() && IsWordChar(text[pos])) t.text += text[pos++];
			return t;
		}
		Fail(line, std::string("unexpected character '") + ch + "'");
	}

	[[noreturn]] void Fail(int at, const std::string& message) const
	{
		throw std::runtime_error(source + ":" + std::to_string(at) + ": " + message);
	}

private:
	static bool IsWordChar(char ch)
	{
		return std::isalnum(static_cast<unsigned char>(ch)) || ch == '_' || ch == '-' || ch == '.' || ch == '+';
	}
	void SkipBlank()
	{
		while (pos < text.size())
		{
			const char ch = text[pos];
			if (ch == '\n') { ++line; ++pos; }
			else if (std::isspace(static_cast<unsigned char>(ch))) ++pos;
			else if (ch == '/' && pos + 1 < text.size() && text[pos + 1] == '/')
			{
				while (pos < text.size() && text[pos] != '\n') ++pos;
			}
			else if (ch == '/' && pos + 1 < text.size() && text[pos + 1] == '*')
			{
				const int start = line;
				pos += 2;
				while (pos + 1 < text.size() && !(text[pos] == '*' && text[pos + 1] == '/'))
				{
					if (text[pos] == '\n') ++line;
					++pos;
				}
				if (pos + 1 >= text.size()) Fail(start, "unterminated comment");
				pos += 2;
			}
			else break;
		}
	}

	const std::string& text;
	const std::string& source;
	size_t pos = 0;
	int line = 1;
};

class Parser
{
public:
	Parser(const std::string& text, const std::string& source) : lex(text, source) { Advance(); }

	ProcInfo Parse()
	{
		ProcInfo info;
		bool sawProcedural = false;
		while (cur.kind != Token::End)
		{
			const Token head = Expect(Token::Word, "a block name");
			const std::string block = Lower(head.text);
			if (block == "procedural")
			{
				if (sawProcedural) lex.Fail(head.line, "duplicate procedural block");
				sawProcedural = true;
				ParseProcedural(info);
			}
			else if (block == "defaults")
				ParseOptions(info.config, info.param, info.director, "defaults");
			else if (block == "episode")
			{
				if (cur.kind == Token::String) Advance(); // optional identifier
				ParseEpisode(info);
			}
			else
				lex.Fail(head.line, "unknown block '" + head.text + "'");
		}
		if (!sawProcedural) lex.Fail(cur.line, "missing procedural block");
		return info;
	}

	int Line() const { return cur.line; }
	[[noreturn]] void Fail(int line, const std::string& message) const { lex.Fail(line, message); }

private:
	static std::string Lower(std::string s)
	{
		for (auto& ch : s) ch = char(std::tolower(static_cast<unsigned char>(ch)));
		return s;
	}
	void Advance() { cur = lex.Next(); }
	bool IsPunct(char ch) const { return cur.kind == Token::Punct && cur.text[0] == ch; }
	Token Expect(Token::Kind kind, const char* what)
	{
		if (cur.kind != kind) lex.Fail(cur.line, std::string("expected ") + what);
		Token t = cur;
		Advance();
		return t;
	}
	void ExpectPunct(char ch)
	{
		if (!IsPunct(ch)) lex.Fail(cur.line, std::string("expected '") + ch + "'");
		Advance();
	}
	// a value: a quoted string or a word
	Token Value()
	{
		if (cur.kind != Token::String && cur.kind != Token::Word) lex.Fail(cur.line, "expected a value");
		Token t = cur;
		Advance();
		return t;
	}
	void SkipSemicolon()
	{
		if (IsPunct(';')) Advance();
	}
	bool Bool(const Token& t)
	{
		const std::string v = Lower(t.text);
		if (v == "true" || v == "yes" || v == "on" || v == "1") return true;
		if (v == "false" || v == "no" || v == "off" || v == "0") return false;
		lex.Fail(t.line, "expected true or false");
	}
	long long Integer(const Token& t, long long low, long long high)
	{
		size_t used = 0;
		long long v = 0;
		try { v = std::stoll(t.text, &used); }
		catch (...) { used = 0; }
		if (used == 0 || used != t.text.size()) lex.Fail(t.line, "expected a whole number");
		if (v < low || v > high) lex.Fail(t.line, "value out of range (" + std::to_string(low) + " to " + std::to_string(high) + ")");
		return v;
	}
	// config "name" = value  /  param "name" = value  /  director "name" = value
	bool Option(const std::string& key, OptionList& config, OptionList& param, OptionList& director)
	{
		if (key != "config" && key != "param" && key != "director") return false;
		const Token name = Value();
		ExpectPunct('=');
		const Token value = Value();
		auto& list = key == "config" ? config : key == "param" ? param : director;
		// a later entry replaces an earlier one
		auto it = std::find_if(list.begin(), list.end(), [&](const auto& p) { return p.first == name.text; });
		if (it != list.end()) it->second = value.text;
		else list.emplace_back(name.text, value.text);
		SkipSemicolon();
		return true;
	}

	void ParseProcedural(ProcInfo& info)
	{
		ExpectPunct('{');
		while (!IsPunct('}'))
		{
			const Token key = Expect(Token::Word, "a property");
			const std::string k = Lower(key.text);
			ExpectPunct('=');
			const Token v = Value();
			if (k == "enabled") info.enabled = Bool(v);
			else if (k == "generator") info.generator = v.text;
			else if (k == "seed")
			{
				const std::string s = Lower(v.text);
				if (s == "random" || s == "0" || s == "-1") info.randomSeed = true;
				else
				{
					info.randomSeed = false;
					info.seed = uint64_t(Integer(v, 1, 9007199254740991LL));
				}
			}
			else if (k == "menu") info.menuProcedural = v.text;
			else if (k == "normalmenu") info.menuNormal = v.text;
			else if (k == "hub") info.hub = v.text;
			else if (k == "profile") info.profile = Profile(v);
			else lex.Fail(key.line, "unknown procedural property '" + key.text + "'");
			SkipSemicolon();
		}
		Advance();
	}

	std::string Profile(const Token& v)
	{
		const std::string p = Lower(v.text);
		if (p != "classic" && p != "advanced") lex.Fail(v.line, "unknown profile '" + v.text + "' (classic or advanced)");
		return p;
	}

	void ParseOptions(OptionList& config, OptionList& param, OptionList& director, const char* block)
	{
		ExpectPunct('{');
		while (!IsPunct('}'))
		{
			const Token key = Expect(Token::Word, "config, param or director");
			if (!Option(Lower(key.text), config, param, director)) lex.Fail(key.line, std::string("unknown ") + block + " property '" + key.text + "'");
		}
		Advance();
	}

	void ParseEpisode(ProcInfo& info)
	{
		const int line = cur.line;
		ProcEpisode e;
		ExpectPunct('{');
		while (!IsPunct('}'))
		{
			const Token key = Expect(Token::Word, "a property");
			const std::string k = Lower(key.text);
			if (Option(k, e.config, e.param, e.director)) continue;
			ExpectPunct('=');
			const Token v = Value();
			if (k == "name") e.name = v.text;
			else if (k == "key") e.key = v.text;
			else if (k == "maps") e.maps = int(Integer(v, 1, 30));
			else if (k == "prefix") e.prefix = v.text;
			else if (k == "levelnum") e.levelnum = int(Integer(v, 1, 32767));
			else if (k == "next") e.next = v.text;
			else if (k == "boss") e.boss = v.text;
			else if (k == "intermission") e.intermission = Bool(v);
			else if (k == "profile") e.profile = Profile(v);
			else if (k == "music")
			{
				e.music.push_back(v.text);
				while (IsPunct(','))
				{
					Advance();
					e.music.push_back(Value().text);
				}
			}
			else lex.Fail(key.line, "unknown episode property '" + key.text + "'");
			SkipSemicolon();
		}
		Advance();
		const int number = int(info.episodes.size()) + 1;
		if (number > 9) lex.Fail(line, "at most 9 episodes");
		if (e.name.empty()) e.name = "Episode " + std::to_string(number);
		if (e.prefix.empty()) e.prefix = "PE" + std::to_string(number) + "M";
		if (e.levelnum == 0) e.levelnum = 9000 + number * 100 + 1;
		if (e.prefix.size() + std::to_string(e.maps).size() > 8) lex.Fail(line, "map names longer than 8 characters (prefix '" + e.prefix + "')");
		for (char ch : e.prefix)
			if (!(std::isalnum(static_cast<unsigned char>(ch)) || ch == '_')) lex.Fail(line, "invalid character in map prefix '" + e.prefix + "'");
		info.episodes.push_back(std::move(e));
	}

	Lexer lex;
	Token cur;
};

std::string Upper(std::string s)
{
	for (auto& ch : s) ch = char(std::toupper(static_cast<unsigned char>(ch)));
	return s;
}

// a ZMAPINFO string literal
std::string Quote(const std::string& s)
{
	std::string out = "\"";
	for (char ch : s)
	{
		if (ch == '"' || ch == '\\') out += '\\';
		if (ch != '\r' && ch != '\n') out += ch;
	}
	return out + "\"";
}
}

ProcInfo ParseProcInfo(const std::string& text, const std::string& sourceName)
{
	Parser parser(text, sourceName);
	ProcInfo info = parser.Parse();
	if (info.enabled && info.episodes.empty()) parser.Fail(parser.Line(), "procedural is enabled but no episode is defined");
	std::set<std::string> names;
	std::set<int> numbers;
	for (const auto& e : info.episodes)
		for (int m = 1; m <= e.maps; ++m)
		{
			if (!names.insert(Upper(e.MapName(m))).second) parser.Fail(parser.Line(), "map name " + e.MapName(m) + " used twice");
			if (!numbers.insert(e.levelnum + m - 1).second) parser.Fail(parser.Line(), "levelnum " + std::to_string(e.levelnum + m - 1) + " used twice");
		}
	if (!info.hub.empty() && names.count(Upper(info.hub))) parser.Fail(parser.Line(), "the hub cannot be a procedural map");
	return info;
}

bool ProcInfo::Locate(const std::string& mapName, int& episode, int& map) const
{
	const std::string name = Upper(mapName);
	for (size_t e = 0; e < episodes.size(); ++e)
		for (int m = 1; m <= episodes[e].maps; ++m)
			if (Upper(episodes[e].MapName(m)) == name)
			{
				episode = int(e) + 1;
				map = m;
				return true;
			}
	return false;
}

std::string ProcInfo::NextMap(int episode, int map) const
{
	const auto& e = episodes.at(size_t(episode - 1));
	if (map < e.maps) return e.MapName(map + 1);
	std::string next = e.next;
	std::string lower = next;
	for (auto& ch : lower) ch = char(std::tolower(static_cast<unsigned char>(ch)));
	if (lower.empty()) return hub;
	if (lower == "hub") return hub;
	if (lower == "end") return {};
	return next;
}

OptionList ProcInfo::Config(int episode) const
{
	OptionList out = config;
	for (const auto& [k, v] : episodes.at(size_t(episode - 1)).config)
	{
		auto it = std::find_if(out.begin(), out.end(), [&](const auto& p) { return p.first == k; });
		if (it != out.end()) it->second = v;
		else out.emplace_back(k, v);
	}
	return out;
}

OptionList ProcInfo::Param(int episode) const
{
	OptionList out = param;
	for (const auto& [k, v] : episodes.at(size_t(episode - 1)).param)
	{
		auto it = std::find_if(out.begin(), out.end(), [&](const auto& p) { return p.first == k; });
		if (it != out.end()) it->second = v;
		else out.emplace_back(k, v);
	}
	return out;
}

std::string ProcInfo::Profile(int episode) const
{
	const auto& e = episodes.at(size_t(episode - 1));
	return e.profile.empty() ? profile : e.profile;
}

OptionList ProcInfo::Director(int episode) const
{
	OptionList out = director;
	for (const auto& [k, v] : episodes.at(size_t(episode - 1)).director)
	{
		auto it = std::find_if(out.begin(), out.end(), [&](const auto& p) { return p.first == k; });
		if (it != out.end()) it->second = v;
		else out.emplace_back(k, v);
	}
	return out;
}

std::string ProcInfo::MapInfo(const std::vector<std::string>& iwadMusic) const
{
	std::string out = "// UZBloom: maps of the procedural campaign (PROCINFO)\n";
	int slot = 0;
	for (size_t e = 0; e < episodes.size(); ++e)
	{
		const auto& ep = episodes[e];
		for (int m = 1; m <= ep.maps; ++m, ++slot)
		{
			out += "map " + ep.MapName(m) + " " + Quote(ep.name + " " + std::to_string(m)) + "\n{\n";
			out += "\tlevelnum = " + std::to_string(ep.levelnum + m - 1) + "\n";
			std::string next = NextMap(int(e) + 1, m);
			out += "\tnext = " + Quote(next.empty() ? std::string("EndTitle") : next) + "\n";
			std::string music;
			if (!ep.music.empty()) music = ep.music[size_t(m - 1) % ep.music.size()];
			else if (!iwadMusic.empty()) music = iwadMusic[size_t(slot) % iwadMusic.size()];
			if (!music.empty()) out += "\tmusic = " + Quote(music) + "\n";
			if (!ep.intermission) out += "\tnointermission\n";
			out += "}\n";
		}
	}
	return out;
}

uint64_t ProcInfo::Digest() const
{
	// FNV-1a over a canonical text of the configuration
	std::string text = generator + '\n' + hub + '\n';
	auto add = [&](const OptionList& list) { for (const auto& [k, v] : list) text += k + '=' + v + '\n'; };
	// the profile and the director options are only part of the text when
	// present: configurations without them keep their earlier digest
	auto add_profile = [&](const std::string& p, const OptionList& d) {
		if (!p.empty() && p != "classic") text += "profile=" + p + '\n';
		for (const auto& [k, v] : d) text += "director." + k + '=' + v + '\n';
	};
	add(config);
	add(param);
	add_profile(profile, director);
	for (const auto& e : episodes)
	{
		text += e.prefix + '/' + std::to_string(e.maps) + '/' + e.boss + '/' + e.next + (e.intermission ? "" : "/ni") + '\n';
		add(e.config);
		add(e.param);
		add_profile(e.profile, e.director);
	}
	uint64_t h = 0xcbf29ce484222325ull;
	for (unsigned char ch : text) { h ^= ch; h *= 0x100000001b3ull; }
	return h;
}
}
