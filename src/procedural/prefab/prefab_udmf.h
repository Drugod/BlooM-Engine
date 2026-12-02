// SPDX-License-Identifier: GPL-3.0-or-later
// UDMF documents for the prefab assembler (FASE 1.5): a TEXTMAP is read into
// blocks of key/value fields that keep every field as it was written, known
// or not, so that a prefab is copied into the final map without losing
// anything. Also the PWAD container (map markers, TEXTMAP, ENDMAP).
#pragma once

#include <cstdint>
#include <string>
#include <utility>
#include <vector>

namespace BloomProc::Prefab
{
struct Field
{
	enum Kind : uint8_t { Number, Bool, String };
	std::string key;  // lower case
	Kind kind = Number;
	std::string text; // number: the literal; string: the unescaped text
	bool flag = false;
};

struct Block
{
	std::vector<Field> fields;

	const Field* Find(const std::string& key) const;
	bool Has(const std::string& key) const { return Find(key) != nullptr; }
	double Num(const std::string& key, double fallback = 0) const;
	int Int(const std::string& key, int fallback = 0) const;
	bool Flag(const std::string& key) const;
	std::string Str(const std::string& key, const std::string& fallback = {}) const;

	void SetNum(const std::string& key, double value);
	void SetInt(const std::string& key, long long value);
	void SetFlag(const std::string& key, bool value);
	void SetStr(const std::string& key, const std::string& value);
	void Erase(const std::string& key);
};

struct UdmfDoc
{
	std::string ns = "zdoom";
	std::vector<Block> vertices, lines, sides, sectors, things;
	// global assignments other than namespace, and unknown block types
	std::vector<Field> globals;
	std::vector<std::pair<std::string, Block>> others;
};

// Throws std::runtime_error with the line number on a syntax error.
UdmfDoc ParseUdmf(const std::string& text);
std::string WriteUdmf(const UdmfDoc& doc);
std::string FormatNumber(double value);

struct WadLump
{
	std::string name;
	std::vector<uint8_t> data;
};
// The lumps of a PWAD or IWAD; throws std::runtime_error when it is not one.
std::vector<WadLump> ReadWad(const std::vector<uint8_t>& bytes);
std::vector<uint8_t> WriteWad(const std::vector<WadLump>& lumps);

// The UDMF maps of a WAD: marker name and TEXTMAP text, in order.
std::vector<std::pair<std::string, std::string>> UdmfMaps(const std::vector<WadLump>& lumps);

uint64_t Fnv1a(const void* data, size_t size, uint64_t h = 0xcbf29ce484222325ull);
}
