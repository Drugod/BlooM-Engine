// SPDX-License-Identifier: GPL-3.0-or-later
#include "proc_startup.h"
#include "proc_doom_combat.h"
#include "proc_rng.h"
#include "m_argv.h"
#include "filesystem.h"
#include "texturemanager.h"
#include "gametexture.h"
#include "image.h"
#include "p_setup.h"
#include "gamedata/g_mapinfo.h"
#include "gamedata/info.h"
#include "gamedata/a_keys.h"
#include "actor.h"
#include "i_system.h"
#include "printf.h"
#include "m_random.h"
#include "serializer.h"
#include <chrono>
#include <filesystem>
#include <map>
#include <set>
#include <stdexcept>

FARG(procedural, "Play", "Generate the experimental BlooM rooms (Doom II)", "",
    "Load two single-player UDMF rooms from memory. No BlooM mod is required.");
FARG(seed, "Play", "Seed for -procedural only (default 12345)", "12345",
    "Unsigned decimal 64-bit seed. Independent of the simulation option -rngseed.");
FARG(procexport, "Play", "Export each generated map as a PWAD", "",
    "Opt in to WAD export in build-procedural-generated. Maps still load from memory.");
FARG(procgrammar, "Play", "Use the native ROOT_L1 grammar with -procedural", "",
    "Generate concave UDMF rooms from a grid rule instead of the rectangular prototype.");
FARG(procshapes, "Play", "Compose architectural footprints with -procedural", "",
    "Use weighted rules, variable dimensions, rotations and mirroring.");
FARG(proclevel, "Play", "Generate a native multisector level with -procedural", "", "Connect rooms and corridors in memory.");
FARG(procdirector, "Play", "Plan progression before generating architecture", "", "Generate a native Director level with -procedural (6 to 20 rooms).");
FARG(procprogression, "Play", "Generate objectives, keys and secrets", "", "Use the native progression planner with -procedural.");
FARG(proccombat, "Play", "Generate combat and resource economy", "", "Plan encounters with -procedural.");
FARG_CUSTOM(obsidian_native, "-obsidian-native", "Play", false, "Use the native Obsidian grammar", "", "Compose architecture with -procedural.");
FARG(procglobalgrower, "Play", "Use shared global seed growth with -obsidian-native", "", "Grow rooms and links without physical slots.");
FARG_CUSTOM(obsidian_v20, "-obsidian-v20", "Play", false, "Generate with the native port of Obsidian v20", "",
    "Doom II/Boom profile, one map per slot, from the embedded v20 data.");
FARG(obsidianconfig, "Play", "Obsidian v20 options for -obsidian-v20", "",
    "Semicolon-separated name=value pairs of an Obsidian config, for example theme=hell;size=36.");
FARG(obsidianparam, "Play", "Obsidian v20 module parameters for -obsidian-v20", "",
    "Semicolon-separated name=value pairs of PARAM, for example float_size=50;float_mons=1.5.");
FARG(obsidianres, "Play", "Directory with the Obsidian v20 resources", "obsidian",
    "Folder holding games/doom/fabs of an Obsidian v20 install (prefab maps).");
FARG(proccombatprofile, "Play", "Set combat intensity", "1", "0 low, 1 normal, 2 high.");
FARG(procpopseed, "Play", "Set independent population seed", "0", "Unsigned seed offset for combat actors.");
FARG(procobjectives, "Play", "Mandatory objective count", "4", "1 to 6, including keys.");
FARG(prockeys, "Play", "Number of key objectives", "2", "0 to 3.");
FARG(procsecrets, "Play", "Number of secret sectors", "2", "0 to 3, requiring additional rooms.");
FARG(procdependencies, "Play", "Chance of chained objectives", "55", "0 to 100.");
FARG(procreuse, "Play", "Preference for spatial reuse", "70", "0 to 100.");
FARG(procshortcuts, "Play", "Chance of an unlocked shortcut", "85", "0 to 100.");
FARG(procoptional, "Play", "Chance of optional switch objectives", "60", "0 to 100.");
FARG(procnonlinear, "Play", "Frequency of alternate links and objective orders", "75", "0 to 100.");
FARG(procforeshadow, "Play", "Preference for visible objectives and locks", "85", "0 to 100.");
FARG(procpatterns, "Play", "Director pattern weights", "", "Six comma-separated weights for circuit, hub, branch, interconnected, shortcut and arena.");
FARG(procpreferences, "Play", "Director quality weights", "", "Seven comma-separated weights for thresholds, light, outdoors, secrets, return, landmarks and views.");
FARG(procdesignlinks, "Play", "Director extra link chance", "45", "0 to 100 percent.");
FARG(procdesigncandidates, "Play", "Director candidate budget", "3", "1 to 8 candidates.");
FARG(procrooms, "Play", "Procedural room count", "10", "5 to 20 rooms.");
FARG(procroomsize, "Play", "Procedural room size", "2", "Scale profile from 1 to 3.");
FARG(procwidth, "Play", "Procedural corridor width", "2", "2 to 3 cells of 48 units.");
FARG(procspacing, "Play", "Additional spacing between rooms", "8", "0 to 16 cells.");
FARG(procbranches, "Play", "Bias towards branching", "45", "Percent from 0 to 100.");
FARG(procloops, "Play", "Chance per eligible extra link", "35", "Percent from 0 to 100.");
FARG(procvertical, "Play", "Choose verticality", "0", "0 flat, 1 moderate or 2 intense.");
FARG(procrise, "Play", "Limit height difference between rooms", "64", "16 to 96 map units.");
FARG(procclearance, "Play", "Set standing headroom", "80", "64 to 192 map units.");
FARG(procstairs, "Play", "Stair selection weight", "75", "0 to 100 relative to -proclifts.");
FARG(proclifts, "Play", "Lift selection weight", "25", "0 to 100 relative to -procstairs.");
FARG(procstep, "Play", "Limit stair riser height", "16", "12 to 24 map units.");
FARG(proctread, "Play", "Set stair tread depth", "1", "1 or 2 cells of 48 units.");
FARG(procliftdepth, "Play", "Set lift depth", "2", "1 or 2 cells of 48 units.");
FARG(procdetail, "Play", "Choose architectural detail profile", "0", "0 none, 1 light, 2 moderate, 3 intense.");
FARG(procdetailfreq, "Play", "Scale architectural feature frequency", "100", "Percent from 0 to 100.");
FARG(procdetaillight, "Play", "Scale architectural lighting contrast", "100", "Percent from 0 to 100.");
FARG(procoutdoors, "Play", "Scale outdoor room frequency", "100", "Percent from 0 to 100.");
FARG(procdensity, "Play", "Scale architectural density", "100", "Percent from 0 to 100.");
FARG(procsectorbudget, "Play", "Limit final map sectors", "512", "Maximum 512.");
FARG(procvertexbudget, "Play", "Limit final map vertices", "16000", "Maximum 30000.");
FARG(proclinebudget, "Play", "Limit final map linedefs", "16000", "Maximum 30000.");
FARG(procworkcells, "Play", "Limit working geometry cells", "100000", "1 to 100000 cells.");
FARG(procrecipe, "Play", "Select procedural recipe version", "0", "0 automatic, 1 historical without detail, 2 independent streams.");

namespace BloomProc
{
namespace
{
const char* FinalMap = "MAP02";
const RoomProfile Profile = {512, 512, 128, "STARTAN3", "FLOOR0_1", "CEIL1_1", "SW1BRCOM",
    MapProvider::First, MapProvider::Second,
    {"METAL","SUPPORT3","STONE2","STEP1","FLOOR4_8","FLAT5_4","F_SKY1","SKY1","BIGDOOR2","BIGDOOR7"},
    {16,56,24,64}, {1,243,206,32,105}, "doom2",
    {{13,1,"DOORRED"},{5,2,"DOORBLU"},{6,3,"DOORYEL"}}};
MapProvider Provider;
ProceduralRecipe Recipe;
bool Export = false;
bool Active = false;
RoomLayout Layout = RoomLayout::Rectangle;
LevelOptions Options;
ObsidianV20Settings V20Settings;
bool V20GraphicsRegistered = false;
DirectorOptions Director;
QuestOptions Quest;
CombatOptions Combat;
CombatCatalog Catalog;

int ReadOption(const FArg& option, const char* name, int fallback, int maximum)
{
    if (!Args->CheckParm(option)) return fallback;
    const char* value = Args->CheckValue(option);
    if (!value) throw std::runtime_error(std::string("Missing value for ") + name);
    const auto number = ParseSeed(value);
    if (number > unsigned(maximum)) throw std::runtime_error(std::string("Value out of range for ") + name);
    return int(number);
}

template<size_t N>
void ReadWeights(const FArg& option, std::array<int,N>& weights)
{
    if (!Args->CheckParm(option)) return;
    const char* value = Args->CheckValue(option);
    if (!value) throw std::runtime_error("Missing Director weights.");
    std::string_view text(value);
    for (size_t i = 0; i < N; ++i)
    {
        const auto end = text.find(',');
        if ((end == std::string_view::npos) != (i+1 == N))
            throw std::runtime_error("Wrong number of comma-separated Director weights.");
        const auto number = ParseSeed(std::string(text.substr(0,end)));
        if (number > 100) throw std::runtime_error("Director weights must be between 0 and 100.");
        weights[i] = int(number);
        if (end != std::string_view::npos) text.remove_prefix(end+1);
    }
}

std::string SimulationRngState()
{
    FSerializer archive;
    archive.OpenWriter(false);
    FRandom::StaticWriteRNGState(archive);
    return archive.GetOutput();
}

void ExportWad(const MapDescriptor& descriptor, const WadBytes& bytes)
{
    const std::filesystem::path folder = "build-procedural-generated";
    std::filesystem::create_directories(folder);
    if (Layout == RoomLayout::ObsidianV20)
    {
        const auto path = folder / ("obsidian-v20-" + descriptor.name + "-" + std::to_string(descriptor.seed) + ".wad");
        ExportArtifact(path,bytes);
        Printf("BlooM procedural: exported %s\n", path.generic_string().c_str());
        return;
    }
    const bool obsidian = Layout == RoomLayout::Obsidian;
    const bool combat = Layout == RoomLayout::Combat || obsidian;
    const bool quest = Layout == RoomLayout::Quest || combat;
    const bool directed = Layout == RoomLayout::Director || quest;
    const bool level = Layout == RoomLayout::Multisector;
    if (directed)
    {
        uint64_t key = 1;
        const auto& o = Options;
        const auto& d = o.detail;
        for (int value : {o.rooms,o.roomSize,o.corridorWidth,o.separation,o.verticality,o.maxRise,o.clearance,
            o.stairWeight,o.liftWeight,o.stepHeight,o.treadCells,o.liftCells,o.workCells,d.profile,d.frequency,
            d.lighting,d.outdoors,d.density,d.sectors,d.vertices,d.lines,Director.candidates,Director.extraLinkChance})
            key = StageSeed(key,RandomStage::Planning,value);
        for (int value : Director.weights) key = StageSeed(key,RandomStage::Planning,value);
        for (int value : Director.preferences) key = StageSeed(key,RandomStage::Planning,value);
        if (quest)
            for (int value : {Quest.objectives,Quest.keys,Quest.secrets,Quest.dependencies,Quest.reuse,
                Quest.shortcuts,Quest.optional,Quest.nonlinear,Quest.foreshadow}) key = StageSeed(key,RandomStage::Planning,value);
        if (combat) key = StageSeed(StageSeed(key,RandomStage::Population,Combat.populationSeed),
            RandomStage::Economy,Combat.intensity);
        const auto path = folder / (std::string(obsidian ? (Options.obsidianGlobal ? "obsidian-global-v1-" : "obsidian-native-v1-") :
            combat ? "combat-v1-" : quest ? "quest-v1-" : "director-v1-")+std::to_string(key)+"-"+descriptor.name+"-"+
            std::to_string(descriptor.seed)+".wad");
        ExportArtifact(path,bytes);
        Printf("BlooM procedural: exported %s\n", path.generic_string().c_str());
        return;
    }
    const std::string prefix = level ?
        "level-v" + std::to_string(descriptor.recipeVersion) + "-r" + std::to_string(Options.rooms) + "-s" + std::to_string(Options.roomSize) +
        "-w" + std::to_string(Options.corridorWidth) + "-d" + std::to_string(Options.separation) +
        "-b" + std::to_string(Options.branchChance) + "-l" + std::to_string(Options.loopChance) + "-" :
        Layout == RoomLayout::Architectural ? "shapes-v1-" :
        Layout == RoomLayout::RootGrammar ? "root-l1-v1-" : "room-v2-";
    const auto vertical = level && Options.verticality ?
        "v" + std::to_string(Options.verticality) + "-h" + std::to_string(Options.maxRise) +
        "-c" + std::to_string(Options.clearance) + "-st" + std::to_string(Options.stairWeight) +
        "-lf" + std::to_string(Options.liftWeight) + "-p" + std::to_string(Options.stepHeight) +
        "-t" + std::to_string(Options.treadCells) + "-q" + std::to_string(Options.liftCells) + "-" : "";
    const auto& d = Options.detail;
    const auto detail = d.profile ?
        "detail-v2-p" + std::to_string(d.profile) + "-f" + std::to_string(d.frequency) +
        "-i" + std::to_string(d.lighting) + "-o" + std::to_string(d.outdoors) + "-g" + std::to_string(d.density) +
        "-s" + std::to_string(d.sectors) + "-x" + std::to_string(d.vertices) + "-e" + std::to_string(d.lines) + "-" : "";
    const LevelOptions defaults;
    const auto flatClearance = !Options.verticality && Options.clearance != defaults.clearance ?
        "c" + std::to_string(Options.clearance) + "-" : "";
    const auto work = Options.workCells != defaults.workCells ? "work" + std::to_string(Options.workCells) + "-" : "";
    const auto final = !d.profile && (d.sectors != defaults.detail.sectors || d.vertices != defaults.detail.vertices ||
        d.lines != defaults.detail.lines) ? "final" + std::to_string(d.sectors) + "-" +
        std::to_string(d.vertices) + "-" + std::to_string(d.lines) + "-" : "";
    const auto path = folder / (prefix + vertical + flatClearance + detail + work + final +
        descriptor.name + "-" + std::to_string(descriptor.seed) + ".wad");
    ExportArtifact(path,bytes);
    Printf("BlooM procedural: exported %s\n", path.generic_string().c_str());
}

void ResolveMapResources(const Map& map, const MapDescriptor& descriptor)
{
    std::set<std::string> walls, flats;
    walls.insert(descriptor.sky.empty() ? Profile.palette.sky : descriptor.sky);
    for (const auto& sector : map.sectors)
    {
        flats.insert(sector.floorTexture);
        flats.insert(sector.ceilingTexture);
    }
    for (const auto& side : map.sides)
    {
        walls.insert(side.middle);
        walls.insert(side.upper);
        walls.insert(side.lower);
    }
    for (const auto& [names,type] : {std::pair{&walls,ETextureType::Wall},std::pair{&flats,ETextureType::Flat}})
        for (const auto& name : *names)
            if (!name.empty() && name != "-" && !TexMan.CheckForTexture(name.c_str(),type).isValid())
                throw std::runtime_error("Missing loaded map material " + name);
    for (size_t i = 1; i < map.things.size(); ++i)
    {
        const int type = map.things[i].type;
        if (map.things[i].population)
        {
            const auto* entry = DoomEdMap.CheckKey(type);
            if (!entry || !entry->Type || entry->NoSkillFlags)
                throw std::runtime_error("Missing or incompatible loaded population binding "+std::to_string(type));
            const auto* defaults = GetDefaultByType(entry->Type->GetReplacement(nullptr,false));
            const auto enemy = std::find_if(Catalog.enemies.begin(),Catalog.enemies.end(),[&](const auto& model) {
                return model.type == type;
            });
            if (type != Catalog.patrolPoint &&
                (enemy != Catalog.enemies.end() ?
                    !(defaults->flags3 & MF3_ISMONSTER) || defaults->radius > enemy->radius || defaults->Height > enemy->height :
                    !(defaults->flags & MF_SPECIAL) || (defaults->flags & MF_SOLID)))
                throw std::runtime_error("Loaded actor exceeds its procedural contract "+std::to_string(type));
            continue;
        }
        const auto binding = std::find_if(map.keys.begin(),map.keys.end(),[&](const auto& key) { return key.thing == type; });
        if (!DoomEdMap.CheckKey(type) || binding == map.keys.end() || !P_IsLockDefined(binding->lock))
            throw std::runtime_error("Missing loaded key binding "+std::to_string(type));
    }
    if (descriptor.destination != MapProvider::Second && !P_CheckMapData(descriptor.destination.c_str()))
        throw std::runtime_error("Missing procedural destination " + descriptor.destination);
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
    auto i32 = [](const uint8_t* p) { return int32_t(uint32_t(p[0]) | uint32_t(p[1]) << 8 | uint32_t(p[2]) << 16 | uint32_t(p[3]) << 24); };
    auto i16 = [](const uint8_t* p) { return int16_t(uint16_t(p[0]) | uint16_t(p[1]) << 8); };
    auto name8 = [](const uint8_t* p) {
        std::string s;
        for (int k = 0; k < 8 && p[k]; ++k) s += char(toupper(p[k]));
        return s;
    };
    if (pnamesSize < 4) return out;
    const int32_t patchCount = i32(pn);
    if (patchCount < 0 || size_t(patchCount) * 8 + 4 > pnamesSize) return out;
    for (const char* lumpName : {"TEXTURE1", "TEXTURE2"})
    {
        const int lump = fileSystem.CheckNumForName(lumpName);
        if (lump < 0) continue;
        const auto texdir = fileSystem.ReadFile(lump);
        const uint8_t* d = texdir.bytes();
        const size_t size = texdir.size();
        if (size < 4) continue;
        const int32_t count = i32(d);
        if (count < 0 || size_t(count) * 4 + 4 > size) continue;
        for (int32_t i = 0; i < count; ++i)
        {
            const int32_t at = i32(d + 4 + size_t(i) * 4);
            // maptexture_t: name[8], masked, width, height, columndirectory,
            // patchcount, then mappatch_t entries (originx, originy, patch, ...)
            if (at < 0 || size_t(at) + 22 + 10 > size) continue;
            const uint8_t* tex = d + at;
            if (i16(tex + 20) != 1 || i16(tex + 22) != 0 || i16(tex + 24) != 0) continue;
            const int16_t patch = i16(tex + 26);
            if (patch < 0 || patch >= patchCount) continue;
            out.emplace(name8(pn + 4 + size_t(patch) * 8), name8(tex));
        }
    }
    return out;
}

// The patches and flats that Obsidian v20 writes into its WAD (logos of
// DOOM.make_cool_gfx). A flat becomes a flat texture of that name (a
// ZDoom-family port also accepts it on walls, as v20 maps use O_BLACK);
// a patch replaces each wall texture that the loaded TEXTUREx lumps make
// of that single patch, as the patch lump of the v20 WAD does.
void RegisterV20Graphics(const std::vector<GeneratedGraphic>& graphics)
{
    std::multimap<std::string, std::string> walls;
    bool wallsRead = false;
    int replaced = 0, added = 0;
    for (const auto& g : graphics)
    {
        const bool flat = g.section == 'F';
        std::vector<uint8_t> copy = g.data;
        const int lump = fileSystem.AddFromBuffer((g.name + ".lmp").c_str(), reinterpret_cast<char*>(copy.data()), int(copy.size()), -1, 0);
        auto make = [&](ETextureType type) -> FGameTexture* {
            auto image = FImageSource::GetImage(lump, flat);
            return image ? MakeGameTexture(CreateImageTexture(image), g.name.c_str(), type) : nullptr;
        };
        if (flat)
        {
            const auto existing = TexMan.CheckForTexture(g.name.c_str(), ETextureType::Flat);
            auto texture = make(ETextureType::Flat);
            if (!texture) continue;
            if (existing.isValid() && TexMan.GetGameTexture(existing)->GetUseType() == ETextureType::Flat)
            {
                TexMan.ReplaceTexture(existing, texture, true);
                ++replaced;
            }
            else
            {
                TexMan.AddGameTexture(texture);
                ++added;
            }
            continue;
        }
        if (!wallsRead)
        {
            walls = SinglePatchTextures();
            wallsRead = true;
        }
        std::string key = g.name;
        for (auto& ch : key) ch = char(toupper(static_cast<unsigned char>(ch)));
        const auto range = walls.equal_range(key);
        for (auto it = range.first; it != range.second; ++it)
        {
            const auto id = TexMan.CheckForTexture(it->second.c_str(), ETextureType::Wall);
            if (!id.isValid()) continue;
            auto texture = make(ETextureType::Wall);
            if (!texture) continue;
            TexMan.ReplaceTexture(id, texture, true);
            ++replaced;
        }
    }
    if (!graphics.empty())
        Printf("BlooM Obsidian v20: %zu generated graphics, %d textures replaced, %d added.\n", graphics.size(), replaced, added);
}

void Publish(const RoomProfile& profile, uint64_t seed)
{
    // Scope the check to publication, excluding normal level initialization and gameplay.
    const auto before = SimulationRngState();
    // Commit only after verification and optional export succeed.
    auto candidate = Provider;
    LevelStats stats{};
    const auto start = std::chrono::steady_clock::now();
    std::vector<uint8_t> sky;
    std::vector<GeneratedGraphic> graphics;
    const std::string skyName = std::string("BLMSKY") + (profile.mapName == MapProvider::First ? "1" : "2");
    const auto bytes = Layout == RoomLayout::ObsidianV20 ? candidate.PrepareV20(profile, seed, V20Settings, &stats, skyName, &sky, &graphics) :
        candidate.Prepare(profile, seed, Layout, Options, &stats, ResolveMapResources,Director,Quest,Catalog,Combat);
    const auto ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count();
    if (before != SimulationRngState())
        throw std::logic_error("Generation changed the simulation RNG state.");
    if (Export) ExportWad(*candidate.Describe(profile.mapName),*bytes);
    Provider = std::move(candidate);
    if (!sky.empty())
    {
        // the generated sky of the Obsidian v20 level, in memory, as a texture of its own
        const int lump = fileSystem.AddFromBuffer((skyName + ".lmp").c_str(), reinterpret_cast<char*>(sky.data()), int(sky.size()), -1, 0);
        // a buffer lump has no short name, so the texture is reached through an alias
        const auto created = TexMan.CreateTexture(lump, ETextureType::Override);
        if (created.isValid()) TexMan.AddAlias(skyName.c_str(), created);
        const auto found = TexMan.GetTextureID(skyName.c_str(), ETextureType::Wall, FTextureManager::TEXMAN_Overridable | FTextureManager::TEXMAN_ReturnFirst);
        if (!created.isValid() || found != created)
            Printf("BlooM Obsidian v20: the generated sky %s could not be registered; using the default sky.\n", skyName.c_str());
    }
    // one set of logos per session: the first level's, as one v20 run writes one set
    if (!graphics.empty() && !V20GraphicsRegistered)
    {
        RegisterV20Graphics(graphics);
        V20GraphicsRegistered = true;
    }
    Printf("BlooM procedural: published %s in memory, seed %s, %zu bytes; simulation RNG unchanged.\n",
        profile.mapName.c_str(), std::to_string(seed).c_str(), bytes->size());
    if (Layout == RoomLayout::RootGrammar) Printf("BlooM procedural: native ROOT_L1 grammar.\n");
    if (Layout == RoomLayout::ObsidianV20)
        Printf("BlooM Obsidian v20: \"%s\", %d sectors, %d linedefs, %d vertexes, %.2f ms.\n",
            Provider.Describe(profile.mapName)->title.c_str(), stats.sectors, stats.lines, stats.vertices, ms);
    if (Layout == RoomLayout::Architectural) Printf("BlooM procedural: native architectural grammar.\n");
    if (Layout == RoomLayout::Director)
        Printf("BlooM Director: detour %d, shortcut %d, score %d, valid candidates %d, sightlines %d. View: %d %d. Objective: %d %d\n",
            stats.design.detour,stats.design.shortcut,stats.design.score,stats.design.candidates,
            stats.design.sightlines,stats.design.view.x,stats.design.view.y,stats.design.objective.x,stats.design.objective.y);
    if (Layout == RoomLayout::Quest || Layout == RoomLayout::Combat || Layout == RoomLayout::Obsidian)
    {
        const auto& q = stats.quest;
        Printf("BlooM Quest: main %d, optional %d, decisions %d, visible %d, shortcut savings %d, reused %d, secrets %d; "
            "%d valid / %d rejected; structure %s.\n",q.mainDistance,q.optionalDistance,q.decisions,q.visible,q.savings,q.reused,
            q.secrets,q.candidates,q.rejected,std::to_string(q.structure).c_str());
        if (!q.rejection.empty()) Printf("BlooM Quest: last rejection: %s\n",q.rejection.c_str());
    }
    if (Layout == RoomLayout::Obsidian)
        Printf("BlooM Obsidian Native: %d applied rules, %d grammar areas, %d realized area sectors, %d exterior diagonal walls, %d caverns.\n",
            stats.obsidianRules,stats.obsidianAreas,stats.obsidianSectors,stats.obsidianDiagonals,stats.obsidianCaverns);
    if (Options.obsidianGlobal)
        Printf("BlooM Obsidian Global: %d sprouts, %d rejected positions, %d room seeds.\n",
            stats.globalSprouts,stats.globalRejected,stats.globalSeeds);
    if (Layout == RoomLayout::Combat || Layout == RoomLayout::Obsidian)
    {
        const auto& c = stats.combat;
        Printf("BlooM Combat: %d encounters, %d optional, %d delayed, %d patrols, peak adjacent threat %d, rewards %d (+%d optional), "
            "threat %d/%d/%d, estimated ammo %d/%d/%d, available ammo %d/%d/%d, estimated damage %d/%d/%d; "
            "%d rejected positions, %d/%d rejected candidates, %.2f ms planning, %.2f ms population.\n",
            c.encounters,c.optional,c.delayed,c.patrols,c.peakNeighborThreat,c.rewards,c.optionalRewards,c.threat[0],c.threat[1],c.threat[2],
            c.ammoEstimate[0],c.ammoEstimate[1],c.ammoEstimate[2],c.ammoGranted[0],c.ammoGranted[1],c.ammoGranted[2],
            c.healthEstimate[0],c.healthEstimate[1],c.healthEstimate[2],
            c.rejectedPositions,c.rejectedCandidates,c.candidates,c.planMs,c.populateMs);
        auto list = [](const auto& values) {
            std::string result;
            for (int value : values) { if (!result.empty()) result += '/'; result += std::to_string(value); }
            return result;
        };
        Printf("BlooM Combat: families %s, roles %s, intensity %s.\n",
            list(c.families).c_str(),list(c.roles).c_str(),list(c.intensityCurve).c_str());
        for (auto [type,count] : c.enemies) Printf("BlooM Combat enemy %d: %d.\n",type,count);
        for (auto [type,count] : c.supplies) Printf("BlooM Combat supply %d: %d.\n",type,count);
        if (!c.rejection.empty()) Printf("BlooM Combat: last rejection: %s\n",c.rejection.c_str());
    }
    if (Layout == RoomLayout::Multisector || Layout == RoomLayout::Director || Layout == RoomLayout::Quest || Layout == RoomLayout::Combat ||
        Layout == RoomLayout::Obsidian)
    {
        Printf("BlooM procedural: %d rooms, %d connections, %d sectors, %d linedefs, %d bends, %d direct, %d attempts, %.2f ms. Exit approach: %d %d\n",
            stats.rooms, stats.connections, stats.sectors, stats.lines, stats.bends, stats.direct, stats.attempts,
            ms, stats.exitApproach.x, stats.exitApproach.y);
        if (Options.verticality || Options.detail.profile)
            Printf("BlooM procedural: %d stair routes, %d lifts, vertices %d -> %d, linedefs %d -> %d.\n",
                stats.stairs, stats.lifts, stats.originalVertices, stats.vertices, stats.originalLines, stats.lines);
        if (Options.detail.profile)
        {
            const auto& n = stats.detailCounts;
            Printf("BlooM procedural detail: %d columns, %d pilasters, %d niches, %d frames, %d windows, "
                "%d beams, %d stepped ceilings, %d platforms, %d moldings, %d alcoves, %d courtyards, %d exterior platforms.\n",
                n[0],n[1],n[2],n[3],n[4],n[5],n[6],n[7],n[8],n[9],n[10],n[11]);
        }
    }
}
}

bool Enabled() { return Active; }
const char* StartupMap() { return MapProvider::First; }
WadHandle FindPreparedMap(const char* name) { return Active ? Provider.Find(name) : nullptr; }

void ResetSession()
{
    Active = false;
    Provider.Reset();
}

std::vector<std::string> SessionResourceFiles()
{
    std::vector<std::string> files;
    if (!Args->CheckParm(FArg_procedural) || !Args->CheckParm(FArg_obsidian_v20)) return files;
    const char* res = Args->CheckValue(FArg_obsidianres);
    const std::filesystem::path data = std::filesystem::path(res ? res : "obsidian") / "games" / "doom" / "data";
    // games/doom/resources.lua DOOM.all_done (Doom II): gui.wad_merge_sections
    for (const char* name : {"doom_falls.wad", "lift_flat.wad", "metal_step.wad", "vine_dude.wad", "logos.wad", "invisible_wall.wad"})
    {
        const auto path = data / name;
        if (std::filesystem::is_regular_file(path)) files.push_back(path.generic_string());
        else Printf("BlooM Obsidian v20: missing resource %s\n", path.generic_string().c_str());
    }
    return files;
}

bool PrepareSession(const char* iwadAutoname)
{
    ResetSession();
    if (!Args->CheckParm(FArg_procedural)) return false;
    try
    {
        if (std::string_view(iwadAutoname).find("doom.id.doom2") != 0)
            throw std::runtime_error("The prototype profile requires a Doom II IWAD.");
        for (int i = 1; i < Args->NumArgs(); ++i)
        {
            const FString arg = Args->GetArg(i);
            for (const char* conflict : {"-host", "-join", "-net", "-deathmatch", "-altdeath", "-deathmatch3",
                "-coop", "-record", "-playdemo", "-timedemo", "-loadgame", "-warp", "+map", "-episode", "-bots"})
                if (arg.CompareNoCase(conflict) == 0)
                    throw std::runtime_error(std::string("-procedural cannot be combined with ") + conflict);
        }
        const char* value = Args->CheckValue(FArg_seed);
        if (Args->CheckParm(FArg_seed) && !value) throw std::runtime_error("-seed requires a value.");
        Recipe.seed = ParseSeed(value ? value : "12345");
        Export = Args->CheckParm(FArg_procexport) != 0;
        const bool rootGrammar = Args->CheckParm(FArg_procgrammar) != 0;
        const bool architecture = Args->CheckParm(FArg_procshapes) != 0;
        const bool multisector = Args->CheckParm(FArg_proclevel) != 0;
        const bool obsidian = Args->CheckParm(FArg_obsidian_native) != 0;
        const bool obsidianV20 = Args->CheckParm(FArg_obsidian_v20) != 0;
        const bool combat = Args->CheckParm(FArg_proccombat) != 0 || obsidian;
        const bool quest = Args->CheckParm(FArg_procprogression) != 0 || combat;
        const bool directed = Args->CheckParm(FArg_procdirector) != 0;
        if (int(rootGrammar) + int(architecture) + int(multisector) + int(directed) + int(obsidian) + int(obsidianV20) + int(Args->CheckParm(FArg_proccombat) != 0) +
            int(Args->CheckParm(FArg_procprogression) != 0) > 1)
            throw std::runtime_error("Choose one procedural layout.");
        Layout = obsidian ? RoomLayout::Obsidian : combat ? RoomLayout::Combat : quest ? RoomLayout::Quest : directed ? RoomLayout::Director : multisector ? RoomLayout::Multisector : architecture ? RoomLayout::Architectural :
            rootGrammar ? RoomLayout::RootGrammar : RoomLayout::Rectangle;
        Options = {};
        V20Settings = {};
        if (obsidianV20)
        {
            Layout = RoomLayout::ObsidianV20;
            const char* res = Args->CheckValue(FArg_obsidianres);
            V20Settings.resources = res ? res : "obsidian";
            if (!std::filesystem::is_directory(std::filesystem::path(V20Settings.resources) / "games" / "doom" / "fabs"))
                throw std::runtime_error("-obsidian-v20 needs the Obsidian v20 resources (games/doom/fabs) in " + V20Settings.resources);
            auto readPairs = [](const char* value, const char* option, std::vector<std::pair<std::string, std::string>>& out)
            {
                if (!value) return;
                std::string_view text(value);
                while (!text.empty())
                {
                    const auto end = text.find(';');
                    const auto item = text.substr(0, end);
                    const auto eq = item.find('=');
                    if (eq == std::string_view::npos || eq == 0) throw std::runtime_error(std::string(option) + " expects name=value pairs.");
                    out.emplace_back(std::string(item.substr(0, eq)), std::string(item.substr(eq + 1)));
                    if (end == std::string_view::npos) break;
                    text.remove_prefix(end + 1);
                }
            };
            readPairs(Args->CheckValue(FArg_obsidianconfig), "-obsidianconfig", V20Settings.config);
            readPairs(Args->CheckValue(FArg_obsidianparam), "-obsidianparam", V20Settings.param);
        }
        if (Args->CheckParm(FArg_procglobalgrower) && !obsidian)
            throw std::runtime_error("-procglobalgrower requires -obsidian-native.");
        Options.obsidianGlobal = obsidian && Args->CheckParm(FArg_procglobalgrower);
        Director = {};
        Quest = {};
        Combat = {};
        Catalog = {};
        if (combat)
        {
            Combat.intensity = ReadOption(FArg_proccombatprofile,"-proccombatprofile",Combat.intensity,2);
            if (Args->CheckParm(FArg_procpopseed))
            {
                const auto* value = Args->CheckValue(FArg_procpopseed);
                if (!value) throw std::runtime_error("-procpopseed requires a value.");
                Combat.populationSeed = ParseSeed(value);
            }
            Catalog = DoomCombatCatalog();
        }
        if (directed || quest)
        {
            Options.recipeVersion = 2;
            Options.verticality = 1;
            Options.detail.profile = 1;
            ReadWeights(FArg_procpatterns,Director.weights);
            ReadWeights(FArg_procpreferences,Director.preferences);
            Director.extraLinkChance = ReadOption(FArg_procdesignlinks,"-procdesignlinks",Director.extraLinkChance,100);
            Director.candidates = ReadOption(FArg_procdesigncandidates,"-procdesigncandidates",Director.candidates,8);
        }
        if (quest)
        {
            Quest.objectives = ReadOption(FArg_procobjectives,"-procobjectives",Quest.objectives,6);
            Quest.keys = ReadOption(FArg_prockeys,"-prockeys",Quest.keys,3);
            Quest.secrets = ReadOption(FArg_procsecrets,"-procsecrets",Quest.secrets,3);
            Quest.dependencies = ReadOption(FArg_procdependencies,"-procdependencies",Quest.dependencies,100);
            Quest.reuse = ReadOption(FArg_procreuse,"-procreuse",Quest.reuse,100);
            Quest.shortcuts = ReadOption(FArg_procshortcuts,"-procshortcuts",Quest.shortcuts,100);
            Quest.optional = ReadOption(FArg_procoptional,"-procoptional",Quest.optional,100);
            Quest.nonlinear = ReadOption(FArg_procnonlinear,"-procnonlinear",Quest.nonlinear,100);
            Quest.foreshadow = ReadOption(FArg_procforeshadow,"-procforeshadow",Quest.foreshadow,100);
        }
        if (multisector || directed || quest)
        {
            Options.rooms = ReadOption(FArg_procrooms, "-procrooms", Options.rooms, 20);
            Options.roomSize = ReadOption(FArg_procroomsize, "-procroomsize", Options.roomSize, 3);
            Options.corridorWidth = ReadOption(FArg_procwidth, "-procwidth", Options.corridorWidth, 3);
            Options.separation = ReadOption(FArg_procspacing, "-procspacing", Options.separation, 16);
            Options.branchChance = ReadOption(FArg_procbranches, "-procbranches", Options.branchChance, 100);
            Options.loopChance = ReadOption(FArg_procloops, "-procloops", Options.loopChance, 100);
            Options.verticality = ReadOption(FArg_procvertical, "-procvertical", Options.verticality, 2);
            Options.maxRise = ReadOption(FArg_procrise, "-procrise", Options.maxRise, 96);
            Options.clearance = ReadOption(FArg_procclearance, "-procclearance", Options.clearance, 192);
            Options.stairWeight = ReadOption(FArg_procstairs, "-procstairs", Options.stairWeight, 100);
            Options.liftWeight = ReadOption(FArg_proclifts, "-proclifts", Options.liftWeight, 100);
            Options.stepHeight = ReadOption(FArg_procstep, "-procstep", Options.stepHeight, 24);
            Options.treadCells = ReadOption(FArg_proctread, "-proctread", Options.treadCells, 2);
            Options.liftCells = ReadOption(FArg_procliftdepth, "-procliftdepth", Options.liftCells, 2);
            auto& d = Options.detail;
            d.profile = ReadOption(FArg_procdetail, "-procdetail", d.profile, 3);
            d.frequency = ReadOption(FArg_procdetailfreq, "-procdetailfreq", d.frequency, 100);
            d.lighting = ReadOption(FArg_procdetaillight, "-procdetaillight", d.lighting, 100);
            d.outdoors = ReadOption(FArg_procoutdoors, "-procoutdoors", d.outdoors, 100);
            d.density = ReadOption(FArg_procdensity, "-procdensity", d.density, 100);
            d.sectors = ReadOption(FArg_procsectorbudget, "-procsectorbudget", d.sectors, GeometryLimits::sectors);
            d.vertices = ReadOption(FArg_procvertexbudget, "-procvertexbudget", d.vertices, GeometryLimits::vertices);
            d.lines = ReadOption(FArg_proclinebudget, "-proclinebudget", d.lines, GeometryLimits::lines);
            Options.recipeVersion = ReadOption(FArg_procrecipe, "-procrecipe", Options.recipeVersion, 2);
            Options.workCells = ReadOption(FArg_procworkcells, "-procworkcells", Options.workCells, 100000);
            if ((directed || quest) && Options.recipeVersion != 2)
                throw std::runtime_error("The Director uses procedural recipe v2.");
            ValidateLevelOptions(Options);
            if (quest) ValidateQuestOptions(Options,Quest);
        }
        else if (Args->CheckParm(FArg_procdetail))
            throw std::runtime_error("-procdetail requires -proclevel or -procdirector.");
        for (const auto* name : {MapProvider::First, MapProvider::Second})
        {
            const auto path = std::string("maps/") + name;
            if (fileSystem.CheckNumForName(name) >= 0 ||
                fileSystem.CheckNumForFullName((path + ".wad").c_str()) >= 0 ||
                fileSystem.CheckNumForFullName((path + ".map").c_str()) >= 0 ||
                FindLevelInfo(name, false))
                throw std::runtime_error(std::string("Map identity already used by loaded content: ") + name);
        }
        if (!P_CheckMapData(FinalMap)) throw std::runtime_error("Missing exit destination MAP02.");
        // The regular playloop loads LOCKDEFS after procedural startup publication.
        if (quest && Quest.keys) P_InitKeyMessages();
        Recipe.version = RecipeVersion(Options);
        Publish(Profile, Recipe.MapSeed(0));
        Active = true;
        return true;
    }
    catch (const std::exception& error)
    {
        ResetSession();
        I_FatalError("BlooM procedural: %s", error.what());
    }
    return false;
}

const MapDescriptor* PreparedDescriptor(const char* name)
{
    return Active ? Provider.Describe(name) : nullptr;
}

bool PrepareTransition(const char* from, const char* to)
{
    if (!Active || stricmp(from, MapProvider::First) || stricmp(to, MapProvider::Second)) return true;
    if (Provider.Find(to)) return true;
    try
    {
        auto profile = Profile;
        profile.mapName = MapProvider::Second;
        profile.nextMap = FinalMap;
        Publish(profile, Recipe.MapSeed(1));
        return true;
    }
    catch (const std::exception& error)
    {
        Printf("BlooM procedural: cannot prepare destination: %s\n", error.what());
        return false;
    }
}

bool RejectUnsupported(const char* operation)
{
    if (!Active) return false;
    Printf("BlooM procedural: %s disabled for this experimental session.\n", operation);
    return true;
}
}
