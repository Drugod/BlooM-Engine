// SPDX-License-Identifier: GPL-3.0-or-later
// Ported from Obsidian v20 csg_bsp.cc HandleOverlaps, TestOverlap and
// ClockwiseSnags. Copyright (C) 2021-2022 The OBSIDIAN Team and
// Copyright (C) 2006-2017 Andrew Apted. Upstream GPL-2.0-or-later.
#include "brush.h"

#include <algorithm>
#include <cmath>
#include <deque>
#include <iterator>
#include <numbers>
#include <stdexcept>

namespace BloomProc::Obsidian
{
namespace
{
constexpr double SnagEpsilon = 0.001;

struct TaggedSnag
{
	Snag snag;
	std::size_t region;
	std::optional<std::size_t> partner;
	double first = 0, last = 0;
	bool deleted = false;

	void Project(const Partition& partition)
	{
		first = std::round(partition.Along(snag.start) / SnagEpsilon);
		last = std::round(partition.Along(snag.end) / SnagEpsilon);
	}
};

double Angle(Point2 origin, Point2 end)
{
	const double x = end.x - origin.x, y = end.y - origin.y;
	if (std::abs(x) < 0.0001) return y > 0 ? 90 : 270;
	if (std::abs(y) < 0.0001) return x > 0 ? 0 : 180;
	const auto degrees = std::atan2(y, x) * 180 / std::numbers::pi;
	return degrees < 0 ? degrees + 360 : degrees;
}
}

void ResolvePartitionOverlaps(CsgPartitionTree& tree)
{
	std::deque<TaggedSnag> snags;
	std::vector<std::vector<std::size_t>> groups(tree.partitions.size());
	std::vector<std::vector<std::size_t>> byRegion(tree.leaves.size());
	for (std::size_t regionId = 0; regionId < tree.leaves.size(); ++regionId)
		for (auto& edge : tree.leaves[regionId].snags)
		{
			const auto id = snags.size();
			byRegion[regionId].push_back(id);
			snags.push_back({edge, regionId});
			if (edge.partition)
			{
				groups.at(*edge.partition).push_back(id);
				snags.back().Project(tree.partitions[*edge.partition]);
			}
		}

	auto disconnect = [&](std::size_t index) {
		auto& edge = snags[index];
		if (edge.partner && snags[*edge.partner].partner == index)
			snags[*edge.partner].partner.reset();
		edge.partner.reset();
	};
	for (std::size_t partition = 0; partition < groups.size(); ++partition)
	{
		auto& group = groups[partition];
		auto cut = [&](std::size_t index, Point2 at) {
			disconnect(index);
			auto& edge = snags[index];
			auto remainder = edge;
			edge.snag.end = remainder.snag.start = at;
			edge.Project(tree.partitions[partition]);
			remainder.Project(tree.partitions[partition]);
			group.push_back(snags.size());
			byRegion[edge.region].push_back(snags.size());
			snags.push_back(std::move(remainder));
		};
		auto test = [&](std::size_t i, std::size_t j) {
			auto& a = snags[i];
			auto& b = snags[j];
			if (a.deleted || b.deleted) return false;
			const auto [aMin, aMax] = std::minmax(a.first, a.last);
			const auto [bMin, bMax] = std::minmax(b.first, b.last);
			if (aMin >= bMax || aMax <= bMin) return false;
			if (b.first > aMin && b.first < aMax) cut(i, b.snag.start);
			else if (b.last > aMin && b.last < aMax) cut(i, b.snag.end);
			else if (a.first > bMin && a.first < bMax) cut(j, a.snag.start);
			else if (a.last > bMin && a.last < bMax) cut(j, a.snag.end);
			else if (a.first == b.first)
			{
				a.snag.sources.insert(a.snag.sources.end(),
					std::make_move_iterator(b.snag.sources.begin()), std::make_move_iterator(b.snag.sources.end()));
				disconnect(j);
				b.deleted = true;
				auto& original = byRegion[b.region];
				const auto where = std::find(original.begin(), original.end(), j);
				*where = original.back();
				original.pop_back();
			}
			else
			{
				disconnect(i);
				disconnect(j);
				a.partner = j;
				b.partner = i;
				return false;
			}
			return true;
		};
		bool changed;
		do
		{
			changed = false;
			for (std::size_t i = 0; i < group.size(); ++i)
				for (std::size_t j = i + 1; j < group.size(); ++j)
					changed |= test(group[i], group[j]);
		}
		while (changed);
	}

	// Match the angular pass without putting an epsilon comparison into std::sort.
	std::vector<SnagReference> addresses(snags.size());
	for (std::size_t regionId = 0; regionId < byRegion.size(); ++regionId)
	{
		auto& region = tree.leaves[regionId];
		auto& order = byRegion[regionId];
		region.snags.clear();
		for (const auto id : order) region.snags.push_back(snags[id].snag);
		const auto midpoint = region.Midpoint();
		auto angle = [&](std::size_t id) { return Angle(midpoint, snags[id].snag.start); };
		for (std::size_t i = 0; i + 1 < order.size();)
		{
			if (angle(order[i]) < angle(order[i + 1]) - (1.0 / 1024.0))
			{
				std::swap(order[i], order[i + 1]);
				if (i > 0) --i;
			}
			else ++i;
		}
		for (std::size_t edge = 0; edge < order.size(); ++edge) addresses[order[edge]] = {regionId, edge};
	}
	for (std::size_t regionId = 0; regionId < byRegion.size(); ++regionId)
	{
		auto& edges = tree.leaves[regionId].snags;
		const auto& order = byRegion[regionId];
		for (std::size_t i = 0; i < order.size(); ++i)
		{
			auto& edge = snags[order[i]];
			edge.snag.partner = edge.partner ? std::optional(addresses[*edge.partner]) : std::nullopt;
			edges[i] = std::move(edge.snag);
		}
	}
}
}
