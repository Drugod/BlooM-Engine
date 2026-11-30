// SPDX-License-Identifier: GPL-3.0-or-later
#include "v20_data.h"

#include <cmath>
#include <functional>
#include <limits>
#include <stdexcept>

#include "../../common/thirdparty/rapidjson/document.h"

namespace BloomProc::Obsidian::V20
{
Value Value::Boolean(bool value)
{
	Value result;
	result.kind = Kind::Boolean;
	result.boolean = value;
	return result;
}

Value Value::Number(double value)
{
	Value result;
	result.kind = Kind::Number;
	result.number = value == 0 ? 0.0 : value; // -0 and 0 are the same key
	return result;
}

Value Value::String(std::string_view value)
{
	Value result;
	result.kind = Kind::String;
	result.text = std::make_shared<const std::string>(value);
	return result;
}

Value Value::Function(std::string_view location)
{
	Value result;
	result.kind = Kind::Function;
	result.text = std::make_shared<const std::string>(location);
	return result;
}

Value Value::Of(Table* table)
{
	Value result;
	if (table)
	{
		result.kind = Kind::Table;
		result.table = table;
	}
	return result;
}

bool Value::AsBoolean() const
{
	if (kind != Kind::Boolean) throw std::runtime_error("v20 value is not a boolean");
	return boolean;
}

double Value::AsNumber() const
{
	if (kind != Kind::Number) throw std::runtime_error("v20 value is not a number");
	return number;
}

const std::string& Value::AsString() const
{
	if (kind != Kind::String && kind != Kind::Function) throw std::runtime_error("v20 value is not a string");
	return *text;
}

Table* Value::AsTable() const
{
	if (kind != Kind::Table) throw std::runtime_error("v20 value is not a table");
	return table;
}

bool Value::operator==(const Value& other) const
{
	if (kind != other.kind) return false;
	switch (kind)
	{
	case Kind::Nil: return true;
	case Kind::Boolean: return boolean == other.boolean;
	case Kind::Number: return number == other.number;
	case Kind::String:
	case Kind::Function: return *text == *other.text;
	case Kind::Table: return table == other.table;
	}
	return false;
}

size_t Value::Hash() const
{
	switch (kind)
	{
	case Kind::Nil: return 0;
	case Kind::Boolean: return boolean ? 1 : 2;
	case Kind::Number: return std::hash<double>{}(number);
	case Kind::String: return std::hash<std::string_view>{}(*text);
	case Kind::Function: return ~std::hash<std::string_view>{}(*text);
	case Kind::Table: return std::hash<const void*>{}(table);
	}
	return 0;
}

Value Table::Get(const Value& key) const
{
	const auto found = index.find(key);
	return found == index.end() || !entries[found->second].live ? Value{} : entries[found->second].value;
}

void Table::Set(const Value& key, const Value& value)
{
	if (key.IsNil()) throw std::runtime_error("v20 table index is nil");
	if (key.IsNumber() && std::isnan(key.AsNumber())) throw std::runtime_error("v20 table index is NaN");
	const auto found = index.find(key);
	if (found != index.end())
	{
		Entry& entry = entries[found->second];
		if (value.IsNil())
		{
			if (entry.live) --live;
			entry.live = false;
			entry.value = {};
			return;
		}
		if (!entry.live) ++live;
		entry.live = true;
		entry.value = value;
		return;
	}
	if (value.IsNil()) return;
	index.emplace(key, entries.size());
	entries.push_back({ key, value, true });
	++live;
}

size_t Table::Length() const
{
	size_t length = 0;
	while (!Get(Value::Number(double(length + 1))).IsNil()) ++length;
	return length;
}

std::vector<std::pair<Value, Value>> Table::Pairs() const
{
	std::vector<std::pair<Value, Value>> result;
	result.reserve(live);
	for (const Entry& entry : entries)
		if (entry.live) result.emplace_back(entry.key, entry.value);
	return result;
}

Table* Store::NewTable()
{
	return &tables.emplace_back();
}

Value Store::Root(std::string_view name) const
{
	for (const auto& [rootName, value] : roots)
		if (rootName == name) return value;
	return {};
}

namespace
{
Value Decode(const rapidjson::Value& json, const std::vector<Table*>& byId)
{
	if (json.IsString()) return Value::String({ json.GetString(), json.GetStringLength() });
	if (json.IsBool()) return Value::Boolean(json.GetBool());
	if (json.IsNumber()) return Value::Number(json.GetDouble());
	if (!json.IsObject() || json.MemberCount() != 1) throw std::runtime_error("invalid v20 data value");
	const auto& member = *json.MemberBegin();
	const std::string_view tag(member.name.GetString(), member.name.GetStringLength());
	if (tag == "$t")
	{
		const unsigned id = member.value.GetUint();
		if (id == 0 || id >= byId.size()) throw std::runtime_error("invalid v20 table reference");
		return Value::Of(byId[id]);
	}
	if (tag == "$f") return Value::Function({ member.value.GetString(), member.value.GetStringLength() });
	if (tag == "$n")
	{
		const std::string_view special = member.value.GetString();
		if (special == "inf") return Value::Number(std::numeric_limits<double>::infinity());
		if (special == "-inf") return Value::Number(-std::numeric_limits<double>::infinity());
		return Value::Number(std::numeric_limits<double>::quiet_NaN());
	}
	if (tag == "$u") return Value::String(std::string("<userdata:") + member.value.GetString() + ">");
	throw std::runtime_error("unknown v20 data tag");
}

std::vector<std::string_view> Lines(std::string_view text)
{
	std::vector<std::string_view> lines;
	while (!text.empty())
	{
		const size_t end = text.find('\n');
		const std::string_view line = text.substr(0, end);
		if (!line.empty()) lines.push_back(line);
		if (end == std::string_view::npos) break;
		text.remove_prefix(end + 1);
	}
	return lines;
}
}

std::unique_ptr<Store> Store::Parse(std::string_view jsonl)
{
	auto store = std::make_unique<Store>();
	const auto lines = Lines(jsonl);
	if (lines.size() < 3) throw std::runtime_error("truncated v20 data");

	rapidjson::Document last;
	last.Parse<rapidjson::kParseFullPrecisionFlag>(lines.back().data(), lines.back().size());
	if (last.HasParseError() || !last.HasMember("end")) throw std::runtime_error("v20 data has no end marker");
	const unsigned count = last["end"].GetUint();
	if (lines.size() != size_t(count) + 3) throw std::runtime_error("v20 data table count mismatch");

	std::vector<Table*> byId(count + 1, nullptr);
	for (unsigned id = 1; id <= count; ++id) byId[id] = store->NewTable();

	for (unsigned i = 1; i <= count; ++i)
	{
		rapidjson::Document line;
		line.Parse<rapidjson::kParseFullPrecisionFlag>(lines[i].data(), lines[i].size());
		if (line.HasParseError()) throw std::runtime_error("invalid v20 table record");
		const unsigned id = line["id"].GetUint();
		if (id != i) throw std::runtime_error("v20 table records out of order");
		Table* table = byId[id];
		const auto& kv = line["kv"];
		if (!kv.IsArray() || kv.Size() % 2) throw std::runtime_error("invalid v20 key/value list");
		for (rapidjson::SizeType k = 0; k < kv.Size(); k += 2)
			table->Set(Decode(kv[k], byId), Decode(kv[k + 1], byId));
		if (line.HasMember("mt")) table->metatable = Decode(line["mt"], byId).AsTable();
	}

	rapidjson::Document header;
	header.Parse<rapidjson::kParseFullPrecisionFlag>(lines[0].data(), lines[0].size());
	if (header.HasParseError() || !header.HasMember("roots")) throw std::runtime_error("v20 data has no roots");
	for (const auto& root : header["roots"].GetObject())
		store->roots.emplace_back(root.name.GetString(), Decode(root.value, byId));

	rapidjson::Document modules;
	const auto& moduleLine = lines[count + 1];
	modules.Parse<rapidjson::kParseFullPrecisionFlag>(moduleLine.data(), moduleLine.size());
	if (modules.HasParseError() || !modules.HasMember("modules")) throw std::runtime_error("v20 data has no modules");
	for (const auto& module : modules["modules"].GetArray())
	{
		ModuleHooks hooks{ module["name"].GetString(), module["priority"].GetDouble(), {} };
		for (const auto& hook : module["hooks"].GetObject())
			hooks.hooks.emplace_back(hook.name.GetString(), hook.value["$f"].GetString());
		store->modules.push_back(std::move(hooks));
	}
	return store;
}

namespace
{
constexpr const char* DoomPieces[] = {
#include "data_doom2_boom_v20.inc"
};
}

const Store& Store::DoomReference()
{
	static const std::unique_ptr<Store> store = []
	{
		std::string text;
		for (const char* piece : DoomPieces) text += piece;
		return Parse(text);
	}();
	return *store;
}
}
