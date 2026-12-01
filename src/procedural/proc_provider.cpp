// SPDX-License-Identifier: GPL-3.0-or-later
#include "proc_provider.h"
#include "obsidian/v20_generate.h"
#include "proc_grammar.h"
#include "proc_shapes.h"
#include <algorithm>
#include <cstdlib>
#include <fstream>
#include <stdexcept>

namespace BloomProc
{
size_t MapProvider::Slot(std::string_view name)
{
    char canonical[6];
    if (name.size() != sizeof(canonical)) return 2;
    for (size_t i = 0; i < sizeof(canonical); ++i)
    {
        char c = name[i];
        canonical[i] = c >= 'a' && c <= 'z' ? char(c - 'a' + 'A') : c;
    }
    auto key = std::string_view(canonical, sizeof(canonical));
    if (key == First) return 0;
    if (key == Second) return 1;
    return 2;
}

void MapProvider::Reset() { maps = {}; }

WadHandle MapProvider::Prepare(const RoomProfile& profile, uint64_t seed, RoomLayout layout,
    const LevelOptions& options, LevelStats* stats, const std::function<void(const Map&,const MapDescriptor&)>& resolve,
    const DirectorOptions& design,const QuestOptions& quest,const CombatCatalog& catalog,const CombatOptions& combat)
{
    const auto slot = Slot(profile.mapName);
    if (slot >= maps.size() || maps[slot].bytes)
        throw std::logic_error("Invalid or already published procedural map identity.");
    Map map;
    switch (layout)
    {
    case RoomLayout::Rectangle: map = GenerateRoom(profile, seed); break;
    case RoomLayout::RootGrammar: map = GenerateGrammarRoom(profile, seed); break;
    case RoomLayout::Architectural: map = GenerateArchitecturalRoom(profile, seed).map; break;
    case RoomLayout::Multisector:
    case RoomLayout::Director:
    case RoomLayout::Quest:
    case RoomLayout::Combat:
    case RoomLayout::Obsidian:
    {
        DesignReport report;
        QuestReport progression;
        CombatReport population;
        auto settings = options;
        settings.obsidian = layout == RoomLayout::Obsidian;
        auto level = layout == RoomLayout::Combat || settings.obsidian ?
            GenerateCombat(profile,settings,design,quest,catalog,combat,seed,&progression,&population) :
            layout == RoomLayout::Quest ? GenerateQuest(profile,options,design,quest,seed,&progression) :
            layout == RoomLayout::Director ? GenerateDirectedLevel(profile, options, design, seed,&report) :
            GenerateLevel(profile, options, seed);
        if (stats)
            *stats = {level.topology.rooms, int(level.topology.links.size()), int(level.map.sectors.size()),
                int(level.map.lines.size()), level.attempts, level.bends,
                int(std::count(level.corridors.begin(), level.corridors.end(), -1)), level.exitApproach,
                level.stairs, level.lifts, int(level.map.vertices.size()), level.originalVertices, level.originalLines,
                level.detailCounts,report,progression,population,level.obsidianRules,level.obsidianAreas,level.obsidianDiagonals,
                level.obsidianSectors,level.obsidianCaverns,level.globalSprouts,level.globalRejected,level.globalSeeds};
        map = std::move(level.map);
        break;
    }
    }
    auto descriptor = DescribeMap(map,profile,seed,map.recipeVersion);
    if (layout == RoomLayout::Director) descriptor.title = "BlooM Engine - Director";
    if (layout == RoomLayout::Quest) descriptor.title = "BlooM Engine - Progression";
    if (layout == RoomLayout::Combat) descriptor.title = "BlooM Engine - Combat";
    if (layout == RoomLayout::Obsidian) descriptor.title = "BlooM Engine - Obsidian Native";
    if (resolve) resolve(map,descriptor);
    auto bytes = std::make_shared<const WadBytes>(WriteWAD(map,descriptor));
    maps[slot] = {bytes,std::move(descriptor)};
    return bytes;
}

V20LevelResult BuildV20Level(const V20LevelRequest& request)
{
    namespace V20 = Obsidian::V20;
    V20::GenerateOptions options;
    options.seed = request.seed;
    options.resourceRoot = request.settings.resources;
    options.loadResource = request.loadResource;
    options.progress = request.progress;
    options.config = request.settings.config;
    options.param = request.settings.param;
    // the engine keeps its own title and intermission pictures
    options.drawTitles = false;
    if (request.profile == "advanced")
    {
        options.director.enabled = true;
        for (const auto& [key, value] : request.director)
        {
            if (key == "pattern") options.director.pattern = value;
            else
            {
                char* end = nullptr;
                const double number = std::strtod(value.c_str(), &end);
                if (value.empty() || !end || *end) throw std::runtime_error("director option '" + key + "' needs a number from 0 to 1");
                const double clamped = std::clamp(number, 0.0, 1.0);
                if (key == "circularity") options.director.circularity = clamped;
                else if (key == "shortcuts") options.director.shortcuts = clamped;
                else if (key == "vertical") options.director.vertical = clamped;
                else if (key == "anticipation") options.director.anticipation = clamped;
                else throw std::runtime_error("unknown director option '" + key + "'");
            }
        }
    }
    if (request.episodeMaps > 0)
    {
        options.episodeMaps = request.episodeMaps;
        options.buildLevel = request.buildLevel;
    }
    else
        options.config.emplace_back("length", "single");
    const auto data = V20::Store::DoomMakeAllCopy();
    const auto game = V20::Generate(*data, options);
    if (game.levels.size() != 1) throw std::runtime_error("Obsidian v20 did not produce exactly one level.");
    const auto& level = game.levels.front();

    V20LevelResult result;
    MapDescriptor& descriptor = result.descriptor;
    descriptor = MapDescriptor{request.mapName, request.nextMap, "RSKY1"};
    if (!request.skyName.empty())
        for (const auto& patch : game.skyPatches)
            if (patch.name == level.skyPatch)
            {
                result.sky = V20::Sky::DoomPatch(patch);
                descriptor.sky = request.skyName;
            }
    for (const auto& g : game.graphics)
        if (g.section == 'P' || g.section == 'F') result.graphics.push_back({g.section, g.name, g.data});
    descriptor.seed = request.seed;
    descriptor.profileId = options.director.enabled ? "uzbloom-advanced-" + std::to_string(V20::DirectorRecipe) : "obsidian-v20";
    if (level.director) result.directorReport = level.director->Text();
    std::string title = level.description.empty() ? std::string("UZBloom - Obsidian v20") : level.description;
    title.erase(std::remove_if(title.begin(), title.end(), [](char ch) { return ch == '"' || ch == '\\' || ch == '\r' || ch == '\n'; }), title.end());
    if (title.size() > 80) title.resize(80);
    descriptor.title = title;

    auto map = level.map;
    if (request.adjustThings)
    {
        std::vector<V20Thing> things;
        things.reserve(map.things.size());
        for (const auto& t : map.things) things.push_back({t.x, t.y, t.angle, t.type, t.options});
        request.adjustThings(things);
        map.things.clear();
        for (const auto& t : things)
            map.things.push_back({int16_t(t.x), int16_t(t.y), int16_t(t.angle), uint16_t(t.type), uint16_t(t.options)});
    }
    std::vector<std::pair<std::string, std::string>> extra;
    if (request.mapInfoLump)
    {
        // the level-name patches of the intermission (DOOM.make_level_gfx) are not
        // rasterised; skip the intermission as the v2 procedural recipes do
        descriptor.noIntermission = true;
        extra.emplace_back("MAPINFO", "map " + descriptor.name + " \"" + descriptor.title + "\"\n{\n next = \"" + descriptor.destination +
            "\"\n sky1 = \"" + descriptor.sky + "\"\n nointermission\n}\n");
    }
    result.bytes = std::make_shared<const WadBytes>(V20::WriteMapWad(map, descriptor.name, extra));
    result.sectors = int(map.sectors.size());
    result.lines = int(map.linedefs.size());
    result.vertices = int(map.vertexes.size());
    return result;
}

WadHandle MapProvider::PrepareV20(const RoomProfile& profile, uint64_t seed, const ObsidianV20Settings& settings, LevelStats* stats,
    const std::string& skyName, std::vector<uint8_t>* skyLump, std::vector<GeneratedGraphic>* graphics,
    const std::function<bool(const std::string&, std::vector<uint8_t>&)>& loadResource)
{
    const auto slot = Slot(profile.mapName);
    if (slot >= maps.size() || maps[slot].bytes)
        throw std::logic_error("Invalid or already published procedural map identity.");
    V20LevelRequest request;
    request.seed = seed;
    request.settings = settings;
    request.mapName = profile.mapName;
    request.nextMap = profile.nextMap;
    request.skyName = skyLump ? skyName : std::string();
    request.loadResource = loadResource;
    request.mapInfoLump = true;
    auto result = BuildV20Level(request);
    if (skyLump) *skyLump = std::move(result.sky);
    if (graphics) *graphics = std::move(result.graphics);
    if (stats)
    {
        *stats = {};
        stats->sectors = result.sectors;
        stats->lines = result.lines;
        stats->vertices = result.vertices;
    }
    maps[slot] = {result.bytes, std::move(result.descriptor)};
    return result.bytes;
}

WadHandle MapProvider::Find(std::string_view name) const
{
    const auto slot = Slot(name);
    return slot < maps.size() ? maps[slot].bytes : nullptr;
}

const MapDescriptor* MapProvider::Describe(std::string_view name) const
{
    const auto slot = Slot(name);
    return slot < maps.size() && maps[slot].bytes ? &maps[slot].descriptor : nullptr;
}

void ExportArtifact(const std::filesystem::path& filename, const WadBytes& bytes)
{
    namespace fs = std::filesystem;
    auto path = fs::absolute(filename).lexically_normal().make_preferred();
#ifdef _WIN32
    // Keep the staging suffix usable when a versioned filename sits in a deep workspace.
    const auto& native = path.native();
    if (!native.starts_with(L"\\\\?\\"))
        path = native.starts_with(L"\\\\") ? L"\\\\?\\UNC\\" + native.substr(2) : L"\\\\?\\" + native;
#endif
    const auto verifyExisting = [&]()
    {
        if (fs::symlink_status(path).type() == fs::file_type::not_found) return false;
        if (fs::symlink_status(path).type() != fs::file_type::regular || fs::file_size(path) != bytes.size())
            throw std::runtime_error("Existing export is not a matching regular file.");
        std::ifstream input(path,std::ios::binary);
        std::array<char,4096> block{};
        for (size_t offset = 0; offset < bytes.size();)
        {
            const auto count = std::min(block.size(),bytes.size()-offset);
            if (!input.read(block.data(),std::streamsize(count)) ||
                !std::equal(block.begin(),block.begin()+count,bytes.begin()+offset,
                    [](char a,uint8_t b) { return uint8_t(a) == b; }))
                throw std::runtime_error("Existing export differs.");
            offset += count;
        }
        if (input.peek() != std::char_traits<char>::eof() || input.bad())
            throw std::runtime_error("Existing export changed during verification.");
        return true;
    };
    if (verifyExisting()) return;
    auto lock = path;
    lock += ".lock";
    if (!fs::create_directory(lock))
        throw std::runtime_error("Export is in progress or a previous export left a lock directory.");
    struct Cleanup
    {
        fs::path directory, temp;
        ~Cleanup()
        {
            std::error_code error;
            fs::remove(temp,error);
            fs::remove(directory,error);
        }
    } cleanup{lock,lock/"artifact"};
    if (verifyExisting()) return;
    std::ofstream output(cleanup.temp,std::ios::binary | std::ios::trunc);
    output.write(reinterpret_cast<const char*>(bytes.data()),std::streamsize(bytes.size()));
    output.close();
    if (!output) throw std::runtime_error("Cannot write generated WAD.");
    // A hard link exposes complete bytes in one step and never replaces a target.
    std::error_code error;
    fs::create_hard_link(cleanup.temp,path,error);
    if (error && !verifyExisting()) throw std::system_error(error,"Cannot publish WAD without replacing existing data");
}
}
