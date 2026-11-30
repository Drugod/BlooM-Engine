// SPDX-License-Identifier: GPL-3.0-or-later
// Based on fastPRNG by Michele Morrone (c) 2020 and the Obsidian v20
// sys_xoshiro wrapper by Dashodanger (2020). See docs/licenses/fastPRNG.txt.
// xoshiro256+ by David Blackman and Sebastiano Vigna, CC0-1.0.
// The selection helpers follow Obsidian scripts/util.lua. Copyright (C)
// 2006-2017 Andrew Apted, GPL-2.0-or-later, used under the GPLv3 option.
#include "v20_random.h"

#include <algorithm>
#include <bit>
#include <cmath>
#include <limits>
#include <stdexcept>

namespace BloomProc::Obsidian
{
namespace
{
uint64_t SplitMix(uint64_t value)
{
	value += 0x9e3779b97f4a7c15ULL;
	value = (value ^ (value >> 30)) * 0xbf58476d1ce4e5b9ULL;
	value = (value ^ (value >> 27)) * 0x94d049bb133111ebULL;
	return value ^ (value >> 31);
}
}

V20Random::V20Random(uint64_t seed)
{
	Reseed(seed);
}

void V20Random::Reseed(uint64_t seed)
{
	for (auto &word : state)
	{
		seed = SplitMix(seed);
		word = seed;
	}
}

uint64_t V20Random::Word()
{
	auto &[s0, s1, s2, s3] = state;
	const uint64_t result = s0 + s3;
	const uint64_t shifted = s1 << 17;
	s2 ^= s0;
	s3 ^= s1;
	s1 ^= s2;
	s0 ^= s3;
	s2 ^= shifted;
	s3 = std::rotl(s3, 45);
	return result;
}

uint64_t V20Random::Unsigned()
{
	const auto word = Word();
	return (word >> 63) ? uint64_t(0) - word : word;
}

double V20Random::Unit()
{
	return double(Word()) * 0x1p-64;
}

int V20Random::Between(int low, int high)
{
	const float fraction = float(double(float(Word())) * 0x1p-64);
	const float result = float(low) + (float(high) - float(low)) * fraction;
	return int(std::clamp(double(result), double(std::numeric_limits<int>::min()),
		double(std::numeric_limits<int>::max())));
}

// Obsidian scripts/util.lua rand.odds, range, irange and index_by_probs.
bool V20Random::Odds(double chance)
{
	return Unit() * 100 <= chance;
}

double V20Random::Range(double low, double high)
{
	return low + Unit() * (high - low);
}

int V20Random::IntRange(int low, int high)
{
	return int(std::floor(low + Unit() * (double(high) - low + 0.9999)));
}

std::size_t V20Random::WeightedIndex(std::span<const double> weights)
{
	if (weights.empty()) throw std::invalid_argument("Empty Obsidian weight table");
	double total = 0;
	for (const auto weight : weights) total += weight;
	if (total > 0)
	{
		double value = Unit() * total;
		for (std::size_t i = 0; i < weights.size(); ++i)
		{
			value -= weights[i];
			if (value <= 0) return i;
		}
	}
	return 0;
}
}
