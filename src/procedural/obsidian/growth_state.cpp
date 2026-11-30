// SPDX-License-Identifier: GPL-3.0-or-later
// Adapted from Obsidian v20 scripts/grower.lua (set_seed, unset_seed,
// match_a_focal_point, match_an_element, match_or_install_element,
// try_apply_a_rule, install_create_chunks, Grower_prune_hallway),
// scripts/seed.lua (Seed_squarify), and
// scripts/area.lua (AREA_CLASS.calc_volume).
// Copyright (C) 2008-2017 Andrew Apted
// Copyright (C) 2019-2022 MsrSgtShooterPerson
// The original is GPL-2.0-or-later. This port uses the GPLv3 option.
#include "growth_state.h"
#include "grammar_catalog.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <stdexcept>

namespace BloomProc::Obsidian
{
namespace
{
bool Within(const SeedCell& position, ShapeBounds bounds)
{
	return position.x >= bounds.lower.x && position.x <= bounds.upper.x &&
		position.y >= bounds.lower.y && position.y <= bounds.upper.y;
}

Vertex Nudge(Vertex point, int direction, int length = 1)
{
	return {point.x + ((direction - 1) % 3 - 1) * length,
		point.y + ((direction - 1) / 3 - 1) * length};
}

constexpr std::array<int, 10> Right{0, 7, 4, 1, 8, 5, 2, 9, 6, 3};
}

GrowthState::GrowthState(int gridWidth, int gridHeight)
	: width(gridWidth), height(gridHeight), grid(width, height),
	seeds(std::size_t(width) * height)
{
}

RoomId GrowthState::AddRoom(bool hallway, bool symmetrical)
{
	const auto index = rooms.size();
	rooms.push_back({hallway, symmetrical});
	return index;
}

AreaId GrowthState::AppendArea(RoomId room, AreaMode mode, std::size_t maxSize, std::optional<ChunkId> chunk)
{
	auto& list = rooms.at(room).areas;
	const auto id = areas.size();
	list.push_back(id);
	try { areas.push_back({room, mode, chunk, {}, maxSize}); }
	catch (...) { list.pop_back(); throw; }
	return id;
}

AreaId GrowthState::AddArea(RoomId room, AreaMode mode, std::size_t maxSize, double preliminaryHeight)
{
	if (mode == AreaMode::Chunk) throw std::invalid_argument("Chunk area needs a shape part");
	const auto id = AppendArea(room, mode, maxSize, std::nullopt);
	areas[id].preliminaryHeight = preliminaryHeight;
	return id;
}

AreaId GrowthState::AddChunk(RoomId room, ShapePart part, std::size_t maxSize)
{
	const auto chunk = chunks.size();
	chunks.push_back({std::move(part), areas.size()});
	try { return AppendArea(room, AreaMode::Chunk, maxSize, chunk); }
	catch (...) { chunks.pop_back(); throw; }
}

void GrowthState::RestrictArea(AreaId id, bool noGrow, bool noSprout)
{
	auto& area = areas.at(id);
	area.noGrow = noGrow;
	area.noSprout = noSprout;
}

std::optional<AreaId> GrowthState::Owner(SeedId seed) const
{
	grid.Get(seed);
	return seeds.at(seed).owner;
}

const GrowArea& GrowthState::Area(AreaId id) const
{
	const auto& area = areas.at(id);
	if (!area.alive) throw std::out_of_range("Dead Grower area");
	return area;
}

const GrowChunk& GrowthState::Chunk(ChunkId id) const
{
	const auto& chunk = chunks.at(id);
	Area(chunk.area);
	return chunk;
}

void GrowthState::RetireChunk(ChunkId id)
{
	const auto& chunk = Chunk(id);
	for (std::size_t dir = 1; dir < chunk.joins.size(); ++dir)
	{
		const auto neighbor = chunk.joins[dir];
		if (!neighbor) continue;
		auto& other = chunks.at(*neighbor);
		if (other.joins[10 - dir] != id)
			throw std::logic_error("Non-reciprocal Grower hallway join");
		other.joins[10 - dir].reset();
	}
	auto& retired = areas[chunk.area];
	while (!retired.seeds.empty()) SetSeed(retired.seeds.back(), std::nullopt);
	retired.alive = false;
	std::erase(rooms[retired.room].areas, chunk.area);
}

void GrowthState::SetSeed(SeedId seed, std::optional<AreaId> owner)
{
	const auto& location = grid.Get(seed);
	auto& current = seeds.at(seed).owner;
	if (current == owner) return;
	if (owner)
	{
		Area(*owner);
		auto& area = areas.at(*owner);
		if (current && areas.at(*current).room != area.room)
			throw std::invalid_argument("Cannot replace another room's seed");
		area.seeds.push_back(seed);
		const Vertex point{location.x, location.y};
		auto& room = rooms[area.room];
		if (!room.bounds) room.bounds = ShapeBounds{point, point};
		else
		{
			auto& [lower, upper] = *room.bounds;
			lower.x = std::min(lower.x, point.x);
			lower.y = std::min(lower.y, point.y);
			upper.x = std::max(upper.x, point.x);
			upper.y = std::max(upper.y, point.y);
		}
	}
	if (current) std::erase(areas.at(*current).seeds, seed);
	current = owner;
}

void GrowthState::RestrictSeed(SeedId id, std::optional<RoomId> disabled,
	std::optional<RoomId> noStair, bool noAssignment)
{
	grid.Get(id);
	auto& seed = seeds.at(id);
	seed.disabled = disabled;
	seed.noStair = noStair;
	seed.noAssignment = noAssignment;
}

SeedId GrowthState::SplitSeed(SeedId seed, SeedDiagonal diagonal)
{
	const auto owner = Owner(seed);
	if (owner)
	{
		auto& list = areas.at(*owner).seeds;
		if (list.size() == list.capacity()) list.reserve(list.size() + 1);
	}
	const auto top = seeds.size();
	seeds.emplace_back();
	try { grid.Split(seed, diagonal); }
	catch (...) { seeds.pop_back(); throw; }
	if (owner)
	{
		// Grower unsets and then reinstalls both halves in area order.
		SetSeed(seed, std::nullopt);
		SetSeed(seed, owner);
		SetSeed(top, owner);
	}
	return top;
}

bool GrowthState::JoinIfSameArea(SeedId seed)
{
	const auto top = grid.Get(seed).top;
	if (!top || Owner(seed) != Owner(*top)) return false;
	SetSeed(*top, std::nullopt);
	grid.Join(seed);
	return true;
}

double GrowthState::Volume(AreaId id) const
{
	double result = 0.0;
	for (const auto seed : areas.at(id).seeds)
		result += grid.Get(seed).diagonal == SeedDiagonal::Square ? 1 : 0.5;
	return result;
}

std::optional<FocalMatch> GrowthState::MatchFocals(RoomId roomId, const ShapePattern& pattern,
	const ShapeTransform& transform, const FocalConstraints& constraints) const
{
	const auto& room = rooms.at(roomId);
	FocalMatch match{};
	for (std::size_t i = 0; i < pattern.focalPoints.size(); ++i)
	{
		if (!pattern.focalPoints[i]) continue;
		const auto point = transform.Point(*pattern.focalPoints[i]);
		if (point.x <= 1 || point.x >= width || point.y <= 1 || point.y >= height) return std::nullopt;
		const auto seed = grid.At(point.x, point.y).value();
		const auto id = Owner(seed);
		if (!id) return std::nullopt;
		const auto top = grid.Get(seed).top;
		if (top && Owner(*top) != id) return std::nullopt;
		const auto& area = Area(*id);
		if (area.room != roomId) return std::nullopt;

		if (i == 0)
		{
			if (!area.chunk || chunks.at(*area.chunk).part.info.kind != ShapeSymbol::Link)
				return std::nullopt;
			match.link = area.chunk;
			continue;
		}
		if (room.hallway)
		{
			if (!area.chunk || chunks.at(*area.chunk).part.info.kind != ShapeSymbol::Hallway)
				return std::nullopt;
		}
		else if (area.mode != AreaMode::Floor) return std::nullopt;

		if (std::find(match.areas.begin(), match.areas.end(), id) != match.areas.end())
			return std::nullopt;
		if ((constraints.pass == "grow" && area.noGrow) ||
			(constraints.pass == "sprout" && area.noSprout)) return std::nullopt;
		const auto growth = pattern.areaGrowth[i - 1];
		if (growth > 0 && !constraints.emergency &&
			(growth > area.maxSize || area.seeds.size() > area.maxSize - growth)) return std::nullopt;
		if (!room.hallway && constraints.createsArea && constraints.pass != "sprout" &&
			Volume(*id) < (room.symmetrical ? 8 : 4)) return std::nullopt;
		match.areas[i - 1] = id;
	}
	return match;
}

bool GrowthState::MatchElement(RoomId room, SeedId id, const ShapeElement& input,
	const ShapeElement& output, const GrowthLimits& limits, const FocalMatch& binding) const
{
	using enum ShapeSymbol;
	const auto& position = grid.Get(id);
	const auto& seed = seeds[id];
	const auto* area = seed.owner ? &this->Area(*seed.owner) : nullptr;
	const auto* chunk = area && area->chunk ? &chunks.at(*area->chunk) : nullptr;
	const bool sameRoom = area && area->room == room;
	const bool disabled = seed.disabled == room;
	const bool closedChunk = chunk && (chunk->part.info.kind == Closet || chunk->part.info.kind == Joiner);
	if (input.symbol == Magic)
	{
		if (input.value == 'x') return true;
		if (input.value == 'c') return !sameRoom || disabled || closedChunk;
		if (!sameRoom || disabled) return false;
		if (input.value == 'r') return true;
		if (input.value == 'f') return area->mode == AreaMode::Floor;
		if (input.value == 'o') return !closedChunk;
		throw std::logic_error("Unknown Grower match subtype");
	}

	if ((output.symbol == NewRoom || output.symbol == Hallway) && !Within(position, limits.sprout))
		return false;
	if (output.symbol == Stair && output.assignment && seed.noStair == room) return false;
	if (input.symbol == Free && input.utterlyFree)
		return !area && !disabled && Within(position, limits.walkable);
	if (input.symbol == Disable) return disabled;
	if (output.assignment && (seed.noAssignment || disabled)) return false;
	if (input.symbol == Free) return !sameRoom;
	if (!sameRoom) return false;
	if (input.symbol == Area) return binding.areas.at(input.value - 1) == seed.owner;
	if (input.symbol == Link) return chunk && area->chunk == binding.link;
	if (input.symbol == Liquid) return area->mode == AreaMode::Liquid;
	if (input.symbol == Cage) return area->mode == AreaMode::Cage;
	if (input.symbol == Stair || input.symbol == Closet) return chunk && chunk->part.info.kind == input.symbol;
	throw std::logic_error("Unsupported v20 Grower match symbol");
}

bool GrowthState::MatchPattern(RoomId room, const ShapePattern& pattern, const ShapeTransform& transform,
	const GrowthLimits& limits, const FocalMatch& binding) const
{
	for (int x = 1; x <= pattern.width; ++x)
		for (int y = 1; y <= pattern.height; ++y)
		{
			const auto pos = transform.Point({x, y});
			if (pos.x <= 1 || pos.x >= width || pos.y <= 1 || pos.y >= height) return false;
			const auto id = grid.At(pos.x, pos.y).value();
			const auto& square = grid.Get(id);
			const auto& rewrite = pattern.At(x, y);
			const auto top = square.top.value_or(id);
			if (!rewrite.input.top)
			{
				if (!MatchElement(room, id, rewrite.input.bottom, rewrite.output.bottom, limits, binding) ||
					(top != id && !MatchElement(room, top, rewrite.input.bottom, rewrite.output.bottom, limits, binding)))
					return false;
				continue;
			}

			const auto input = transform.Seed(rewrite.input);
			const auto output = transform.Seed(rewrite.output);
			if ((top != id && square.diagonal != input.diagonal) ||
				!MatchElement(room, id, input.bottom, output.bottom, limits, binding) ||
				!MatchElement(room, top, *input.top, *output.top, limits, binding))
				return false;
		}
	return true;
}

template<class Assign>
void GrowthState::InstallPattern(const ShapePattern& pattern, const ShapeTransform& transform, Assign assign)
{
	for (int x = 1; x <= pattern.width; ++x)
		for (int y = 1; y <= pattern.height; ++y)
		{
			const auto point = transform.Point({x, y});
			const auto seed = grid.At(point.x, point.y).value();
			const auto output = transform.Seed(pattern.At(x, y).output);
			const auto top = grid.Get(seed).top;
			if (output.top)
			{
				if (!output.bottom.assignment && !output.top->assignment) continue;
				const auto upper = top ? *top : SplitSeed(seed, output.diagonal);
				if (output.bottom.assignment) assign(seed, output.bottom);
				if (output.top->assignment) assign(upper, *output.top);
			}
			else if (output.bottom.assignment)
			{
				if (top)
				{
					SetSeed(*top, std::nullopt);
					SetSeed(seed, std::nullopt);
					grid.Join(seed);
				}
				assign(seed, output.bottom);
			}
		}
	for (int x = 1; x <= width; ++x)
		for (int y = 1; y <= height; ++y)
			JoinIfSameArea(grid.At(x, y).value());
}

std::optional<ShapeTransform> GrowthState::EstablishRoot(RoomId room, AreaId floor, const RootRule& rule,
	std::span<const ShapeTransform> transforms, const GrowthLimits& limits)
{
	if (Room(room).bounds || Area(floor).room != room || Area(floor).mode != AreaMode::Floor)
		throw std::invalid_argument("Grower root requires an unplaced room and its initial floor");
	const auto pattern = PreprocessShape(rule.rows, rule.diagonals);
	for (const auto& rewrite : pattern.rewrites)
		for (const auto* element : {&rewrite.output.bottom, rewrite.output.top ? &*rewrite.output.top : nullptr})
			if (element && element->assignment && element->symbol != ShapeSymbol::NewRoom &&
				element->symbol != ShapeSymbol::Disable && element->symbol != ShapeSymbol::Liquid &&
				element->symbol != ShapeSymbol::Cage)
				throw std::invalid_argument("Unsupported v20 root assignment");

	const int midX = width / 2, midY = height / 2;
	const int radiusX = std::min(10, width / 4), radiusY = std::min(10, height / 4);

	std::optional<ShapeTransform> selected;
	for (auto transform : transforms)
	{
		for (int x = midX - radiusX; x <= midX + radiusX && !selected; ++x)
			for (int y = midY - radiusY; y <= midY + radiusY; ++y)
			{
				transform.origin = {x, y};
				if (!MatchPattern(room, pattern, transform, limits, FocalMatch{})) continue;
				selected = transform;
				break;
			}
		if (selected) break;
	}
	if (!selected) return std::nullopt;

	std::optional<AreaId> liquid, cage;
	auto assign = [&](SeedId seed, const ShapeElement& output) {
		if (output.symbol == ShapeSymbol::NewRoom) SetSeed(seed, floor);
		else if (output.symbol == ShapeSymbol::Disable) seeds[seed].disabled = room;
		else if (output.symbol == ShapeSymbol::Liquid)
		{
			if (!liquid) liquid = AddArea(room, AreaMode::Liquid, std::numeric_limits<std::size_t>::max());
			SetSeed(seed, liquid);
		}
		else if (output.symbol == ShapeSymbol::Cage)
		{
			if (!cage)
			{
				cage = AddArea(room, AreaMode::Cage, std::numeric_limits<std::size_t>::max());
				areas[*cage].fancyCage = rule.fancyCage;
			}
			SetSeed(seed, cage);
		}
	};
	InstallPattern(pattern, *selected, assign);
	return selected;
}

std::optional<GrowthMatch> GrowthState::FirstMatch(RoomId roomId, const ShapePattern& pattern,
	std::span<const ShapeTransform> transforms, const GrowthLimits& limits,
	const FocalConstraints& constraints) const
{
	const auto& room = Room(roomId);
	if (room.symmetrical)
		throw std::invalid_argument("Full v20 room symmetry is needed for mirrored Grower placement");
	if (!room.bounds) return std::nullopt;
	for (auto transform : transforms)
	{
		const auto origins = GrowthOrigins(pattern, transform, *room.bounds, width, height);
		for (int x = origins.lower.x; x <= origins.upper.x; ++x)
			for (int y = origins.lower.y; y <= origins.upper.y; ++y)
			{
				transform.origin = {x, y};
				const auto bindings = MatchFocals(roomId, pattern, transform, constraints);
				if (bindings && MatchPattern(roomId, pattern, transform, limits, *bindings))
					return GrowthMatch{transform, *bindings};
			}
	}
	return std::nullopt;
}

std::optional<GrowthMatch> GrowthState::GrowFloor(RoomId room, const CompiledCatalogRule& rule,
	std::span<const ShapeTransform> transforms, const GrowthLimits& limits, bool emergency,
	std::optional<NewFloorBudget> budget)
{
	if (rule.source.pass != "grow" || !rule.parts.empty() || rule.newRoom)
		throw std::invalid_argument("GrowFloor requires a v20 floor rewrite without chunks");
	V20Random unusedRandom(0);
	return ApplyRoomRule(room, rule, transforms, limits, unusedRandom, {budget, {}, nullptr, emergency});
}

AreaId GrowthState::GetGrowthArea(RoomId room, AreaMode mode, bool fancy)
{
	for (const auto id : Room(room).areas)
		if (Area(id).mode == mode && Area(id).fancyCage == fancy)
			return id;
	const auto area = AddArea(room, mode, std::numeric_limits<std::size_t>::max());
	areas[area].fancyCage = fancy;
	return area;
}

void GrowthState::ReserveOpening(PreliminaryEdge& connection, const RuleOpening& opening, const ShapeTransform& transform)
{
	auto start = transform.Point(opening.origin);
	const auto direction = transform.Direction(opening.direction);
	const bool straight = direction % 2 == 0;
	if (opening.width > 1 && straight && (transform.transpose ^ transform.flipX ^ transform.flipY))
		start = Nudge(start, transform.Direction(Right[opening.direction]), opening.width - 1);
	auto seed = grid.At(start.x, start.y).value();
	if (direction == 1 || direction == 3) seed = grid.Get(seed).top.value();
	connection.seed = seed;
	connection.direction = direction;
	connection.width = opening.width;
	for (int i = 0; i < opening.width; ++i)
	{
		const auto neighbor = grid.Neighbor(seed, direction);
		if (neighbor.status != NeighborStatus::Found)
			throw std::logic_error("v20 preliminary opening has no neighbor");
		seeds[seed].noAssignment = true;
		seeds[neighbor.id].noAssignment = true;
		if (straight && i + 1 < opening.width)
		{
			const auto pos = Nudge(start, Right[direction], i + 1);
			seed = grid.At(pos.x, pos.y).value();
		}
	}
}

std::optional<GrowthMatch> GrowthState::ApplyRoomRule(RoomId room, const CompiledCatalogRule& rule,
	std::span<const ShapeTransform> transforms, const GrowthLimits& limits, V20Random& random,
	const RoomRuleOptions& options)
{
	if (Room(room).hallway || rule.source.pass == "root" || rule.source.pass == "exit")
		throw std::invalid_argument("Room rule requires an existing non-hallway room");
	std::array<bool, 3> required{};
	std::size_t newFloorLimit = 0;
	if (rule.newFloor)
	{
		const auto& budget = options.floorBudget;
		if (!budget || !std::isfinite(budget->roomLimit) || !std::isfinite(budget->roomVolume))
			throw std::invalid_argument("New v20 floor needs the source room limits");
		required.at(rule.newFloor->fromArea - 1) = true;
		const auto limit = (budget->roomLimit - budget->roomVolume) * 1.25;
		const auto max = std::numeric_limits<std::size_t>::max();
		newFloorLimit = limit <= 0 ? 0 : limit >= double(max) ? max : std::size_t(limit);
	}
	bool joinsRoom = false;
	for (const auto& part : rule.parts)
	{
		if (part.fromArea) required.at(*part.fromArea - 1) = true;
		if (part.info.destinationArea) required.at(*part.info.destinationArea - 1) = true;
		switch (part.info.kind)
		{
		case ShapeSymbol::Closet: break;
		case ShapeSymbol::Stair:
			if (!rule.newFloor || !part.fromArea || !part.info.fromDirection || !options.stairs || !options.stairs->pick)
				throw std::invalid_argument("v20 stair needs a source, a destination and a prefab picker");
			break;
		case ShapeSymbol::Joiner:
			if (!part.fromArea) throw std::invalid_argument("v20 joiner needs a source area");
			joinsRoom = true;
			break;
		default: throw std::invalid_argument("This room pass does not install hallway or link chunks");
		}
	}
	if (joinsRoom != rule.newRoom.has_value() ||
		(joinsRoom && (!options.childFloorLimit || !rule.hallType.empty() || rule.source.pass != "sprout")))
		throw std::invalid_argument("v20 joiner requires an ordinary sprout and child floor limit");

	auto findPart = [](const auto& parts, int x, int y) {
		return std::find_if(parts.begin(), parts.end(), [&](const ShapePart& part) {
			return x >= part.lower.x && x <= part.upper.x && y >= part.lower.y && y <= part.upper.y;
		});
	};
	for (int x = 1; x <= rule.pattern.width; ++x)
		for (int y = 1; y <= rule.pattern.height; ++y)
		{
			const auto& output = rule.pattern.At(x, y).output;
			const auto part = findPart(rule.parts, x, y);
			for (const auto* element : {&output.bottom, output.top ? &*output.top : nullptr})
			{
				if (!element || !element->assignment || part != rule.parts.end()) continue;
				using enum ShapeSymbol;
				const auto symbol = element->symbol;
				if (symbol == Area) required.at(element->value - 1) = true;
				else if (symbol != Free && symbol != Disable && symbol != Liquid && symbol != Cage &&
					!(symbol == NewArea && rule.newFloor) && !(symbol == NewRoom && joinsRoom))
					throw std::invalid_argument("Unsupported assignment in v20 room rewrite");
			}
		}
	const auto match = FirstMatch(room, rule.pattern, transforms, limits,
		{rule.source.pass, rule.newFloor.has_value(), options.emergency});
	if (!match) return std::nullopt;
	for (std::size_t i = 0; i < required.size(); ++i)
		if (required[i] && !match->bindings.areas[i])
			throw std::logic_error("Unbound v20 Grower room assignment");

	// Resolve stair choice and all height shifts before mutating seed ownership.
	V20Random pendingRandom = random;
	auto rolled = Room(room).rolledConsistentStairs;
	auto consistent = Room(room).consistentStairs;
	std::vector<ShapePart> parts;
	std::vector<bool> keepShape;
	std::optional<StairPrefabChoice> stair;
	std::optional<double> targetHeight;
	for (const auto& raw : rule.parts)
	{
		const auto& part = parts.emplace_back(match->transform.Part(raw));
		keepShape.push_back(pendingRandom.Odds(part.info.keepShapeProbability.value_or(0)));
		if (part.info.kind != ShapeSymbol::Stair || stair) continue;
		const auto& context = *options.stairs;
		const bool pickedConsistency = pendingRandom.Odds(context.consistencyProbability);
		if (!rolled && pickedConsistency) consistent = true;
		int seedWidth = part.upper.x - part.lower.x + 1;
		int seedHeight = part.upper.y - part.lower.y + 1;
		if (*part.info.fromDirection == 4 || *part.info.fromDirection == 6) std::swap(seedWidth, seedHeight);
		stair = context.pick({seedWidth, seedHeight, part.info.shape, !rolled, consistent}, pendingRandom);
		rolled = true;
		if (stair->name.empty() || !std::isfinite(stair->deltaHeight))
			throw std::runtime_error("Invalid v20 staircase prefab");
		double delta = context.zDirection < 0 ? -stair->deltaHeight : stair->deltaHeight;
		if (pendingRandom.Odds(context.fudgeProbability)) delta = -delta;
		targetHeight = Area(*match->bindings.areas[*part.fromArea - 1]).preliminaryHeight + delta;
		if (!std::isfinite(*targetHeight)) throw std::overflow_error("v20 staircase height overflow");
	}

	std::optional<RoomId> child;
	std::optional<AreaId> childFloor;
	if (joinsRoom)
	{
		child = AddRoom();
		rooms[*child].requestedEnvironment = rule.newRoom->environment;
		childFloor = AddArea(*child, AreaMode::Floor, *options.childFloorLimit);
		RestrictArea(*childFloor, rule.newRoom->noGrow, rule.newRoom->noSprout);
	}
	std::optional<AreaId> newFloor;
	if (rule.newFloor)
	{
		const auto origin = *match->bindings.areas[rule.newFloor->fromArea - 1];
		newFloor = AddArea(room, AreaMode::Floor, newFloorLimit, targetHeight.value_or(Area(origin).preliminaryHeight));
		RestrictArea(*newFloor, rule.newFloor->noGrow, rule.newFloor->noSprout);
		rooms[room].internalConnections.push_back({origin, *newFloor});
	}
	std::optional<PreliminaryEdge> connection;
	std::vector<AreaId> partAreas;
	for (std::size_t i = 0; i < parts.size(); ++i)
	{
		const auto& part = parts[i];
		const auto area = AddChunk(room, part, std::numeric_limits<std::size_t>::max());
		partAreas.push_back(area);
		const auto chunkId = *Area(area).chunk;
		auto& chunk = chunks[chunkId];
		chunk.keepShape = keepShape[i];
		if (part.fromArea) chunk.fromArea = match->bindings.areas[*part.fromArea - 1];
		if (part.info.destinationArea) chunk.destinationArea = match->bindings.areas[*part.info.destinationArea - 1];
		if (part.info.kind == ShapeSymbol::Joiner)
		{
			chunk.destinationArea = childFloor;
			connection = PreliminaryEdge{room, *child, *chunk.fromArea, *childFloor, {}, 0, 0, chunkId};
		}
		if (part.info.kind == ShapeSymbol::Stair)
		{
			chunk.destinationArea = newFloor;
			chunk.prefab = stair->name;
			rooms[room].internalConnections.back().stair = chunkId;
			auto& elevation = areas[area].preliminaryHeight;
			elevation = Area(*chunk.fromArea).preliminaryHeight;
			if (*targetHeight < elevation)
			{
				elevation -= stair->deltaHeight;
				chunk.flipped = true;
				std::swap(chunk.fromArea, chunk.destinationArea);
				auto& from = chunk.part.info.fromDirection;
				auto& to = chunk.part.info.destinationDirection;
				if (part.info.shape == "L") std::swap(from, to);
				else
				{
					*from = 10 - *from;
					if (to) *to = 10 - *to;
				}
			}
			for (int x = std::max(1, part.lower.x - 2); x <= std::min(width, part.upper.x + 2); ++x)
				for (int y = std::max(1, part.lower.y - 2); y <= std::min(height, part.upper.y + 2); ++y)
					seeds[*grid.At(x, y)].noStair = room;
		}
	}
	InstallPattern(rule.pattern, match->transform, [&](SeedId seed, const ShapeElement& element) {
		const auto position = grid.Get(seed);
		const auto part = findPart(parts, position.x, position.y);
		if (element.symbol == ShapeSymbol::Disable) seeds[seed].disabled = room;
		else if (element.symbol == ShapeSymbol::Free) SetSeed(seed, std::nullopt);
		else if (part != parts.end()) SetSeed(seed, partAreas[part - parts.begin()]);
		else if (element.symbol == ShapeSymbol::NewArea) SetSeed(seed, newFloor);
		else if (element.symbol == ShapeSymbol::NewRoom) SetSeed(seed, childFloor);
		else if (element.symbol == ShapeSymbol::Liquid) SetSeed(seed, GetGrowthArea(room, AreaMode::Liquid));
		else if (element.symbol == ShapeSymbol::Cage) SetSeed(seed, GetGrowthArea(room, AreaMode::Cage, rule.fancyCage));
		else SetSeed(seed, match->bindings.areas[element.value - 1]);
	});
	if (connection)
	{
		if (rule.newRoom->opening) ReserveOpening(*connection, *rule.newRoom->opening, match->transform);
		edges.push_back(*connection);
	}
	rooms[room].rolledConsistentStairs = rolled;
	rooms[room].consistentStairs = consistent;
	random = pendingRandom;
	return match;
}

// v20 transform_connection and mark_connection_used for straight SPROUT_DIRECT edges.
std::optional<PreliminaryEdge> GrowthState::SproutDirect(RoomId room, const DirectSproutRule& rule,
	std::span<const ShapeTransform> transforms, const GrowthLimits& limits, std::size_t childFloorLimit)
{
	if (rule.direction < 2 || rule.direction > 8 || rule.direction % 2 != 0 || rule.width <= 0)
		throw std::invalid_argument("Direct sprout connection needs cardinal direction and positive width");
	const auto pattern = PreprocessShape(rule.rows);
	for (const auto& rewrite : pattern.rewrites)
		if (rewrite.output.top ||
			(rewrite.output.bottom.assignment && rewrite.output.bottom.symbol != ShapeSymbol::NewRoom))
			throw std::invalid_argument("Direct sprout rule must assign whole room seeds");
	const auto match = FirstMatch(room, pattern, transforms, limits, {"sprout", false, false});
	if (!match) return std::nullopt;
	const auto& transform = match->transform;
	const auto parentArea = match->bindings.areas[0].value();

	auto start = transform.Point(rule.from);
	const auto direction = transform.Direction(rule.direction);
	if (transform.transpose ^ transform.flipX ^ transform.flipY)
		start = Nudge(start, transform.Direction(Right[rule.direction]), rule.width - 1);
	const auto first = grid.At(start.x, start.y).value();
	std::vector<SeedId> protectedSeeds;
	for (int i = 0; i < rule.width; ++i)
	{
		const auto pos = Nudge(start, Right[direction], i);
		const auto head = grid.At(pos.x, pos.y).value();
		const auto neighbor = grid.Neighbor(head, direction);
		const auto next = Nudge(pos, direction);
		const auto foot = grid.At(next.x, next.y).value();
		if (neighbor.status != NeighborStatus::Found || Owner(head) != parentArea || Owner(neighbor.id))
			throw std::logic_error("Direct sprout returned an invalid provisional connection");
		protectedSeeds.push_back(head);
		protectedSeeds.push_back(foot);
	}

	const auto child = AddRoom();
	const auto childArea = AddArea(child, AreaMode::Floor, childFloorLimit);
	for (int x = 1; x <= pattern.width; ++x)
		for (int y = 1; y <= pattern.height; ++y)
		{
			if (!pattern.At(x, y).output.bottom.assignment) continue;
			const auto pos = transform.Point({x, y});
			const auto seed = grid.At(pos.x, pos.y).value();
			JoinIfSameArea(seed);
			SetSeed(seed, childArea);
		}
	for (const auto seed : protectedSeeds) seeds[seed].noAssignment = true;
	const PreliminaryEdge edge{room, child, parentArea, childArea, first, direction, rule.width};
	edges.push_back(edge);
	return edge;
}

// The built-in hall_1 and hall_2 growth rules share the same installation path.
bool GrowthState::GrowHall(RoomId roomId, const HallRule& rule, std::span<const ShapeTransform> transforms,
	const GrowthLimits& limits, V20Random& random)
{
	if (!Room(roomId).hallway) throw std::invalid_argument("Hall growth requires a hallway room");
	const auto pattern = PreprocessShape(rule.rows);
	const auto match = FirstMatch(roomId, pattern, transforms, limits, {rule.pass, false, false});
	if (!match) return false;
	if (!match->bindings.link || !match->bindings.areas[0])
		throw std::invalid_argument("Hall growth must consume a link from an existing hallway piece");
	const auto consumed = Chunk(*match->bindings.link);
	const auto prior = Area(*match->bindings.areas[0]).chunk.value();
	const auto previousDirection = consumed.part.info.destinationDirection.value();
	if (previousDirection < 1 || previousDirection > 9 || previousDirection == 5)
		throw std::invalid_argument("Hall link lacks a valid destination direction");
	const auto parts = LocateHallParts(pattern, rule);
	if (std::count_if(parts.begin(), parts.end(), [](const auto& part) {
		return part.info.kind == ShapeSymbol::Hallway;
	}) != 1)
		throw std::invalid_argument("Expected one new hallway piece");
	for (int x = 1; x <= pattern.width; ++x)
		for (int y = 1; y <= pattern.height; ++y)
		{
			const auto& output = pattern.At(x, y).output;
			if (!output.bottom.assignment && !(output.top && output.top->assignment)) continue;
			if (output.top || !std::any_of(parts.begin(), parts.end(), [&](const auto& part) {
				return x >= part.lower.x && x <= part.upper.x && y >= part.lower.y && y <= part.upper.y;
			}))
				throw std::invalid_argument("Hall growth assignment must lie inside a whole-seed chunk");
		}

	RetireChunk(*match->bindings.link);
	for (const auto& source : parts)
	{
		const auto part = match->transform.Part(source);
		const auto area = AddChunk(roomId, part, std::numeric_limits<std::size_t>::max());
		const auto id = Area(area).chunk.value();
		chunks[id].keepShape = random.Odds(part.info.keepShapeProbability.value_or(0));
		if (part.info.kind == ShapeSymbol::Hallway)
		{
			chunks[prior].joins[previousDirection] = id;
			chunks[id].joins[10 - previousDirection] = prior;
		}
		for (int x = part.lower.x; x <= part.upper.x; ++x)
			for (int y = part.lower.y; y <= part.upper.y; ++y)
			{
				const auto seed = grid.At(x, y).value();
				if (const auto top = grid.Get(seed).top)
				{
					SetSeed(*top, std::nullopt);
					SetSeed(seed, std::nullopt);
					grid.Join(seed);
				}
				SetSeed(seed, area);
			}
	}
	return true;
}

std::vector<HallPassTrial> GrowthState::RunHallGrowthPass(RoomId room, bool narrow, bool randomTransforms,
	std::span<const WeightedHallRule> weightedRules, std::span<ShapeTransform> transforms,
	const GrowthLimits& limits, V20Random& random)
{
	if (!Room(room).hallway) throw std::invalid_argument("Only a hallway runs hall growth");
	const std::string_view pass = narrow ? "hall_1" : "hall_2";
	std::vector<const HallRule*> rules;
	std::vector<double> weights;
	for (const auto& option : weightedRules)
		if (option.rule && option.rule->pass == pass && option.effectiveWeight > 0)
		{
			rules.push_back(option.rule);
			weights.push_back(option.effectiveWeight);
		}

	// Grower_grammatical_room first draws the ordinary room budget, even when
	// overwriting that budget for a hallway.
	random.IntRange(1, 3);
	const auto attempts = narrow ? random.IntRange(5, 15) : random.IntRange(3, 8);
	std::vector<HallPassTrial> trace;
	if (rules.empty()) return trace;
	for (int i = 0; i < attempts; ++i)
	{
		// apply_a_rule uses #rules on a table keyed by rule names, so only
		// its x=0 trial is executed for that pass iteration in v20.
		const auto& rule = *rules[random.WeightedIndex(weights)];
		if (randomTransforms) random.Shuffle(transforms);
		trace.push_back({rule.name, GrowHall(room, rule, transforms, limits, random)});
	}
	return trace;
}

void GrowthState::MarkHallTerminator(ChunkId piece, bool cutOff)
{
	if (Chunk(piece).part.info.kind != ShapeSymbol::Hallway)
		throw std::invalid_argument("Hall terminator must be a hallway chunk");
	chunks[piece].terminator = true;
	chunks[piece].cutOff = cutOff;
}

bool GrowthState::PruneHall(RoomId room, ChunkId firstPiece, std::size_t preliminaryConnections)
{
	if (!Room(room).hallway) throw std::invalid_argument("Only hallways have a chunk frontier");
	const auto areasInRoom = Room(room).areas;
	for (auto it = areasInRoom.rbegin(); it != areasInRoom.rend(); ++it)
	{
		const auto chunk = Area(*it).chunk;
		if (chunk && Chunk(*chunk).part.info.kind == ShapeSymbol::Link) RetireChunk(*chunk);
	}
	if (preliminaryConnections < 2) return false;
	if (Area(Chunk(firstPiece).area).room != room)
		throw std::invalid_argument("Hall prune anchor is in a different room");
	std::vector<bool> seen(chunks.size());
	auto visit = [&](const auto& recurse, ChunkId id, std::optional<ChunkId> parent) -> void
	{
		seen[id] = true;
		auto& chunk = chunks[id];
		auto neighbors = chunk.joins;
		for (const auto neighbor : neighbors)
			if (neighbor && !seen[*neighbor]) recurse(recurse, *neighbor, id);
		if (chunk.terminator && !chunk.cutOff) return;
		const auto exits = std::count_if(chunk.joins.begin(), chunk.joins.end(), [&](const auto neighbor) {
			return neighbor && !chunks[*neighbor].delayPruned;
		});
		if (exits >= 2) return;
		neighbors = chunk.joins;
		for (const auto neighbor : neighbors)
			if (neighbor && chunks[*neighbor].delayPruned) RetireChunk(*neighbor);
		if (parent && chunks[*parent].keepShape && !chunk.terminator)
		{
			chunk.delayPruned = true;
			return;
		}
		RetireChunk(id);
	};
	visit(visit, firstPiece, std::nullopt);
	return true;
}
}
