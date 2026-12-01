// SPDX-License-Identifier: GPL-3.0-or-later
// Native data model for the Obsidian v20 port. The v20 generator keeps its
// state (GAME, PARAM, PREFABS, LEVEL, THEME, STYLE, ...) in dynamic tables
// whose fields are added all over the original code. The port keeps that state
// in these C++ tables, with Lua value and identity rules, and translates the
// logic function by function. No Lua runs in the engine.
#pragma once

#include <cstdint>
#include <deque>
#include <functional>
#include <memory>
#include <span>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace BloomProc::Obsidian::V20
{
struct Table;

// Interned immutable string. Equal contents share one address.
const std::string* Intern(std::string_view text);

class Value
{
public:
	enum class Kind : uint8_t { Nil, Boolean, Number, String, Table, Function };

	Value() = default;
	Value(double number) : kind(Kind::Number), number(number == 0 ? 0.0 : number) {}
	Value(int number) : Value(double(number)) {}
	Value(bool) = delete; // use Value::Boolean, avoids pointer/int conversions
	Value(const char* text) : Value(std::string_view(text)) {}
	Value(std::string_view text) : kind(Kind::String), text(Intern(text)) {}
	Value(const std::string& text) : Value(std::string_view(text)) {}
	Value(Table* table) : kind(table ? Kind::Table : Kind::Nil), table(table) {}

	static Value Boolean(bool value) { Value v; v.kind = Kind::Boolean; v.boolean = value; return v; }
	static Value Number(double value) { return Value(value); }
	static Value String(std::string_view value) { return Value(value); }
	static Value Function(std::string_view location) { Value v(location); v.kind = Kind::Function; return v; }
	static Value Of(Table* table) { return Value(table); }

	Kind GetKind() const { return kind; }
	bool IsNil() const { return kind == Kind::Nil; }
	bool IsTable() const { return kind == Kind::Table; }
	bool IsString() const { return kind == Kind::String; }
	bool IsNumber() const { return kind == Kind::Number; }
	bool IsBoolean() const { return kind == Kind::Boolean; }
	bool IsFunction() const { return kind == Kind::Function; }
	// Lua truthiness: only nil and false are false.
	bool Truthy() const { return !(kind == Kind::Nil || (kind == Kind::Boolean && !boolean)); }
	explicit operator bool() const { return Truthy(); }

	bool AsBoolean() const;
	double AsNumber() const;
	const std::string& AsString() const; // strings and function locations
	Table* AsTable() const;
	// Field access through metatables, as t[k] in Lua. Nil when not a table.
	Value operator[](const Value& key) const;

	bool operator==(const Value& other) const
	{
		if (kind != other.kind) return false;
		switch (kind)
		{
		case Kind::Nil: return true;
		case Kind::Boolean: return boolean == other.boolean;
		case Kind::Number: return number == other.number;
		case Kind::String: case Kind::Function: return text == other.text;
		case Kind::Table: return table == other.table;
		}
		return false;
	}
	size_t Hash() const;

private:
	Kind kind = Kind::Nil;
	bool boolean = false;
	union
	{
		double number = 0;
		const std::string* text;
		Table* table;
	};
};

struct ValueHash { size_t operator()(const Value& value) const { return value.Hash(); } };
using Entries = std::vector<std::pair<Value, Value>>;

struct Table
{
	// Raw access (rawget/rawset).
	Value Get(const Value& key) const;
	// Assigning nil removes the key. As in a Lua node, a removed key keeps its
	// position and reuses it when assigned again; new keys go last.
	void Set(const Value& key, const Value& value);
	// Lua border (#t) of the sequence part.
	size_t Length() const { return border; }
	// table.insert / table.remove with Lua semantics on the sequence part.
	void Insert(const Value& value) { Set(double(border + 1), value); }
	void Insert(size_t position, const Value& value);
	Value Remove(size_t position);
	Value Remove() { return Remove(border); }
	// Live entries in this table's own (insertion) order.
	Entries Pairs() const;
	size_t Size() const { return live; }
	bool Empty() const { return live == 0; }

	Table* metatable = nullptr;

private:
	struct Entry { Value key, value; bool live; };
	std::vector<Entry> entries;
	std::unordered_map<Value, size_t, ValueHash> index;
	size_t live = 0, border = 0;
};

// Index with metatables (__index tables and util.lua INHERIT_META).
Value Index(const Table* table, const Value& key);

// Iteration order of pairs() at an original call site. Production uses each
// table's own order. Verification installs a provider that replays the order
// recorded from a v20 run (see OBSIDIAN_COVERAGE.md).
class OrderProvider
{
public:
	virtual ~OrderProvider() = default;
	virtual Entries Pairs(std::string_view site, const Table& table) = 0;
	// A pairs() of the original over a value the port keeps as a C++ struct
	// (for example table.copy of a transform): consume its record.
	virtual void Skip(std::string_view site) = 0;
};
void SetOrderProvider(OrderProvider* provider);
// pairs(t) at the original site "file.lua:line".
Entries Pairs(std::string_view site, const Table* table);
void SkipPairs(std::string_view site);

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
	// The embedded Doom II/Boom data state at the start of Level_make_all
	// (input of the native generator, see v20_generate.h).
	static const Store& DoomMakeAll();
	// A fresh copy of the same data (generation changes the tables it uses).
	static std::unique_ptr<Store> DoomMakeAllCopy();

	Table* NewTable();
	// Table with the dump id (1-based); tables are created in id order by Parse.
	Table* ById(size_t id) const { return id >= 1 && id <= tables.size() ? const_cast<Table*>(&tables[id - 1]) : nullptr; }
	Value Root(std::string_view name) const;
	void SetRoot(std::string_view name, const Value& value);
	std::span<const ModuleHooks> Modules() const { return modules; }
	size_t TableCount() const { return tables.size(); }
	std::span<const std::pair<std::string, Value>> Roots() const { return roots; }
	// Raw JSON of an extra section such as "scalars" or "rng"; empty if absent.
	std::string_view Section(std::string_view name) const;

private:
	std::deque<Table> tables;
	std::vector<std::pair<std::string, Value>> roots;
	std::vector<ModuleHooks> modules;
	std::vector<std::pair<std::string, std::string>> sections;
};
}
