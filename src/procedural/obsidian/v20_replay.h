// SPDX-License-Identifier: GPL-3.0-or-later
// Stage-by-stage verification of the v20 port against a recorded v20 run:
// entry state, pairs() order log, exit state and RNG samples of one execution
// (src/procedural/tests/export_obsidian_v20_data.ps1 -StopAfter).
#pragma once

#include "v20_util.h"

#include <deque>
#include <map>
#include <memory>
#include <string>
#include <vector>

namespace BloomProc::Obsidian::V20
{
// Steps of xoshiro256+ after reseeding with the dump's seed that precede its
// three gui.random_int() samples.
uint64_t LocateSamples(const Store& dump);
std::vector<double> Samples(const Store& dump);
uint64_t DumpSeed(const Store& dump);
// Globals of a data dump (roots and scalars) with a fresh stream from seed.
std::unique_ptr<Context> ContextFromData(const Store& data, uint64_t seed);

// Builds a context whose globals are the dump roots (plus LEVEL and SEEDS) and
// scalars, with the RNG positioned right after the dump's samples.
std::unique_ptr<Context> ContextFromDump(const Store& entry);

class ReplayOrder : public OrderProvider
{
public:
	ReplayOrder(std::string_view log, const Store& entry);
	Entries Pairs(std::string_view site, const Table& table) override;
	void Skip(std::string_view site) override;
	// Recorded calls not consumed by the port, per site.
	std::map<std::string, size_t> Unconsumed() const;
	size_t Consumed() const { return consumed; }

private:
	Value Resolve(const std::string& token, const Table& table) const;
	// Interned key sequences and, per site, run-length encoded calls.
	struct Run { size_t sequence, count; };
	std::vector<std::vector<std::string>> sequences;
	std::map<std::string, std::deque<Run>, std::less<>> calls;
	const Store& entry;
	size_t consumed = 0;
};

// Differences between the context state and an exit dump, matching table
// identity from the roots. Empty when equal.
std::vector<std::string> CompareWithDump(const Context& c, const Store& exit, size_t limit = 20);
}
