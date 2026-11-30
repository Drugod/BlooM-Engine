// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <array>
#include <cstdint>
#include <span>
#include <utility>

namespace BloomProc::Obsidian
{
// One instance per generation context. Never shares state with FRandom.
class V20Random
{
public:
	explicit V20Random(uint64_t seed);
	void Reseed(uint64_t seed);
	uint64_t Word();
	uint64_t Unsigned();
	double Unit();
	int Between(int low, int high);
	bool Odds(double chance);
	double Range(double low, double high);
	int IntRange(int low, int high);

	// Inputs retain the caller's upstream enumeration order.
	std::size_t WeightedIndex(std::span<const double> weights);
	template<class T> void Shuffle(std::span<T> entries)
	{
		for (std::size_t i = 0; i + 1 < entries.size(); ++i)
			std::swap(entries[i], entries[IntRange(int(i), int(entries.size() - 1))]);
	}

private:
	std::array<uint64_t, 4> state;
};
}
