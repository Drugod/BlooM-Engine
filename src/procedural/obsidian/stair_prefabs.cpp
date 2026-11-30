// SPDX-License-Identifier: GPL-3.0-or-later
// Adapted from Obsidian v20 scripts/prefab.lua Fab_find_matches
// for the requirements used by grower.lua pick_stair_prefab.
// Copyright (C) 2013-2017 Andrew Apted and 2019-2022 MsrSgtShooterPerson.
// Upstream GPL-2.0-or-later, used under the GPLv3 option.
#include "stair_prefabs.h"
#include "../../common/thirdparty/rapidjson/document.h"

#include <algorithm>
#include <stdexcept>

namespace BloomProc::Obsidian
{
namespace
{
struct RawPrefab { std::string_view name, json; };
constexpr RawPrefab Source[] = {
#include "stairs_v20.inc"
};

StairPrefabDefinition ReadPrefab(const RawPrefab& source)
{
	rapidjson::Document def;
	def.Parse(source.json.data(), source.json.size());
	if (def.HasParseError() || !def.IsObject()) throw std::runtime_error("Invalid v20 stair prefab definition");
	auto word = [&](const char* key, const char* fallback = "") {
		const auto value = def.FindMember(key);
		return std::string(value == def.MemberEnd() ? fallback : value->value.GetString());
	};
	auto size = [&](const char* key) {
		const auto value = def.FindMember(key);
		return value == def.MemberEnd() ? 1 : value->value.GetInt();
	};
	auto truthy = [&](const char* key) {
		const auto value = def.FindMember(key);
		return value != def.MemberEnd() && (!value->value.IsBool() || value->value.GetBool());
	};
	if (word("kind") != "stairs" || word("where") != "seeds")
		throw std::runtime_error("Invalid placement in v20 stair catalog");
	// This profile has no such prefab constraints. Fail explicitly if importing a
	// profile which would need additional branches from Fab_find_matches.
	for (const auto key : {"group", "key", "height", "feature", "neighbor", "door", "secret",
		"open_to_sky", "liquid", "dark_map", "jump_crouch", "outdoor_theme", "item_kind",
		"need_solid_depth", "scenic_mode", "on_liquids"})
		if (def.HasMember(key)) throw std::runtime_error("Unsupported constraint in v20 stair catalog: " + std::string(key));
	const auto skew = def.FindMember("prob_skew");
	return {source.name, source.json, word("dir_name") + "/" + word("file"), word("map", "*"),
		word("shape"), word("env"), word("theme"), word("game"), word("port"), word("filter"), word("style"),
		size("seed_w"), size("seed_h"), def["delta_h"].GetDouble(), def["prob"].GetDouble(),
		skew == def.MemberEnd() ? std::nullopt : std::optional(skew->value.GetDouble()),
		truthy("x_fit"), truthy("y_fit"), truthy("has_teleporter")};
}

bool MatchEnvironment(std::string_view room, std::string_view required)
{
	if (required.empty() || required == "any") return true;
	if (room.empty()) return false;
	if (required.front() == '!') return !MatchEnvironment(required.substr(1), room);
	if (required == "nature" && (room == "park" || room == "cave")) return true;
	if (required == "outdoor" && (room == "park" || room == "courtyard")) return true;
	return room == required;
}

bool MatchTheme(std::string_view theme, std::string_view required)
{
	if (required.empty() || required == "any") return true;
	const bool positive = required.front() != '!';
	if (!positive) required.remove_prefix(1);
	const bool same = theme == required ||
		(theme == "deimos" && (required == "tech" || required == "hell")) ||
		(theme == "flesh" && (required == "urban" || required == "hell")) ||
		(theme == "egypt" && required == "hell");
	return same == positive;
}
}

std::span<const StairPrefabDefinition> DoomBoomStairDefinitions()
{
	static const auto definitions = [] {
		std::vector<StairPrefabDefinition> result;
		result.reserve(std::size(Source));
		for (const auto& raw : Source) result.push_back(ReadPrefab(raw));
		return result;
	}();
	return definitions;
}

std::vector<StairPrefabMatch> MatchStairPrefabs(std::span<const StairPrefabDefinition> definitions,
	std::span<const StairPrefabState> state, const StairPrefabRequest& request, const StairPrefabLevel& level)
{
	if (definitions.size() != state.size())
		throw std::invalid_argument("Missing per-level v20 stair prefab probabilities");
	int bestRank = 0;
	std::vector<StairPrefabMatch> matches;
	for (std::size_t i = 0; i < definitions.size(); ++i)
	{
		const auto& def = definitions[i];
		if (state[i].probability <= 0) continue;
		const double factor = StyleWeight(def.style, level.styles);
		if ((level.matchTheme && !MatchTheme(level.theme, def.theme)) || factor <= 0 || state[i].rank < bestRank)
			continue;
		if (request.shape != def.shape || !MatchEnvironment(level.environment, def.environment) ||
			(def.teleporter && !level.teleporters)) continue;
		if (!(def.seedWidth == request.seedWidth || (def.fitWidth && def.seedWidth < request.seedWidth)) ||
			!(def.seedHeight == request.seedHeight || (def.fitDepth && def.seedHeight < request.seedHeight))) continue;
		if (state[i].rank > bestRank)
		{
			bestRank = state[i].rank;
			matches.clear();
		}
		matches.push_back({i, state[i].probability * factor});
	}
	return matches;
}

StairPrefabChoice ChooseStairPrefab(std::span<const StairPrefabDefinition> definitions,
	std::span<StairPrefabState> state, const StairPrefabRequest& request, const StairPrefabLevel& level,
	std::span<const std::string_view> matchOrder, V20Random& random)
{
	std::vector<StairPrefabState> next(state.begin(), state.end());
	if (request.resetRanks)
		for (auto& prefab : next)
		{
			prefab.rank = prefab.originalRank.value_or(0);
			prefab.originalRank.reset();
		}
	auto matches = MatchStairPrefabs(definitions, next, request, level);
	if (matches.empty()) throw std::runtime_error("No matching v20 staircase prefab");
	if (matchOrder.size() != matches.size())
		throw std::invalid_argument("v20 staircase selection needs the full candidate order");
	for (std::size_t i = 0; i < matchOrder.size(); ++i)
	{
		const auto found = std::find_if(matches.begin() + i, matches.end(),
			[&](const auto& match) { return definitions[match.index].name == matchOrder[i]; });
		if (found == matches.end()) throw std::invalid_argument("Invalid v20 staircase candidate order");
		std::iter_swap(matches.begin() + i, found);
	}
	std::vector<double> weights;
	weights.reserve(matches.size());
	for (const auto& match : matches) weights.push_back(match.weight);
	const auto index = matches[random.WeightedIndex(weights)].index;
	const auto& definition = definitions[index];
	if (request.consistent)
	{
		next[index].originalRank = next[index].rank;
		next[index].rank = 1;
	}
	std::copy(next.begin(), next.end(), state.begin());
	return {std::string(definition.name), definition.deltaHeight};
}
}
