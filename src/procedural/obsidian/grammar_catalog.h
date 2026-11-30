// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "grammar.h"
#include "v20_random.h"

namespace BloomProc::Obsidian
{
struct CatalogRule
{
	std::string_view grammar, name, pass, rows, diagonals, metadata;
};

struct NewFloorRule
{
	int fromArea;
	bool noGrow, noSprout;
};

struct RuleOpening { Vertex origin; int direction, width; };
struct NewRoomRule
{
	std::string environment;
	std::optional<RuleOpening> opening;
	bool noGrow, noSprout;
};

struct CompiledCatalogRule
{
	CatalogRule source;
	ShapePattern pattern;
	std::vector<ShapePart> parts;
	double probability;
	std::optional<double> skipProbability, skew;
	std::vector<std::string> styles;
	std::string hallType;
	std::optional<NewFloorRule> newFloor;
	std::optional<NewRoomRule> newRoom;
	bool fancyCage;
};

enum class StyleAmount { None, Rare, Few, Less, Some, More, Heaps };
struct V20Style { std::string_view name; StyleAmount amount; };
struct RuleWeightContext
{
	std::span<const V20Style> styles;
	bool gameAllowed, portAllowed, hasLiquid, narrowHalls, wideHalls, nature;
};

std::span<const CatalogRule> V20GrammarCatalog();
CompiledCatalogRule CompileCatalogRule(const CatalogRule& rule);
double RollRuleWeight(const CompiledCatalogRule& rule, const RuleWeightContext& context, V20Random& random);
double StyleWeight(std::string_view name, std::span<const V20Style> styles);

// Compare native preprocessing with the focal points, growth and rectangles
// serialized by the pinned reference.
void CheckCatalogRule(const CompiledCatalogRule& rule);
}
