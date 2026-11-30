// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>

namespace BloomProc
{
// SplitMix64 v1. Unsigned overflow is intentional.
inline uint64_t NextProceduralRandom(uint64_t& state)
{
    uint64_t z = (state += UINT64_C(0x9e3779b97f4a7c15));
    z = (z ^ (z >> 30)) * UINT64_C(0xbf58476d1ce4e5b9);
    z = (z ^ (z >> 27)) * UINT64_C(0x94d049bb133111eb);
    return z ^ (z >> 31);
}

// Explicit numeric domains are part of recipe v2. Keep their values stable.
enum class RandomStage : uint64_t
{
    Map = 1, Planning = 2, Grammar = 3, Placement = 4, Routing = 5,
    Verticality = 6, Detail = 7, Materials = 8, Lighting = 9, Attempt = 10,
    Population = 11, Economy = 12
};
inline uint64_t StageSeed(uint64_t seed, RandomStage stage, uint64_t id = 0)
{
    uint64_t key = static_cast<uint64_t>(stage);
    key = NextProceduralRandom(key) ^ seed;
    id = NextProceduralRandom(id) ^ key;
    return NextProceduralRandom(id);
}
}
