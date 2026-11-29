// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "proc_level.h"
#include <array>
#include <memory>
#include <string_view>

namespace BloomProc
{
using WadBytes = std::vector<uint8_t>;
using WadHandle = std::shared_ptr<const WadBytes>;
enum class RoomLayout { Rectangle, RootGrammar, Architectural, Multisector };

struct LevelStats
{
    int rooms, connections, sectors, lines, attempts, bends, direct;
    Vertex exitApproach;
    int stairs, lifts, vertices, originalVertices, originalLines;
    DetailCounts detailCounts;
};

// Owned by the main thread. Readers can retain bytes after a session reset.
class MapProvider
{
public:
    static constexpr const char* First = "BPR001";
    static constexpr const char* Second = "BPR002";

    void Reset();
    WadHandle Prepare(const RoomProfile& profile, uint64_t seed, RoomLayout layout = RoomLayout::Rectangle,
        const LevelOptions& options = {}, LevelStats* stats = nullptr);
    WadHandle Find(std::string_view name) const;

private:
    static size_t Slot(std::string_view name);
    std::array<WadHandle, 2> maps;
};
}
