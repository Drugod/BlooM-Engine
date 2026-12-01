// SPDX-License-Identifier: GPL-3.0-or-later
#include "proc_textures.h"

#include "filesystem.h"
#include "gametexture.h"
#include "image.h"
#include "printf.h"
#include "texturemanager.h"

#include <cctype>
#include <cstring>
#include <map>
#include <set>

namespace BloomProc
{
namespace
{
struct Swapped
{
	FTextureID slot, backup; // the original texture waits in backup
};
std::vector<Swapped> swapped;
std::set<std::string> replacedKeys;			   // replaced since the overlay began
std::map<std::string, FTextureID> ownTextures; // added by an overlay (any session)

std::string Upper(std::string s)
{
	for (auto& ch : s) ch = char(std::toupper(static_cast<unsigned char>(ch)));
	return s;
}

int32_t I32(const uint8_t* p) { return int32_t(uint32_t(p[0]) | uint32_t(p[1]) << 8 | uint32_t(p[2]) << 16 | uint32_t(p[3]) << 24); }
int16_t I16(const uint8_t* p) { return int16_t(uint16_t(p[0]) | uint16_t(p[1]) << 8); }
std::string Name8(const uint8_t* p)
{
	std::string s;
	for (int k = 0; k < 8 && p[k]; ++k) s += char(std::toupper(p[k]));
	return s;
}

// Textures of the loaded TEXTURE1/TEXTURE2 (with the last PNAMES) made of a
// single patch at the origin, by upper-case patch name.
std::multimap<std::string, std::string> SinglePatchTextures()
{
	std::multimap<std::string, std::string> out;
	const int pnamesLump = fileSystem.CheckNumForName("PNAMES");
	if (pnamesLump < 0) return out;
	const auto pnames = fileSystem.ReadFile(pnamesLump);
	const size_t pnamesSize = pnames.size();
	const uint8_t* pn = pnames.bytes();
	if (pnamesSize < 4) return out;
	const int32_t patchCount = I32(pn);
	if (patchCount < 0 || size_t(patchCount) * 8 + 4 > pnamesSize) return out;
	for (const char* lumpName : {"TEXTURE1", "TEXTURE2"})
	{
		const int lump = fileSystem.CheckNumForName(lumpName);
		if (lump < 0) continue;
		const auto texdir = fileSystem.ReadFile(lump);
		const uint8_t* d = texdir.bytes();
		const size_t size = texdir.size();
		if (size < 4) continue;
		const int32_t count = I32(d);
		if (count < 0 || size_t(count) * 4 + 4 > size) continue;
		for (int32_t i = 0; i < count; ++i)
		{
			const int32_t at = I32(d + 4 + size_t(i) * 4);
			// maptexture_t: name[8], masked, width, height, columndirectory,
			// patchcount, then mappatch_t entries (originx, originy, patch, ...)
			if (at < 0 || size_t(at) + 22 + 10 > size) continue;
			const uint8_t* tex = d + at;
			if (I16(tex + 20) != 1 || I16(tex + 22) != 0 || I16(tex + 24) != 0) continue;
			const int16_t patch = I16(tex + 26);
			if (patch < 0 || patch >= patchCount) continue;
			out.emplace(Name8(pn + 4 + size_t(patch) * 8), Name8(tex));
		}
	}
	return out;
}

int BufferLump(const OverlayLump& g)
{
	std::vector<uint8_t> copy = g.data;
	return fileSystem.AddFromBuffer((g.name + ".lmp").c_str(), reinterpret_cast<char*>(copy.data()), int(copy.size()), -1, 0);
}

FGameTexture* MakeTexture(int lump, bool flat, const std::string& name, ETextureType type)
{
	auto image = FImageSource::GetImage(lump, flat);
	return image ? MakeGameTexture(CreateImageTexture(image), name.c_str(), type) : nullptr;
}

// Puts a new texture under name: in place of the texture of that name, or as
// a new one.
bool Install(int lump, bool flat, const std::string& name, ETextureType type, OverlayCounts& counts)
{
	const std::string key = std::string(flat ? "F:" : "W:") + Upper(name);
	const auto existing = TexMan.CheckForTexture(name.c_str(), type);
	const bool same = existing.isValid() &&
		(flat ? TexMan.GetGameTexture(existing)->GetUseType() == ETextureType::Flat
			  : TexMan.GetGameTexture(existing)->GetUseType() == ETextureType::Wall);
	if (same)
	{
		// the new texture goes to a nameless slot and trades places with the old one
		auto texture = MakeTexture(lump, flat, "", type);
		if (!texture) return false;
		const auto slot = TexMan.AddGameTexture(texture, false);
		TexMan.SwapGameTextures(existing, slot);
		if (!ownTextures.count(key) && replacedKeys.insert(key).second) swapped.push_back({existing, slot});
		++counts.replaced;
		return true;
	}
	auto texture = MakeTexture(lump, flat, name, type);
	if (!texture) return false;
	ownTextures[key] = TexMan.AddGameTexture(texture);
	++counts.added;
	return true;
}
}

std::vector<OverlayLump> WadSectionLumps(const std::vector<uint8_t>& wad)
{
	std::vector<OverlayLump> out;
	if (wad.size() < 12 || (std::memcmp(wad.data(), "PWAD", 4) && std::memcmp(wad.data(), "IWAD", 4))) return out;
	const int32_t count = I32(wad.data() + 4), dir = I32(wad.data() + 8);
	if (count < 0 || dir < 0 || size_t(dir) + size_t(count) * 16 > wad.size()) return out;
	char section = 0;
	for (int32_t i = 0; i < count; ++i)
	{
		const uint8_t* e = wad.data() + dir + size_t(i) * 16;
		const int32_t pos = I32(e), size = I32(e + 4);
		const std::string name = Name8(e + 8);
		if (name == "P_START" || name == "PP_START") { section = 'P'; continue; }
		if (name == "F_START" || name == "FF_START") { section = 'F'; continue; }
		if (name == "P_END" || name == "PP_END" || name == "F_END" || name == "FF_END") { section = 0; continue; }
		if (!section || size <= 0 || pos < 0 || size_t(pos) + size_t(size) > wad.size()) continue;
		out.push_back({section, name, std::vector<uint8_t>(wad.begin() + pos, wad.begin() + pos + size)});
	}
	return out;
}

OverlayCounts ApplyTextureOverlay(const std::vector<OverlayLump>& lumps)
{
	OverlayCounts counts;
	std::multimap<std::string, std::string> walls;
	bool wallsRead = false;
	for (const auto& g : lumps)
	{
		const bool flat = g.section == 'F';
		const int lump = BufferLump(g);
		if (flat)
		{
			Install(lump, true, g.name, ETextureType::Flat, counts);
			continue;
		}
		if (!wallsRead)
		{
			walls = SinglePatchTextures();
			wallsRead = true;
		}
		const auto range = walls.equal_range(Upper(g.name));
		bool used = false;
		for (auto it = range.first; it != range.second; ++it)
			used |= Install(lump, false, it->second, ETextureType::Wall, counts);
		// a patch that no texture uses can be named directly by a map
		if (!used && !TexMan.CheckForTexture(g.name.c_str(), ETextureType::Wall).isValid())
			Install(lump, false, g.name, ETextureType::Wall, counts);
	}
	return counts;
}

void RestoreTextureOverlay()
{
	for (auto it = swapped.rbegin(); it != swapped.rend(); ++it) TexMan.SwapGameTextures(it->slot, it->backup);
	swapped.clear();
	replacedKeys.clear();
}

bool TextureOverlayActive() { return !swapped.empty(); }

bool RegisterGeneratedSky(const std::string& name, const std::vector<uint8_t>& patch)
{
	std::vector<uint8_t> copy = patch;
	const int lump = fileSystem.AddFromBuffer((name + ".lmp").c_str(), reinterpret_cast<char*>(copy.data()), int(copy.size()), -1, 0);
	// a buffer lump has no short name, so the texture is reached through an alias
	const auto created = TexMan.CreateTexture(lump, ETextureType::Override);
	if (created.isValid()) TexMan.AddAlias(name.c_str(), created);
	const auto found = TexMan.GetTextureID(name.c_str(), ETextureType::Wall, FTextureManager::TEXMAN_Overridable | FTextureManager::TEXMAN_ReturnFirst);
	return created.isValid() && found == created;
}
}
