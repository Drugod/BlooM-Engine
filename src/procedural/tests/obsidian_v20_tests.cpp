#include <cstring>
#include "../obsidian/csg/doom_output.h"
#include <cstdlib>
#include <filesystem>
#include "../obsidian/csg/csg_main.h"
// SPDX-License-Identifier: GPL-3.0-or-later
#include "../obsidian/brush.h"
#include "../obsidian/doom_sector.h"
#include "../obsidian/grammar.h"
#include "../obsidian/grammar_catalog.h"
#include "../obsidian/growth_state.h"
#include "../obsidian/seed.h"
#include "../obsidian/stair_prefabs.h"
#include "../obsidian/v20_data.h"
#include "../obsidian/v20_grower.h"
#include "../obsidian/v20_level.h"
#include "../obsidian/v20_prepare.h"
#include "../obsidian/v20_generate.h"
#include "../obsidian/v20_quest.h"
#include "../obsidian/v20_replay.h"
#include "../obsidian/rapidjson_config.h"
#include "../obsidian/v20_random.h"
#include "../proc_info.h"

#ifdef BLOOM_TEST_OBSIDIAN_V20
#include <obsidian_main/sys_xoshiro.h>
#include <fastPRNG/fastPRNG.h>
#endif

#include <algorithm>
#include <cstdio>
#include <functional>
#include <iterator>
#include <bit>
#include <cmath>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <limits>
#include <map>
#include <tuple>
#include <sstream>
#include <stdexcept>
#include <string_view>

using namespace BloomProc::Obsidian;

namespace
{
void Check(bool condition, const char* message)
{
	if (!condition) throw std::runtime_error(message);
}

void TestRandom()
{
	for (const uint64_t seed : {uint64_t(0), uint64_t(1), uint64_t(12345), UINT64_MAX})
	{
		V20Random native(seed);
		V20Random reference(seed);
#ifdef BLOOM_TEST_OBSIDIAN_V20
		fastPRNG::fastXS64 original(seed);
		xoshiro_Reseed(seed);
#endif
		for (int i = 0; i < 1024; ++i)
		{
			const auto word = native.Word();
			const auto unit = native.Unit();
			const auto magnitude = native.Unsigned();
			const auto between = native.Between(-123, 271);
			Check(word == reference.Word() && unit == reference.Unit() &&
				magnitude == reference.Unsigned() && between == reference.Between(-123, 271),
				"Obsidian RNG replay diverged");
#ifdef BLOOM_TEST_OBSIDIAN_V20
			Check(word == original.xoshiro256p(), "Original fastPRNG word differs");
			original.xoshiro256p_UNI<double>();
			original.xoshiro256p();
			original.xoshiro256p_Range<float>(-123, 271);
			// Both original APIs represent the same stream. Advance the wrapper
			// past the raw word to compare the other calls in the same sequence.
			xoshiro_UInt();
			Check(std::bit_cast<uint64_t>(unit) == std::bit_cast<uint64_t>(xoshiro_Double()),
				"Original Obsidian uniform conversion differs");
			Check(magnitude == xoshiro_UInt(), "Original Obsidian magnitude differs");
			Check(between == xoshiro_Between(-123, 271), "Original Obsidian float range differs");
#endif
		}
		native.Reseed(seed);
		Check(native.Word() == V20Random(seed).Word(), "Obsidian RNG did not restore initial state");
	}
}

void TestRandomDecisions()
{
	const double weights[] = {0, 18, 3, 6, 0};
	V20Random random(19287), words(19287);
	for (int i = 0; i < 256; ++i)
	{
		Check(random.Odds(35) == (words.Unit() * 100 <= 35), "Odds changed v20 draw order");
		Check(random.Range(-30, 10) == -30 + words.Unit() * 40, "Continuous draw differs");
		Check(random.IntRange(-7, 3) == int(std::floor(-7 + words.Unit() * 10.9999)),
			"Integer draw differs");
		double value = words.Unit() * 27;
		std::size_t index = 0;
		while (index + 1 < std::size(weights) && (value -= weights[index]) > 0) ++index;
		Check(random.WeightedIndex(weights) == index, "Weighted draw differs");
	}
	const double zeros[] = {0, 0};
	Check(random.WeightedIndex(zeros) == 0, "Zero weight fallback differs");
	std::array<int, 8> shuffled{0, 1, 2, 3, 4, 5, 6, 7};
	auto expected = shuffled;
	for (int i = 0; i < 7; ++i)
	{
		const int next = int(std::floor(i + words.Unit() * (7 - i + 0.9999)));
		std::swap(expected[i], expected[next]);
	}
	random.Shuffle(std::span<int>(shuffled));
	Check(shuffled == expected && random.Word() == words.Word(), "Shuffle consumed the wrong draws");
}

void TestFit()
{
	const double bands[] = {8, 24, 40, 72};
	const AxisFit fit(80, 128, FitMode::Bands, bands);
	Check(fit.Apply(0) == 0 && fit.Apply(16) == 24 && fit.Apply(32) == 48 &&
		fit.Apply(56) == 88 && fit.Apply(80) == 128, "Piecewise prefab fit changed");
	const AxisFit stretch(64, 96);
	Check(stretch.Apply(-8) == -8 && stretch.Apply(32) == 48 &&
		stretch.Apply(72) == 104, "Prefab extrapolation changed");
	Check(AxisFit(64, 80, FitMode::Start).Apply(32) == 48, "Start fit changed");
	Check(AxisFit(64, 80, FitMode::End).Apply(32) == 32, "End fit changed");
	Check(AxisFit(64, 80, FitMode::Frame).Apply(32) == 40, "Frame fit changed");
	Check(AxisFit(64, 64.5).Apply(32) == 32, "Sub-unit prefab threshold changed");
	Check(AxisFit(64, 32).Apply(48) == 24, "Valid prefab contraction rejected");
	try
	{
		AxisFit invalid(64, 48, FitMode::Frame);
		throw std::runtime_error("Inverted prefab bands accepted");
	}
	catch (const std::invalid_argument&) {}
}

void TestBrush()
{
	Brush brush;
	brush.edges = {{{0, 0}, {}}, {{64, 0}, {}}, {{64, 64}, {}}, {{0, 64}, {}}};
	brush.edges.front().face.fields["tex"] = "TEST";
	brush.bottom = BrushPlane{0};
	brush.top = BrushPlane{64};
	brush.Validate();
	const auto region = MakeBrushRegion(brush, 12, 1);
	Check(region && region->snags.size() == 4 && region->snags.front().start.x == 0 &&
		region->snags.front().start.y == 64 && region->snags.front().end.x == 64 &&
		region->snags.front().end.y == 64 && region->snags.front().sources[0].edge == 2,
		"Region conversion changed the winding or lost its source face");
	auto excluded = brush;
	excluded.flags = BrushFlag::Detail;
	Check(!MakeBrushRegion(excluded, 12, 1), "Detail brush entered CSG partitions");
	excluded.flags = 0;
	excluded.fields["link_entity"] = "model";
	Check(!MakeBrushRegion(excluded, 12, 1) && !MakeBrushRegion(brush, 12, 256),
		"Entity brush or quantized degeneracy entered CSG");
	Check(brush.Contains({16, 16, 32}) && !brush.Contains({16, -1, 32}) &&
		!brush.Contains({16, 16, 65}), "Brush point classification failed");
	Check(brush.IntersectsRay({-16, 16, 32}, {80, 16, 32}) &&
		!brush.IntersectsRay({-16, 16, 65}, {80, 16, 65}), "Brush ray clipping failed");
	Check(Classify(brush, {{32, 0}, {32, 64}}) == PartitionSide::Spanning &&
		Classify(brush, {{-1, 0}, {-1, 64}}) == PartitionSide::Front &&
		Classify(brush, {{65, 0}, {65, 64}}) == PartitionSide::Back,
		"Brush partition classification failed");
	PrefabTransform placement;
	placement.mirrorX = 32;
	placement.xFit = AxisFit(64, 128);
	placement.rotation = 90;
	placement.xOffset = 64;
	placement.zOffset = 32;
	const auto fitted = FitFlatBrush(brush, placement);
	Check(fitted.Contains({16, 120, 95}) && !fitted.Contains({16, 120, 31}),
		"Prefab fit did not preserve brush volume");
	const auto& wall = fitted.edges.back();
	Check(wall.face.fields.at("tex") == "TEST" && wall.start.x == 64 && wall.start.y == 0 &&
		fitted.edges.front().start.x == 64 && fitted.edges.front().start.y == 128,
		"Mirroring detached edge properties");

	brush.top->slope = BrushSlope{{0, 0, 64}, {-0.5f, 0, 0.5f}};
	brush.Validate();
	Check(brush.top->HeightAt({32, 0}) == 96 && brush.Contains({32, 16, 92}) &&
		!brush.Contains({32, 16, 98}), "Slope height or containment failed");
}

void TestRegionSplit()
{
	const CsgRegion region{{
		{{0, 0}, {0, 64}, {{7, 0}}},
		{{0, 64}, {64, 64}, {{7, 1}}},
		{{64, 64}, {64, 0}, {{7, 2}}},
		{{64, 0}, {0, 0}, {{7, 3}}},
	}, {7}};
	const auto split = SplitRegion(region, {{32, -8}, {32, 72}}, 3);
	Check(split.front && split.back && split.front->snags.size() == 4 &&
		split.back->snags.size() == 4, "Region cut did not produce two quadrilaterals");
	const auto& front = *split.front;
	const auto& back = *split.back;
	Check(front.brushes == region.brushes && back.brushes == region.brushes,
		"Cut lost region brush ownership");
	Check(front.snags.front().sources.front().edge == 1 &&
		back.snags[1].sources.front().edge == 1, "Cut lost the split surface");
	const auto& a = front.snags.back();
	const auto& b = back.snags.back();
	Check(a.partition == 3 && b.partition == 3 && a.sources.empty() && b.sources.empty() &&
		a.start.x == 32 && a.start.y == 0 && a.end.x == 32 && a.end.y == 64 &&
		b.start.y == a.end.y && b.end.y == a.start.y, "Cut did not make reciprocal minisegs");
	const auto diagonal = SplitRegion(region, {{0, 0}, {64, 64}}, 4);
	Check(diagonal.front && diagonal.back && diagonal.front->snags.size() == 3 &&
		diagonal.back->snags.size() == 3, "Diagonal through two corners was not closed");
	const auto tangent = SplitRegion(region, {{0, 0}, {0, 64}}, 5);
	Check(tangent.front && !tangent.back && tangent.front->snags.front().partition == 5,
		"Collinear boundary was not marked without a split");
}

void TestRegionGaps()
{
	std::array<Brush, 5> brushes;
	const double low[] = {-128, -32, 128, 272, 8};
	const double high[] = {0, 16, 144, 320, 40};
	for (size_t i = 0; i < brushes.size(); ++i)
	{
		brushes[i].bottom = BrushPlane{low[i]};
		brushes[i].top = BrushPlane{high[i]};
	}
	brushes[4].kind = BrushKind::Liquid;
	const CsgRegion region{{{{0, 0}, {0, 64}}, {{0, 64}, {64, 64}},
		{{64, 64}, {64, 0}}, {{64, 0}, {0, 0}}}, {2, 4, 0, 1, 3}};
	auto gaps = DiscoverRegionGaps(region, brushes);
	AssignRegionLiquids(region, brushes, gaps);
	Check(region.Midpoint().x == 32 && region.Midpoint().y == 32,
		"CSG region no longer averages snag endpoints");
	Check(gaps.size() == 2 && gaps[0].floorBrush == 1 && gaps[0].ceilingBrush == 2 &&
		gaps[0].floor == 16 && gaps[0].ceiling == 128 && gaps[0].liquidBrush == 4 &&
		gaps[1].floor == 144 && gaps[1].ceiling == 272 && !gaps[1].liquidBrush,
		"Overlapping solids or liquid changed the available gaps");
	const std::array<RegionGap, 2> neighbors{{{0, 1, 0, 16}, {1, 3, 64, 192}}};
	const auto links = LinkRegionGaps(gaps, neighbors);
	Check(links.size() == 2 && links[0].front == 0 && links[0].back == 1 &&
		links[1].front == 1 && links[1].back == 1, "Region adjacency linked non-overlapping gaps");
}

void TestCsgPartitionTree()
{
	auto box = [](double low, double high)
	{
		Brush brush;
		brush.edges = {{{low, 0}, {}}, {{high, 0}, {}}, {{high, 128}, {}}, {{low, 128}, {}}};
		return brush;
	};
	const std::array brushes{box(0, 256), box(128, 384)};
	const std::array<Point2, 3> entities{{{64, 64}, {192, 64}, {320, 64}}};
	auto tree = PartitionBrushes(brushes, entities, 1, 128);
	Check(tree.root && !tree.root->leaf && tree.leaves.size() == 3 && tree.nodes.size() == 2,
		"Global BSP did not split overlapping brushes into three leaves");
	const std::array<std::vector<std::size_t>, 3> expected{{{0}, {0, 1}, {1}}};
	for (const auto& leaf : tree.leaves)
	{
		Check(leaf.entities.size() == 1 && leaf.brushes == expected.at(leaf.entities.front()),
			"BSP lost an original brush or transferred an entity to the wrong region");
		for (const auto& snag : leaf.snags)
			Check(snag.partition && *snag.partition < tree.partitions.size(),
				"Leaf edge has no valid partition reference");
	}
	ResolvePartitionOverlaps(tree);
	int paired = 0;
	for (size_t region = 0; region < tree.leaves.size(); ++region)
	{
		const auto& snags = tree.leaves[region].snags;
		Check(snags.size() == 4, "Boundary duplicates survived CSG overlap removal");
		for (size_t edge = 0; edge < snags.size(); ++edge)
		{
			const auto& snag = snags[edge];
			if (!snag.partner) continue;
			const auto& reverse = tree.leaves.at(snag.partner->region).snags.at(snag.partner->edge);
			Check(reverse.partner && reverse.partner->region == region && reverse.partner->edge == edge &&
				snag.start.x == reverse.end.x && snag.start.y == reverse.end.y,
				"CSG shared snag reference is stale or asymmetric");
			++paired;
		}
	}
	Check(paired == 4, "Partitioned rectangles lost their two shared boundaries");

	CsgPartitionTree tJunction;
	tJunction.partitions.push_back({{32, 0}, {32, 128}});
	tJunction.leaves = {{{{{32, 0}, {32, 128}, {{0, 1}}, 0}}, {0}},
		{{{{32, 64}, {32, 0}, {{1, 1}}, 0}}, {1}}};
	ResolvePartitionOverlaps(tJunction);
	const auto& full = tJunction.leaves[0].snags;
	Check(full.size() == 2 && std::count_if(full.begin(), full.end(), [](const auto& snag) {
		return snag.partner.has_value();
	}) == 1 && full[0].sources[0].brush == 0 && full[1].sources[0].brush == 0,
		"CSG T-junction did not split with stable source and partner references");
}

void TestCsgReachability()
{
	std::array<Brush, 3> brushes;
	brushes[0].bottom = BrushPlane{-64};
	brushes[0].top = BrushPlane{0};
	brushes[1].bottom = BrushPlane{128};
	brushes[1].top = BrushPlane{192};
	brushes[2].bottom = BrushPlane{256};
	brushes[2].top = BrushPlane{320};
	CsgPartitionTree tree;
	tree.leaves = {
		{{{{0, 64}, {0, 0}, {}, {}, SnagReference{1, 0}}}, {0, 1, 2}, {0}},
		{{{{0, 0}, {0, 64}, {}, {}, SnagReference{0, 0}}}, {0, 1, 2}, {}},
		{{}, {0, 1}, {1}},
	};
	const std::array<CsgEntityHeight, 2> actors{{{32, "player1"}, {32, "LIGHT"}}};
	const auto result = FindReachableGaps(tree, brushes, actors);
	Check(result.regionGaps[0].size() == 1 && result.regionGaps[1].size() == 1 &&
		result.regionGaps[2].empty() && result.regionGaps[1][0].floor == 0 &&
		result.entityGaps[0] == 0 && !result.entityGaps[1],
		"CSG failed to keep just the connected walkable gaps");
}

void TestDoomSector()
{
	std::array<Brush, 4> brushes;
	brushes[0].top = BrushPlane{0};
	brushes[0].top->face.fields = {{"delta_z", "8"}, {"tex", "FLOOR"}, {"special", "5"}, {"is_cave", "1"}};
	brushes[1].bottom = BrushPlane{128};
	brushes[1].bottom->face.fields = {{"light", "90"}, {"special", "11"}, {"tag", "29"}};
	brushes[1].top = BrushPlane{144};
	brushes[1].top->face.fields = {{"tex", "STAIR"}, {"special", "8"}};
	brushes[1].edges = {{{0, 0}, {}}};
	brushes[1].edges[0].face.fields["tex"] = "SLAB";
	brushes[2].bottom = BrushPlane{272};
	brushes[2].bottom->face.fields = {{"tag", "17"}, {"fx_delta", "16"}, {"mark", "3"}};
	brushes[3].top = BrushPlane{192};
	brushes[3].top->face.fields = {{"tex", "WATER"}, {"light", "152"}, {"special", "9"}};
	brushes[3].edges = {{{0, 0}, {}}};
	const std::array<RegionGap, 2> gaps{{{0, 1, 0, 128}, {1, 2, 144, 272, 3}}};
	const auto sector = MakeDoomSector(gaps, brushes, 310, {"DEFAULT", "WALL", 281, 301});
	Check(sector && sector->floor == 8 && sector->ceiling == 272 && sector->floorTexture == "FLOOR" &&
		sector->ceilingTexture == "DEFAULT" && sector->floorSpecial && sector->cave && sector->mark == 3 &&
		sector->special == 5 && sector->tag == 17 && sector->light == 255 && sector->alternateLight == 239,
		"Doom sector defaults or property precedence differ from v20");
	Check(sector->extraFloors.size() == 2, "Doom sector lost liquid or solid layer");
	const auto& liquid = sector->extraFloors[0];
	const auto& slab = sector->extraFloors[1];
	Check(liquid.lineSpecial == 301 && liquid.top == 192 && liquid.bottom == 8 &&
		liquid.topTexture == "WATER" && liquid.wallTexture == "WALL" && liquid.belowLight == 152 &&
		slab.lineSpecial == 281 && slab.top == 144 && slab.bottom == 128 && slab.belowLight == 112 &&
		slab.belowTag == 29 && slab.belowSpecial == 8 && slab.wallTexture == "SLAB",
		"Doom extra floor data differs from v20 legacy mode");
}

void TestSeedFootprints()
{
	using BloomProc::Vertex;
	constexpr std::array<Vertex, 4> corners{{{-16, 8}, {80, 8}, {80, 56}, {-16, 56}}};
	auto same = [](Vertex a, Vertex b) { return a.x == b.x && a.y == b.y; };
	const auto square = MakeSeedFootprint(corners[0], corners[2], SeedDiagonal::Square);
	Check(square.count == 4 && square.edges[0].direction == 2 && square.edges[3].direction == 4,
		"Square seed directions changed");
	for (size_t i = 0; i < 4; ++i)
	{
		const auto triangle = EmptySeedTriangle(corners[0], corners[2], int(i));
		Check(same(triangle.corner, corners[(i + 2) % 4]) &&
			same(triangle.first, corners[(i + 1) % 4]) &&
			same(triangle.second, corners[(i + 3) % 4]),
			"Seed brush changed historical exterior line orientation");
	}
}

void TestSeedGrid()
{
	SeedGrid grid(3, 3);
	const auto center = grid.At(2, 2).value();
	const auto left = grid.At(1, 2).value();
	const auto right = grid.At(3, 2).value();
	const auto south = grid.At(2, 1).value();
	const auto north = grid.At(2, 3).value();
	Check(grid.Get(center).lower.x == 32 && grid.Get(center).lower.y == 32 &&
		grid.Get(center).Midpoint().x == 96, "Seed alignment changed");
	const auto leftTop = grid.Split(left, SeedDiagonal::Southwest);
	const auto rightTop = grid.Split(right, SeedDiagonal::Southeast);
	const auto southTop = grid.Split(south, SeedDiagonal::Southwest);
	grid.Split(north, SeedDiagonal::Southeast);
	Check(grid.Neighbor(center, 4).id == leftTop && grid.Neighbor(center, 6).id == rightTop &&
		grid.Neighbor(center, 2).id == southTop && grid.Neighbor(center, 8).id == north,
		"Square seed picked the wrong neighboring halves");
	const auto top = grid.Split(center, SeedDiagonal::Southwest);
	Check(grid.Neighbor(center, 9).id == top && grid.Neighbor(top, 1).id == center,
		"Split seed lost its diagonal neighbor");
	Check(grid.Neighbor(center, 8).status == NeighborStatus::InvalidDirection &&
		grid.Neighbor(top, 2).status == NeighborStatus::InvalidDirection &&
		grid.Neighbor(right, 6).status == NeighborStatus::MapEdge,
		"Seed lookup confused invalid direction with map edge");
	Check(grid.Get(center).Midpoint().x == 64 && grid.Get(top).Midpoint().y == 128,
		"Triangle midpoint changed");
	grid.Join(center);
	const auto newTop = grid.Split(center, SeedDiagonal::Southeast);
	Check(newTop != top && grid.Get(newTop).diagonal == SeedDiagonal::Northwest,
		"Joining recycled an invalidated seed");
	try
	{
		grid.Get(top);
		throw std::runtime_error("Joined triangle remains active");
	}
	catch (const std::out_of_range&) {}
}

void TestHallShapes()
{
	const auto rules = HallGrowthRules();
	const int newLinks[] = {1, 1, 2, 3, 2, 2, 4, 6};
	Check(rules.size() == std::size(newLinks), "Missing Obsidian hallway rule");
	for (size_t i = 0; i < rules.size(); ++i)
	{
		const auto& rule = rules[i];
		const auto pattern = PreprocessShape(rule.rows);
		const auto parts = LocateHallParts(pattern, rule);
		Check(pattern.focalPoints[0] && pattern.focalPoints[1], "Hall rule lacks an anchor");
		Check(!parts.empty() && parts.front().info.kind == ShapeSymbol::Hallway &&
			parts.front().info.fromDirection == 2, "Hallway chunk lacks its default entrance");
		int count = 0;
		for (const auto& rewrite : pattern.rewrites)
		{
			const auto& output = rewrite.output.bottom;
			if (output.symbol == ShapeSymbol::Link && output.assignment)
			{
				++count;
				Check(rewrite.input.bottom.utterlyFree, "New link fails to demand an empty seed");
			}
		}
		Check(count == newLinks[i], "Hall rule created the wrong number of link seeds");
		for (const auto& link : rule.links)
		{
			const auto& rewrite = pattern.At(link.x, link.y);
			Check(rewrite.output.bottom.symbol == ShapeSymbol::Link &&
				rewrite.output.bottom.assignment, "Hall link points to the wrong seed");
		}
	}
	const std::string_view diag[] = {"1."};
	const auto diagonal = PreprocessShape("..|/%", std::array<std::string_view, 2>{"1.", ".1"});
	Check(diagonal.At(1, 1).output.diagonal == SeedDiagonal::Southeast &&
		diagonal.At(1, 1).output.top->symbol == ShapeSymbol::Area &&
		diagonal.At(2, 1).output.diagonal == SeedDiagonal::Southwest &&
		diagonal.At(2, 1).output.top->symbol == ShapeSymbol::Area,
		"Grammar diagonal consumed the wrong half");
	Check(PreprocessShape("1|%", diag).At(1, 1).input.top->value == 1,
		"Grammar diagonal did not duplicate a square match input");
	const ShapePartInfo joiner{ShapeSymbol::Joiner, 0, 0, 2};
	const auto joined = LocateShapeParts(PreprocessShape(".|J|1|1"), std::span(&joiner, 1));
	Check(joined.size() == 1 && joined[0].fromArea == 1 &&
		joined[0].info.destinationDirection == 8 && joined[0].info.shape == "I",
		"Joiner failed to locate its input area");
	const auto stairs = LocateShapeParts(PreprocessShape(".|^|1|1"), {});
	Check(stairs.size() == 1 && stairs[0].floorOnly && stairs[0].fromArea == 1,
		"Directional stairs failed to locate their floor");
}

void TestShapeTransforms()
{
	const auto transforms = DefaultShapeTransforms();
	const auto transform = transforms.back();
	auto placed = transform;
	placed.origin = {8, 12};
	const auto point = placed.Point({3, 2});
	Check(point.x == 7 && point.y == 10 && transform.Direction(2) == 6 &&
		transform.Direction(4) == 8, "Grower mirrors must run before transpose");
	const auto bounds = GrowthOrigins(PreprocessShape("...|...|...|..."), transform,
		{{2, 4}, {6, 9}}, 8, 11);
	Check(bounds.lower.x == 2 && bounds.lower.y == 3 && bounds.upper.x == 8 && bounds.upper.y == 11,
		"Grower origin scan exceeds the map or leaves out a room edge");
	const ShapeSeed a{{ShapeSymbol::Area, 1}, ShapeElement{ShapeSymbol::Area, 2}, SeedDiagonal::Southeast};
	const auto transposed = transforms[4].Seed(a);
	const auto flipped = transforms[1].Seed(a);
	Check(transposed.diagonal == SeedDiagonal::Southeast && transposed.bottom.value == 2 &&
		flipped.diagonal == SeedDiagonal::Southwest && flipped.bottom.value == 2,
		"Grower lost triangle ownership in a mirrored rule");
}

void TestGrowthFocals()
{
	GrowthState state(9, 9);
	const auto room = state.AddRoom();
	const auto floor = state.AddArea(room, AreaMode::Floor, 1);
	const auto spare = state.AddArea(room, AreaMode::Floor, 2);
	const auto seed = state.Grid().At(4, 4).value();
	state.SetSeed(seed, floor);
	const auto pattern = PreprocessShape("1.|11");
	const ShapeTransform place{false, false, false, {4, 4}};
	Check(pattern.areaGrowth[0] == 1 && state.Volume(floor) == 1 &&
		!state.MatchFocals(room, pattern, place, {"grow", false, false}),
		"Grower ignored area growth limit");
	const auto emergency = state.MatchFocals(room, pattern, place, {"grow", false, true});
	Check(emergency && emergency->areas[0] == floor,
		"Emergency growth incorrectly applied normal area size limit");
	state.RestrictArea(floor, false, true);
	Check(!state.MatchFocals(room, pattern, place, {"sprout", false, true}),
		"Grower sprouted from a restricted area");
	const auto top = state.SplitSeed(seed, SeedDiagonal::Southeast);
	Check(state.Volume(floor) == 1 && state.Owner(top) == floor &&
		state.Area(floor).seeds.size() == 2, "Area ownership failed to follow the seed split");
	state.SetSeed(top, spare);
	Check(!state.JoinIfSameArea(seed) && state.Volume(floor) == 0.5 &&
		!state.MatchFocals(room, pattern, place, {"grow", false, true}),
		"Grower anchored on a seed split across areas");
	state.SetSeed(top, floor);
	Check(state.JoinIfSameArea(seed) && state.Volume(floor) == 1 && state.Area(floor).seeds.size() == 1,
		"Joining a seed left a dangling area reference");

	const auto hallway = state.AddRoom(true);
	const auto hallArea = state.AddChunk(hallway, {{5, 5}, {5, 5}, {ShapeSymbol::Hallway}}, 4);
	const auto hallLink = state.AddChunk(hallway, {{5, 6}, {5, 6}, {ShapeSymbol::Link}}, 4);
	state.SetSeed(state.Grid().At(5, 5).value(), hallArea);
	state.SetSeed(state.Grid().At(5, 6).value(), hallLink);
	const auto hall = PreprocessShape(HallGrowthRules().front().rows);
	const auto matches = state.MatchFocals(hallway, hall, {false, false, false, {5, 5}}, {"hall_1"});
	Check(matches && matches->areas[0] == hallArea && matches->link == state.Area(hallLink).chunk,
		"Hallway rule could not bind its existing link and hall chunks");
	Check(!state.MatchFocals(room, hall, {false, false, false, {5, 5}}, {"hall_1"}),
		"Hallway rule bound to the chunks of a different room");
}

void TestHallInstallation()
{
	GrowthState state(11, 11);
	const auto hall = state.AddRoom(true);
	const auto entrance = state.AddChunk(hall, {{5, 5}, {5, 5}, {ShapeSymbol::Hallway}}, 8);
	const auto opening = state.AddChunk(hall, {{5, 6}, {5, 6}, {ShapeSymbol::Link, 0, 0, {}, 8}}, 8);
	const auto outside = state.AddArea(state.AddRoom(), AreaMode::Floor, 8);
	const auto base = state.Grid().At(5, 5).value();
	const auto linkSeed = state.Grid().At(5, 6).value();
	const auto next = state.Grid().At(5, 7).value();
	state.SetSeed(base, entrance);
	state.SetSeed(linkSeed, opening);
	state.SetSeed(next, outside);
	const auto transforms = DefaultShapeTransforms();
	const auto orientations = std::span(transforms).first(1);
	const auto& rule = HallGrowthRules().front();
	const GrowthLimits limits{{{2, 2}, {10, 10}}, {{2, 2}, {10, 10}}};
	V20Random random(42), reference(42);
	Check(!state.GrowHall(hall, rule, orientations, limits, random) &&
		state.Owner(linkSeed) == opening && state.Owner(next) == outside,
		"Rejected hall rule modified an occupied seed");
	Check(random.Word() == reference.Word(), "Rejected hall rule consumed a chunk decision");

	state.SetSeed(next, std::nullopt);
	Check(state.GrowHall(hall, rule, orientations, limits, random), "Straight hall rule failed");
	const auto prior = state.Area(entrance).chunk.value();
	const auto middle = state.Area(state.Owner(linkSeed).value()).chunk.value();
	const auto frontier = state.Area(state.Owner(next).value()).chunk.value();
	Check(state.Chunk(prior).joins[8] == middle && state.Chunk(middle).joins[2] == prior &&
		state.Chunk(frontier).part.info.kind == ShapeSymbol::Link &&
		state.Chunk(frontier).part.info.destinationDirection == 8,
		"Hallway installation failed to connect the old piece and create the new link");
	Check(state.Chunk(middle).keepShape == reference.Odds(0) &&
		state.Chunk(frontier).keepShape == reference.Odds(0), "Chunk keep-shape rolls are out of order");
	Check(random.Word() == reference.Word(), "Hall installation changed the v20 chunk draw count");
	Check(std::find(state.Room(hall).areas.begin(), state.Room(hall).areas.end(), opening) ==
		state.Room(hall).areas.end(), "Consumed link remains registered in the room");
	Check(state.GrowHall(hall, rule, orientations, limits, random), "Hall could not continue from its new frontier");
	const auto newMiddle = state.Area(state.Owner(next).value()).chunk.value();
	Check(state.Chunk(middle).joins[8] == newMiddle && state.Chunk(newMiddle).joins[2] == middle,
		"Successive hall rules lost reciprocal connections");
}

void TestHallOrientations()
{
	const auto transforms = DefaultShapeTransforms();
	const GrowthLimits limits{{{2, 2}, {18, 18}}, {{2, 2}, {18, 18}}};
	for (const auto& rule : HallGrowthRules())
	{
		const auto pattern = PreprocessShape(rule.rows);
		const auto parts = LocateHallParts(pattern, rule);
		for (auto transform : transforms)
		{
			transform.origin = {8, 8};
			GrowthState state(19, 19);
			const auto room = state.AddRoom(true);
			const auto oldHall = state.AddChunk(room, {{8, 8}, {8, 8}, {ShapeSymbol::Hallway}}, 8);
			const auto oldLink = state.AddChunk(room, {{8, 8}, {8, 8},
				{ShapeSymbol::Link, 0, 0, {}, transform.Direction(8)}}, 8);
			for (int x = 1; x <= pattern.width; ++x)
				for (int y = 1; y <= pattern.height; ++y)
				{
					const auto pos = transform.Point({x, y});
					const auto seed = state.Grid().At(pos.x, pos.y).value();
					switch (pattern.At(x, y).input.bottom.symbol)
					{
					case ShapeSymbol::Link: state.SetSeed(seed, oldLink); break;
					case ShapeSymbol::Area: state.SetSeed(seed, oldHall); break;
					case ShapeSymbol::Disable: state.RestrictSeed(seed, room, {}, false); break;
					default: break;
					}
				}
			V20Random random(42);
			Check(state.GrowHall(room, rule, std::span(&transform, 1), limits, random),
				"Obsidian hall shape failed in a legal orientation");
			for (const auto& part : parts)
			{
				const auto bounds = transform.Bounds({part.lower, part.upper});
				const auto expected = state.Owner(state.Grid().At(bounds.lower.x, bounds.lower.y).value());
				Check(expected && expected != oldLink && state.Area(*expected).chunk,
					"New chunk was not placed at the transformed rectangle");
				const auto& newChunk = state.Chunk(*state.Area(*expected).chunk);
				Check(newChunk.part.info.kind == part.info.kind &&
					newChunk.part.upper.x == bounds.upper.x && newChunk.part.upper.y == bounds.upper.y,
					"Chunk type or extent differs from its transformed rule");
				if (part.info.destinationDirection)
					Check(newChunk.part.info.destinationDirection == transform.Direction(*part.info.destinationDirection),
						"New hallway link points in the wrong transformed direction");
			}
		}
	}
}

void TestHallPruning()
{
	const auto transforms = DefaultShapeTransforms();
	const GrowthLimits limits{{{2, 2}, {13, 13}}, {{2, 2}, {13, 13}}};
	for (const bool keepBranch : {false, true})
	{
		GrowthState state(14, 14);
		const auto room = state.AddRoom(true);
		const auto initial = state.AddChunk(room, {{5, 5}, {5, 5}, {ShapeSymbol::Hallway}}, 16);
		const auto opening = state.AddChunk(room, {{5, 6}, {5, 6}, {ShapeSymbol::Link, 0, 0, {}, 8}}, 16);
		auto cell = [&](int x, int y) { return state.Grid().At(x, y).value(); };
		auto chunkAt = [&](int x, int y) { return state.Area(state.Owner(cell(x, y)).value()).chunk.value(); };
		state.SetSeed(cell(5, 5), initial);
		state.SetSeed(cell(5, 6), opening);
		state.RestrictSeed(cell(5, 7), room, {}, false);
		uint64_t seed = 0;
		while (seed < 256 && V20Random(seed).Odds(90) != keepBranch) ++seed;
		Check(seed < 256, "Pruning fixture did not cover the v20 keep-shape roll");
		V20Random random(seed);
		const auto hallRules = HallGrowthRules();
		Check(state.GrowHall(room, hallRules[2], std::span(&transforms[0], 1), limits, random),
			"Could not build the T fixture before pruning");
		Check(state.GrowHall(room, hallRules[0], std::span(&transforms[4], 1), limits, random) &&
			state.GrowHall(room, hallRules[0], std::span(&transforms[5], 1), limits, random),
			"Could not grow both branches of the T fixture");
		const auto middle = chunkAt(5, 6);
		state.MarkHallTerminator(chunkAt(5, 5));
		state.MarkHallTerminator(chunkAt(6, 6));
		Check(state.PruneHall(room, chunkAt(5, 5), 2), "Hall pruning reported loss of connected room");
		Check(!state.Owner(cell(3, 6)) && !state.Owner(cell(7, 6)), "Unused link seeds survived pruning");
		Check(state.Owner(cell(4, 6)).has_value() == keepBranch &&
			state.Chunk(middle).joins[4].has_value() == keepBranch &&
			state.Chunk(middle).joins[6] == chunkAt(6, 6), "Pruning lost a terminating branch or kept a dead end");
		if (keepBranch)
			Check(state.Chunk(chunkAt(4, 6)).delayPruned, "Kept shape did not delay the dead-end prune");
	}
}

void TestRootGrowth()
{
	const auto roots = RootGrowthRules();
	const std::array<double, 7> floors{9, 16, 14, 12, 17, 16, 16};
	const GrowthLimits limits{{{2, 2}, {25, 25}}, {{2, 2}, {25, 25}}};
	const auto transforms = DefaultShapeTransforms();
	Check(roots.size() == floors.size(), "Incomplete v20 root table");
	for (size_t i = 0; i < roots.size(); ++i)
		for (const auto& orientation : transforms)
		{
			GrowthState state(26, 26);
			const auto root = state.AddRoom();
			const auto floor = state.AddArea(root, AreaMode::Floor, 40);
			const auto placement = state.EstablishRoot(root, floor, roots[i], std::span(&orientation, 1), limits);
			Check(placement && state.Volume(floor) == floors[i], "Root geometry lost a square or triangular seed");
			int liquids = 0, cages = 0;
			for (const auto id : state.Room(root).areas)
			{
				if (state.Area(id).mode == AreaMode::Liquid)
				{
					++liquids;
					Check(state.Volume(id) == (i == 5 ? 7 : 6), "Liquid root lost a half seed");
				}
				if (state.Area(id).mode == AreaMode::Cage)
				{
					++cages;
					Check(state.Volume(id) == 1 && state.Area(id).fancyCage, "Inherited cage root metadata changed");
				}
			}
			Check(liquids == (i >= 5) && cages == (i == 6), "Unexpected root area types");
		}
}

void TestDirectSprouts()
{
	const auto transforms = DefaultShapeTransforms();
	const GrowthLimits limits{{{2, 2}, {22, 22}}, {{2, 2}, {22, 22}}};
	const std::array right{0, 7, 4, 1, 8, 5, 2, 9, 6, 3};
	for (const auto& rule : DirectSproutRules())
	{
		const auto pattern = PreprocessShape(rule.rows);
		for (auto transform : transforms)
		{
			transform.origin = {10, 10};
			GrowthState state(23, 23);
			const auto room = state.AddRoom();
			const auto area = state.AddArea(room, AreaMode::Floor, 64);
			for (int x = 1; x <= pattern.width; ++x)
				for (int y = 1; y <= pattern.height; ++y)
				{
					if (pattern.At(x, y).input.bottom.symbol != ShapeSymbol::Area) continue;
					const auto cell = transform.Point({x, y});
					state.SetSeed(state.Grid().At(cell.x, cell.y).value(), area);
				}
			const auto edge = state.SproutDirect(room, rule, std::span(&transform, 1), limits, 32);
			Check(edge && edge->parentArea == area && edge->width == rule.width &&
				edge->direction == transform.Direction(8) && state.PreliminaryEdges().size() == 1,
				"Direct sprout did not create a preliminary room connection");
			auto source = edge->seed.value();
			for (int i = 0; i < edge->width; ++i)
			{
				const auto reachable = state.Grid().Neighbor(source, edge->direction);
				Check(state.Owner(source) == area && reachable.status == NeighborStatus::Found &&
					state.Owner(reachable.id) == edge->childArea,
					"Sprout connection lost a seed opening after reflection");
				if (i + 1 < edge->width) source = state.Grid().Neighbor(source, right[edge->direction]).id;
			}
			Check(state.Volume(edge->childArea) == double(rule.width * 2) &&
				!state.SproutDirect(room, rule, std::span(&transform, 1), limits, 32),
				"Occupied direct sprout was not rejected");
		}
	}
}

void TestHallPass()
{
	GrowthState state(30, 40);
	const auto room = state.AddRoom(true);
	const auto initial = state.AddChunk(room, {{5, 5}, {5, 5}, {ShapeSymbol::Hallway}}, 16);
	const auto link = state.AddChunk(room, {{5, 6}, {5, 6}, {ShapeSymbol::Link, 0, 0, {}, 8}}, 16);
	state.SetSeed(state.Grid().At(5, 5).value(), initial);
	state.SetSeed(state.Grid().At(5, 6).value(), link);
	auto transforms = DefaultShapeTransforms();
	const auto choices = HallGrowthRules();
	const WeightedHallRule weights[] = {{&choices[0], 90}, {&choices[1], 0}, {&choices[4], 55}};
	const GrowthLimits limits{{{2, 2}, {29, 39}}, {{2, 2}, {29, 39}}};
	V20Random random(777), oracle(777);
	oracle.IntRange(1, 3);
	const auto attempts = oracle.IntRange(5, 15);
	const auto trials = state.RunHallGrowthPass(room, true, false, weights, std::span(transforms).first(1), limits, random);
	Check(trials.size() == std::size_t(attempts), "Hall growth used the wrong v20 iteration budget");
	for (const auto& trial : trials)
	{
		Check(trial.rule == choices[0].name && trial.applied, "Hall pass selected a disabled or mismatched rule");
		oracle.Word(); // Weighted selection from the one eligible rule.
		oracle.Word(); // Preserve shape roll on the hallway chunk.
		oracle.Word(); // Preserve shape roll on the new link.
	}
	Check(random.Word() == oracle.Word() && state.Room(room).areas.size() == trials.size() + 2,
		"Hall pass consumed the wrong draws or failed to replace its frontier");
}

void TestGrammarCatalog()
{
	int main = 0, alternate = 0;
	for (const auto& entry : V20GrammarCatalog())
	{
		if (entry.grammar == "OBSIDIAN") ++main;
		else if (entry.grammar == "BOXES_OF_DEATH") ++alternate;
		CheckCatalogRule(CompileCatalogRule(entry));
	}
	Check(main == 728 && alternate == 114, "Incomplete v20 grammar catalog");
	std::cout << "PASS: 842 v20 rules reproduced focal points, area growth and chunk rectangles\n";
}

void TestCatalogFloorGrowth()
{
	const GrowthLimits limits{{{2, 2}, {23, 23}}, {{2, 2}, {23, 23}}};
	const auto transform = DefaultShapeTransforms().front();
	const std::span placement(&transform, 1);
	const auto rules = V20GrammarCatalog();
	for (const auto name : {"GROW_2", "GROW_DIAGONAL_L"})
	{
		const auto entry = std::find_if(rules.begin(), rules.end(), [&](const auto& rule) {
			return rule.grammar == "OBSIDIAN" && rule.name == name;
		});
		Check(entry != rules.end(), "Missing reference floor rule");
		const auto rule = CompileCatalogRule(*entry);
		GrowthState state(24, 24);
		const auto room = state.AddRoom();
		const auto floor = state.AddArea(room, AreaMode::Floor, 40);
		state.SetSeed(state.Grid().At(9, 10).value(), floor);
		state.SetSeed(state.Grid().At(10, 10).value(), floor);
		const auto outside = state.AddArea(state.AddRoom(), AreaMode::Floor, 40);
		const auto obstructed = state.Grid().At(9, 11).value();
		state.SetSeed(obstructed, outside);
		Check(!state.GrowFloor(room, rule, placement, limits) && state.Volume(floor) == 2,
			"Rejected reference floor rule mutated ownership");
		state.SetSeed(obstructed, std::nullopt);
		const auto match = state.GrowFloor(room, rule, placement, limits);
		Check(match && match->transform.origin.x == 8 && match->transform.origin.y == 10 &&
			match->bindings.areas[0] == floor, "Reference floor grew at the wrong attachment");
		int triangles = 0;
		for (const auto seed : state.Area(floor).seeds)
			triangles += state.Grid().Get(seed).diagonal != SeedDiagonal::Square;
		const bool diagonal = std::string_view(name) == "GROW_DIAGONAL_L";
		Check(triangles == (diagonal ? 4 : 0) && state.Volume(floor) == (diagonal ? 22 : 4),
			"Reference floor growth produced the wrong volume");
	}

	const auto entry = std::find_if(rules.begin(), rules.end(), [](const auto& rule) {
		return rule.grammar == "OBSIDIAN" && rule.name == "GROW_SQUEEZE_STRAIGHT_NEW_AREA";
	});
	Check(entry != rules.end(), "Missing v20 new-area rule");
	const auto rule = CompileCatalogRule(*entry);
	GrowthState state(24, 24);
	const auto room = state.AddRoom();
	const auto floor = state.AddArea(room, AreaMode::Floor, 40, 48);
	for (int y = 8; y <= 10; ++y) state.SetSeed(state.Grid().At(9, y).value(), floor);
	Check(!state.GrowFloor(room, rule, placement, limits, false, NewFloorBudget{32, 3}) &&
		state.Room(room).areas.size() == 1, "New floor ignored the source volume requirement");
	state.SetSeed(state.Grid().At(9, 7).value(), floor);
	const auto match = state.GrowFloor(room, rule, placement, limits, false, NewFloorBudget{32, 4});
	const auto& grown = state.Room(room);
	Check(match && grown.areas.size() == 2 && grown.internalConnections.size() == 1,
		"v20 floor rewrite did not create an internal area connection");
	const auto connection = grown.internalConnections.front();
	Check(connection.from == floor && connection.to == grown.areas[1] &&
		state.Volume(floor) == 7 && state.Volume(connection.to) == 6 &&
		state.Area(connection.to).preliminaryHeight == 48 && state.Area(connection.to).maxSize == 35,
		"New v20 floor lost source height, bounds or volume");
}

void TestCatalogWeights()
{
	const auto rules = V20GrammarCatalog();
	auto compile = [&](std::string_view name) {
		const auto entry = std::find_if(rules.begin(), rules.end(), [&](const auto& rule) {
			return rule.grammar == "OBSIDIAN" && rule.name == name;
		});
		Check(entry != rules.end(), "Missing v20 probability fixture");
		return CompileCatalogRule(*entry);
	};
	const auto skewed = compile("GROW_2");
	const auto liquid = compile("GROW_LIQUID_U_ALT_NEW_AREA");
	const V20Style styles[] = {{"liquids", StyleAmount::Rare}};
	const RuleWeightContext context{styles, true, true, true, true, true, false};
	double skewedWeights[] = {50, 100 * (1.0 / 1.5), 100, 150, 200};
	for (uint64_t seed = 0; seed < 64; ++seed)
	{
		V20Random random(seed), reference(seed);
		Check(RollRuleWeight(skewed, context, random) == skewedWeights[reference.IntRange(0, 4)],
			"Grower skewed probability or draw differs");
		const double expected = reference.Odds(75) ? 0 : 15 * (0.28 / 2);
		Check(RollRuleWeight(liquid, context, random) == expected && random.Word() == reference.Word(),
			"Grower liquid style or skip draw differs");
	}
	auto disabled = context;
	disabled.gameAllowed = false;
	V20Random random(42), reference(42);
	reference.Word();
	Check(RollRuleWeight(liquid, disabled, random) == 0 && random.Word() == reference.Word(),
		"Reference rolls skip probability before checking the game");
}

void TestCatalogChunks()
{
	const auto catalog = V20GrammarCatalog();
	auto compile = [&](std::string_view name) {
		const auto rule = std::find_if(catalog.begin(), catalog.end(), [&](const auto& entry) {
			return entry.grammar == "OBSIDIAN" && entry.name == name;
		});
		Check(rule != catalog.end(), "Missing v20 chunk rule");
		return CompileCatalogRule(*rule);
	};
	const auto transform = DefaultShapeTransforms().front();
	const std::span placement(&transform, 1);
	const GrowthLimits limits{{{2, 2}, {25, 25}}, {{2, 2}, {25, 25}}};
	auto placeRow = [](GrowthState& state, AreaId area, int length, int y = 10) {
		for (int x = 10; x < 10 + length; ++x) state.SetSeed(state.Grid().At(x, y).value(), area);
	};
	const auto closet = compile("START_CLOSET_4x2");
	const auto joiner = compile("SPROUT_JOINER_3x2");
	for (bool joins : {false, true})
	{
		GrowthState state(26, 26);
		const auto room = state.AddRoom();
		const auto floor = state.AddArea(room, AreaMode::Floor, 40);
		placeRow(state, floor, joins ? 3 : 4);
		V20Random random(777), reference(777);
		const RoomRuleOptions options{{}, 40};
		const auto result = state.ApplyRoomRule(room, joins ? joiner : closet, placement, limits, random, options);
		Check(result && state.Room(room).areas.size() == 2, "v20 closet or joiner failed to grow");
		const auto area = state.Room(room).areas.back();
		const auto id = state.Area(area).chunk.value();
		const auto& chunk = state.Chunk(id);
		const bool keep = reference.Odds(0);
		Check(chunk.fromArea == floor && chunk.part.info.fromDirection == 2 &&
			state.Volume(area) == (joins ? 6 : 8) && chunk.keepShape == keep && random.Word() == reference.Word(),
			"Unexpected closet or joiner ownership, direction or RNG use");
		if (joins)
		{
			const auto& edge = state.PreliminaryEdges().front();
			Check(edge.joiner == id && !edge.seed && edge.parentArea == floor &&
				edge.childArea == chunk.destinationArea && state.Volume(edge.childArea) == 6 &&
				chunk.part.info.destinationDirection == 8, "Joiner did not connect the parent and child floors");
		}
		else Check(chunk.part.info.usage == "start" && state.PreliminaryEdges().empty(), "Closet lost its start usage");
	}

	const auto explicitJoiner = std::find_if(catalog.begin(), catalog.end(), [](const auto& entry) {
		return entry.grammar == "BOXES_OF_DEATH" && entry.name == "SPROUT_JOINER_1";
	});
	Check(explicitJoiner != catalog.end(), "Missing v20 explicit joiner");
	const auto explicitRule = CompileCatalogRule(*explicitJoiner);
	for (bool flipped : {false, true})
	{
		GrowthState state(26, 26);
		const auto room = state.AddRoom();
		const auto floor = state.AddArea(room, AreaMode::Floor, 40);
		placeRow(state, floor, 5);
		V20Random random(42);
		const ShapeTransform orientation{false, flipped, false};
		const auto result = state.ApplyRoomRule(room, explicitRule, std::span(&orientation, 1), limits, random, {{}, 40});
		Check(result && state.PreliminaryEdges().size() == 1, "Joiner with a declared opening failed placement");
		const auto& edge = state.PreliminaryEdges().front();
		const auto& chunk = state.Chunk(edge.joiner.value());
		Check(edge.seed && state.Grid().Get(*edge.seed).x == 11 && edge.width == 3 && edge.direction == 8,
			"v20 reflection misplaced the explicit joiner opening");
		for (int x = 11; x <= 13; ++x)
		{
			const auto head = *state.Grid().At(x, 11);
			const auto foot = state.Grid().Neighbor(head, edge.direction);
			Check(state.Owner(head) == chunk.area && foot.status == NeighborStatus::Found &&
				state.Owner(foot.id) == edge.childArea, "Joiner portal does not reach its child floor");
		}
	}

	const auto stairs = compile("GROW_STAIRPAIR_4B");
	for (int direction : {1, -1})
	{
		GrowthState state(26, 26);
		const auto room = state.AddRoom();
		const auto floor = state.AddArea(room, AreaMode::Floor, 40, 64);
		placeRow(state, floor, 5);
		int picks = 0;
		const StairInstallContext context{direction, 0, 100,
			[&](const StairPrefabRequest& request, V20Random&) {
				++picks;
				Check(request.seedWidth == 2 && request.seedHeight == 2 && request.shape == "I" &&
					request.resetRanks && request.consistent, "Unexpected v20 stair prefab requirements");
				return StairPrefabChoice{"fixture", 24};
			}};
		const RoomRuleOptions options{NewFloorBudget{32, 5}, {}, &context};
		V20Random random(42), reference(42);
		const auto result = state.ApplyRoomRule(room, stairs, placement, limits, random, options);
		const auto& grown = state.Room(room);
		Check(result && grown.internalConnections.size() == 1 && picks == 1 && grown.areas.size() == 4,
			"Stair rule did not reuse the first chosen prefab");
		const auto& link = grown.internalConnections.front();
		Check(link.from == floor && state.Area(link.to).preliminaryHeight == 64 + direction * 24 &&
			link.stair == state.Area(grown.areas.back()).chunk, "Stair link lost its target elevation or final chunk");
		for (int i = 2; i < 4; ++i)
		{
			const auto& area = state.Area(grown.areas[i]);
			const auto& chunk = state.Chunk(*area.chunk);
			const bool descending = direction < 0;
			Check(area.preliminaryHeight == (descending ? 40 : 64) && chunk.prefab == "fixture" &&
				chunk.flipped == descending && chunk.fromArea == (descending ? link.to : floor) &&
				chunk.destinationArea == (descending ? floor : link.to) &&
				chunk.part.info.fromDirection == (descending ? 8 : 2), "Stair direction or elevation differs from v20");
		}
		for (int i = 0; i < 4; ++i) reference.Word();
		Check(random.Word() == reference.Word(), "Stair rule changed v20 draw ordering");
	}
}

void TestStairPrefabOracle(const char* path)
{
	std::ifstream input(path);
	Check(bool(input), "Cannot open v20 staircase oracle");
	const auto definitions = DoomBoomStairDefinitions();
	std::vector<StairPrefabState> states(definitions.size());
	std::vector<bool> loaded(definitions.size());
	struct Query
	{
		int width, depth;
		std::string env, theme, shape;
		std::map<std::string, double> matches;
		std::vector<std::string> order;
	};
	std::map<int, Query> queries;
	const std::array keywords{"none", "rare", "few", "less", "some", "more", "heaps"};
	V20Style style{"steepness", StyleAmount::Some};
	bool haveProfile = false, matchTheme = false, teleporters = false;
	for (std::string line; std::getline(input, line);)
	{
		std::istringstream row(line);
		row.imbue(std::locale::classic());
		std::string prefix, kind;
		row >> prefix >> kind;
		Check(prefix == "BLOOM_STAIR_ORACLE", "Unrecognized v20 stair reference record");
		if (kind == "state")
		{
			std::string name;
			StairPrefabState state{};
			row >> name >> state.probability >> state.rank;
			const auto def = std::find_if(definitions.begin(), definitions.end(),
				[&](const auto& entry) { return entry.name == name; });
			Check(def != definitions.end(), "Oracle referenced a staircase missing from the native catalog");
			const auto index = std::size_t(def - definitions.begin());
			Check(!loaded[index], "Duplicate staircase in reference state");
			loaded[index] = true;
			states[index] = state;
		}
		else if (kind == "profile")
		{
			std::string amount;
			row >> amount >> matchTheme >> teleporters;
			const auto keyword = std::find(keywords.begin(), keywords.end(), amount);
			Check(!haveProfile && keyword != keywords.end(), "Invalid v20 profile style");
			style.amount = StyleAmount(keyword - keywords.begin());
			haveProfile = true;
		}
		else if (kind == "query")
		{
			int index = 0;
			Query query{};
			row >> index >> query.env >> query.theme >> query.width >> query.depth >> query.shape;
			Check(queries.emplace(index, std::move(query)).second, "Duplicate reference query");
		}
		else if (kind == "match")
		{
			int index = 0;
			std::string name;
			double probability = 0;
			row >> index >> name >> probability;
			auto& query = queries.at(index);
			Check(query.matches.emplace(name, probability).second, "Duplicate reference match");
			query.order.push_back(std::move(name));
		}
		else throw std::runtime_error("Unknown staircase reference record");
		Check(!row.fail(), "Truncated staircase reference record");
	}
	Check(haveProfile && definitions.size() == 87 && queries.size() == 14 &&
		std::all_of(loaded.begin(), loaded.end(), [](bool exists) { return exists; }),
		"Incomplete v20 stair oracle");
	std::size_t count = 0;
	for (const auto& [id, query] : queries)
	{
		const auto matches = MatchStairPrefabs(definitions, states, {query.width, query.depth, query.shape},
			{query.env, query.theme, std::span(&style, 1), matchTheme, teleporters});
		if (matches.size() != query.matches.size())
			throw std::runtime_error("Stair query " + std::to_string(id) + " candidate count differs");
		for (const auto& match : matches)
		{
			const auto found = query.matches.find(std::string(definitions[match.index].name));
			Check(found != query.matches.end() && std::abs(found->second - match.weight) < 1e-12,
				"Stair candidate or probability differs from Fab_find_matches");
		}
		if (!matches.empty())
		{
			std::vector<std::string_view> order(query.order.begin(), query.order.end());
			std::vector<double> weights;
			for (const auto& name : query.order) weights.push_back(query.matches.at(name));
			V20Random random(id), reference(id);
			auto state = states;
			const auto pick = ChooseStairPrefab(definitions, state, {query.width, query.depth, query.shape, false, true},
				{query.env, query.theme, std::span(&style, 1), matchTheme, teleporters}, order, random);
			Check(pick.name == order[reference.WeightedIndex(weights)] && random.Word() == reference.Word(),
				"Prefab choice differed in reference enumeration order");
			const auto higherRank = MatchStairPrefabs(definitions, state, {query.width, query.depth, query.shape},
				{query.env, query.theme, std::span(&style, 1), matchTheme, teleporters});
			Check(higherRank.size() == 1 && definitions[higherRank.front().index].name == pick.name,
				"Consistent stairs did not prioritize their previous prefab");
			ChooseStairPrefab(definitions, state, {query.width, query.depth, query.shape, true, false},
				{query.env, query.theme, std::span(&style, 1), matchTheme, teleporters}, order, random);
			Check(std::none_of(state.begin(), state.end(), [](const auto& prefab) { return prefab.rank != 0; }),
				"New room retained the previous stair preference");
		}
		count += matches.size();
	}
	std::cout << "PASS: " << queries.size() << " v20 staircase queries, " << count << " matching candidates\n";
}

void PrintReferencePoints()
{
	const double bands[] = {8, 24, 40, 72};
	const AxisFit fits[] = {AxisFit(64, 96), AxisFit(64, 80, FitMode::Start),
		AxisFit(64, 80, FitMode::End), AxisFit(64, 80, FitMode::Frame),
		AxisFit(80, 128, FitMode::Bands, bands), AxisFit(64, 32), AxisFit(64, 64.5)};
	const double points[] = {-8, 0, 0.5, 1, 8, 16, 24, 32, 40, 56, 63, 63.5, 64, 72, 80, 88};
	std::cout << std::setprecision(std::numeric_limits<double>::max_digits10);
	for (size_t i = 0; i < std::size(fits); ++i)
		for (const double point : points)
			std::cout << "BLOOM_V20_FIT " << i + 1 << ' ' << point << ' ' << fits[i].Apply(point) << '\n';

	PrefabTransform transform;
	transform.mirrorX = 32;
	transform.xFit = AxisFit(64, 128);
	transform.xScale = 1.25;
	transform.yScale = 0.5;
	transform.zFit = AxisFit(64, 32);
	transform.zScale = 2;
	transform.xOffset = 64;
	transform.yOffset = -16;
	transform.zOffset = 8;
	for (double angle : {0., 90., 180., -90., 22.5})
	{
		transform.rotation = angle;
		const auto point = transform.ApplyXY({8, 32});
		std::cout << "BLOOM_V20_TRANS " << angle << ' ' << point.x << ' ' << point.y <<
			' ' << transform.ApplyZ(40) << '\n';
	}

	for (const auto& rule : HallGrowthRules())
	{
		const auto pattern = PreprocessShape(rule.rows);
		const auto link = pattern.focalPoints[0].value();
		const auto area = pattern.focalPoints[1].value();
		std::cout << "BLOOM_V20_HALL " << rule.name << ' ' << rule.pass << ' ' << rule.probability <<
			' ' << rule.probabilitySkew.value_or(-1) << ' ' << rule.keepShapeProbability.value_or(-1) <<
			' ' << rule.rows << ' ' << link.x << ',' << link.y << ' ' << area.x << ',' << area.y;
		for (const auto& endpoint : rule.links)
			std::cout << ' ' << endpoint.x << ',' << endpoint.y << ',' << endpoint.direction;
		for (const auto& part : LocateHallParts(pattern, rule))
			std::cout << ' ' << (part.info.kind == ShapeSymbol::Hallway ? "hallway" : "link") << ':' <<
				part.lower.x << ',' << part.lower.y << ',' << part.upper.x << ',' << part.upper.y << ',' <<
				part.info.fromDirection.value_or(-1) << ',' << part.info.destinationDirection.value_or(-1) <<
				',' << part.info.keepShapeProbability.value_or(-1);
		std::cout << '\n';
	}
	for (const auto& rule : RootGrowthRules())
	{
		std::cout << "BLOOM_V20_ROOT " << rule.name << ' ' << rule.probability << ' ' << rule.rows << ' ' <<
			(rule.auxiliary.empty() ? "-" : rule.auxiliary) << ' ' << rule.fancyCage;
		for (const auto diagonal : rule.diagonals) std::cout << ' ' << diagonal;
		for (const auto& sym : rule.symmetries)
			std::cout << ' ' << (sym.kind == RootSymmetry::Kind::Mirror ? "mirror" : "rotate") << ':' <<
				sym.first.x << ',' << sym.first.y << ',' << sym.second.x << ',' << sym.second.y << ',' <<
				sym.direction << ',' << sym.width;
		std::cout << '\n';
	}
	for (const auto& rule : DirectSproutRules())
		std::cout << "BLOOM_V20_SPROUT " << rule.name << ' ' << rule.probability << ' ' << rule.rows <<
			' ' << rule.from.x << ',' << rule.from.y << ',' << rule.direction << ',' << rule.width << '\n';
}
}

// Serialize a native store with the algorithm of export_obsidian_v20_data.ps1.
std::string EncodeDataStore(const V20::Store& store)
{
	using V20::Value;
	std::map<const V20::Table*, unsigned> ids;
	std::vector<const V20::Table*> queue;
	auto quote = [](const std::string& text) {
		std::string result = "\"";
		for (const unsigned char ch : text)
		{
			if (ch == '"' || ch == '\\') { result += '\\'; result += char(ch); }
			else if (ch < 32 || ch >= 127)
			{
				char buffer[8];
				std::snprintf(buffer, sizeof(buffer), "\\u%04x", ch);
				result += buffer;
			}
			else result += char(ch);
		}
		return result + '"';
	};
	std::function<std::string(const Value&)> encode = [&](const Value& value) -> std::string {
		switch (value.GetKind())
		{
		case Value::Kind::String: return quote(value.AsString());
		case Value::Kind::Boolean: return value.AsBoolean() ? "true" : "false";
		case Value::Kind::Function: return "{\"$f\":" + quote(value.AsString()) + "}";
		case Value::Kind::Number:
		{
			const double n = value.AsNumber();
			if (std::isnan(n)) return "{\"$n\":\"nan\"}";
			if (std::isinf(n)) return n > 0 ? "{\"$n\":\"inf\"}" : "{\"$n\":\"-inf\"}";
			char buffer[40];
			if (n == std::floor(n) && std::fabs(n) < 9007199254740992.0)
				std::snprintf(buffer, sizeof(buffer), "%lld", (long long)n);
			else
				std::snprintf(buffer, sizeof(buffer), "%.17g", n);
			return buffer;
		}
		case Value::Kind::Table:
		{
			auto [found, inserted] = ids.emplace(value.AsTable(), unsigned(ids.size() + 1));
			if (inserted) queue.push_back(value.AsTable());
			return "{\"$t\":" + std::to_string(found->second) + "}";
		}
		case Value::Kind::Nil: break;
		}
		throw std::runtime_error("Unexpected nil in v20 data");
	};
	std::string out = "{\"roots\":{";
	const char* roots[] = { "GAME", "PARAM", "PREFABS", "OB_CONFIG", "GLOBAL_PARAMETERS", "OB_MODULES" };
	for (size_t i = 0; i < std::size(roots); ++i)
		out += std::string(i ? "," : "") + quote(roots[i]) + ":" + encode(store.Root(roots[i]));
	out += "}}\n";
	for (size_t head = 0; head < queue.size(); ++head)
	{
		const V20::Table* table = queue[head];
		std::string line = "{\"id\":" + std::to_string(ids[table]) + ",\"kv\":[";
		bool first = true;
		for (const auto& [key, value] : table->Pairs())
		{
			line += (first ? "" : ",") + encode(key) + "," + encode(value);
			first = false;
		}
		line += "]";
		if (table->metatable) line += ",\"mt\":" + encode(Value::Of(table->metatable));
		out += line + "}\n";
	}
	return out;
}

void TestDataStore(const char* exportPath)
{
	const auto& store = V20::Store::DoomReference();
	const auto game = store.Root("GAME");
	Check(game.IsTable() && game.AsTable()->Get("format").AsString() == "doom", "v20 GAME data missing");
	Check(game.AsTable()->Get("PARAMETERS").AsTable() == store.Root("PARAM").AsTable(),
		"v20 PARAM lost its identity with GAME.PARAMETERS");
	Check(store.Root("PREFABS").AsTable()->Size() > 800, "v20 prefab definitions missing");
	Check(store.Modules().size() == 4 && store.Modules()[0].name == "doom2" && store.Modules()[1].name == "boom",
		"v20 module order differs");
	const auto encoded = EncodeDataStore(store);
	if (exportPath)
	{
		std::ifstream input(exportPath, std::ios::binary);
		Check(bool(input), "Cannot open v20 data export");
		const std::string reference((std::istreambuf_iterator<char>(input)), std::istreambuf_iterator<char>());
		const size_t tableSection = reference.find("{\"modules\":");
		if (tableSection == std::string::npos || reference.substr(0, tableSection) != encoded)
		{
			size_t at = 0;
			while (at < encoded.size() && at < reference.size() && encoded[at] == reference[at]) ++at;
			const size_t from = at > 160 ? at - 160 : 0;
			std::cerr << "First difference at byte " << at << "\nreference: " << reference.substr(from, 320)
				<< "\nnative:    " << encoded.substr(from, 320) << '\n';
		}
		Check(tableSection != std::string::npos && reference.substr(0, tableSection) == encoded,
			"Native v20 data differs from the reference export");
		std::cout << "PASS: native v20 data store re-encodes byte-identical to the reference export\n";
	}
	std::cout << "PASS: " << store.TableCount() << " v20 data tables with pairs order and shared identity\n";
}

// Number of xoshiro256+ steps after the build reseed that precede the three
// gui.random_int() samples written by the build-stage probe.
uint64_t LocateFixtureRandom(const V20::Store& store)
{
	rapidjson::Document rng;
	const auto section = store.Section("rng");
	rng.Parse<rapidjson::kParseFullPrecisionFlag>(section.data(), section.size());
	Check(!rng.HasParseError() && rng.HasMember("samples") && rng["samples"].Size() == 3, "Fixture has no RNG samples");
	const uint64_t seed = std::stoull(std::string(rng["seed"].GetString()));
	double samples[3];
	for (unsigned i = 0; i < 3; ++i) samples[i] = rng["samples"][i].GetDouble();
	auto asLua = [](uint64_t value) { return double(int64_t(value)); }; // lua_pushinteger
	V20Random random(seed);
	double window[3] = { asLua(random.Unsigned()), asLua(random.Unsigned()), asLua(random.Unsigned()) };
	for (uint64_t steps = 0; steps < 400'000'000; ++steps)
	{
		if (window[0] == samples[0] && window[1] == samples[1] && window[2] == samples[2]) return steps;
		window[0] = window[1];
		window[1] = window[2];
		window[2] = asLua(random.Unsigned());
	}
	throw std::runtime_error("Fixture RNG position not found");
}

void TestBuildFixture(const char* path)
{
	std::ifstream input(path, std::ios::binary);
	Check(bool(input), "Cannot open v20 build fixture");
	const std::string text((std::istreambuf_iterator<char>(input)), std::istreambuf_iterator<char>());
	const auto store = V20::Store::Parse(text);
	const auto level = store->Root("LEVEL");
	Check(level.IsTable() && store->Root("SEEDS").IsTable(), "Fixture lacks LEVEL or SEEDS");
	const uint64_t steps = LocateFixtureRandom(*store);
	std::cout << "PASS: build fixture with " << store->TableCount() << " tables, level "
		<< level.AsTable()->Get("name").AsString() << ", RNG at step " << steps << " after reseed\n";
}

std::string ReadFile(const char* path)
{
	std::ifstream input(path, std::ios::binary);
	Check(bool(input), "Cannot open v20 stage file");
	return std::string((std::istreambuf_iterator<char>(input)), std::istreambuf_iterator<char>());
}

// Runs one ported v20 stage from a recorded entry state, replaying the recorded
// pairs() order, and compares state and RNG with the exit of the same v20 run.

namespace
{
// Doom map lumps of the v20 export.wad written by the same run.
struct WadMapLumps
{
	std::map<std::string, std::vector<uint8_t>> lumps;
};

bool ReadWadMap(const std::string& path, WadMapLumps& out)
{
	std::ifstream in(path, std::ios::binary);
	if (!in) return false;
	std::vector<uint8_t> data((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
	if (data.size() < 12) return false;
	auto u32 = [&](size_t at) { return uint32_t(data[at]) | uint32_t(data[at + 1]) << 8 | uint32_t(data[at + 2]) << 16 | uint32_t(data[at + 3]) << 24; };
	const uint32_t count = u32(4), dir = u32(8);
	bool in_map = false;
	for (uint32_t i = 0; i < count; ++i)
	{
		const size_t e = dir + size_t(i) * 16;
		const uint32_t pos = u32(e), size = u32(e + 4);
		std::string name(reinterpret_cast<const char*>(&data[e + 8]), 8);
		name = name.substr(0, name.find('\0'));
		if (!in_map)
		{
			if ((name.size() == 5 && name.rfind("MAP", 0) == 0) || (name.size() == 4 && name[0] == 'E' && name[2] == 'M')) in_map = true;
			continue;
		}
		if (name == "THINGS" || name == "LINEDEFS" || name == "SIDEDEFS" || name == "VERTEXES" || name == "SECTORS")
			out.lumps[name] = std::vector<uint8_t>(data.begin() + pos, data.begin() + pos + size);
		if (name == "BEHAVIOR" || name == "BLOCKMAP") break;
	}
	return !out.lumps.empty();
}

std::string Name8Text(const std::array<char, 8>& a)
{
	std::string s(a.data(), 8);
	return s.substr(0, s.find('\0'));
}

int CompareMapOutput(V20::Context& c, const std::string& wadPath)
{
	WadMapLumps wad;
	if (!ReadWadMap(wadPath, wad))
	{
		std::cout << "DIFF cannot read map lumps from " << wadPath << '\n';
		return 1;
	}
	namespace D = V20::Csg::Doom;
	// gui.property("error_tex"/"error_flat") from Level_make_level
	const V20::Value error_mat = c.Global("GAME")["MATERIALS"]["_ERROR"];
	V20::Csg::dummy_wall_tex = error_mat["t"].AsString();
	V20::Csg::dummy_plane_tex = (error_mat["f"].IsString() ? error_mat["f"] : error_mat["t"]).AsString();
	D::BeginLevel();
	V20::Csg::CSG_DOOM_Write();
	const D::MapOutput& out = D::Output();

	int failures = 0;
	auto check_count = [&](const char* lump, size_t native, size_t record) {
		const size_t v20 = wad.lumps[lump].size() / record;
		if (native != v20 && !(std::string(lump) == "VERTEXES" && native <= v20))
		{
			std::cout << "DIFF map " << lump << ": native " << native << ", v20 " << v20 << '\n';
			++failures;
			return false;
		}
		return true;
	};
	auto raw = [&](const char* lump, size_t index, size_t record) { return wad.lumps[lump].data() + index * record; };

	// Sector contents, in output order. The backend numbers sectors when a
	// linedef first references them (csg_doom.cc WriteLinedefs), so the v20
	// overlap ambiguity of the lines can also renumber sectors: the sectors
	// must be equal as a set; their order is reported.
	auto sector_text = [](const D::raw_sector_t& v) {
		return std::to_string(v.floor_h) + "/" + std::to_string(v.ceil_h) + "/" + Name8Text(v.floor_tex) + "/" + Name8Text(v.ceil_tex) + "/" +
			   std::to_string(v.light) + "/" + std::to_string(v.special) + "/" + std::to_string(v.tag);
	};
	std::vector<std::string> native_sectors, v20_sectors;
	for (const auto& n : out.sectors) native_sectors.push_back(sector_text(n));
	for (size_t i = 0; i < wad.lumps["SECTORS"].size() / sizeof(D::raw_sector_t); ++i)
	{
		D::raw_sector_t v;
		std::memcpy(&v, raw("SECTORS", i, sizeof(v)), sizeof(v));
		v20_sectors.push_back(sector_text(v));
	}
	bool sectors_identical = native_sectors == v20_sectors;
	if (!sectors_identical && check_count("SECTORS", out.sectors.size(), sizeof(D::raw_sector_t)))
	{
		auto a = native_sectors, b = v20_sectors;
		std::sort(a.begin(), a.end());
		std::sort(b.begin(), b.end());
		size_t moved = 0;
		for (size_t i = 0; i < native_sectors.size(); ++i) moved += native_sectors[i] != v20_sectors[i];
		if (a == b)
			std::cout << "map sectors equal as a set, " << moved << " renumbered" << std::endl;
		else
		{
			std::cout << "DIFF map SECTORS content" << std::endl;
			++failures;
		}
	}
	{
		// native map as a PWAD next to the dump, for geometric comparisons
		std::vector<std::pair<std::string, std::vector<uint8_t>>> lumps;
		auto bytes = [](const auto& v) {
			const uint8_t* p = reinterpret_cast<const uint8_t*>(v.data());
			return std::vector<uint8_t>(p, p + v.size() * sizeof(v[0]));
		};
		for (const char* name : { "MAP01", "THINGS", "LINEDEFS", "SIDEDEFS", "VERTEXES", "SEGS", "SSECTORS", "NODES", "SECTORS", "REJECT", "BLOCKMAP" })
			lumps.push_back({ name, {} });
		lumps[1].second = bytes(out.things);
		lumps[2].second = bytes(out.linedefs);
		lumps[3].second = bytes(out.sidedefs);
		lumps[4].second = bytes(out.vertexes);
		lumps[8].second = bytes(out.sectors);
		std::ofstream f(wadPath.substr(0, wadPath.size() - 10) + "native-map.wad", std::ios::binary);
		auto put32 = [&](uint32_t v) { f.put(char(v)).put(char(v >> 8)).put(char(v >> 16)).put(char(v >> 24)); };
		uint32_t pos = 12;
		for (auto& l : lumps) pos += uint32_t(l.second.size());
		f.write("PWAD", 4);
		put32(uint32_t(lumps.size()));
		put32(pos);
		for (auto& l : lumps) f.write(reinterpret_cast<const char*>(l.second.data()), std::streamsize(l.second.size()));
		uint32_t at = 12;
		for (auto& l : lumps)
		{
			put32(at);
			put32(uint32_t(l.second.size()));
			char name[8] = {};
			std::memcpy(name, l.first.data(), std::min<size_t>(8, l.first.size()));
			f.write(name, 8);
			at += uint32_t(l.second.size());
		}
	}

	// THINGS must be identical.
	if (check_count("THINGS", out.things.size(), sizeof(D::raw_thing_t)) && !out.things.empty() &&
		std::memcmp(out.things.data(), wad.lumps["THINGS"].data(), out.things.size() * sizeof(D::raw_thing_t)) != 0)
	{
		std::cout << "DIFF map THINGS content\n";
		++failures;
	}

	// LINEDEFS/SIDEDEFS/VERTEXES: byte identical, or else geometrically
	// equivalent. v20 orders coincident snags by partition address
	// (HandleOverlaps), so two v20 runs with the same backend input differ
	// in which texture wins on coincident walls and in where colinear lines
	// stay split, one-sided and two-sided (measured with identical backend
	// input: seed 777 18/19 lines, seed 1001 21/20). The native backend uses
	// creation order, one of the orders v20 can produce. Sectors and things
	// must be identical; at most 1% of the lines may differ.
	const bool lines_identical = out.linedefs.size() * sizeof(D::raw_linedef_t) == wad.lumps["LINEDEFS"].size() &&
								 out.sidedefs.size() * sizeof(D::raw_sidedef_t) == wad.lumps["SIDEDEFS"].size() &&
								 std::memcmp(out.linedefs.data(), wad.lumps["LINEDEFS"].data(), wad.lumps["LINEDEFS"].size()) == 0 &&
								 std::memcmp(out.sidedefs.data(), wad.lumps["SIDEDEFS"].data(), wad.lumps["SIDEDEFS"].size()) == 0 &&
								 out.vertexes.size() * sizeof(D::raw_vertex_t) <= wad.lumps["VERTEXES"].size() &&
								 (out.vertexes.empty() || std::memcmp(out.vertexes.data(), wad.lumps["VERTEXES"].data(), out.vertexes.size() * sizeof(D::raw_vertex_t)) == 0);
	size_t only_native = 0, only_v20 = 0, two_sided = 0;
	if (!lines_identical)
	{
		using Key = std::tuple<int, int, int, int, int, int, int, std::string, std::string>;
		// sides name their sector by its contents (renumbering is not a difference)
		auto key_of = [](const D::raw_linedef_t& L, const D::raw_vertex_t* V, size_t nv, const D::raw_sidedef_t* S, size_t ns,
						 const std::vector<std::string>& sectors) {
			auto side = [&](uint16_t i) {
				if (i == 0xFFFF || i >= ns) return std::string("-");
				const D::raw_sidedef_t& s = S[i];
				const std::string sector = s.sector < sectors.size() ? sectors[s.sector] : std::to_string(s.sector);
				return Name8Text(s.upper_tex) + "/" + Name8Text(s.lower_tex) + "/" + Name8Text(s.mid_tex) + "/[" + sector + "]/" +
					   std::to_string(s.y_offset);
			};
			const D::raw_vertex_t a = L.start < nv ? V[L.start] : D::raw_vertex_t{ 0, 0 };
			const D::raw_vertex_t b = L.end < nv ? V[L.end] : D::raw_vertex_t{ 0, 0 };
			return Key(a.x, a.y, b.x, b.y, L.flags, L.type, L.tag, side(L.sidedef1), side(L.sidedef2));
		};
		auto collect = [&](const D::raw_linedef_t* L, size_t nl, const D::raw_vertex_t* V, size_t nv, const D::raw_sidedef_t* S, size_t ns,
						   const std::vector<std::string>& sectors) {
			std::map<Key, int> m;
			for (size_t i = 0; i < nl; ++i) ++m[key_of(L[i], V, nv, S, ns, sectors)];
			return m;
		};
		auto lump_ptr = [&](const char* lump) { return wad.lumps[lump].data(); };
		const auto native_lines = collect(out.linedefs.data(), out.linedefs.size(), out.vertexes.data(), out.vertexes.size(), out.sidedefs.data(), out.sidedefs.size(), native_sectors);
		const auto v20_lines = collect(reinterpret_cast<const D::raw_linedef_t*>(lump_ptr("LINEDEFS")), wad.lumps["LINEDEFS"].size() / sizeof(D::raw_linedef_t),
									   reinterpret_cast<const D::raw_vertex_t*>(lump_ptr("VERTEXES")), wad.lumps["VERTEXES"].size() / sizeof(D::raw_vertex_t),
									   reinterpret_cast<const D::raw_sidedef_t*>(lump_ptr("SIDEDEFS")), wad.lumps["SIDEDEFS"].size() / sizeof(D::raw_sidedef_t), v20_sectors);
		auto subtract = [&](const std::map<Key, int>& a, const std::map<Key, int>& b, size_t& count, const char* label) {
			int shown = 0;
			for (const auto& [k, n] : a)
			{
				const auto it = b.find(k);
				const int extra = n - (it == b.end() ? 0 : it->second);
				if (extra <= 0) continue;
				count += size_t(extra);
				if (std::get<8>(k) != "-") two_sided += size_t(extra);
				if (shown++ < 4)
					std::cout << "  " << label << " (" << std::get<0>(k) << ',' << std::get<1>(k) << ")-(" << std::get<2>(k) << ',' << std::get<3>(k) << ") "
							  << std::get<7>(k) << " | " << std::get<8>(k) << '\n';
			}
		};
		subtract(native_lines, v20_lines, only_native, "native");
		subtract(v20_lines, native_lines, only_v20, "v20   ");
		const size_t limit = std::max<size_t>(32, out.linedefs.size() / 100);
		std::cout << "map linedefs: " << only_native << " only native, " << only_v20 << " only v20, " << two_sided << " two-sided (limit " << limit << ")\n";
		if (only_native > limit || only_v20 > limit)
		{
			std::cout << "DIFF map LINEDEFS beyond the v20 overlap ambiguity\n";
			++failures;
		}
	}
	if (!failures)
	{
		std::cout << (lines_identical && sectors_identical ? "map output identical: " : sectors_identical ? "map output equivalent (sectors and things identical): " : "map output equivalent (sectors equal as a set, things identical): ") << out.sectors.size()
				  << " sectors, " << out.linedefs.size() << " linedefs, " << out.sidedefs.size() << " sidedefs, " << out.vertexes.size() << " vertexes, "
				  << out.things.size() << " things\n";
	}
	return failures;
}
}


// ob_build_setup random parts: the post-setup state of the exit dump with the
// generator stream rewound to the setup entry; the level plans and prefab
// probabilities are recomputed and compared, as is the stream position.
int TestSetupRandom(const char* entryPath, const char* exitPath, const char* pairsPath)
{
	const auto entry = V20::Store::Parse(ReadFile(entryPath));
	const auto exit = V20::Store::Parse(ReadFile(exitPath));
	const std::string log = ReadFile(pairsPath);
	auto c = V20::ContextFromDump(*exit);
	c->random = BloomProc::Obsidian::V20Random(V20::DumpSeed(*entry));
	const uint64_t steps = V20::LocateSamples(*entry) + 3;
	for (uint64_t i = 0; i < steps; ++i) c->random.Word();
	V20::ReplayOrder replay(log, *entry);
	V20::SetOrderProvider(&replay);
	V20::Factory_plan_levels(*c);
	V20::Fab_calc_all_probs(*c);
	V20::SetOrderProvider(nullptr);

	int failures = 0;
	for (const auto& difference : V20::CompareWithDump(*c, *exit))
	{
		std::cout << "DIFF " << difference << std::endl;
		++failures;
	}
	const auto samples = V20::Samples(*exit);
	for (size_t i = 0; i < samples.size(); ++i)
		if (c->RandomInt() != samples[i])
		{
			std::cout << "DIFF RNG sample " << i << std::endl;
			++failures;
		}
	size_t skipped = 0;
	for (const auto& [site, count] : replay.Unconsumed()) skipped += count;
	std::cout << (failures ? "FAIL: " : "PASS: ") << "ob_build_setup random parts (" << replay.Consumed() << " pairs() replayed, " << skipped
			  << " recorded calls of the unported deterministic setup skipped)" << std::endl;
	return failures ? 1 : 0;
}


// Native generation without a v20 run (v20_generate.cpp): the data state at
// the start of Level_make_all (any -EntryAt make_all dump; only data is used
// from it) and a fresh generator stream from the seed. Writes a PWAD with
// every level. V20_OPTIONS="length=few;theme=hell" overrides OB_CONFIG.
// every lump of a WAD by name (the last one wins)
std::map<std::string, std::vector<uint8_t>> ReadWadLumps(const std::string& path)
{
	std::map<std::string, std::vector<uint8_t>> out;
	const std::string text = ReadFile(path.c_str());
	const std::vector<uint8_t> data(text.begin(), text.end());
	if (data.size() < 12) return out;
	auto u32 = [&](size_t at) { return uint32_t(data[at]) | uint32_t(data[at + 1]) << 8 | uint32_t(data[at + 2]) << 16 | uint32_t(data[at + 3]) << 24; };
	const uint32_t count = u32(4), dir = u32(8);
	for (uint32_t i = 0; i < count; ++i)
	{
		const size_t e = dir + size_t(i) * 16;
		const uint32_t pos = u32(e), size = u32(e + 4);
		std::string name(reinterpret_cast<const char*>(&data[e + 8]), 8);
		name = name.substr(0, name.find('\0'));
		out[name] = std::vector<uint8_t>(data.begin() + pos, data.begin() + pos + size);
	}
	return out;
}

// gui.wad_logo_gfx of DOOM.make_cool_gfx against the lumps of a v20
// export.wad. The colormaps come from rand.shuffle at the end of the build,
// so each of the 720 orders of the six candidate colormaps is tried; a
// match of all nine lumps validates the patch and flat writers.
int TestLogoCheck(const char* wadPath)
{
	const auto wad = ReadWadLumps(wadPath);
	auto c = V20::ContextFromData(V20::Store::DoomMakeAll(), 0);
	const V20::Value LGC = c->Global("DOOM")["LEVEL_GFX_COLORS"];
	auto list = [&](const V20::Value& v) {
		std::vector<int> out;
		for (size_t i = 1; i <= v.AsTable()->Length(); ++i) out.push_back(int(v.AsTable()->Get(double(i)).AsNumber()));
		return out;
	};
	std::vector<std::vector<int>> colmaps = { { 0, 2, 191, 189, 187, 235, 233, 223, 221, 219, 216, 213, 210 },
		{ 0, 7, 127, 126, 125, 124, 123, 122, 120, 118, 116, 113 },
		{ 0, 2, 188, 185, 184, 183, 182, 181, 180, 179, 178, 177, 176, 175, 174, 173, 172 }, list(LGC["gold"]), list(LGC["silver"]), list(LGC["iron"]) };
	struct Call
	{
		const char *lump, *kind, *image;
		int W, H, map;
	};
	const Call calls[] = { { "WALL52_1", "p", "PILL", 128, 128, 1 }, { "WALL53_1", "p", "BOLT", 128, 128, 2 }, { "WALL55_1", "p", "RELIEF", 128, 128, 3 },
		{ "WALL52_2", "p", "CARVE", 128, 128, 5 }, { "O_PILL", "f", "PILL", 64, 64, 1 }, { "O_BOLT", "f", "BOLT", 64, 64, 2 },
		{ "O_RELIEF", "f", "RELIEF", 64, 64, 3 }, { "O_CARVE", "f", "CARVE", 64, 64, 4 }, { "O_BLACK", "f", "CARVE", 64, 64, 5 } };
	std::vector<int> order = { 0, 1, 2, 3, 4, 5 };
	int matches = 0;
	do
	{
		V20::Sky::State s;
		V20::Sky::SetColormap(s, 1, colmaps[size_t(order[0])]);
		V20::Sky::SetColormap(s, 2, colmaps[size_t(order[1])]);
		V20::Sky::SetColormap(s, 3, colmaps[size_t(order[2])]);
		V20::Sky::SetColormap(s, 4, list(LGC["iron"]));
		V20::Sky::SetColormap(s, 5, list(LGC["black"]));
		int same = 0;
		for (const Call& call : calls)
		{
			const auto lump = V20::Gfx::LogoGfx(s, call.lump, call.kind, call.image, call.W, call.H, call.map);
			const auto found = wad.find(call.lump);
			if (found != wad.end() && found->second == lump.data) ++same;
		}
		if (same == int(std::size(calls)))
		{
			++matches;
			std::cout << "order " << order[0] << order[1] << order[2] << ": all " << same << " logo lumps byte-identical" << std::endl;
		}
	} while (std::next_permutation(order.begin(), order.end()));
	std::cout << (matches ? "PASS" : "FAIL") << ": logo graphics of " << wadPath << std::endl;
	return matches ? 0 : 1;
}

// PROCINFO of UZBloom: parse a lump and print what the engine derives from it
int TestProcInfo(const char* path)
{
	std::ifstream in(path, std::ios::binary);
	if (!in) throw std::runtime_error(std::string("cannot read ") + path);
	const std::string text((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
	const auto info = BloomProc::ParseProcInfo(text, path);
	std::cout << "enabled " << info.enabled << ", generator " << info.generator << ", seed " << (info.randomSeed ? std::string("random") : std::to_string(info.seed))
			  << ", hub '" << info.hub << "', menu '" << info.menuProcedural << "' / '" << info.menuNormal << "', digest " << std::hex << info.Digest() << std::dec << std::endl;
	for (size_t e = 1; e <= info.episodes.size(); ++e)
	{
		const auto& ep = info.episodes[e - 1];
		std::cout << "episode " << e << " '" << ep.name << "': " << ep.maps << " maps " << ep.MapName(1) << ".." << ep.MapName(ep.maps)
				  << ", levelnum " << ep.levelnum << ", after the last: '" << info.NextMap(int(e), ep.maps) << "', boss '" << ep.boss << "'" << std::endl;
		for (const auto& [k, v] : info.Config(int(e))) std::cout << "  config " << k << " = " << v << std::endl;
		for (const auto& [k, v] : info.Param(int(e))) std::cout << "  param " << k << " = " << v << std::endl;
		std::cout << "  profile " << info.Profile(int(e)) << std::endl;
		for (const auto& [k, v] : info.Director(int(e))) std::cout << "  director " << k << " = " << v << std::endl;
	}
	std::cout << info.MapInfo({"D_RUNNIN", "D_STALKS"});
	return 0;
}

int GenerateNative(const char* dataPath, const char* seedText, const char* outPath)
{
	// "embedded": the data compiled into the port (Store::DoomMakeAll)
	std::unique_ptr<V20::Store> loaded;
	if (std::string_view(dataPath) != "embedded") loaded = V20::Store::Parse(ReadFile(dataPath));
	const V20::Store& data = loaded ? *loaded : V20::Store::DoomMakeAll();
	V20::GenerateOptions options;
	options.seed = std::strtoull(seedText, nullptr, 10);
	if (const char* root = std::getenv("V20_RESOURCE_ROOT")) options.resourceRoot = root;
	else options.resourceRoot = "build-phase127-reference/portable";
	if (const char* text = std::getenv("V20_OPTIONS"))
	{
		std::string list(text);
		size_t start = 0;
		while (start < list.size())
		{
			size_t end = list.find(';', start);
			if (end == std::string::npos) end = list.size();
			const std::string item = list.substr(start, end - start);
			const size_t eq = item.find('=');
			if (eq != std::string::npos) options.config.emplace_back(item.substr(0, eq), item.substr(eq + 1));
			start = end + 1;
		}
	}
	if (const char* text = std::getenv("V20_PARAMS"))
	{
		std::string list(text);
		size_t start = 0;
		while (start < list.size())
		{
			size_t end = list.find(';', start);
			if (end == std::string::npos) end = list.size();
			const std::string item = list.substr(start, end - start);
			const size_t eq = item.find('=');
			if (eq != std::string::npos) options.param.emplace_back(item.substr(0, eq), item.substr(eq + 1));
			start = end + 1;
		}
	}
	// UZBloom episode extension: V20_EPISODE="maps:level" plans that many maps
	// and builds one of them
	if (const char* text = std::getenv("V20_EPISODE"))
	{
		options.episodeMaps = std::atoi(text);
		if (const char* colon = std::strchr(text, ':')) options.buildLevel = std::atoi(colon + 1);
	}
	// V20_MEMORY_RESOURCES=1: prefab WADs are handed over as bytes, as the engine
	// reads them from uzbloom.pk3
	if (std::getenv("V20_MEMORY_RESOURCES"))
	{
		const std::string root = options.resourceRoot;
		options.loadResource = [root](const std::string& path, std::vector<uint8_t>& out) {
			std::ifstream in(root + "/" + path, std::ios::binary);
			if (!in) return false;
			out.assign(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
			return true;
		};
	}
	// UZBloom Advanced: V20_DIRECTOR="advanced[;circularity=0.8;pattern=hub;...]"
	if (const char* text = std::getenv("V20_DIRECTOR"))
	{
		std::string list(text);
		// "classic": the classic profile, analysed by Director_verify
		options.director.enabled = list.rfind("advanced", 0) == 0 || list.rfind("classic", 0) == 0;
		options.director.plan = list.rfind("advanced", 0) == 0;
		size_t start = 0;
		while (start < list.size())
		{
			size_t end = list.find(';', start);
			if (end == std::string::npos) end = list.size();
			const std::string item = list.substr(start, end - start);
			const size_t eq = item.find('=');
			if (eq != std::string::npos)
			{
				const std::string key = item.substr(0, eq), value = item.substr(eq + 1);
				if (key == "pattern") options.director.pattern = value;
				else if (key == "pattern2") options.director.pattern2 = value;
				else if (!V20::DirectorSetOption(options.director, key, std::atof(value.c_str())))
					std::cerr << "unknown director option " << key << "\n";
			}
			start = end + 1;
		}
	}
	const std::string path(dataPath);
	bool firstUse = true;
	const auto game = V20::GenerateAccepted(
		[&]() -> std::unique_ptr<V20::Store> {
			// the first attempt reads the data as plain Generate did; later
			// attempts need a fresh copy (generation changes the tables)
			if (firstUse && path != "embedded" && loaded)
			{
				firstUse = false;
				return std::move(loaded);
			}
			firstUse = false;
			return path == "embedded" ? V20::Store::DoomMakeAllCopy() : V20::Store::Parse(ReadFile(path.c_str()));
		},
		options);
	for (const auto& level : game.levels)
		if (level.director) std::cout << level.director->Text();

	// all levels in one PWAD: concatenate the per-map directories
	std::vector<std::pair<std::string, std::vector<uint8_t>>> lumps;
	for (const auto& level : game.levels)
	{
		const auto wad = level.prebuiltFile.empty() ? V20::WriteMapWad(level.map, level.name) : V20::TransferMapWad(level.prebuiltFile, level.prebuiltMap, level.name);
		auto u32 = [&](size_t at) { return uint32_t(wad[at]) | uint32_t(wad[at + 1]) << 8 | uint32_t(wad[at + 2]) << 16 | uint32_t(wad[at + 3]) << 24; };
		const uint32_t count = u32(4), dir = u32(8);
		for (uint32_t i = 0; i < count; ++i)
		{
			const size_t e = dir + size_t(i) * 16;
			std::string name(reinterpret_cast<const char*>(&wad[e + 8]), 8);
			name = name.substr(0, name.find('\0'));
			lumps.push_back({ name, std::vector<uint8_t>(wad.begin() + u32(e), wad.begin() + u32(e) + u32(e + 4)) });
		}
		const auto& out = level.map;
		std::cout << level.name << ": " << out.sectors.size() << " sectors, " << out.linedefs.size() << " linedefs, " << out.sidedefs.size()
				  << " sidedefs, " << out.vertexes.size() << " vertexes, " << out.things.size() << " things" << std::endl;
	}
	for (const auto& patch : game.skyPatches)
	{
		std::cout << "sky patch " << patch.name << " " << patch.width << "x" << patch.height << std::endl;
		// palette indices, row major, for inspection
		std::ofstream raw(std::string(outPath) + "." + patch.name + ".raw", std::ios::binary);
		raw.write(reinterpret_cast<const char*>(patch.pixels.data()), std::streamsize(patch.pixels.size()));
	}
	// generated graphics as v20 writes them: plain lumps (TITLEPIC, INTERPIC)
	// before the maps, then the patch and flat sections (Doom::WriteSections)
	std::vector<std::pair<std::string, std::vector<uint8_t>>> front, patches, flats;
	for (const auto& patch : game.skyPatches) patches.push_back({ patch.name, V20::Sky::DoomPatch(patch) });
	for (const auto& g : game.graphics)
		(g.section == 'P' ? patches : g.section == 'F' ? flats : front).push_back({ g.name, g.data });
	lumps.insert(lumps.begin(), front.begin(), front.end());
	if (!patches.empty())
	{
		lumps.push_back({ "PP_START", {} });
		lumps.insert(lumps.end(), patches.begin(), patches.end());
		lumps.push_back({ "PP_END", {} });
	}
	if (!flats.empty())
	{
		lumps.push_back({ "FF_START", {} });
		lumps.insert(lumps.end(), flats.begin(), flats.end());
		lumps.push_back({ "F_END", {} });
	}
	std::ofstream f(outPath, std::ios::binary);
	auto put32 = [&](uint32_t v) { f.put(char(v)).put(char(v >> 8)).put(char(v >> 16)).put(char(v >> 24)); };
	uint32_t pos = 12;
	for (auto& l : lumps) pos += uint32_t(l.second.size());
	f.write("PWAD", 4);
	put32(uint32_t(lumps.size()));
	put32(pos);
	for (auto& l : lumps) f.write(reinterpret_cast<const char*>(l.second.data()), std::streamsize(l.second.size()));
	uint32_t at = 12;
	for (auto& l : lumps)
	{
		put32(at);
		put32(uint32_t(l.second.size()));
		char name[8] = {};
		std::memcpy(name, l.first.data(), std::min<size_t>(8, l.first.size()));
		f.write(name, 8);
		at += uint32_t(l.second.size());
	}
	std::cout << "generated " << outPath << " from seed " << options.seed << std::endl;
	return 0;
}

int TestStage(std::string_view stage, const char* entryPath, const char* exitPath, const char* pairsPath)
{
	const auto entry = V20::Store::Parse(ReadFile(entryPath));
	const auto exit = V20::Store::Parse(ReadFile(exitPath));
	const std::string log = ReadFile(pairsPath);
	auto c = V20::ContextFromDump(*entry);
	// gui.begin_level() runs before Level_build_it
	V20::Csg::CSG_begin_level();
	// v20 resources (wad-fab prefabs) of the reference install
	if (const char* root = std::getenv("V20_RESOURCE_ROOT")) c->resourceRoot = root;
	else c->resourceRoot = "build-phase127-reference/portable";
	c->traceGrower = true;
	V20::ReplayOrder replay(log, *entry);
	V20::SetOrderProvider(&replay);
	V20::Table* LEVEL = c->Global("LEVEL").IsTable() ? c->Global("LEVEL").AsTable() : nullptr;
	struct TraceWriter
	{
		V20::Context& c;
		std::string path;
		~TraceWriter()
		{
			std::ofstream out(path, std::ios::binary);
			for (const auto& line : c.trace) out << line << "\n";
		}
	} traceWriter{ *c, std::string(exitPath) + ".native-grower-trace.log" };
	std::vector<double> randomValues;
	c->randomLog = &randomValues;
	struct RandomWriter
	{
		std::vector<double>& values;
		std::string path;
		~RandomWriter()
		{
			std::ofstream out(path, std::ios::binary);
			char buffer[40];
			for (const double v : values)
			{
				std::snprintf(buffer, sizeof(buffer), "%.17g", v);
				out << buffer << "\n";
			}
		}
	} randomWriter{ randomValues, std::string(exitPath) + ".native-random.log" };
	std::vector<std::string> backendLines;
	c->backendLog = &backendLines;
	if (stage.starts_with("Level_build_it@"))
	{
		c->stopAfter = std::string(stage.substr(std::string_view("Level_build_it@").size()));
		try
		{
			V20::Level_build_it(*c, LEVEL, c->Global("SEEDS").AsTable());
			throw std::runtime_error("Stage cut not reached");
		}
		catch (const V20::Context::StopStage&) {}
	}
	else if (stage.starts_with("Level_make_all@"))
	{
		// Episode and level preparation from the end of ob_build_setup (dump
		// taken with -EntryAt make_all) up to a statement of Level_make_all,
		// or into Level_make_level / Level_build_it.
		c->stopAfter = std::string(stage.substr(std::string_view("Level_make_all@").size()));
		// "<statement>#N": the N-th execution (later levels)
		if (const size_t hash = c->stopAfter.rfind('#'); hash != std::string::npos)
		{
			c->stopAfterCount = std::stoi(c->stopAfter.substr(hash + 1));
			c->stopAfter.resize(hash);
		}
		try
		{
			V20::Level_make_all(*c);
			throw std::runtime_error("Stage cut not reached");
		}
		catch (const V20::Context::StopStage&) {}
	}
	else if (stage == "Level_init") V20::Level_init(*c, LEVEL);
	else if (stage.starts_with("Area_create_rooms@"))
	{
		// Level_build_it up to a statement inside Area_create_rooms.
		V20::Level_init(*c, LEVEL);
		c->stopAfter = std::string(stage.substr(std::string_view("Area_create_rooms@").size()));
		try
		{
			V20::Area_create_rooms(*c, LEVEL, c->Global("SEEDS").AsTable());
			if (!c->stopAfter.empty() && c->stopAfter != "Area_create_rooms(LEVEL, SEEDS)")
				throw std::runtime_error("Stage cut not reached");
		}
		catch (const V20::Context::StopStage&) {}
	}
	else throw std::runtime_error("Unknown v20 stage " + std::string(stage));
	V20::SetOrderProvider(nullptr);

	int failures = 0;
	const auto differences = V20::CompareWithDump(*c, *exit);
	for (const auto& difference : differences) std::cout << "DIFF " << difference << '\n';
	failures += int(differences.size());
	const auto samples = V20::Samples(*exit);
	for (size_t i = 0; i < samples.size(); ++i)
	{
		const double native = c->RandomInt();
		if (native != samples[i])
		{
			std::cout << "DIFF RNG sample " << i << ": native " << native << ", v20 " << samples[i] << '\n';
			++failures;
		}
	}
	{
		// gui.add_brush / gui.add_entity, when the capture recorded them
		const std::string recordedPath = (std::filesystem::path(exitPath).parent_path() / "v20-backend.log").string();
		std::ifstream recorded(recordedPath, std::ios::binary);
		if (recorded)
		{
			std::vector<std::string> v20Lines;
			for (std::string line; std::getline(recorded, line);)
			{
				if (!line.empty() && line.back() == '\r') line.pop_back();
				v20Lines.push_back(line);
			}
			std::ofstream native(std::string(exitPath) + ".native-backend.log", std::ios::binary);
			for (const auto& line : backendLines) native << line << "\n";
			const size_t common = std::min(v20Lines.size(), backendLines.size());
			size_t first = common;
			for (size_t i = 0; i < common; ++i)
				if (v20Lines[i] != backendLines[i])
				{
					first = i;
					break;
				}
			if (first != common || v20Lines.size() != backendLines.size())
			{
				std::cout << "DIFF backend output: " << backendLines.size() << " native calls, " << v20Lines.size() << " v20 calls";
				if (first < common) std::cout << ", first difference at call " << first + 1 << "\n  native " << backendLines[first].substr(0, 300) << "\n  v20    " << v20Lines[first].substr(0, 300);
				std::cout << '\n';
				++failures;
			}
			else
				std::cout << "backend output: " << backendLines.size() << " calls identical\n";
		}
	}
	{
		// Doom map written by the CSG backend, when the capture kept the WAD
		const std::string wadPath = (std::filesystem::path(exitPath).parent_path() / "export.wad").string();
		if ((stage == "Level_build_it@Item_add_pickups(LEVEL)" || stage == "Level_make_all@Item_add_pickups(LEVEL)") && std::filesystem::exists(wadPath)) failures += CompareMapOutput(*c, wadPath);
		// generated sky patches (gui.fsky_write) against the same run's WAD
		// (only a capture that let v20 finish the WAD has the patch section)
		const auto wad = std::filesystem::exists(wadPath) ? ReadWadLumps(wadPath) : std::map<std::string, std::vector<uint8_t>>{};
		// generated pictures (gui.title_write: INTERPIC, TITLEPIC)
		for (const auto& line : c->log)
			if (line.rfind("title background: ", 0) == 0) std::cout << line << '\n';
		if (wad.count("PP_START"))
			for (const auto& g : c->gfxLumps)
			{
				if (g.section) continue;
				const auto found = wad.find(g.name);
				if (found != wad.end() && found->second == g.data)
				{
					std::cout << "picture " << g.name << ": byte-identical (" << g.data.size() << " bytes)\n";
					continue;
				}
				size_t diff = 0;
				if (found != wad.end())
					for (size_t i = 0; i < std::min(found->second.size(), g.data.size()); ++i) diff += found->second[i] != g.data[i];
				std::cout << "DIFF picture " << g.name << (found == wad.end() ? " missing from the v20 WAD" : " differs: " + std::to_string(diff) + " bytes")
						  << '\n';
				std::ofstream(std::filesystem::path(exitPath).parent_path() / ("native-" + g.name + ".lmp"), std::ios::binary)
					.write(reinterpret_cast<const char*>(g.data.data()), std::streamsize(g.data.size()));
				++failures;
			}
		if (!c->sky.patches.empty() && wad.count("PP_START"))
		{
			for (const auto& patch : c->sky.patches)
			{
				const auto found = wad.find(patch.name);
				if (found != wad.end() && found->second == V20::Sky::DoomPatch(patch))
					std::cout << "sky patch " << patch.name << ": byte-identical (" << found->second.size() << " bytes)\n";
				else
				{
					std::cout << "DIFF sky patch " << patch.name << (found == wad.end() ? " missing from the v20 WAD\n" : " differs\n");
					++failures;
				}
			}
		}
	}
	for (const auto& [site, count] : replay.Unconsumed())
	{
		std::cout << "DIFF " << count << " recorded pairs() not reproduced at " << site << '\n';
		++failures;
	}
	std::cout << (failures ? "FAIL: " : "PASS: ") << "v20 stage " << stage << " (" << replay.Consumed()
		<< " pairs() replayed, state and RNG compared with the same v20 run)\n";
	return failures ? 1 : 0;
}

#ifdef _WIN32
// Crash diagnostics for the corpus: print the faulting stack with DbgHelp.
#define NOMINMAX
#include <windows.h>
#include <dbghelp.h>
#pragma comment(lib, "dbghelp.lib")
namespace
{
LONG WINAPI PrintCrashStack(EXCEPTION_POINTERS* info)
{
	HANDLE process = GetCurrentProcess();
	SymSetOptions(SYMOPT_LOAD_LINES | SYMOPT_UNDNAME);
	SymInitialize(process, nullptr, TRUE);
	CONTEXT context = *info->ContextRecord;
	STACKFRAME64 frame{};
	frame.AddrPC.Offset = context.Rip;
	frame.AddrPC.Mode = AddrModeFlat;
	frame.AddrFrame.Offset = context.Rbp;
	frame.AddrFrame.Mode = AddrModeFlat;
	frame.AddrStack.Offset = context.Rsp;
	frame.AddrStack.Mode = AddrModeFlat;
	std::fprintf(stderr, "CRASH: exception 0x%08lx\n", info->ExceptionRecord->ExceptionCode);
	for (int depth = 0; depth < 40; ++depth)
	{
		if (!StackWalk64(IMAGE_FILE_MACHINE_AMD64, process, GetCurrentThread(), &frame, &context, nullptr, SymFunctionTableAccess64, SymGetModuleBase64, nullptr))
			break;
		char buffer[sizeof(SYMBOL_INFO) + 512] = {};
		auto* symbol = reinterpret_cast<SYMBOL_INFO*>(buffer);
		symbol->SizeOfStruct = sizeof(SYMBOL_INFO);
		symbol->MaxNameLen = 511;
		DWORD64 displacement = 0;
		IMAGEHLP_LINE64 line{};
		line.SizeOfStruct = sizeof(line);
		DWORD lineDisplacement = 0;
		const bool named = SymFromAddr(process, frame.AddrPC.Offset, &displacement, symbol);
		const bool lined = SymGetLineFromAddr64(process, frame.AddrPC.Offset, &lineDisplacement, &line);
		std::fprintf(stderr, "  #%d %s %s:%lu\n", depth, named ? symbol->Name : "?", lined ? line.FileName : "?", lined ? line.LineNumber : 0);
	}
	std::fflush(stderr);
	return EXCEPTION_EXECUTE_HANDLER;
}
}
#endif

int main(int argc, char** argv)
{
#ifdef _WIN32
	SetUnhandledExceptionFilter(PrintCrashStack);
#endif
	try
	{
		if (argc == 5 && std::string_view(argv[1]) == "--generate") return GenerateNative(argv[2], argv[3], argv[4]);
		if (argc == 3 && std::string_view(argv[1]) == "--logo-check") return TestLogoCheck(argv[2]);
		if (argc == 3 && std::string_view(argv[1]) == "--procinfo") return TestProcInfo(argv[2]);
		if (argc == 5 && std::string_view(argv[1]) == "--setup-random") return TestSetupRandom(argv[2], argv[3], argv[4]);
		if (argc == 6 && std::string_view(argv[1]) == "--stage")
			return TestStage(argv[2], argv[3], argv[4], argv[5]);
		if (argc == 3 && std::string_view(argv[1]) == "--locate")
		{
			// xoshiro256+ position (draws since the seed) of a v20 dump
			const auto dump = V20::Store::Parse(ReadFile(argv[2]));
			std::cout << V20::LocateSamples(*dump) << std::endl;
			return 0;
		}
		if (argc == 3 && std::string_view(argv[1]) == "--build-fixture")
		{
			TestBuildFixture(argv[2]);
			return 0;
		}
		if (argc == 3 && std::string_view(argv[1]) == "--data-export")
		{
			TestDataStore(argv[2]);
			return 0;
		}
		if (argc == 2 && std::string_view(argv[1]) == "--reference-points")
		{
			PrintReferencePoints();
			return 0;
		}
		if (argc == 3 && std::string_view(argv[1]) == "--stair-oracle")
		{
			TestStairPrefabOracle(argv[2]);
			return 0;
		}
		TestRandom();
		TestRandomDecisions();
		TestFit();
		TestBrush();
		TestRegionSplit();
		TestRegionGaps();
		TestCsgPartitionTree();
		TestCsgReachability();
		TestDoomSector();
		TestSeedFootprints();
		TestSeedGrid();
		TestHallShapes();
		TestShapeTransforms();
		TestGrowthFocals();
		TestHallInstallation();
		TestHallOrientations();
		TestHallPruning();
		TestRootGrowth();
		TestDirectSprouts();
		TestHallPass();
		TestGrammarCatalog();
		TestCatalogFloorGrowth();
		TestCatalogWeights();
		TestCatalogChunks();
		TestDataStore(nullptr);
#ifdef BLOOM_TEST_OBSIDIAN_V20
		std::cout << "PASS: 4,096 mixed sequences against pinned v20 C++ RNG\n";
#endif
		std::cout << "PASS: deterministic RNG, prefab fit, brush planes, ray, region partitions and seed footprints\n";
		return 0;
	}
	catch (const std::exception& error)
	{
		std::cerr << error.what() << '\n';
		return 1;
	}
}
