// SPDX-License-Identifier: GPL-3.0-or-later
#include "proc_startup.h"
#include "proc_map.h"
#include "m_argv.h"
#include "filesystem.h"
#include "texturemanager.h"
#include "p_setup.h"
#include "i_system.h"
#include "printf.h"
#include <filesystem>
#include <fstream>
#include <iterator>
#include <stdexcept>

FARG(procedural, "Play", "Generate the experimental BlooM room (Doom II)", "",
    "Generate and load a single-player UDMF room. No BlooM mod is required.");
FARG(seed, "Play", "Seed for -procedural only (default 12345)", "12345",
    "Unsigned decimal 64-bit seed. Independent of the simulation option -rngseed.");

namespace BloomProc
{
namespace
{
const RoomProfile Profile = {512, 512, 128, "STARTAN3", "FLOOR0_1", "CEIL1_1", "SW1BRCOM", "BPR001", "MAP02"};
}
bool Enabled() { return Args->CheckParm(FArg_procedural) != 0; }
const char* StartupMap() { return Profile.mapName.c_str(); }

std::string PrepareStartup(const char* iwadAutoname)
{
    if (!Enabled()) return {};
    try
    {
        if (std::string(iwadAutoname).find("doom.id.doom2") != 0)
            throw std::runtime_error("The prototype profile requires a Doom II IWAD.");
        // These modes need dedicated lifecycle/network design; do not silently override them.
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
        const uint64_t seed = ParseSeed(value ? value : "12345");
        const auto bytes = WriteWAD(GenerateRoom(Profile, seed), Profile, seed);
        const std::filesystem::path folder = "build-procedural-generated";
        std::filesystem::create_directories(folder);
        const auto path = folder / ("room-v1-" + std::to_string(seed) + ".wad");
        if (std::filesystem::exists(path))
        {
            std::ifstream input(path, std::ios::binary);
            const std::vector<uint8_t> existing((std::istreambuf_iterator<char>(input)), {});
            if (!input || existing != bytes)
                throw std::runtime_error("Existing generated WAD differs; preserve it and move it aside before retrying.");
        }
        else
        {
            std::ofstream output(path, std::ios::binary);
            output.write(reinterpret_cast<const char*>(bytes.data()), std::streamsize(bytes.size()));
            output.close();
            if (!output) throw std::runtime_error("Cannot write generated WAD.");
        }
        Printf("BlooM procedural: room v1, SplitMix64 v1, seed %s, %zu bytes: %s\n",
            std::to_string(seed).c_str(), bytes.size(), path.generic_string().c_str());
        return path.generic_string();
    }
    catch (const std::exception& error)
    {
        I_FatalError("BlooM procedural: %s", error.what());
    }
    return {};
}

void ValidateLoadedResources()
{
    if (!Enabled()) return;
    for (const auto& material : {Profile.wall, Profile.exitSwitch})
        if (!TexMan.CheckForTexture(material.c_str(), ETextureType::Wall).isValid())
            I_FatalError("BlooM procedural: missing wall texture %s", material.c_str());
    for (const auto& material : {Profile.floor, Profile.ceiling})
        if (!TexMan.CheckForTexture(material.c_str(), ETextureType::Flat).isValid())
            I_FatalError("BlooM procedural: missing flat %s", material.c_str());
    int cursor = 0, count = 0;
    while (fileSystem.FindLump(StartupMap(), &cursor) >= 0) ++count;
    if (count != 1 || fileSystem.CheckNumForFullName("maps/BPR001.wad") >= 0 ||
        fileSystem.CheckNumForFullName("maps/BPR001.map") >= 0)
        I_FatalError("BlooM procedural: map name BPR001 conflicts with loaded content.");
    if (!P_CheckMapData(Profile.nextMap.c_str()))
        I_FatalError("BlooM procedural: exit destination %s is missing.", Profile.nextMap.c_str());
    Printf("BlooM procedural: loaded materials and exit destination validated.\n");
}
}
