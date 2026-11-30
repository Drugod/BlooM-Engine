// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "proc_director.h"
#include "proc_combat.h"
#include <array>
#include <filesystem>
#include <functional>
#include <memory>
#include <string_view>

namespace BloomProc
{
using WadBytes = std::vector<uint8_t>;
using WadHandle = std::shared_ptr<const WadBytes>;
enum class RoomLayout { Rectangle, RootGrammar, Architectural, Multisector, Director, Quest, Combat, Obsidian };

struct LevelStats
{
    int rooms, connections, sectors, lines, attempts, bends, direct;
    Vertex exitApproach;
    int stairs, lifts, vertices, originalVertices, originalLines;
    DetailCounts detailCounts;
    DesignReport design;
    QuestReport quest;
    CombatReport combat;
    int obsidianRules = 0, obsidianAreas = 0, obsidianDiagonals = 0, obsidianSectors = 0, obsidianCaverns = 0;
    int globalSprouts = 0, globalRejected = 0, globalSeeds = 0;
};

// Owned by the main thread. Readers can retain bytes after a session reset.
class MapProvider
{
public:
    static constexpr const char* First = "BPR001";
    static constexpr const char* Second = "BPR002";

    void Reset();
    WadHandle Prepare(const RoomProfile& profile, uint64_t seed, RoomLayout layout = RoomLayout::Rectangle,
        const LevelOptions& options = {}, LevelStats* stats = nullptr,
        const std::function<void(const Map&,const MapDescriptor&)>& resolve = {}, const DirectorOptions& design = {},
        const QuestOptions& quest = {}, const CombatCatalog& catalog = {}, const CombatOptions& combat = {});
    WadHandle Find(std::string_view name) const;
    const MapDescriptor* Describe(std::string_view name) const;

private:
    static size_t Slot(std::string_view name);
    struct Entry
    {
        WadHandle bytes;
        MapDescriptor descriptor;
    };
    std::array<Entry, 2> maps;
};

void ExportArtifact(const std::filesystem::path& path, const WadBytes& bytes);
}
