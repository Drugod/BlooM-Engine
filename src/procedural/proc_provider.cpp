// SPDX-License-Identifier: GPL-3.0-or-later
#include "proc_provider.h"
#include "proc_grammar.h"
#include "proc_shapes.h"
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

WadHandle MapProvider::Prepare(const RoomProfile& profile, uint64_t seed, RoomLayout layout)
{
    const auto slot = Slot(profile.mapName);
    if (slot >= maps.size() || maps[slot])
        throw std::logic_error("Invalid or already published procedural map identity.");
    Map map;
    switch (layout)
    {
    case RoomLayout::Rectangle: map = GenerateRoom(profile, seed); break;
    case RoomLayout::RootGrammar: map = GenerateGrammarRoom(profile, seed); break;
    case RoomLayout::Architectural: map = GenerateArchitecturalRoom(profile, seed).map; break;
    }
    auto bytes = std::make_shared<const WadBytes>(WriteWAD(map, profile, seed));
    maps[slot] = bytes;
    return bytes;
}

WadHandle MapProvider::Find(std::string_view name) const
{
    const auto slot = Slot(name);
    return slot < maps.size() ? maps[slot] : nullptr;
}
}
