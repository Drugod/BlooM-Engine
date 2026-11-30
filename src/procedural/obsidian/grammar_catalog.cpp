// SPDX-License-Identifier: GPL-3.0-or-later
#include "grammar_catalog.h"
#include "../../common/thirdparty/rapidjson/document.h"

#include <algorithm>
#include <stdexcept>

namespace BloomProc::Obsidian
{
namespace
{
constexpr CatalogRule Rules[] = {
#include "catalog_v20.inc"
};

rapidjson::Document ReadMetadata(const CatalogRule& rule)
{
	rapidjson::Document metadata;
	metadata.Parse(rule.metadata.data(), rule.metadata.size());
	if (metadata.HasParseError() || !metadata.IsObject())
		throw std::runtime_error("Invalid v20 rule metadata: " + std::string(rule.name));
	return metadata;
}

std::optional<int> Integer(const rapidjson::Value& object, const char* key)
{
	const auto field = object.FindMember(key);
	if (field == object.MemberEnd()) return std::nullopt;
	return field->value.GetInt();
}

double Number(const rapidjson::Value& object, const char* key, double fallback)
{
	const auto field = object.FindMember(key);
	return field == object.MemberEnd() ? fallback : field->value.GetDouble();
}

std::optional<ShapeSymbol> PartKind(std::string_view name)
{
	if (name == "stair") return ShapeSymbol::Stair;
	if (name == "joiner") return ShapeSymbol::Joiner;
	if (name == "closet") return ShapeSymbol::Closet;
	if (name == "hallway") return ShapeSymbol::Hallway;
	if (name == "link") return ShapeSymbol::Link;
	return std::nullopt;
}

std::vector<ShapePartInfo> PartMetadata(const rapidjson::Document& metadata)
{
	std::vector<ShapePartInfo> result;
	for (const auto& item : metadata.GetObject())
	{
		std::string_view name(item.name.GetString(), item.name.GetStringLength());
		const auto found = name.find_first_of("0123456789");
		const auto kind = PartKind(name.substr(0, found));
		if (!kind || !item.value.IsObject()) continue;
		ShapePartInfo part{*kind};
		if (found != name.npos)
		{
			const auto separator = name.find('_', found);
			if (separator == name.npos) continue;
			part.x = std::stoi(std::string(name.substr(found, separator - found)));
			part.y = std::stoi(std::string(name.substr(separator + 1)));
		}
		part.fromDirection = Integer(item.value, "from_dir");
		part.destinationDirection = Integer(item.value, "dest_dir");
		part.keepShapeProbability = Integer(item.value, "keep_shape_prob");
		part.destinationArea = Integer(item.value, "dest_area");
		if (const auto shape = item.value.FindMember("shape"); shape != item.value.MemberEnd())
			part.shape = shape->value.GetString();
		if (const auto usage = item.value.FindMember("usage"); usage != item.value.MemberEnd())
			part.usage = usage->value.GetString();
		result.push_back(std::move(part));
	}
	return result;
}
}

std::span<const CatalogRule> V20GrammarCatalog() { return Rules; }

CompiledCatalogRule CompileCatalogRule(const CatalogRule& rule)
{
	try
	{
		std::vector<std::string_view> diagonals;
		auto remaining = rule.diagonals;
		while (!remaining.empty())
		{
			const auto delimiter = remaining.find('|');
			diagonals.push_back(remaining.substr(0, delimiter));
			if (delimiter == remaining.npos) break;
			remaining.remove_prefix(delimiter + 1);
		}
		auto pattern = PreprocessShape(rule.rows, diagonals);
		if (rule.pass == "root" || rule.pass == "exit") pattern.focalPoints = {};
		const auto metadata = ReadMetadata(rule);
		const auto parts = PartMetadata(metadata);
		auto compiledParts = LocateShapeParts(pattern, parts);
		std::optional<double> skip;
		if (const auto found = metadata.FindMember("skip_prob"); found != metadata.MemberEnd())
			skip = found->value.GetDouble();
		std::optional<double> skew;
		if (const auto found = metadata.FindMember("prob_skew"); found != metadata.MemberEnd())
			skew = found->value.GetDouble();
		std::vector<std::string> styles;
		const auto& styleData = metadata["styles"];
		if (styleData.IsArray())
			for (const auto& style : styleData.GetArray()) styles.emplace_back(style.GetString());
		std::string hallType;
		if (const auto room = metadata.FindMember("new_room"); room != metadata.MemberEnd() && room->value.IsObject())
			if (const auto hall = room->value.FindMember("hall_type"); hall != room->value.MemberEnd())
				hallType = hall->value.GetString();
		auto areaOptions = [&](const char* key) -> std::optional<NewFloorRule> {
			const auto area = metadata.FindMember(key);
			if (area == metadata.MemberEnd()) return std::nullopt;
			const auto& data = area->value;
			if (!data.IsObject()) throw std::runtime_error("Invalid area metadata");
			auto truthy = [&](const char* name) {
				const auto field = data.FindMember(name);
				return field != data.MemberEnd() && (!field->value.IsBool() || field->value.GetBool());
			};
			return NewFloorRule{Integer(data, "from_area").value_or(1), truthy("no_grow"), truthy("no_sprout")};
		};
		std::optional<NewRoomRule> newRoom;
		if (const auto options = areaOptions("new_room"))
		{
			const auto& room = metadata["new_room"];
			std::optional<RuleOpening> opening;
			if (const auto conn = room.FindMember("conn"); conn != room.MemberEnd())
			{
				const auto& data = conn->value;
				opening = RuleOpening{{data["x"].GetInt(), data["y"].GetInt()}, data["dir"].GetInt(),
					Integer(data, "w").value_or(1)};
			}
			const auto env = room.FindMember("env");
			newRoom = NewRoomRule{env == room.MemberEnd() ? "" : env->value.GetString(),
				opening, options->noGrow, options->noSprout};
		}
		return {rule, std::move(pattern), std::move(compiledParts), Number(metadata, "prob", 0), skip, skew,
			std::move(styles), std::move(hallType), areaOptions("new_area"), std::move(newRoom),
			metadata.HasMember("cage_mode")};
	}
	catch (const std::exception& error)
	{
		throw std::runtime_error(std::string(rule.name) + ": " + error.what());
	}
}

double StyleWeight(std::string_view name, std::span<const V20Style> styles)
{
	if (name.empty()) return 1;
	constexpr double amounts[] = {0, 0.28 / 2, 0.28, (0.28 + 1.0) / 2, 1, (1.0 + 3.5) / 2, 3.5};
	const auto style = std::find_if(styles.begin(), styles.end(), [&](const auto& entry) { return entry.name == name; });
	if (style == styles.end()) throw std::invalid_argument("Missing v20 style: " + std::string(name));
	return amounts[std::size_t(style->amount)];
}

// Grower_calc_rule_probs, before contextual pass selection and unusual layout modifiers.
double RollRuleWeight(const CompiledCatalogRule& rule, const RuleWeightContext& context, V20Random& random)
{
	if (rule.skipProbability && random.Odds(*rule.skipProbability)) return 0;
	if (!context.gameAllowed || !context.portAllowed) return 0;
	if (!context.hasLiquid && std::find(rule.styles.begin(), rule.styles.end(), "liquids") != rule.styles.end()) return 0;
	if ((rule.hallType == "narrow" && !context.narrowHalls) ||
		(rule.hallType == "wide" && !context.wideHalls)) return 0;

	double factor = 1;
	for (const auto& name : rule.styles) factor *= StyleWeight(name, context.styles);
	double weight = rule.probability * factor;
	if (rule.skew)
	{
		const auto full = *rule.skew, half = (1.0 + full) / 2;
		const double multipliers[] = {1 / full, 1 / half, 1, half, full};
		weight *= multipliers[random.IntRange(0, 4)];
	}
	return context.nature && !rule.hallType.empty() ? 0 : weight;
}

void CheckCatalogRule(const CompiledCatalogRule& rule)
{
	const auto metadata = ReadMetadata(rule.source);
	auto require = [&](bool passed, const char* field) {
		if (!passed) throw std::runtime_error(std::string(rule.source.name) + " differs in " + field);
	};
	const auto& focal = metadata["focal_points"];
	const auto& growth = metadata["area_growths"];
	for (unsigned i = 0; i < 4; ++i)
	{
		const std::string key = i == 0 ? "link" : std::to_string(i);
		const auto member = focal.IsObject() ? focal.FindMember(key.c_str()) : rapidjson::Value::ConstMemberIterator{};
		const rapidjson::Value* location = nullptr;
		if (focal.IsObject() && member != focal.MemberEnd()) location = &member->value;
		else if (focal.IsArray() && i > 0 && i <= focal.Size()) location = &focal[i - 1];
		const auto point = rule.pattern.focalPoints[i];
		require(point.has_value() == (location != nullptr), "focal count");
		if (point)
			require(point->x == (*location)["gx"].GetInt() && point->y == (*location)["gy"].GetInt(), "focal coordinates");
		if (i > 0)
		{
			int expected = 0;
			if (growth.IsArray() && i <= growth.Size()) expected = growth[i - 1].GetInt();
			else if (growth.IsObject()) expected = Integer(growth, key.c_str()).value_or(0);
			require(rule.pattern.areaGrowth[i - 1] == std::size_t(expected), "area growth");
		}
	}
	const auto rects = metadata.FindMember("rects");
	require(rule.parts.size() == (rects == metadata.MemberEnd() ? 0 : rects->value.Size()), "chunk count");
	for (unsigned i = 0; i < rule.parts.size(); ++i)
	{
		const auto& rect = rects->value[i];
		const auto& part = rule.parts[i];
		require(PartKind(rect["kind"].GetString()) == part.info.kind && rect["x1"].GetInt() == part.lower.x &&
			rect["y1"].GetInt() == part.lower.y && rect["x2"].GetInt() == part.upper.x &&
			rect["y2"].GetInt() == part.upper.y, "chunk coordinates");
		require(part.info.fromDirection == Integer(rect, "from_dir") &&
			part.info.destinationDirection == Integer(rect, "dest_dir") &&
			part.fromArea == Integer(rect, "from_area"), "chunk directions");
		const auto usage = rect.FindMember("usage");
		require(part.info.usage == (usage == rect.MemberEnd() ? "" : usage->value.GetString()) &&
			part.info.destinationArea == Integer(rect, "dest_area"), "chunk metadata");
	}
}
}
