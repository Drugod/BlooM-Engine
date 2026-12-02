// SPDX-License-Identifier: GPL-3.0-or-later
#include "prefab_udmf.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <stdexcept>

namespace BloomProc::Prefab
{
namespace
{
std::string Lower(std::string s)
{
	for (auto& c : s)
		if (c >= 'A' && c <= 'Z') c = char(c - 'A' + 'a');
	return s;
}

Field* FindMutable(std::vector<Field>& fields, const std::string& key)
{
	for (auto& f : fields)
		if (f.key == key) return &f;
	return nullptr;
}

struct Lexer
{
	const std::string& s;
	size_t p = 0;
	int line = 1;

	[[noreturn]] void Fail(const std::string& what) const { throw std::runtime_error("TEXTMAP line " + std::to_string(line) + ": " + what); }

	void Skip()
	{
		for (;;)
		{
			while (p < s.size() && (s[p] == ' ' || s[p] == '\t' || s[p] == '\r' || s[p] == '\n'))
			{
				if (s[p] == '\n') ++line;
				++p;
			}
			if (p + 1 < s.size() && s[p] == '/' && s[p + 1] == '/')
			{
				while (p < s.size() && s[p] != '\n') ++p;
				continue;
			}
			if (p + 1 < s.size() && s[p] == '/' && s[p + 1] == '*')
			{
				p += 2;
				while (p + 1 < s.size() && !(s[p] == '*' && s[p + 1] == '/'))
				{
					if (s[p] == '\n') ++line;
					++p;
				}
				p = std::min(s.size(), p + 2);
				continue;
			}
			return;
		}
	}
	bool End()
	{
		Skip();
		return p >= s.size();
	}
	char Peek()
	{
		Skip();
		return p < s.size() ? s[p] : '\0';
	}
	void Expect(char c)
	{
		if (Peek() != c) Fail(std::string("expected '") + c + "'");
		++p;
	}
	std::string Identifier()
	{
		Skip();
		const size_t b = p;
		while (p < s.size() && (isalnum(static_cast<unsigned char>(s[p])) || s[p] == '_')) ++p;
		if (b == p) Fail("expected an identifier");
		return s.substr(b, p - b);
	}
	Field Value(std::string key)
	{
		Field f;
		f.key = std::move(key);
		const char c = Peek();
		if (c == '"')
		{
			++p;
			f.kind = Field::String;
			while (p < s.size() && s[p] != '"')
			{
				if (s[p] == '\\' && p + 1 < s.size())
				{
					++p;
					f.text += s[p] == 'n' ? '\n' : s[p];
				}
				else
				{
					if (s[p] == '\n') ++line;
					f.text += s[p];
				}
				++p;
			}
			if (p >= s.size()) Fail("unterminated string");
			++p;
			return f;
		}
		const size_t b = p;
		while (p < s.size() && (isalnum(static_cast<unsigned char>(s[p])) || s[p] == '.' || s[p] == '-' || s[p] == '+' || s[p] == '_')) ++p;
		if (b == p) Fail("expected a value for '" + f.key + "'");
		std::string word = s.substr(b, p - b);
		const std::string lw = Lower(word);
		if (lw == "true" || lw == "false")
		{
			f.kind = Field::Bool;
			f.flag = lw == "true";
			f.text = lw;
		}
		else
		{
			f.kind = Field::Number;
			f.text = word;
		}
		return f;
	}
};

void Escape(std::string& out, const std::string& text)
{
	out += '"';
	for (char c : text)
	{
		if (c == '"' || c == '\\') out += '\\';
		if (c == '\n')
		{
			out += "\\n";
			continue;
		}
		out += c;
	}
	out += '"';
}

void WriteBlock(std::string& out, const char* type, const Block& b)
{
	out += type;
	out += "\n{\n";
	for (const auto& f : b.fields)
	{
		out += f.key;
		out += " = ";
		if (f.kind == Field::String) Escape(out, f.text);
		else out += f.text;
		out += ";\n";
	}
	out += "}\n\n";
}

uint32_t U32(const std::vector<uint8_t>& b, size_t at)
{
	if (at + 4 > b.size()) throw std::runtime_error("truncated WAD");
	return uint32_t(b[at]) | uint32_t(b[at + 1]) << 8 | uint32_t(b[at + 2]) << 16 | uint32_t(b[at + 3]) << 24;
}
void Put32(std::vector<uint8_t>& out, uint32_t v)
{
	for (int i = 0; i < 4; ++i) out.push_back(uint8_t(v >> (8 * i)));
}
}

const Field* Block::Find(const std::string& key) const
{
	for (const auto& f : fields)
		if (f.key == key) return &f;
	return nullptr;
}

double Block::Num(const std::string& key, double fallback) const
{
	const Field* f = Find(key);
	if (!f || f->kind != Field::Number) return fallback;
	const char* t = f->text.c_str();
	if ((t[0] == '0' && (t[1] == 'x' || t[1] == 'X')) || (t[0] == '-' && t[1] == '0' && (t[2] == 'x' || t[2] == 'X')))
		return double(strtoll(t, nullptr, 16));
	return strtod(t, nullptr);
}

int Block::Int(const std::string& key, int fallback) const
{
	const Field* f = Find(key);
	if (!f || f->kind != Field::Number) return fallback;
	return int(std::lround(Num(key, fallback)));
}

bool Block::Flag(const std::string& key) const
{
	const Field* f = Find(key);
	return f && f->kind == Field::Bool && f->flag;
}

std::string Block::Str(const std::string& key, const std::string& fallback) const
{
	const Field* f = Find(key);
	return f && f->kind == Field::String ? f->text : fallback;
}

std::string FormatNumber(double value)
{
	if (std::fabs(value - std::round(value)) < 1e-9 && std::fabs(value) < 1e15)
	{
		char buf[32];
		snprintf(buf, sizeof(buf), "%lld", static_cast<long long>(std::llround(value)));
		return buf;
	}
	char buf[48];
	snprintf(buf, sizeof(buf), "%.6f", value);
	std::string s = buf;
	while (s.size() > 1 && s.back() == '0') s.pop_back();
	if (s.back() == '.') s.pop_back();
	return s;
}

void Block::SetNum(const std::string& key, double value)
{
	std::string text = FormatNumber(value);
	// floats must keep a decimal point where the format expects one
	if (text.find('.') == std::string::npos && (key == "x" || key == "y" || key == "height" || key == "zfloor" || key == "zceiling"))
		text += ".0";
	if (Field* f = FindMutable(fields, key))
	{
		f->kind = Field::Number;
		f->text = text;
		return;
	}
	fields.push_back({key, Field::Number, text, false});
}

void Block::SetInt(const std::string& key, long long value)
{
	if (Field* f = FindMutable(fields, key))
	{
		f->kind = Field::Number;
		f->text = std::to_string(value);
		return;
	}
	fields.push_back({key, Field::Number, std::to_string(value), false});
}

void Block::SetFlag(const std::string& key, bool value)
{
	if (Field* f = FindMutable(fields, key))
	{
		f->kind = Field::Bool;
		f->flag = value;
		f->text = value ? "true" : "false";
		return;
	}
	fields.push_back({key, Field::Bool, value ? "true" : "false", value});
}

void Block::SetStr(const std::string& key, const std::string& value)
{
	if (Field* f = FindMutable(fields, key))
	{
		f->kind = Field::String;
		f->text = value;
		return;
	}
	fields.push_back({key, Field::String, value, false});
}

void Block::Erase(const std::string& key)
{
	for (size_t i = 0; i < fields.size(); ++i)
		if (fields[i].key == key)
		{
			fields.erase(fields.begin() + long(i));
			return;
		}
}

UdmfDoc ParseUdmf(const std::string& text)
{
	UdmfDoc doc;
	doc.ns.clear();
	Lexer lex{text};
	while (!lex.End())
	{
		const std::string id = Lower(lex.Identifier());
		const char c = lex.Peek();
		if (c == '=')
		{
			++lex.p;
			Field f = lex.Value(id);
			lex.Expect(';');
			if (id == "namespace") doc.ns = Lower(f.text);
			else doc.globals.push_back(std::move(f));
			continue;
		}
		if (c != '{') lex.Fail("expected '=' or '{' after '" + id + "'");
		++lex.p;
		Block b;
		while (lex.Peek() != '}')
		{
			if (lex.End()) lex.Fail("unterminated block '" + id + "'");
			std::string key = Lower(lex.Identifier());
			lex.Expect('=');
			Field f = lex.Value(std::move(key));
			lex.Expect(';');
			if (Field* old = FindMutable(b.fields, f.key)) *old = std::move(f);
			else b.fields.push_back(std::move(f));
		}
		++lex.p;
		if (id == "vertex") doc.vertices.push_back(std::move(b));
		else if (id == "linedef") doc.lines.push_back(std::move(b));
		else if (id == "sidedef") doc.sides.push_back(std::move(b));
		else if (id == "sector") doc.sectors.push_back(std::move(b));
		else if (id == "thing") doc.things.push_back(std::move(b));
		else doc.others.emplace_back(id, std::move(b));
	}
	if (doc.ns.empty()) throw std::runtime_error("TEXTMAP without namespace");
	return doc;
}

std::string WriteUdmf(const UdmfDoc& doc)
{
	std::string out;
	out.reserve(64 * (doc.vertices.size() + doc.lines.size() * 4 + doc.sides.size() * 3 + doc.sectors.size() * 6 + doc.things.size() * 6));
	out += "namespace = ";
	Escape(out, doc.ns);
	out += ";\n";
	for (const auto& f : doc.globals)
	{
		out += f.key + " = ";
		if (f.kind == Field::String) Escape(out, f.text);
		else out += f.text;
		out += ";\n";
	}
	out += '\n';
	for (const auto& b : doc.things) WriteBlock(out, "thing", b);
	for (const auto& b : doc.vertices) WriteBlock(out, "vertex", b);
	for (const auto& b : doc.lines) WriteBlock(out, "linedef", b);
	for (const auto& b : doc.sides) WriteBlock(out, "sidedef", b);
	for (const auto& b : doc.sectors) WriteBlock(out, "sector", b);
	for (const auto& [type, b] : doc.others) WriteBlock(out, type.c_str(), b);
	return out;
}

std::vector<WadLump> ReadWad(const std::vector<uint8_t>& bytes)
{
	if (bytes.size() < 12 || !((bytes[0] == 'P' || bytes[0] == 'I') && bytes[1] == 'W' && bytes[2] == 'A' && bytes[3] == 'D'))
		throw std::runtime_error("not a WAD file");
	const uint32_t count = U32(bytes, 4), dir = U32(bytes, 8);
	if (uint64_t(dir) + uint64_t(count) * 16 > bytes.size()) throw std::runtime_error("truncated WAD directory");
	std::vector<WadLump> lumps;
	lumps.reserve(count);
	for (uint32_t i = 0; i < count; ++i)
	{
		const size_t e = dir + size_t(i) * 16;
		const uint32_t at = U32(bytes, e), size = U32(bytes, e + 4);
		if (uint64_t(at) + size > bytes.size()) throw std::runtime_error("lump outside the WAD");
		WadLump l;
		for (size_t j = 0; j < 8 && bytes[e + 8 + j]; ++j)
		{
			char c = char(bytes[e + 8 + j]);
			l.name += c >= 'a' && c <= 'z' ? char(c - 'a' + 'A') : c;
		}
		l.data.assign(bytes.begin() + at, bytes.begin() + at + size);
		lumps.push_back(std::move(l));
	}
	return lumps;
}

std::vector<uint8_t> WriteWad(const std::vector<WadLump>& lumps)
{
	uint64_t end = 12;
	for (const auto& l : lumps) end += l.data.size();
	if (end + lumps.size() * 16 > 0x7fffffffull) throw std::runtime_error("WAD exceeds format limits");
	std::vector<uint8_t> out = {'P', 'W', 'A', 'D'};
	Put32(out, uint32_t(lumps.size()));
	Put32(out, uint32_t(end));
	for (const auto& l : lumps) out.insert(out.end(), l.data.begin(), l.data.end());
	uint32_t offset = 12;
	for (const auto& l : lumps)
	{
		Put32(out, offset);
		Put32(out, uint32_t(l.data.size()));
		for (size_t j = 0; j < 8; ++j) out.push_back(j < l.name.size() ? uint8_t(l.name[j]) : 0);
		offset += uint32_t(l.data.size());
	}
	return out;
}

std::vector<std::pair<std::string, std::string>> UdmfMaps(const std::vector<WadLump>& lumps)
{
	std::vector<std::pair<std::string, std::string>> maps;
	for (size_t i = 0; i + 1 < lumps.size(); ++i)
		if (lumps[i + 1].name == "TEXTMAP")
		{
			const auto& d = lumps[i + 1].data;
			maps.emplace_back(lumps[i].name, std::string(d.begin(), d.end()));
		}
	return maps;
}

uint64_t Fnv1a(const void* data, size_t size, uint64_t h)
{
	const auto* p = static_cast<const uint8_t*>(data);
	for (size_t i = 0; i < size; ++i)
	{
		h ^= p[i];
		h *= 0x100000001b3ull;
	}
	return h;
}
}
