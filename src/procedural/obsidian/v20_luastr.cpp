// SPDX-License-Identifier: GPL-3.0-or-later
// Port of the pattern matcher of Lua 5.1 lstrlib.c (str_find_aux, gmatch,
// str_gsub, match and helpers). Copyright (C) 1994-2012 Lua.org, PUC-Rio,
// MIT licence. Only the interface changes: C++ strings instead of the Lua
// stack, errors as exceptions.
#include "v20_luastr.h"

#include <cctype>
#include <stdexcept>

namespace BloomProc::Obsidian::V20::LuaStr
{
namespace
{
constexpr char L_ESC = '%';
constexpr int LUA_MAXCAPTURES = 32;
constexpr long long CAP_UNFINISHED = -1;
constexpr long long CAP_POSITION = -2;
constexpr int MAXCCALLS = 200;
const char* const SPECIALS = "^$*+?.([%-";

struct MatchState
{
	const char* src_init;
	const char* src_end;
	int level;
	int matchdepth;
	struct
	{
		const char* init;
		long long len;
	} capture[LUA_MAXCAPTURES];
};

[[noreturn]] void Error(const std::string& message) { throw std::runtime_error("lua string pattern: " + message); }

int check_capture(MatchState* ms, int l)
{
	l -= '1';
	if (l < 0 || l >= ms->level || ms->capture[l].len == CAP_UNFINISHED) Error("invalid capture index");
	return l;
}

int capture_to_close(MatchState* ms)
{
	int level = ms->level;
	for (level--; level >= 0; level--)
		if (ms->capture[level].len == CAP_UNFINISHED) return level;
	Error("invalid pattern capture");
}

const char* classEnd(MatchState*, const char* p, const char* p_end)
{
	switch (*p++)
	{
	case L_ESC:
		if (p == p_end) Error("malformed pattern (ends with '%')");
		return p + 1;
	case '[':
		if (*p == '^') p++;
		do
		{
			// look for a ']'
			if (p == p_end) Error("malformed pattern (missing ']')");
			if (*(p++) == L_ESC && p < p_end) p++; // skip escapes (e.g. '%]')
		} while (*p != ']');
		return p + 1;
	default:
		return p;
	}
}

int match_class(int c, int cl)
{
	int res;
	switch (std::tolower(cl))
	{
	case 'a': res = std::isalpha(c); break;
	case 'c': res = std::iscntrl(c); break;
	case 'd': res = std::isdigit(c); break;
	case 'l': res = std::islower(c); break;
	case 'p': res = std::ispunct(c); break;
	case 's': res = std::isspace(c); break;
	case 'u': res = std::isupper(c); break;
	case 'w': res = std::isalnum(c); break;
	case 'x': res = std::isxdigit(c); break;
	case 'z': res = (c == 0); break;
	default: return (cl == c);
	}
	return std::islower(cl) ? res : !res;
}

int matchbracketclass(int c, const char* p, const char* ec)
{
	int sig = 1;
	if (*(p + 1) == '^')
	{
		sig = 0;
		p++; // skip the '^'
	}
	while (++p < ec)
	{
		if (*p == L_ESC)
		{
			p++;
			if (match_class(c, static_cast<unsigned char>(*p))) return sig;
		}
		else if ((*(p + 1) == '-') && (p + 2 < ec))
		{
			p += 2;
			if (static_cast<unsigned char>(*(p - 2)) <= c && c <= static_cast<unsigned char>(*p)) return sig;
		}
		else if (static_cast<unsigned char>(*p) == c)
			return sig;
	}
	return !sig;
}

int singlematch(int c, const char* p, const char* ep)
{
	switch (*p)
	{
	case '.': return 1; // matches any char
	case L_ESC: return match_class(c, static_cast<unsigned char>(*(p + 1)));
	case '[': return matchbracketclass(c, p, ep - 1);
	default: return (static_cast<unsigned char>(*p) == c);
	}
}

const char* match(MatchState* ms, const char* s, const char* p, const char* p_end);

const char* matchbalance(MatchState* ms, const char* s, const char* p, const char* p_end)
{
	if (p + 1 >= p_end) Error("unbalanced pattern");
	if (s >= ms->src_end || *s != *p) return nullptr;
	int b = *p;
	int e = *(p + 1);
	int cont = 1;
	while (++s < ms->src_end)
	{
		if (*s == e)
		{
			if (--cont == 0) return s + 1;
		}
		else if (*s == b)
			cont++;
	}
	return nullptr; // string ends out of balance
}

const char* max_expand(MatchState* ms, const char* s, const char* p, const char* ep, const char* p_end)
{
	long long i = 0; // counts maximum expand for item
	while ((s + i) < ms->src_end && singlematch(static_cast<unsigned char>(*(s + i)), p, ep)) i++;
	// keeps trying to match with the maximum repetitions
	while (i >= 0)
	{
		const char* res = match(ms, (s + i), ep + 1, p_end);
		if (res) return res;
		i--; // else didn't match; reduce 1 repetition to try again
	}
	return nullptr;
}

const char* min_expand(MatchState* ms, const char* s, const char* p, const char* ep, const char* p_end)
{
	for (;;)
	{
		const char* res = match(ms, s, ep + 1, p_end);
		if (res != nullptr) return res;
		else if (s < ms->src_end && singlematch(static_cast<unsigned char>(*s), p, ep))
			s++; // try with one more repetition
		else
			return nullptr;
	}
}

const char* start_capture(MatchState* ms, const char* s, const char* p, const char* p_end, long long what)
{
	int level = ms->level;
	if (level >= LUA_MAXCAPTURES) Error("too many captures");
	ms->capture[level].init = s;
	ms->capture[level].len = what;
	ms->level = level + 1;
	const char* res = match(ms, s, p, p_end);
	if (res == nullptr) ms->level--; // undo capture
	return res;
}

const char* end_capture(MatchState* ms, const char* s, const char* p, const char* p_end)
{
	int l = capture_to_close(ms);
	ms->capture[l].len = s - ms->capture[l].init; // close capture
	const char* res = match(ms, s, p, p_end);
	if (res == nullptr) ms->capture[l].len = CAP_UNFINISHED; // undo capture
	return res;
}

const char* match_capture(MatchState* ms, const char* s, int l)
{
	l = check_capture(ms, l);
	const size_t len = size_t(ms->capture[l].len);
	if (size_t(ms->src_end - s) >= len && std::string_view(ms->capture[l].init, len) == std::string_view(s, len)) return s + len;
	return nullptr;
}

const char* match(MatchState* ms, const char* s, const char* p, const char* p_end)
{
	if (ms->matchdepth-- == 0) Error("pattern too complex");
init: // using goto's to optimize tail recursion
	if (p == p_end)
	{
		ms->matchdepth++;
		return s; // end of pattern
	}
	switch (*p)
	{
	case '(':
	{ // start capture
		const char* r;
		if (p + 1 < p_end && *(p + 1) == ')') // position capture?
			r = start_capture(ms, s, p + 2, p_end, CAP_POSITION);
		else
			r = start_capture(ms, s, p + 1, p_end, CAP_UNFINISHED);
		ms->matchdepth++;
		return r;
	}
	case ')':
	{ // end capture
		const char* r = end_capture(ms, s, p + 1, p_end);
		ms->matchdepth++;
		return r;
	}
	case L_ESC:
	{
		if (p + 1 < p_end)
		{
			switch (*(p + 1))
			{
			case 'b':
			{ // balanced string?
				s = matchbalance(ms, s, p + 2, p_end);
				if (s == nullptr)
				{
					ms->matchdepth++;
					return nullptr;
				}
				p += 4;
				goto init; // else return match(ms, s, p+4);
			}
			case 'f':
			{ // frontier?
				p += 2;
				if (p >= p_end || *p != '[') Error("missing '[' after '%f' in pattern");
				const char* ep = classEnd(ms, p, p_end); // points to what is next
				const int previous = (s == ms->src_init) ? '\0' : static_cast<unsigned char>(*(s - 1));
				const int current = (s < ms->src_end) ? static_cast<unsigned char>(*s) : '\0';
				if (matchbracketclass(previous, p, ep - 1) || !matchbracketclass(current, p, ep - 1))
				{
					ms->matchdepth++;
					return nullptr;
				}
				p = ep;
				goto init; // else return match(ms, s, ep);
			}
			default:
				if (std::isdigit(static_cast<unsigned char>(*(p + 1))))
				{ // capture results (%0-%9)?
					s = match_capture(ms, s, static_cast<unsigned char>(*(p + 1)));
					if (s == nullptr)
					{
						ms->matchdepth++;
						return nullptr;
					}
					p += 2;
					goto init; // else return match(ms, s, p+2)
				}
				goto dflt; // case default
			}
		}
		goto dflt;
	}
	case '$':
	{
		if ((p + 1) == p_end)
		{ // is the `$' the last char in pattern?
			ms->matchdepth++;
			return (s == ms->src_end) ? s : nullptr; // check end of string
		}
		goto dflt;
	}
	default:
	dflt:
	{ // it is a pattern item
		const char* ep = classEnd(ms, p, p_end); // points to what is next
		const int m = s < ms->src_end && singlematch(static_cast<unsigned char>(*s), p, ep);
		if (ep < p_end)
		{
			switch (*ep)
			{
			case '?':
			{ // optional
				const char* res;
				if (m && ((res = match(ms, s + 1, ep + 1, p_end)) != nullptr))
				{
					ms->matchdepth++;
					return res;
				}
				p = ep + 1;
				goto init; // else return match(ms, s, ep+1);
			}
			case '*':
			{ // 0 or more repetitions
				const char* r = max_expand(ms, s, p, ep, p_end);
				ms->matchdepth++;
				return r;
			}
			case '+':
			{ // 1 or more repetitions
				const char* r = (m ? max_expand(ms, s + 1, p, ep, p_end) : nullptr);
				ms->matchdepth++;
				return r;
			}
			case '-':
			{ // 0 or more repetitions (minimum)
				const char* r = min_expand(ms, s, p, ep, p_end);
				ms->matchdepth++;
				return r;
			}
			default: break;
			}
		}
		if (!m)
		{
			ms->matchdepth++;
			return nullptr;
		}
		s++;
		p = ep;
		goto init; // else return match(ms, s+1, ep);
	}
	}
}

Capture get_onecapture(MatchState* ms, int i, const char* s, const char* e)
{
	Capture c;
	if (i >= ms->level)
	{
		if (i == 0) // ms->level == 0, too
			c.text.assign(s, size_t(e - s)); // add whole match
		else
			Error("invalid capture index");
	}
	else
	{
		const long long l = ms->capture[i].len;
		if (l == CAP_UNFINISHED) Error("unfinished capture");
		if (l == CAP_POSITION)
			c.position = (ms->capture[i].init - ms->src_init) + 1;
		else
			c.text.assign(ms->capture[i].init, size_t(l));
	}
	return c;
}

std::vector<Capture> push_captures(MatchState* ms, const char* s, const char* e, bool wholeIfNone)
{
	const int nlevels = (ms->level == 0 && s && wholeIfNone) ? 1 : ms->level;
	std::vector<Capture> out;
	for (int i = 0; i < nlevels; i++) out.push_back(get_onecapture(ms, i, s, e));
	return out;
}

size_t posrelat(long long pos, size_t len)
{
	// relative string position: negative means back from end
	if (pos < 0) pos += (long long)len + 1;
	return (pos >= 0) ? size_t(pos) : 0;
}

void Init(MatchState& ms, std::string_view s)
{
	ms.src_init = s.data();
	ms.src_end = s.data() + s.size();
	ms.level = 0;
	ms.matchdepth = MAXCCALLS;
}

std::string CaptureText(const Capture& c) { return c.IsPosition() ? std::to_string(c.position) : c.text; }
}

std::optional<MatchResult> Find(std::string_view s, std::string_view pattern, long long init)
{
	size_t start = posrelat(init, s.size());
	if (start < 1) start = 1;
	if (start > s.size() + 1) return std::nullopt; // start after string's end?
	const char* p = pattern.data();
	const char* p_end = pattern.data() + pattern.size();
	MatchState ms;
	const bool anchor = (!pattern.empty() && *p == '^');
	if (anchor) p++;
	const char* s1 = s.data() + start - 1;
	do
	{
		Init(ms, s);
		const char* e = match(&ms, s1, p, p_end);
		if (e != nullptr)
		{
			MatchResult r;
			r.start = size_t(s1 - s.data());
			r.end = size_t(e - s.data());
			r.captures = push_captures(&ms, nullptr, nullptr, false);
			return r;
		}
	} while (s1++ < ms.src_end && !anchor);
	return std::nullopt;
}

std::optional<std::vector<Capture>> Match(std::string_view s, std::string_view pattern, long long init)
{
	size_t start = posrelat(init, s.size());
	if (start < 1) start = 1;
	if (start > s.size() + 1) return std::nullopt;
	const char* p = pattern.data();
	const char* p_end = pattern.data() + pattern.size();
	MatchState ms;
	const bool anchor = (!pattern.empty() && *p == '^');
	if (anchor) p++;
	const char* s1 = s.data() + start - 1;
	do
	{
		Init(ms, s);
		const char* e = match(&ms, s1, p, p_end);
		if (e != nullptr) return push_captures(&ms, s1, e, true);
	} while (s1++ < ms.src_end && !anchor);
	return std::nullopt;
}

std::vector<std::vector<Capture>> Gmatch(std::string_view s, std::string_view pattern)
{
	std::vector<std::vector<Capture>> out;
	const char* p = pattern.data();
	const char* p_end = pattern.data() + pattern.size();
	MatchState ms;
	for (const char* src = s.data(); src <= s.data() + s.size(); src++)
	{
		Init(ms, s);
		const char* e = match(&ms, src, p, p_end);
		if (e != nullptr)
		{
			const char* newstart = e;
			if (e == src) newstart++; // empty match? go at least one position
			out.push_back(push_captures(&ms, src, e, true));
			src = newstart - 1;
		}
	}
	return out;
}

namespace
{
template <typename AddValue>
std::string GsubImpl(std::string_view s, std::string_view pattern, long long max_n, int* count, AddValue&& add_value)
{
	const char* src = s.data();
	const char* src_end = s.data() + s.size();
	const char* p = pattern.data();
	const char* p_end = pattern.data() + pattern.size();
	const bool anchor = (!pattern.empty() && *p == '^');
	if (anchor) p++;
	if (max_n < 0) max_n = (long long)s.size() + 1;
	long long n = 0;
	std::string b;
	MatchState ms;
	while (n < max_n)
	{
		Init(ms, s);
		const char* e = match(&ms, src, p, p_end);
		if (e)
		{
			n++;
			add_value(ms, src, e, b);
		}
		if (e && e > src) // non empty match?
			src = e;	  // skip it
		else if (src < src_end)
			b += *src++;
		else
			break;
		if (anchor) break;
	}
	b.append(src, size_t(src_end - src));
	if (count) *count = int(n);
	return b;
}
}

std::string Gsub(std::string_view s, std::string_view pattern, std::string_view repl, long long max_n, int* count)
{
	return GsubImpl(s, pattern, max_n, count, [&](MatchState& ms, const char* src, const char* e, std::string& b) {
		const size_t l = repl.size();
		for (size_t i = 0; i < l; i++)
		{
			if (repl[i] != L_ESC)
				b += repl[i];
			else
			{
				i++; // skip ESC
				if (i >= l || !std::isdigit(static_cast<unsigned char>(repl[i])))
				{
					if (i < l) b += repl[i];
				}
				else if (repl[i] == '0')
					b.append(src, size_t(e - src));
				else
					b += CaptureText(get_onecapture(&ms, repl[i] - '1', src, e)); // add capture to accumulated result
			}
		}
	});
}

std::string Gsub(std::string_view s, std::string_view pattern, const std::function<std::optional<std::string>(const std::vector<Capture>&)>& repl,
				 long long max_n, int* count)
{
	return GsubImpl(s, pattern, max_n, count, [&](MatchState& ms, const char* src, const char* e, std::string& b) {
		const auto value = repl(push_captures(&ms, src, e, true));
		if (!value)
			b.append(src, size_t(e - src)); // keep original text
		else
			b += *value;
	});
}

std::string Upper(std::string_view s)
{
	std::string out(s);
	for (char& ch : out) ch = char(std::toupper(static_cast<unsigned char>(ch)));
	return out;
}

std::string Lower(std::string_view s)
{
	std::string out(s);
	for (char& ch : out) ch = char(std::tolower(static_cast<unsigned char>(ch)));
	return out;
}

std::string Sub(std::string_view s, long long i, long long j)
{
	const long long l = (long long)s.size();
	if (i < 0) i += l + 1;
	if (i < 1) i = 1;
	if (j < 0) j += l + 1;
	if (j > l) j = l;
	if (i > j) return {};
	return std::string(s.substr(size_t(i - 1), size_t(j - i + 1)));
}
}
