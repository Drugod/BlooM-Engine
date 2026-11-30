// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "grammar.h"
#include "v20_random.h"

#include <functional>

namespace BloomProc::Obsidian
{
using RoomId = std::size_t;
using AreaId = std::size_t;
using ChunkId = std::size_t;

enum class AreaMode { Floor, Nature, Liquid, Cage, Chunk, Scenic, Void };

struct PreliminaryAreaLink { AreaId from, to; std::optional<ChunkId> stair; };

struct GrowRoom
{
	bool hallway, symmetrical;
	std::vector<AreaId> areas;
	std::optional<ShapeBounds> bounds;
	std::vector<PreliminaryAreaLink> internalConnections;
	bool rolledConsistentStairs = false, consistentStairs = false;
	std::string requestedEnvironment;
};

struct GrowArea
{
	RoomId room;
	AreaMode mode;
	std::optional<ChunkId> chunk;
	std::vector<SeedId> seeds;
	std::size_t maxSize;
	bool noGrow = false, noSprout = false;
	bool alive = true;
	bool fancyCage = false;
	double preliminaryHeight = 0;
};

struct GrowChunk
{
	ShapePart part;
	AreaId area;
	std::array<std::optional<ChunkId>, 10> joins{};
	bool keepShape = false;
	bool terminator = false, cutOff = false, delayPruned = false;
	std::optional<AreaId> fromArea, destinationArea;
	std::string prefab;
	bool flipped = false;
};

struct FocalMatch
{
	std::array<std::optional<AreaId>, 3> areas;
	std::optional<ChunkId> link;
};

struct FocalConstraints
{
	std::string_view pass;
	bool createsArea, emergency;
};

struct GrowthLimits
{
	ShapeBounds walkable, sprout;
};

struct GrowthMatch
{
	ShapeTransform transform;
	FocalMatch bindings;
};

struct PreliminaryEdge
{
	RoomId parent, child;
	AreaId parentArea, childArea;
	std::optional<SeedId> seed;
	int direction, width;
	std::optional<ChunkId> joiner;
};

struct WeightedHallRule
{
	const HallRule* rule;
	double effectiveWeight;
};

struct HallPassTrial
{
	std::string_view rule;
	bool applied;
};

struct CompiledCatalogRule;
struct RuleOpening;
struct NewFloorBudget { double roomLimit, roomVolume; };

struct StairPrefabRequest
{
	int seedWidth, seedHeight;
	std::string_view shape;
	bool resetRanks, consistent;
};

struct StairPrefabChoice { std::string name; double deltaHeight; };

struct StairInstallContext
{
	int zDirection;
	double fudgeProbability, consistencyProbability;
	std::function<StairPrefabChoice(const StairPrefabRequest&, V20Random&)> pick;
};

struct RoomRuleOptions
{
	std::optional<NewFloorBudget> floorBudget;
	std::optional<std::size_t> childFloorLimit;
	const StairInstallContext* stairs = nullptr;
	bool emergency = false;
};

class GrowthState
{
public:
	GrowthState(int width, int height);
	RoomId AddRoom(bool hallway = false, bool symmetrical = false);
	AreaId AddArea(RoomId room, AreaMode mode, std::size_t maxSize, double preliminaryHeight = 0);
	AreaId AddChunk(RoomId room, ShapePart part, std::size_t maxSize);
	void RestrictArea(AreaId area, bool noGrow, bool noSprout);
	void SetSeed(SeedId seed, std::optional<AreaId> owner);
	void RestrictSeed(SeedId seed, std::optional<RoomId> disabled,
		std::optional<RoomId> noStair, bool noAssignment);
	SeedId SplitSeed(SeedId seed, SeedDiagonal diagonal);
	bool JoinIfSameArea(SeedId seed);
	std::optional<AreaId> Owner(SeedId seed) const;
	double Volume(AreaId area) const;
	std::optional<FocalMatch> MatchFocals(RoomId room, const ShapePattern& pattern,
		const ShapeTransform& transform, const FocalConstraints& constraints) const;
	std::optional<GrowthMatch> FirstMatch(RoomId room, const ShapePattern& pattern,
		std::span<const ShapeTransform> transforms, const GrowthLimits& limits,
		const FocalConstraints& constraints) const;
	std::optional<ShapeTransform> EstablishRoot(RoomId room, AreaId floor, const RootRule& rule,
		std::span<const ShapeTransform> transforms, const GrowthLimits& limits);
	std::optional<PreliminaryEdge> SproutDirect(RoomId room, const DirectSproutRule& rule,
		std::span<const ShapeTransform> transforms, const GrowthLimits& limits, std::size_t childFloorLimit);
	std::optional<GrowthMatch> GrowFloor(RoomId room, const CompiledCatalogRule& rule,
		std::span<const ShapeTransform> transforms, const GrowthLimits& limits, bool emergency = false,
		std::optional<NewFloorBudget> budget = std::nullopt);
	std::optional<GrowthMatch> ApplyRoomRule(RoomId room, const CompiledCatalogRule& rule,
		std::span<const ShapeTransform> transforms, const GrowthLimits& limits, V20Random& random,
		const RoomRuleOptions& options = {});
	bool GrowHall(RoomId room, const HallRule& rule, std::span<const ShapeTransform> transforms,
		const GrowthLimits& limits, V20Random& random);
	std::vector<HallPassTrial> RunHallGrowthPass(RoomId room, bool narrow, bool randomTransforms,
		std::span<const WeightedHallRule> weightedRules, std::span<ShapeTransform> transforms,
		const GrowthLimits& limits, V20Random& random);
	void MarkHallTerminator(ChunkId piece, bool cutOff = false);
	// False hands room-level removal back to the preliminary connection graph.
	bool PruneHall(RoomId room, ChunkId firstPiece, std::size_t preliminaryConnections);

	const SeedGrid& Grid() const { return grid; }
	const GrowArea& Area(AreaId id) const;
	const GrowChunk& Chunk(ChunkId id) const;
	const GrowRoom& Room(RoomId id) const { return rooms.at(id); }
	std::span<const PreliminaryEdge> PreliminaryEdges() const { return edges; }

private:
	struct SeedBinding
	{
		std::optional<AreaId> owner;
		std::optional<RoomId> disabled, noStair;
		bool noAssignment = false;
	};

	AreaId AppendArea(RoomId room, AreaMode mode, std::size_t maxSize, std::optional<ChunkId> chunk);
	void RetireChunk(ChunkId id);
	bool MatchPattern(RoomId room, const ShapePattern& pattern, const ShapeTransform& transform,
		const GrowthLimits& limits, const FocalMatch& binding) const;
	bool MatchElement(RoomId room, SeedId seed, const ShapeElement& input, const ShapeElement& output,
		const GrowthLimits& limits, const FocalMatch& binding) const;
	template<class Assign>
	void InstallPattern(const ShapePattern& pattern, const ShapeTransform& transform, Assign assign);
	AreaId GetGrowthArea(RoomId room, AreaMode mode, bool fancy = false);
	void ReserveOpening(PreliminaryEdge& connection, const RuleOpening& opening, const ShapeTransform& transform);
	int width, height;
	SeedGrid grid;
	std::vector<GrowRoom> rooms;
	std::vector<GrowArea> areas;
	std::vector<GrowChunk> chunks;
	std::vector<PreliminaryEdge> edges;
	std::vector<SeedBinding> seeds;
};
}
