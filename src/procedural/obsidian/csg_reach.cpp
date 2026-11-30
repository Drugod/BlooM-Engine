// SPDX-License-Identifier: GPL-3.0-or-later
// Ported from Obsidian v20 csg_bsp.cc CSG_DiscoverGaps. Copyright (C)
// 2021-2022 The OBSIDIAN Team and 2006-2017 Andrew Apted.
// Upstream GPL-2.0-or-later, used under the GPLv3 option.
#include "brush.h"

#include <algorithm>
#include <stdexcept>

namespace BloomProc::Obsidian
{
namespace
{
bool Is(const std::string_view type, const std::string_view name)
{
	if (type.size() != name.size()) return false;
	for (std::size_t i = 0; i < type.size(); ++i)
	{
		const char lower = type[i] >= 'A' && type[i] <= 'Z' ? char(type[i] + ('a' - 'A')) : type[i];
		if (lower != name[i]) return false;
	}
	return true;
}

bool Ignored(const CsgEntityHeight& entity)
{
	return entity.model || Is(entity.type, "light") || Is(entity.type, "oblige_sun") ||
		Is(entity.type, "oblige_rtlight") || Is(entity.type, "oblige_box");
}

double Middle(const Brush& brush)
{
	return ((brush.bottom ? brush.bottom->height : -32000) +
		(brush.top ? brush.top->height : 32000)) / 2;
}

bool ForcesReachability(const std::optional<BrushPlane>& plane)
{
	if (!plane) return false;
	const auto value = plane->face.fields.find("reachable");
	return value != plane->face.fields.end() && !value->second.empty();
}
}

CsgGapResult FindReachableGaps(const CsgPartitionTree& tree, std::span<const Brush> brushes,
	std::span<const CsgEntityHeight> entities)
{
	CsgGapResult result;
	result.entityGaps.resize(entities.size());
	std::vector<std::size_t> offsets;
	std::size_t count = 0;
	for (const auto& leaf : tree.leaves)
	{
		offsets.push_back(count);
		auto gaps = DiscoverRegionGaps(leaf, brushes);
		count += gaps.size();
		result.regionGaps.push_back(std::move(gaps));
	}

	std::vector<bool> reachable(count);
	std::vector<std::size_t> pending;
	std::vector<std::vector<std::size_t>> graph(count);
	auto reach = [&](std::size_t id) {
		if (reachable[id]) return;
		reachable[id] = true;
		pending.push_back(id);
	};
	auto markEntities = [&](std::size_t region, auto record) {
		const auto& gaps = result.regionGaps[region];
		for (const auto id : tree.leaves[region].entities)
		{
			if (id >= entities.size()) throw std::out_of_range("Unregistered CSG entity");
			const auto& entity = entities[id];
			if (Ignored(entity)) continue;
			for (std::size_t i = 0; i < gaps.size(); ++i)
			{
				const auto& gap = gaps[i];
				if (entity.z <= Middle(brushes[gap.floorBrush]) || entity.z >= Middle(brushes[gap.ceilingBrush]))
					continue;
				record(id, i);
				break;
			}
		}
	};
	for (std::size_t region = 0; region < tree.leaves.size(); ++region)
	{
		const auto& leaf = tree.leaves[region];
		const auto& gaps = result.regionGaps[region];
		for (std::size_t i = 0; i < gaps.size(); ++i)
			if (ForcesReachability(brushes[gaps[i].floorBrush].top) ||
				ForcesReachability(brushes[gaps[i].ceilingBrush].bottom))
				reach(offsets[region] + i);
		markEntities(region, [&](std::size_t, std::size_t gap) { reach(offsets[region] + gap); });
		for (const auto& snag : leaf.snags)
		{
			if (!snag.partner || snag.partner->region >= region) continue;
			const auto other = snag.partner->region;
			for (const auto link : LinkRegionGaps(gaps, result.regionGaps[other]))
			{
				const auto a = offsets[region] + link.front;
				const auto b = offsets[other] + link.back;
				graph[a].push_back(b);
				graph[b].push_back(a);
			}
		}
	}
	if (pending.empty()) throw std::runtime_error("CSG has no reachable gaps");
	for (std::size_t i = 0; i < pending.size(); ++i)
		for (const auto neighbor : graph[pending[i]]) reach(neighbor);

	for (std::size_t region = 0; region < tree.leaves.size(); ++region)
	{
		auto& gaps = result.regionGaps[region];
		for (std::size_t index = gaps.size(); index-- > 0;)
			if (!reachable[offsets[region] + index]) gaps.erase(gaps.begin() + index);
		AssignRegionLiquids(tree.leaves[region], brushes, gaps);
		markEntities(region, [&](std::size_t id, std::size_t gap) { result.entityGaps[id] = gap; });
	}
	return result;
}
}
