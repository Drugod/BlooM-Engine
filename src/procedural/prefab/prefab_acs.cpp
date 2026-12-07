// SPDX-License-Identifier: GPL-3.0-or-later
// The script directory of a compiled ACS object (FASE 1.6, part 2). The layout is the one FBehavior::Init and
// FBehavior::LoadScriptsDirectory read in src/playsim/p_acs.cpp; this reads only the scripts (numbers, names,
// types and argument counts), for the validator and the assembler, without the engine.
#include "prefab_acs.h"

#include <algorithm>
#include <cctype>

namespace BloomProc::Prefab
{
namespace
{
uint32_t U32(const std::vector<uint8_t>& b, size_t at)
{
	return at + 4 <= b.size() ? uint32_t(b[at]) | uint32_t(b[at + 1]) << 8 | uint32_t(b[at + 2]) << 16 | uint32_t(b[at + 3]) << 24 : 0;
}
int16_t S16(const std::vector<uint8_t>& b, size_t at)
{
	return at + 2 <= b.size() ? int16_t(uint16_t(b[at]) | uint16_t(b[at + 1]) << 8) : 0;
}
uint32_t Id(const char* s)
{
	return uint32_t(uint8_t(s[0])) | uint32_t(uint8_t(s[1])) << 8 | uint32_t(uint8_t(s[2])) << 16 | uint32_t(uint8_t(s[3])) << 24;
}
}

const char* AcsScriptTypeName(int type)
{
	switch (type)
	{
	case 0: return "closed";
	case 1: return "OPEN";
	case 2: return "RESPAWN";
	case 3: return "DEATH";
	case 4: return "ENTER";
	case 5: return "PICKUP";
	case 6: return "BLUERETURN";
	case 7: return "REDRETURN";
	case 8: return "WHITERETURN";
	case 12: return "LIGHTNING";
	case 13: return "UNLOADING";
	case 14: return "DISCONNECT";
	case 15: return "RETURN";
	case 16: return "EVENT";
	case 17: return "KILL";
	case 18: return "REOPEN";
	default: return "unknown";
	}
}

std::string AcsUpper(std::string s)
{
	for (char& c : s) c = char(std::toupper(static_cast<unsigned char>(c)));
	return s;
}

std::string AcsCopyName(const std::string& name, int copy)
{
	return name + "@" + std::to_string(copy);
}

const AcsScript* AcsObject::Find(int number) const
{
	for (const auto& s : scripts)
		if (s.name.empty() && s.number == number) return &s;
	return nullptr;
}

const AcsScript* AcsObject::Find(const std::string& name) const
{
	const std::string u = AcsUpper(name);
	for (const auto& s : scripts)
		if (!s.name.empty() && AcsUpper(s.name) == u) return &s;
	return nullptr;
}

AcsObject ReadAcsObject(const std::vector<uint8_t>& b)
{
	AcsObject o;
	if (b.size() < 32 || b[0] != 'A' || b[1] != 'C' || b[2] != 'S')
	{
		o.error = "not a compiled ACS object";
		return o;
	}
	const uint32_t dirofs = U32(b, 4);
	if (dirofs > b.size())
	{
		o.error = "the directory is outside the lump";
		return o;
	}
	// where the chunks are, and whether the script pointers are those of ACC 1.60 behind the old header
	size_t chunks = 0, end = b.size();
	bool enhanced = false, compact = false;
	if (b[3] == 0)
	{
		const uint32_t pretag = dirofs >= 8 ? U32(b, dirofs - 4) : 0;
		if (dirofs >= 24 && (pretag == Id("ACSe") || pretag == Id("ACSE")))
		{
			enhanced = compact = true;
			chunks = U32(b, dirofs - 8);
			end = dirofs - 8;
		}
	}
	else if (b[3] == 'E' || b[3] == 'e')
	{
		enhanced = true;
		chunks = dirofs;
	}
	else
	{
		o.error = "unknown ACS format";
		return o;
	}
	if (!enhanced)
	{
		// Hexen: count, then number (type * 1000 + number), address, argument count
		const uint32_t n = U32(b, dirofs);
		if (size_t(dirofs) + 4 + size_t(n) * 12 > b.size())
		{
			o.error = "the script directory is outside the lump";
			return o;
		}
		for (uint32_t i = 0; i < n; ++i)
		{
			const uint32_t num = U32(b, dirofs + 4 + i * 12);
			AcsScript s;
			s.number = int(num % 1000);
			s.type = int(num / 1000);
			s.args = int(U32(b, dirofs + 4 + i * 12 + 8));
			o.scripts.push_back(s);
		}
		o.ok = true;
		return o;
	}
	if (chunks > end || end > b.size())
	{
		o.error = "the chunks are outside the lump";
		return o;
	}
	auto find = [&](uint32_t id) -> size_t {
		for (size_t at = chunks; at + 8 <= end;)
		{
			const uint32_t size = U32(b, at + 4);
			if (U32(b, at) == id) return at + 8 + size <= end ? at : std::string::npos;
			at += 8 + size_t(size);
		}
		return std::string::npos;
	};
	std::vector<std::string> names;
	const size_t snam = find(Id("SNAM"));
	if (snam != std::string::npos)
	{
		const size_t data = snam + 8, size = U32(b, snam + 4);
		const uint32_t count = U32(b, data);
		for (uint32_t i = 0; i < count && 4 + size_t(i + 1) * 4 <= size; ++i)
		{
			size_t at = data + U32(b, data + 4 + i * 4);
			std::string name;
			while (at < data + size && b[at]) name += char(b[at++]);
			names.push_back(name);
		}
	}
	const size_t sptr = find(Id("SPTR"));
	if (sptr != std::string::npos)
	{
		const size_t size = U32(b, sptr + 4), entry = compact ? 8 : 12;
		for (size_t at = sptr + 8; at + entry <= sptr + 8 + size; at += entry)
		{
			AcsScript s;
			const int number = S16(b, at);
			if (compact)
			{
				s.type = b[at + 2];
				s.args = b[at + 3];
			}
			else
			{
				s.type = int(uint16_t(S16(b, at + 2)));
				s.args = int(U32(b, at + 8));
			}
			if (number < 0)
			{
				// a named script: an index into SNAM, -1 first
				const size_t index = size_t(-number - 1);
				if (index >= names.size())
				{
					o.error = "a named script without its name";
					return o;
				}
				s.name = names[index];
			}
			else
				s.number = number;
			o.scripts.push_back(s);
		}
	}
	o.ok = true;
	return o;
}
}
