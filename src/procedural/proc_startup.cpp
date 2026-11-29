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
    const std::string prefix = Layout == RoomLayout::Architectural ? "shapes-v1-" :
        Layout == RoomLayout::RootGrammar ? "root-l1-v1-" : "room-v2-";
    const auto path = folder / (prefix + profile.mapName + "-" + std::to_string(seed) + ".wad");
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
    const auto bytes = candidate.Prepare(profile, seed, Layout);
    if (before != SimulationRngState())
        throw std::logic_error("Generation changed the simulation RNG state.");
    if (Export) ExportWad(profile, seed, *bytes);
    Provider = std::move(candidate);
    Printf("BlooM procedural: published %s in memory, seed %s, %zu bytes; simulation RNG unchanged.\n",
        profile.mapName.c_str(), std::to_string(seed).c_str(), bytes->size());
    if (Layout == RoomLayout::RootGrammar) Printf("BlooM procedural: native ROOT_L1 grammar.\n");
    if (Layout == RoomLayout::Architectural) Printf("BlooM procedural: native architectural grammar.\n");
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
        if (rootGrammar && architecture) throw std::runtime_error("Choose either -procgrammar or -procshapes.");
        Layout = architecture ? RoomLayout::Architectural :
            rootGrammar ? RoomLayout::RootGrammar : RoomLayout::Rectangle;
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
