// SPDX-License-Identifier: GPL-3.0-or-later
// Native data model for the Obsidian v20 port. It holds the tables that v20
// keeps in GAME, PARAM, PREFABS and related globals, with the iteration order
// observed through pairs() in the pinned reference. No Lua runs in the engine:
// the data is C++ (generated from the reference) and the logic is ported C++.
#pragma once

#include <cstdint>
#include <deque>
#include <memory>
#include <span>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace BloomProc::Obsidian::V20
{
struct Table;

// Value with Lua-equivalent identity rules: numbers compare by value, strings
// by content, tables by identity. Functions are kept as source locations of the
// v20 function they refer to; the ported C++ implementation is looked up there.
class Value
{
public:
	enum class Kind : uint8_t { Nil, Boolean, Number, String, Table, Function };

	Value() = default;
	static Value Boolean(bool value);
	static Value Number(double value);
	static Value String(std::string_view value);
	static Value Function(std::string_view location);
	static Value Of(Table* table);

	Kind GetKind() const { return kind; }
	bool IsNil() const { return kind == Kind::Nil; }
	bool IsTable() const { return kind == Kind::Table; }
	bool IsString() const { return kind == Kind::String; }
	bool IsNumber() const { return kind == Kind::Number; }
	bool IsBoolean() const { return kind == Kind::Boolean; }
	bool IsFunction() const { return kind == Kind::Function; }
	// Lua truthiness: only nil and false are false.
	bool Truthy() const { return !(kind == Kind::Nil || (kind == Kind::Boolean && !boolean)); }

	bool AsBoolean() const;
	double AsNumber() const;
	const std::string& AsString() const; // strings and function locations
	Table* AsTable() const;

	bool operator==(const Value& other) const;
	size_t Hash() const;

private:
	Kind kind = Kind::Nil;
	bool boolean = false;
	double number = 0;
	std::shared_ptr<const std::string> text;
	Table* table = nullptr;
};

struct ValueHash { size_t operator()(const Value& value) const { return value.Hash(); } };

struct Table
{
	struct Entry { Value key, value; bool live; };

	Value Get(const Value& key) const;
	Value Get(std::string_view key) const { return Get(Value::String(key)); }
	Value Get(double key) const { return Get(Value::Number(key)); }
	// Assigning nil removes the key. As in a Lua node, a removed key keeps its
	// position and reuses it when assigned again; new keys go last.
	void Set(const Value& key, const Value& value);
	void Set(std::string_view key, const Value& value) { Set(Value::String(key), value); }
	// Lua border (#t) of the sequence part.
	size_t Length() const;
	// Live entries in iteration order.
	std::vector<std::pair<Value, Value>> Pairs() const;
	size_t Size() const { return live; }

	Table* metatable = nullptr;

private:
	std::vector<Entry> entries;
	std::unordered_map<Value, size_t, ValueHash> index;
	size_t live = 0;
};

struct ModuleHooks
{
	std::string name;
	double priority;
	std::vector<std::pair<std::string, std::string>> hooks; // hook -> v20 function location
};

class Store
{
public:
	// Parse the JSON lines produced by export_obsidian_v20_data.ps1.
	static std::unique_ptr<Store> Parse(std::string_view jsonl);
	// The embedded Doom II/Boom reference state after ob_build_setup.
	static const Store& DoomReference();

	Table* NewTable();
	Value Root(std::string_view name) const;
	std::span<const ModuleHooks> Modules() const { return modules; }
	size_t TableCount() const { return tables.size(); }

private:
	std::deque<Table> tables;
	std::vector<std::pair<std::string, Value>> roots;
	std::vector<ModuleHooks> modules;
};
}
