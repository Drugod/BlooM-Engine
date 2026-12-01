// SPDX-License-Identifier: GPL-3.0-or-later
#include "v20_generate.h"

#include "v20_prepare.h"
#include "v20_replay.h"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iterator>
#include <memory>
#include <stdexcept>

namespace BloomProc::Obsidian::V20
{
GeneratedGame Generate(const Store& data, const GenerateOptions& options)
{
	auto c = ContextFromData(data, options.seed);
	c->resourceRoot = options.resourceRoot;
	c->drawTitles = options.drawTitles;
	c->loadResource = options.loadResource;
	c->progress = options.progress;
	std::unique_ptr<DirectorState> director;
	if (options.director.enabled)
	{
		director = std::make_unique<DirectorState>();
		director->options = options.director;
		director->seed = options.seed;
		c->director = director.get();
	}
	c->Stage(StagePlanning);
	c->seed = options.seed;
	c->attempt = director ? options.attempt : 0;
	if (options.episodeMaps > 0)
	{
		if (options.episodeMaps > 30) throw std::runtime_error("An episode has at most 30 maps.");
		if (options.buildLevel < 1 || options.buildLevel > options.episodeMaps) throw std::runtime_error("Invalid episode level.");
		c->episodeMaps = options.episodeMaps;
		c->buildLevel = options.buildLevel;
	}

	Table* OB_CONFIG = c->Global("OB_CONFIG").AsTable();
	OB_CONFIG->Set("seed", Value(std::to_string(options.seed)));
	for (const auto& [name, value] : options.config) OB_CONFIG->Set(Value(name), Value(value));
	// an UZBloom episode follows the "few" branches of v20 (progression from
	// the first to the last level) with its own number of levels
	if (c->episodeMaps > 0) OB_CONFIG->Set("length", Value("few"));
	Table* PARAM = c->Global("PARAM").AsTable();
	for (const auto& [name, value] : options.param)
	{
		char* end = nullptr;
		const double number = std::strtod(value.c_str(), &end);
		if (!value.empty() && end && *end == 0) PARAM->Set(Value(name), number);
		else PARAM->Set(Value(name), Value(value));
	}
	c->Global("namelib").AsTable()->Set("cache", c->New()); // Naming_init

	// ob_build_setup: the parts that draw from the generator stream
	Factory_plan_levels(*c);
	Fab_calc_all_probs(*c);

	Csg::Doom::FinishedLevels().clear();
	Level_make_all(*c);

	GeneratedGame game;
	Table* levels = c->Global("GAME")["levels"].AsTable();
	for (auto& [name, map] : Csg::Doom::FinishedLevels())
	{
		GeneratedLevel level;
		level.name = name;
		for (size_t i = 1; i <= levels->Length(); ++i)
		{
			const Value LEV = levels->Get(double(i));
			if (!(LEV["name"].IsString() && LEV["name"].AsString() == name)) continue;
			if (LEV["description"].IsString()) level.description = LEV["description"].AsString();
			if (LEV["episode"]["sky_patch"].IsString()) level.skyPatch = LEV["episode"]["sky_patch"].AsString();
		}
		for (const auto& [op, arg] : c->guiOps)
			if (op == "wad_transfer_map" && arg[3].IsString() && arg[3].AsString() == name)
			{
				level.prebuiltFile = options.resourceRoot + "/" + arg[1].AsString();
				level.prebuiltMap = arg[2].AsString();
			}
		level.map = std::move(map);
		if (director)
			for (const auto& report : director->reports)
				if (report.level == name) level.director = report;
		game.levels.push_back(std::move(level));
	}
	Csg::Doom::FinishedLevels().clear();
	game.skyPatches = c->sky.patches;
	game.graphics = c->gfxLumps;
	for (const auto& [op, arg] : c->guiOps)
		if (op == "wad_add_text_lump" && arg[1].IsString() && arg[1].AsString() == "DEHACKED") game.dehacked = arg[2].AsString();
	return game;
}

// UZBloom Advanced: a level is accepted only when the evaluation of its
// finished map proves it (geometry, progression to the exit, every key, no
// stranding region, the director's connections and the level pattern on the
// geometry); otherwise it is built again from the next attempt's stream
GeneratedGame GenerateAccepted(const std::function<std::unique_ptr<Store>()>& makeData, const GenerateOptions& options, int budget)
{
	if (!options.director.enabled || !options.director.plan || options.episodeMaps <= 0) return Generate(*makeData(), options);
	GenerateOptions o = options;
	std::vector<std::string> rejections;
	GeneratedGame last;
	// diagnostics: V20_FORCE_ATTEMPT=k builds only that attempt
	int first = 0;
	if (const char* forced = std::getenv("V20_FORCE_ATTEMPT")) first = std::atoi(forced), budget = first + 1;
	else if (const char* b = std::getenv("UZB_ACCEPT_BUDGET")) budget = std::max(1, std::atoi(b));
	for (int attempt = first; attempt < budget; ++attempt)
	{
		o.attempt = attempt;
		const auto data = makeData();
		GeneratedGame game = Generate(*data, o);
		GeneratedLevel* level = nullptr;
		for (auto& l : game.levels)
			if (l.director) level = &l;
		if (!level) return game;
		DirectorReport& rep = *level->director;
		std::string why;
		const bool ok = DirectorAccepts(rep, why);
		if (ok)
		{
			rep.accepted = true;
			rep.attempt = attempt;
			rep.rejections = rejections;
			return game;
		}
		rejections.push_back("attempt " + std::to_string(attempt) + ": " + why);
		if (std::getenv("UZB_ATTEMPTS")) std::fprintf(stderr, "rejected attempt %d (%s):\n%s", attempt, why.c_str(), rep.Text().c_str());
		rep.attempt = attempt;
		rep.rejections = rejections;
		last = std::move(game);
	}
	return last;
}

std::vector<uint8_t> WriteMapWad(const Csg::Doom::MapOutput& out, const std::string& mapName, const std::vector<std::pair<std::string, std::string>>& extraLumps)
{
	auto bytes = [](const auto& v) {
		const uint8_t* p = reinterpret_cast<const uint8_t*>(v.data());
		return std::vector<uint8_t>(p, p + v.size() * sizeof(v[0]));
	};
	std::vector<std::pair<std::string, std::vector<uint8_t>>> lumps;
	lumps.push_back({ mapName, {} });
	lumps.push_back({ "THINGS", bytes(out.things) });
	lumps.push_back({ "LINEDEFS", bytes(out.linedefs) });
	lumps.push_back({ "SIDEDEFS", bytes(out.sidedefs) });
	lumps.push_back({ "VERTEXES", bytes(out.vertexes) });
	lumps.push_back({ "SEGS", {} });
	lumps.push_back({ "SSECTORS", {} });
	lumps.push_back({ "NODES", {} });
	lumps.push_back({ "SECTORS", bytes(out.sectors) });
	lumps.push_back({ "REJECT", {} });
	lumps.push_back({ "BLOCKMAP", {} });
	for (const auto& [name, text] : extraLumps) lumps.push_back({ name, std::vector<uint8_t>(text.begin(), text.end()) });

	std::vector<uint8_t> wad;
	auto put32 = [&](uint32_t v) {
		for (int k = 0; k < 4; ++k) wad.push_back(uint8_t(v >> (8 * k)));
	};
	uint32_t dir = 12;
	for (const auto& l : lumps) dir += uint32_t(l.second.size());
	wad.insert(wad.end(), { 'P', 'W', 'A', 'D' });
	put32(uint32_t(lumps.size()));
	put32(dir);
	for (const auto& l : lumps) wad.insert(wad.end(), l.second.begin(), l.second.end());
	uint32_t at = 12;
	for (const auto& l : lumps)
	{
		if (l.first.size() > 8) throw std::runtime_error("lump name too long: " + l.first);
		put32(at);
		put32(uint32_t(l.second.size()));
		char name[8] = {};
		std::memcpy(name, l.first.data(), l.first.size());
		wad.insert(wad.end(), name, name + 8);
		at += uint32_t(l.second.size());
	}
	return wad;
}

std::vector<uint8_t> TransferMapWad(const std::string& path, const std::string& mapName, const std::string& newName,
									const std::vector<std::pair<std::string, std::string>>& extraLumps)
{
	std::ifstream in(path, std::ios::binary);
	if (!in) throw std::runtime_error("cannot open prebuilt level WAD " + path);
	const std::vector<uint8_t> data((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
	auto u32 = [&](size_t at) { return uint32_t(data.at(at)) | uint32_t(data.at(at + 1)) << 8 | uint32_t(data.at(at + 2)) << 16 | uint32_t(data.at(at + 3)) << 24; };
	const uint32_t count = u32(4), dir = u32(8);
	auto lumpName = [&](uint32_t i) {
		std::string name(reinterpret_cast<const char*>(&data.at(dir + size_t(i) * 16 + 8)), 8);
		return name.substr(0, name.find('\0'));
	};
	static const char* const parts[] = { "THINGS", "LINEDEFS", "SIDEDEFS", "VERTEXES", "SEGS", "SSECTORS", "NODES", "SECTORS", "REJECT", "BLOCKMAP", "BEHAVIOR", "SCRIPTS" };
	std::vector<std::pair<std::string, std::vector<uint8_t>>> lumps;
	for (uint32_t i = 0; i < count; ++i)
	{
		if (lumpName(i) != mapName) continue;
		lumps.push_back({ newName, {} });
		for (uint32_t k = i + 1; k < count; ++k)
		{
			const std::string name = lumpName(k);
			bool part = false;
			for (const char* p : parts) part = part || name == p;
			if (!part) break;
			const size_t e = dir + size_t(k) * 16;
			lumps.push_back({ name, std::vector<uint8_t>(data.begin() + u32(e), data.begin() + u32(e) + u32(e + 4)) });
		}
		break;
	}
	if (lumps.empty()) throw std::runtime_error("prebuilt map " + mapName + " not found in " + path);
	for (const auto& [name, text] : extraLumps) lumps.push_back({ name, std::vector<uint8_t>(text.begin(), text.end()) });

	std::vector<uint8_t> wad;
	auto put32 = [&](uint32_t v) {
		for (int k = 0; k < 4; ++k) wad.push_back(uint8_t(v >> (8 * k)));
	};
	uint32_t total = 12;
	for (const auto& l : lumps) total += uint32_t(l.second.size());
	wad.insert(wad.end(), { 'P', 'W', 'A', 'D' });
	put32(uint32_t(lumps.size()));
	put32(total);
	for (const auto& l : lumps) wad.insert(wad.end(), l.second.begin(), l.second.end());
	uint32_t at = 12;
	for (const auto& l : lumps)
	{
		put32(at);
		put32(uint32_t(l.second.size()));
		char name[8] = {};
		std::memcpy(name, l.first.data(), std::min<size_t>(8, l.first.size()));
		wad.insert(wad.end(), name, name + 8);
		at += uint32_t(l.second.size());
	}
	return wad;
}
}
