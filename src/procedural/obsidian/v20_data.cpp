// SPDX-License-Identifier: GPL-3.0-or-later
#include "v20_data.h"

#include <cmath>
#include <limits>
#include <mutex>
#include <stdexcept>
#include <unordered_set>

#include "rapidjson_config.h"

namespace BloomProc::Obsidian::V20
{
const std::string* Intern(std::string_view text)
{
	struct Pool
	{
		std::mutex lock;
		std::unordered_set<std::string> strings;
	};
	static Pool pool;
	std::lock_guard guard(pool.lock);
	return &*pool.strings.emplace(text).first;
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

Value Value::operator[](const Value& key) const
{
	return kind == Kind::Table ? Index(table, key) : Value{};
}

size_t Value::Hash() const
{
	switch (kind)
	{
	case Kind::Nil: return 0;
	case Kind::Boolean: return boolean ? 1 : 2;
	case Kind::Number: return std::hash<double>{}(number);
	case Kind::String: return std::hash<const void*>{}(text);
	case Kind::Function: return ~std::hash<const void*>{}(text);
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
		}
		else
		{
			if (!entry.live) ++live;
			entry.live = true;
			entry.value = value;
		}
	}
	else if (!value.IsNil())
	{
		index.emplace(key, entries.size());
		entries.push_back({ key, value, true });
		++live;
	}
	// Keep the border of the 1..n sequence.
	if (key.IsNumber())
	{
		const double n = key.AsNumber();
		if (n >= 1 && n == std::floor(n))
		{
			const size_t k = size_t(n);
			if (value.IsNil() && k <= border) border = k - 1;
			else if (!value.IsNil() && k == border + 1)
				while (!Get(double(border + 1)).IsNil()) ++border;
		}
	}
}

void Table::Insert(size_t position, const Value& value)
{
	const size_t length = border;
	if (position < 1 || position > length + 1) throw std::runtime_error("v20 table.insert position out of bounds");
	for (size_t i = length; i >= position; --i) Set(double(i + 1), Get(double(i)));
	Set(double(position), value);
}

Value Table::Remove(size_t position)
{
	const size_t length = border;
	if (length == 0) return {};
	if (position < 1 || position > length) throw std::runtime_error("v20 table.remove position out of bounds");
	const Value removed = Get(double(position));
	for (size_t i = position; i < length; ++i) Set(double(i), Get(double(i + 1)));
	Set(double(length), Value{});
	return removed;
}

Entries Table::Pairs() const
{
	Entries result;
	result.reserve(live);
	for (const Entry& entry : entries)
		if (entry.live) result.emplace_back(entry.key, entry.value);
	return result;
}

Value Index(const Table* table, const Value& key)
{
	for (int depth = 0; table && depth < 100; ++depth)
	{
		Value value = table->Get(key);
		if (!value.IsNil() || !table->metatable) return value;
		const Value handler = table->metatable->Get("__index");
		if (handler.IsTable()) { table = handler.AsTable(); continue; }
		if (handler.IsFunction() && handler.AsString().starts_with("scripts/util.lua:"))
		{
			// table.INHERIT_META: if t.__parent then return t.__parent[k] end
			const Value parent = table->Get("__parent");
			if (!parent.IsTable()) return {};
			table = parent.AsTable();
			continue;
		}
		if (handler.IsNil()) return {};
		throw std::runtime_error("unsupported v20 __index " + handler.AsString());
	}
	return {};
}

namespace
{
thread_local OrderProvider* orderProvider = nullptr;
}

void SetOrderProvider(OrderProvider* provider)
{
	orderProvider = provider;
}

Entries Pairs(std::string_view site, const Table* table)
{
	if (!table) throw std::runtime_error("v20 pairs() on nil at " + std::string(site));
	return orderProvider ? orderProvider->Pairs(site, *table) : table->Pairs();
}

void SkipPairs(std::string_view site)
{
	if (orderProvider) orderProvider->Skip(site);
}

void Store::SetRoot(std::string_view name, const Value& value)
{
	for (auto& [rootName, rootValue] : roots)
		if (rootName == name) { rootValue = value; return; }
	roots.emplace_back(std::string(name), value);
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
	if (lines.size() < size_t(count) + 3) throw std::runtime_error("v20 data table count mismatch");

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
	// Further single-member sections (scalars, rng, ...) are kept as JSON text.
	for (size_t i = size_t(count) + 2; i + 1 < lines.size(); ++i)
	{
		const std::string_view line = lines[i];
		const size_t open = line.find('"'), close = line.find('"', open + 1);
		if (open != 1 || close == std::string_view::npos || line.substr(close, 2) != "\":")
			throw std::runtime_error("invalid v20 data section");
		store->sections.emplace_back(std::string(line.substr(2, close - 2)),
			std::string(line.substr(close + 2, line.size() - close - 3)));
	}
	return store;
}

std::string_view Store::Section(std::string_view name) const
{
	for (const auto& [sectionName, json] : sections)
		if (sectionName == name) return json;
	return {};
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

namespace
{
constexpr const char* MakeAllPieces[] = {
#include "data_doom2_boom_v20_make_all.inc"
};
}

namespace
{
const std::string& MakeAllText()
{
	static const std::string text = []
	{
		std::string joined;
		size_t size = 0;
		for (const char* piece : MakeAllPieces) size += std::char_traits<char>::length(piece);
		joined.reserve(size);
		for (const char* piece : MakeAllPieces) joined += piece;
		return joined;
	}();
	return text;
}
}

const Store& Store::DoomMakeAll()
{
	static const std::unique_ptr<Store> store = Parse(MakeAllText());
	return *store;
}

std::unique_ptr<Store> Store::DoomMakeAllCopy() { return Parse(MakeAllText()); }
}
