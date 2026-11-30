// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "prefab_fit.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <map>
#include <string>
#include <string_view>

namespace BloomProc::Obsidian
{
using SurfaceProperties = std::map<std::string, std::string, std::less<>>;
using TextureMatrix = std::array<double, 8>;

enum class BrushKind { Solid, Liquid, Trigger, Rail, Light };
enum BrushFlag : uint32_t
{
	Detail = 1 << 0, Sky = 1 << 1, NoClip = 1 << 2, NoDraw = 1 << 3, NoShadow = 1 << 4
};

struct BrushFace
{
	SurfaceProperties fields;
	std::optional<TextureMatrix> uv;
};

struct BrushEdge
{
	Point2 start;
	BrushFace face; // Properties belong to the edge from start to the next point.
};

struct BrushPoint { float x, y, z; };

struct BrushSlope
{
	BrushPoint origin, normal;
	double HeightAt(Point2 point) const;
};

struct BrushPlane
{
	double height = 0;
	std::optional<BrushSlope> slope;
	BrushFace face;
	double HeightAt(Point2 point) const;
};

struct Brush
{
	BrushKind kind = BrushKind::Solid;
	uint32_t flags = 0;
	SurfaceProperties fields;
	std::vector<BrushEdge> edges;
	std::optional<BrushPlane> bottom, top;

	void Validate() const;
	bool Contains(BrushPoint point) const;
	bool IntersectsRay(BrushPoint start, BrushPoint end) const;
};

struct Partition
{
	Point2 start, end;
	double SignedDistance(Point2 point) const;
	double Along(Point2 point) const;
	Point2 AtDistance(double distance) const;
};

// The v20 endpoint classification from region_c::TestSide.
enum class PartitionSide { Back = -1, Spanning = 0, Front = 1 };
PartitionSide Classify(const Brush& brush, const Partition& partition);

// Flat-cap subset of Fab_transform_XY/Z. Sloped caps need the slope transform.
Brush FitFlatBrush(Brush brush, const PrefabTransform& transform);

struct BrushSideReference { std::size_t brush, edge; };
struct SnagReference { std::size_t region, edge; };

struct Snag
{
	Point2 start, end;
	std::vector<BrushSideReference> sources;
	std::optional<std::size_t> partition;
	std::optional<SnagReference> partner;
};

struct CsgRegion
{
	std::vector<Snag> snags;
	std::vector<std::size_t> brushes;
	std::vector<std::size_t> entities;
	Point2 Midpoint() const;
};

struct RegionSplit
{
	std::optional<CsgRegion> front, back;
};

// Entity-linked brushes are handled by the model pass before region creation.
std::optional<CsgRegion> MakeBrushRegion(const Brush& brush, std::size_t id, double grid);
RegionSplit SplitRegion(CsgRegion region, const Partition& partition, std::size_t partitionId);

struct RegionGap
{
	std::size_t floorBrush, ceilingBrush;
	double floor, ceiling;
	std::optional<std::size_t> liquidBrush;
};

struct GapLink { std::size_t front, back; };

std::vector<RegionGap> DiscoverRegionGaps(const CsgRegion& region, std::span<const Brush> brushes);
void AssignRegionLiquids(const CsgRegion& region, std::span<const Brush> brushes, std::span<RegionGap> gaps);
std::vector<GapLink> LinkRegionGaps(std::span<const RegionGap> front, std::span<const RegionGap> back);

struct CsgBspChild
{
	std::size_t index;
	bool leaf;
};

struct CsgBspNode
{
	std::size_t partition;
	CsgBspChild front, back;
};

struct CsgPartitionTree
{
	std::vector<Partition> partitions;
	std::vector<CsgBspNode> nodes;
	std::vector<CsgRegion> leaves;
	std::optional<CsgBspChild> root;
};

// Geometry and entity distribution before HandleOverlaps and gap reachability.
CsgPartitionTree PartitionBrushes(std::span<const Brush> brushes, std::span<const Point2> entities,
	double grid = 1.0, double chunkSize = 512.0);
void ResolvePartitionOverlaps(CsgPartitionTree& tree);

struct CsgEntityHeight
{
	double z;
	std::string_view type;
	bool model = false;
};

struct CsgGapResult
{
	std::vector<std::vector<RegionGap>> regionGaps;
	std::vector<std::optional<std::size_t>> entityGaps;
};

CsgGapResult FindReachableGaps(const CsgPartitionTree& tree, std::span<const Brush> brushes,
	std::span<const CsgEntityHeight> entities);
}
