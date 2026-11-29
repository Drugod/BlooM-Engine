// SPDX-License-Identifier: GPL-3.0-or-later
#include "proc_startup.h"
#include "m_argv.h"
#include "filesystem.h"
#include "texturemanager.h"
#include "p_setup.h"
#include "gamedata/g_mapinfo.h"
#include "i_system.h"
#include "printf.h"
#include "m_random.h"
#include "serializer.h"
#include <chrono>
#include <filesystem>
#include <fstream>
#include <iterator>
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
FARG(procsectorbudget, "Play", "Limit detailed map sectors", "512", "Maximum 1024.");
FARG(procvertexbudget, "Play", "Limit detailed map vertices", "16000", "Maximum 32768.");
FARG(proclinebudget, "Play", "Limit detailed map linedefs", "16000", "Maximum 32768.");

namespace BloomProc
{
namespace
{
const char* FinalMap = "MAP02";
const RoomProfile Profile = {512, 512, 128, "STARTAN3", "FLOOR0_1", "CEIL1_1", "SW1BRCOM", MapProvider::First, MapProvider::Second};
MapProvider Provider;
uint64_t SessionSeed = 0;
bool Export = false;
bool Active = false;
RoomLayout Layout = RoomLayout::Rectangle;
LevelOptions Options;

int ReadOption(const FArg& option, const char* name, int fallback, int maximum)
{
    if (!Args->CheckParm(option)) return fallback;
    const char* value = Args->CheckValue(option);
    if (!value) throw std::runtime_error(std::string("Missing value for ") + name);
    const auto number = ParseSeed(value);
    if (number > unsigned(maximum)) throw std::runtime_error(std::string("Value out of range for ") + name);
    return int(number);
}

std::string SimulationRngState()
{
    FSerializer archive;
    archive.OpenWriter(false);
    FRandom::StaticWriteRNGState(archive);
    return archive.GetOutput();
}

void ExportWad(const RoomProfile& profile, uint64_t seed, const WadBytes& bytes)
{
    const std::filesystem::path folder = "build-procedural-generated";
    std::filesystem::create_directories(folder);
    const std::string prefix = Layout == RoomLayout::Multisector ?
        "level-v1-r" + std::to_string(Options.rooms) + "-s" + std::to_string(Options.roomSize) +
        "-w" + std::to_string(Options.corridorWidth) + "-d" + std::to_string(Options.separation) +
        "-b" + std::to_string(Options.branchChance) + "-l" + std::to_string(Options.loopChance) + "-" :
        Layout == RoomLayout::Architectural ? "shapes-v1-" :
        Layout == RoomLayout::RootGrammar ? "root-l1-v1-" : "room-v2-";
    const auto vertical = Layout == RoomLayout::Multisector && Options.verticality ?
        "v" + std::to_string(Options.verticality) + "-h" + std::to_string(Options.maxRise) +
        "-c" + std::to_string(Options.clearance) + "-st" + std::to_string(Options.stairWeight) +
        "-lf" + std::to_string(Options.liftWeight) + "-p" + std::to_string(Options.stepHeight) +
        "-t" + std::to_string(Options.treadCells) + "-q" + std::to_string(Options.liftCells) + "-" : "";
    const auto& d = Options.detail;
    const auto detail = d.profile ?
        "detail-v1-p" + std::to_string(d.profile) + "-f" + std::to_string(d.frequency) +
        "-i" + std::to_string(d.lighting) + "-o" + std::to_string(d.outdoors) + "-g" + std::to_string(d.density) +
        "-s" + std::to_string(d.sectors) + "-x" + std::to_string(d.vertices) + "-e" + std::to_string(d.lines) + "-" : "";
    const auto path = folder / (prefix + vertical + detail + profile.mapName + "-" + std::to_string(seed) + ".wad");
    if (std::filesystem::exists(path))
    {
        std::ifstream input(path, std::ios::binary);
        const WadBytes existing((std::istreambuf_iterator<char>(input)), {});
        if (!input || existing != bytes)
            throw std::runtime_error("Existing export differs. Move it aside before retrying.");
    }
    else
    {
        std::ofstream output(path, std::ios::binary);
        output.write(reinterpret_cast<const char*>(bytes.data()), std::streamsize(bytes.size()));
        output.close();
        if (!output) throw std::runtime_error("Cannot write generated WAD.");
    }
    Printf("BlooM procedural: exported %s\n", path.generic_string().c_str());
}

void Publish(const RoomProfile& profile, uint64_t seed)
{
    // Scope the check to publication, excluding normal level initialization and gameplay.
    const auto before = SimulationRngState();
    // Commit only after verification and optional export succeed.
    auto candidate = Provider;
    LevelStats stats{};
    const auto start = std::chrono::steady_clock::now();
    const auto bytes = candidate.Prepare(profile, seed, Layout, Options, &stats);
    const auto ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count();
    if (before != SimulationRngState())
        throw std::logic_error("Generation changed the simulation RNG state.");
    if (Export) ExportWad(profile, seed, *bytes);
    Provider = std::move(candidate);
    Printf("BlooM procedural: published %s in memory, seed %s, %zu bytes; simulation RNG unchanged.\n",
        profile.mapName.c_str(), std::to_string(seed).c_str(), bytes->size());
    if (Layout == RoomLayout::RootGrammar) Printf("BlooM procedural: native ROOT_L1 grammar.\n");
    if (Layout == RoomLayout::Architectural) Printf("BlooM procedural: native architectural grammar.\n");
    if (Layout == RoomLayout::Multisector)
    {
        Printf("BlooM procedural: %d rooms, %d connections, %d sectors, %d linedefs, %d bends, %d direct, %d attempts, %.2f ms. Exit approach: %d %d\n",
            stats.rooms, stats.connections, stats.sectors, stats.lines, stats.bends, stats.direct, stats.attempts,
            ms, stats.exitApproach.x, stats.exitApproach.y);
        if (Options.verticality || Options.detail.profile)
            Printf("BlooM procedural: %d stair routes, %d lifts, vertices %d -> %d, linedefs %d -> %d.\n",
                stats.stairs, stats.lifts, stats.originalVertices, stats.vertices, stats.originalLines, stats.lines);
        if (Options.detail.profile)
        {
            if (!TexMan.CheckForTexture(DetailSky, ETextureType::Wall).isValid())
                throw std::runtime_error("Missing detail sky texture SKY1.");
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
        SessionSeed = ParseSeed(value ? value : "12345");
        Export = Args->CheckParm(FArg_procexport) != 0;
        const bool rootGrammar = Args->CheckParm(FArg_procgrammar) != 0;
        const bool architecture = Args->CheckParm(FArg_procshapes) != 0;
        const bool multisector = Args->CheckParm(FArg_proclevel) != 0;
        if (int(rootGrammar) + int(architecture) + int(multisector) > 1)
            throw std::runtime_error("Choose one procedural layout.");
        Layout = multisector ? RoomLayout::Multisector : architecture ? RoomLayout::Architectural :
            rootGrammar ? RoomLayout::RootGrammar : RoomLayout::Rectangle;
        Options = {};
        if (multisector)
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
            d.sectors = ReadOption(FArg_procsectorbudget, "-procsectorbudget", d.sectors, 1024);
            d.vertices = ReadOption(FArg_procvertexbudget, "-procvertexbudget", d.vertices, 32768);
            d.lines = ReadOption(FArg_proclinebudget, "-proclinebudget", d.lines, 32768);
            ValidateLevelOptions(Options);
        }
        else if (Args->CheckParm(FArg_procdetail))
            throw std::runtime_error("-procdetail requires -proclevel.");
        if (Options.detail.profile)
        {
            for (const auto* material : DetailWalls)
                if (!TexMan.CheckForTexture(material, ETextureType::Wall).isValid())
                    throw std::runtime_error(std::string("Missing detail wall texture ") + material);
            for (const auto* material : DetailFlats)
                if (!TexMan.CheckForTexture(material, ETextureType::Flat).isValid())
                    throw std::runtime_error(std::string("Missing detail flat ") + material);
        }
        for (const auto& material : {Profile.wall, Profile.exitSwitch})
            if (!TexMan.CheckForTexture(material.c_str(), ETextureType::Wall).isValid())
                throw std::runtime_error("Missing wall texture " + material);
        for (const auto& material : {Profile.floor, Profile.ceiling})
            if (!TexMan.CheckForTexture(material.c_str(), ETextureType::Flat).isValid())
                throw std::runtime_error("Missing flat " + material);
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
        Publish(Profile, SessionSeed);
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

const char* PreparedDestination(const char* name)
{
    if (!FindPreparedMap(name)) return nullptr;
    return stricmp(name, MapProvider::First) == 0 ? MapProvider::Second : FinalMap;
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
        Publish(profile, SessionSeed + uint64_t{1});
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
