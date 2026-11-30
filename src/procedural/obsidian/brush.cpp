// SPDX-License-Identifier: GPL-3.0-or-later
// Adapted from Obsidian v20 csg_main.cc, csg_bsp.cc and lib_util.cc.
// Copyright (C) 2021-2022 The OBSIDIAN Team
// Copyright (C) 2006-2017 Andrew Apted
// The original is GPL-2.0-or-later. This port uses the GPLv3 option.
#include "brush.h"

#include <algorithm>
#include <cmath>
#include <iterator>
#include <limits>
#include <stdexcept>

namespace BloomProc::Obsidian
{
namespace
{
constexpr double SnagEpsilon = 0.001;
constexpr double HeightEpsilon = 0.01;
constexpr double ExtremeHeight = 32000;

double Length(Point2 a, Point2 b)
{
	const double dx = b.x - a.x, dy = b.y - a.y;
	const double length = std::sqrt(dx * dx + dy * dy);
	if (!(length > 0) || !std::isfinite(length))
		throw std::invalid_argument("Invalid CSG partition");
	return length;
}

int SideOf(double distance)
{
	return (distance > SnagEpsilon) - (distance < -SnagEpsilon);
}

double Cap(const std::optional<BrushPlane>& plane, double missing)
{
	return plane ? plane->height : missing;
}

double Height(const std::optional<BrushPlane>& plane, Point2 at, double missing)
{
	return plane ? plane->HeightAt(at) : missing;
}
}

double BrushSlope::HeightAt(Point2 point) const
{
	if (std::abs(normal.z) < 0.01) return 0;
	if (std::abs(normal.z) > 0.999) return origin.z;
	const double x = normal.x * (point.x - origin.x);
	const double y = normal.y * (point.y - origin.y);
	return origin.z - (x + y) / normal.z;
}

double BrushPlane::HeightAt(Point2 point) const
{
	return slope ? slope->HeightAt(point) : height;
}

double Partition::SignedDistance(Point2 point) const
{
	const double dx = end.x - start.x;
	const double dy = end.y - start.y;
	return ((point.x - start.x) * dy - (point.y - start.y) * dx) / Length(start, end);
}

double Partition::Along(Point2 point) const
{
	return ((point.x - start.x) * (end.x - start.x) +
		(point.y - start.y) * (end.y - start.y)) / Length(start, end);
}

Point2 Partition::AtDistance(double distance) const
{
	const double length = Length(start, end);
	return {start.x + distance * (end.x - start.x) / length,
		start.y + distance * (end.y - start.y) / length};
}

void Brush::Validate() const
{
	constexpr double epsilon = 0.001;
	if (edges.size() < 3) throw std::invalid_argument("Brush needs at least three edges");
	for (const auto* plane : {&top, &bottom})
	{
		if (!*plane) continue;
		if (!std::isfinite((*plane)->height))
			throw std::invalid_argument("Invalid brush height");
		if (const auto& slope = (*plane)->slope)
			for (const auto& point : {slope->origin, slope->normal})
				if (!std::isfinite(point.x) || !std::isfinite(point.y) || !std::isfinite(point.z))
					throw std::invalid_argument("Invalid brush slope");
	}

	double twiceArea = 0;
	const auto origin = edges.front().start;
	for (size_t i = 0; i < edges.size(); ++i)
	{
		const auto a = edges[i].start;
		const auto b = edges[(i + 1) % edges.size()].start;
		const Partition edge{a, b};
		if (!std::isfinite(a.x) || !std::isfinite(a.y) ||
			std::hypot(b.x - a.x, b.y - a.y) < epsilon)
			throw std::invalid_argument("Degenerate brush edge");
		for (const auto& point : edges)
			if (edge.SignedDistance(point.start) > epsilon)
				throw std::invalid_argument("Brush winding must be convex and counterclockwise");
		twiceArea += (a.x - origin.x) * (b.y - origin.y) - (a.y - origin.y) * (b.x - origin.x);
		if (bottom && top && !(top->HeightAt(a) > bottom->HeightAt(a)))
			throw std::invalid_argument("Brush planes cross or touch");
	}
	if (!std::isfinite(twiceArea) || twiceArea <= epsilon)
		throw std::invalid_argument("Degenerate brush polygon");
}

bool Brush::Contains(BrushPoint point) const
{
	constexpr double epsilon = 0.01;
	const Point2 xy{point.x, point.y};
	for (size_t i = 0; i < edges.size(); ++i)
		if (Partition{edges[i].start, edges[(i + 1) % edges.size()].start}.SignedDistance(xy) > epsilon)
			return false;
	return (!bottom || point.z >= bottom->HeightAt(xy) - epsilon) &&
		(!top || point.z <= top->HeightAt(xy) + epsilon);
}

bool Brush::IntersectsRay(BrushPoint start, BrushPoint end) const
{
	auto interpolate = [](BrushPoint a, BrushPoint b, double fraction) -> BrushPoint
	{
		return {float(a.x + (b.x - a.x) * fraction), float(a.y + (b.y - a.y) * fraction),
			float(a.z + (b.z - a.z) * fraction)};
	};
	for (size_t i = 0; i < edges.size(); ++i)
	{
		const Partition edge{edges[i].start, edges[(i + 1) % edges.size()].start};
		const double a = edge.SignedDistance({start.x, start.y});
		const double b = edge.SignedDistance({end.x, end.y});
		if (a > 0 && b > 0) return false;
		if (a <= 0 && b <= 0) continue;
		const auto cut = interpolate(start, end, a / (a - b));
		if (a > 0) start = cut;
		else end = cut;
	}
	// v20 samples the planes at the first clipped endpoint.
	const Point2 first{start.x, start.y};
	return (!bottom || std::max(start.z, end.z) >= bottom->HeightAt(first) - 0.1) &&
		(!top || std::min(start.z, end.z) <= top->HeightAt(first) + 0.1);
}

PartitionSide Classify(const Brush& brush, const Partition& partition)
{
	bool front = false, back = false;
	for (const auto& edge : brush.edges)
	{
		const int side = SideOf(partition.SignedDistance(edge.start));
		front |= side > 0;
		back |= side < 0;
		if (front && back) return PartitionSide::Spanning;
	}
	return back ? PartitionSide::Back : PartitionSide::Front;
}

Brush FitFlatBrush(Brush brush, const PrefabTransform& transform)
{
	if (!(transform.xScale > 0 && transform.yScale > 0 && transform.zScale > 0))
		throw std::invalid_argument("Prefab brush scale must be positive");
	for (auto* plane : {&brush.bottom, &brush.top})
	{
		if (!*plane) continue;
		if ((*plane)->slope) throw std::invalid_argument("Sloped prefab cap needs slope fitting");
		(*plane)->height = transform.ApplyZ((*plane)->height);
	}
	for (auto& edge : brush.edges) edge.start = transform.ApplyXY(edge.start);
	if (transform.mirrorX.has_value() != transform.mirrorY.has_value() && !brush.edges.empty())
	{
		const auto first = brush.edges.front().start;
		for (size_t i = 1; i < brush.edges.size(); ++i)
			brush.edges[i - 1].start = brush.edges[i].start;
		brush.edges.back().start = first;
		std::reverse(brush.edges.begin(), brush.edges.end());
	}
	brush.Validate();
	return brush;
}

// csg_bsp.cc CreateRegion / HasFlattened. Keep exact coordinates after
// rejecting coincident vertices at the output format's quantization scale.
std::optional<CsgRegion> MakeBrushRegion(const Brush& brush, std::size_t id, double grid)
{
	if (!(grid > 0) || !std::isfinite(grid))
		throw std::invalid_argument("Invalid CSG region quantization");
	if (brush.flags & (Detail | NoClip | NoDraw)) return std::nullopt;
	if (const auto entity = brush.fields.find("link_entity");
		entity != brush.fields.end() && !entity->second.empty()) return std::nullopt;
	brush.Validate();

	CsgRegion region{{}, {id}};
	const auto count = brush.edges.size();
	region.snags.reserve(count);
	const double inf = std::numeric_limits<double>::infinity();
	Point2 minimum{inf, inf}, maximum{-inf, -inf};
	Point2 left{inf, 0}, right{-inf, 0};
	for (std::size_t index = count; index-- > 0;)
	{
		const auto source = index == 0 ? count - 1 : index - 1;
		const auto first = brush.edges[index].start;
		const auto second = brush.edges[source].start;
		const Point2 q1{std::round(first.x / grid), std::round(first.y / grid)};
		const Point2 q2{std::round(second.x / grid), std::round(second.y / grid)};
		if (q1.x == q2.x && q1.y == q2.y) continue;
		region.snags.push_back({first, second, {{id, source}}, {}});
		minimum.x = std::min({minimum.x, q1.x, q2.x});
		minimum.y = std::min({minimum.y, q1.y, q2.y});
		maximum.x = std::max({maximum.x, q1.x, q2.x});
		maximum.y = std::max({maximum.y, q1.y, q2.y});
		for (const auto point : {first, second})
		{
			if (point.x < left.x) left = point;
			if (point.x > right.x) right = point;
		}
	}
	const double distance = grid / 1.98;
	if (region.snags.size() < 3 || maximum.x <= minimum.x || maximum.y <= minimum.y ||
		std::abs(right.x - left.x) < distance) return std::nullopt;
	const Partition longest{left, right};
	const bool flattened = std::all_of(region.snags.begin(), region.snags.end(), [&](const auto& snag) {
		return std::abs(longest.SignedDistance(snag.start)) <= distance &&
			std::abs(longest.SignedDistance(snag.end)) <= distance;
	});
	if (flattened) return std::nullopt;
	return region;
}

// csg_bsp.cc DivideOneSnag and DivideOneRegion. Snags may be unordered.
RegionSplit SplitRegion(CsgRegion region, const Partition& partition, size_t partitionId)
{
	if (region.snags.size() < 3) throw std::invalid_argument("Degenerate CSG region");
	bool hasFront = false, hasBack = false;
	struct Distances { double start, end; };
	std::vector<Distances> distances;
	distances.reserve(region.snags.size());
	for (auto& snag : region.snags)
	{
		const auto a = partition.SignedDistance(snag.start);
		const auto b = partition.SignedDistance(snag.end);
		const int sa = SideOf(a), sb = SideOf(b);
		if (sa == 0 && sb == 0) snag.partition = partitionId;
		hasFront |= sa > 0 || sb > 0;
		hasBack |= sa < 0 || sb < 0;
		distances.push_back({a, b});
	}
	if (!hasBack) return {std::move(region), std::nullopt};
	if (!hasFront) return {std::nullopt, std::move(region)};

	CsgRegion front{{}, region.brushes};
	CsgRegion back{{}, std::move(region.brushes)};
	double low = std::numeric_limits<double>::infinity(), high = -low;
	for (size_t i = 0; i < region.snags.size(); ++i)
	{
		auto& snag = region.snags[i];
		const auto [a, b] = distances[i];
		const int sa = SideOf(a), sb = SideOf(b);
		if (sa == 0 && sb == 0)
		{
			auto& side = partition.Along(snag.end) >= partition.Along(snag.start) ? front : back;
			side.snags.push_back(std::move(snag));
			continue;
		}
		Point2 cut{};
		if (sa != sb)
		{
			const double fraction = a / (a - b);
			cut = {snag.start.x + fraction * (snag.end.x - snag.start.x),
				snag.start.y + fraction * (snag.end.y - snag.start.y)};
			const double along = partition.Along(cut);
			low = std::min(low, along);
			high = std::max(high, along);
		}
		if (sa >= 0 && sb >= 0) front.snags.push_back(std::move(snag));
		else if (sa <= 0 && sb <= 0) back.snags.push_back(std::move(snag));
		else
		{
			auto remainder = snag;
			snag.end = remainder.start = cut;
			(sa > 0 ? front : back).snags.push_back(std::move(snag));
			(sa > 0 ? back : front).snags.push_back(std::move(remainder));
		}
	}

	if (high > low + SnagEpsilon)
	{
		const auto start = partition.AtDistance(low);
		const auto end = partition.AtDistance(high);
		front.snags.push_back({start, end, {}, partitionId});
		back.snags.push_back({end, start, {}, partitionId});
	}
	RegionSplit output;
	if (front.snags.size() >= 3) output.front = std::move(front);
	if (back.snags.size() >= 3) output.back = std::move(back);
	return output;
}

Point2 CsgRegion::Midpoint() const
{
	Point2 midpoint{};
	if (snags.empty()) return midpoint;
	for (const auto& snag : snags)
	{
		midpoint.x += snag.start.x + snag.end.x;
		midpoint.y += snag.start.y + snag.end.y;
	}
	const auto size = 2.0 * snags.size();
	return {midpoint.x / size, midpoint.y / size};
}

// csg_bsp.cc DiscoverThemGaps.
std::vector<RegionGap> DiscoverRegionGaps(const CsgRegion& region, std::span<const Brush> brushes)
{
	std::vector<std::size_t> solids;
	for (const auto id : region.brushes)
	{
		if (id >= brushes.size()) throw std::out_of_range("Unknown brush in CSG region");
		if (brushes[id].kind == BrushKind::Solid) solids.push_back(id);
	}
	if (solids.size() < 2) return {};
	std::sort(solids.begin(), solids.end(), [&](std::size_t a, std::size_t b) {
		return Cap(brushes[a].bottom, -ExtremeHeight) < Cap(brushes[b].bottom, -ExtremeHeight);
	});
	const auto midpoint = region.Midpoint();
	auto high = solids.front();
	std::vector<RegionGap> gaps;
	for (std::size_t i = 1; i < solids.size(); ++i)
	{
		const auto next = solids[i];
		const auto floor = Height(brushes[high].top, midpoint, ExtremeHeight);
		const auto ceiling = Height(brushes[next].bottom, midpoint, -ExtremeHeight);
		if (ceiling > floor + HeightEpsilon)
		{
			gaps.push_back({high, next, floor, ceiling, {}});
			high = next;
		}
		else if (Height(brushes[next].top, midpoint, ExtremeHeight) > floor)
			high = next;
	}
	return gaps;
}

void AssignRegionLiquids(const CsgRegion& region, std::span<const Brush> brushes, std::span<RegionGap> gaps)
{
	if (gaps.empty()) return;
	for (auto& gap : gaps) gap.liquidBrush.reset();
	const auto midpoint = region.Midpoint();
	const auto low = Cap(brushes[gaps.front().floorBrush].bottom, -ExtremeHeight);
	const auto highCap = Cap(brushes[gaps.back().ceilingBrush].top, ExtremeHeight);
	for (auto it = region.brushes.rbegin(); it != region.brushes.rend(); ++it)
	{
		const auto& brush = brushes[*it];
		if (brush.kind != BrushKind::Liquid || Cap(brush.top, ExtremeHeight) < low + HeightEpsilon ||
			Cap(brush.bottom, -ExtremeHeight) > highCap - HeightEpsilon) continue;
		for (auto gap = gaps.rbegin(); gap != gaps.rend(); ++gap)
		{
			const auto& floorBrush = brushes[gap->floorBrush];
			const auto floorMiddle = (Cap(floorBrush.bottom, -ExtremeHeight) +
				Cap(floorBrush.top, ExtremeHeight)) * 0.5;
			if (Height(brush.top, midpoint, ExtremeHeight) <= floorMiddle) continue;
			gap->liquidBrush = *it;
			break;
		}
	}
}

// csg_bsp.cc CompareRegionGaps. The caller supplies neighboring regions.
std::vector<GapLink> LinkRegionGaps(std::span<const RegionGap> front, std::span<const RegionGap> back)
{
	std::vector<GapLink> links;
	std::size_t a = 0, b = 0;
	while (a < front.size() && b < back.size())
	{
		if (front[a].ceiling < back[b].floor + HeightEpsilon) ++a;
		else if (back[b].ceiling < front[a].floor + HeightEpsilon) ++b;
		else
		{
			links.push_back({a, b});
			if (back[b].ceiling < front[a].ceiling) ++b;
			else ++a;
		}
	}
	return links;
}

namespace
{
struct RegionGroup
{
	std::vector<CsgRegion> regions;
	std::vector<std::size_t> entities;
};

struct RegionBounds { Point2 minimum, maximum; };

RegionBounds GroupBounds(const RegionGroup& group)
{
	const double inf = std::numeric_limits<double>::infinity();
	RegionBounds bounds{{inf, inf}, {-inf, -inf}};
	for (const auto& region : group.regions)
		for (const auto& snag : region.snags)
			for (const auto point : {snag.start, snag.end})
			{
				bounds.minimum.x = std::min(bounds.minimum.x, point.x);
				bounds.minimum.y = std::min(bounds.minimum.y, point.y);
				bounds.maximum.x = std::max(bounds.maximum.x, point.x);
				bounds.maximum.y = std::max(bounds.maximum.y, point.y);
			}
	return bounds;
}

std::optional<Partition> ChoosePartition(const RegionGroup& group, bool& reachedChunk, double chunkSize)
{
	if (!reachedChunk)
	{
		const auto [lo, hi] = GroupBounds(group);
		const auto x1 = std::floor(lo.x / chunkSize + SnagEpsilon);
		const auto y1 = std::floor(lo.y / chunkSize + SnagEpsilon);
		const auto width = std::ceil(hi.x / chunkSize - SnagEpsilon) - x1;
		const auto height = std::ceil(hi.y / chunkSize - SnagEpsilon) - y1;
		if (width >= 2 || height >= 2)
		{
			if (width >= height)
			{
				const auto x = (x1 + std::floor(width / 2)) * chunkSize;
				return Partition{{x, lo.y}, {x, std::max(hi.y, lo.y + 4)}};
			}
			const auto y = (y1 + std::floor(height / 2)) * chunkSize;
			return Partition{{lo.x, y}, {std::max(hi.x, lo.x + 4), y}};
		}
		reachedChunk = true;
	}
	std::optional<Partition> diagonal;
	for (const auto& region : group.regions)
		for (const auto& snag : region.snags)
		{
			if (snag.partition) continue;
			const Partition partition{snag.start, snag.end};
			if (snag.start.x == snag.end.x || snag.start.y == snag.end.y) return partition;
			diagonal = partition;
		}
	return diagonal;
}
}

CsgPartitionTree PartitionBrushes(std::span<const Brush> brushes, std::span<const Point2> entities,
	double grid, double chunkSize)
{
	if (!(grid > 0) || !std::isfinite(grid) || !(chunkSize > 0) || !std::isfinite(chunkSize))
		throw std::invalid_argument("Invalid CSG BSP scale");
	RegionGroup initial;
	for (std::size_t i = 0; i < brushes.size(); ++i)
		if (auto region = MakeBrushRegion(brushes[i], i, grid))
			initial.regions.push_back(std::move(*region));
	CsgPartitionTree tree;
	if (initial.regions.empty()) return tree;
	for (std::size_t i = 0; i < entities.size(); ++i) initial.entities.push_back(i);

	const auto [lo, hi] = GroupBounds(initial);
	const Point2 a{std::floor(lo.x), std::floor(lo.y)}, c{std::ceil(hi.x), std::ceil(hi.y)};
	const Point2 b{a.x, c.y}, d{c.x, a.y};
	initial.regions.push_back({{{a, b}, {b, c}, {c, d}, {d, a}}, {}});

	// csg_bsp.cc SplitGroup. The depth cap turns malformed subdivisions into failures.
	auto split = [&](const auto& recurse, RegionGroup group, bool reachedChunk, int depth)
		-> std::optional<CsgBspChild>
	{
		if (group.regions.empty()) return std::nullopt;
		if (depth > 1024) throw std::runtime_error("CSG BSP reached its subdivision limit");
		const auto partition = ChoosePartition(group, reachedChunk, chunkSize);
		if (!partition)
		{
			auto leaf = std::move(group.regions.front());
			for (std::size_t i = 1; i < group.regions.size(); ++i)
			{
				auto& other = group.regions[i];
				leaf.snags.insert(leaf.snags.end(), std::make_move_iterator(other.snags.begin()),
					std::make_move_iterator(other.snags.end()));
				leaf.brushes.insert(leaf.brushes.end(), other.brushes.begin(), other.brushes.end());
			}
			leaf.entities = std::move(group.entities);
			const auto index = tree.leaves.size();
			tree.leaves.push_back(std::move(leaf));
			return CsgBspChild{index, true};
		}
		const auto index = tree.partitions.size();
		tree.partitions.push_back(*partition);
		RegionGroup front, back;
		for (auto& region : group.regions)
		{
			auto result = SplitRegion(std::move(region), *partition, index);
			if (result.front) front.regions.push_back(std::move(*result.front));
			if (result.back) back.regions.push_back(std::move(*result.back));
		}
		for (const auto id : group.entities)
			(partition->SignedDistance(entities[id]) >= 0 ? front : back).entities.push_back(id);
		auto frontChild = recurse(recurse, std::move(front), reachedChunk, depth + 1);
		auto backChild = recurse(recurse, std::move(back), reachedChunk, depth + 1);
		if (!frontChild) return backChild;
		if (!backChild) return frontChild;
		const auto node = tree.nodes.size();
		tree.nodes.push_back({index, *frontChild, *backChild});
		return CsgBspChild{node, false};
	};
	tree.root = split(split, std::move(initial), false, 0);
	return tree;
}
}
