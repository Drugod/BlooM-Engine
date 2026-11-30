// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "grammar_catalog.h"
#include "growth_state.h"

namespace BloomProc::Obsidian
{
struct StairPrefabDefinition
{
	std::string_view name, metadata;
	std::string file, map, shape, environment, theme, game, port, filter, style;
	int seedWidth, seedHeight;
	double deltaHeight, probability;
	std::optional<double> skew;
	bool fitWidth, fitDepth, teleporter;
};

struct StairPrefabState { double probability; int rank; std::optional<int> originalRank; };
struct StairPrefabMatch { std::size_t index; double weight; };
struct StairPrefabLevel
{
	std::string_view environment, theme;
	std::span<const V20Style> styles;
	bool matchTheme, teleporters;
};

std::span<const StairPrefabDefinition> DoomBoomStairDefinitions();
std::vector<StairPrefabMatch> MatchStairPrefabs(std::span<const StairPrefabDefinition> definitions,
	std::span<const StairPrefabState> state, const StairPrefabRequest& request, const StairPrefabLevel& level);
StairPrefabChoice ChooseStairPrefab(std::span<const StairPrefabDefinition> definitions,
	std::span<StairPrefabState> state, const StairPrefabRequest& request, const StairPrefabLevel& level,
	std::span<const std::string_view> matchOrder, V20Random& random);
}
