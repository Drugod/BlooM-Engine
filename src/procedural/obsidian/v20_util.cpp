// SPDX-License-Identifier: GPL-3.0-or-later
// Port of Obsidian v20 scripts/util.lua. Copyright (C) 2006-2017 Andrew Apted
// and the Obsidian team, GPL-2.0-or-later, used under the GPLv3 option.
#include "v20_util.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <stdexcept>

namespace BloomProc::Obsidian::V20
{
namespace
{
// defs.lua: REMOVE_ME = "__REMOVE__"
bool IsRemoveMe(const Value& v)
{
	return v.IsString() && v.AsString() == "__REMOVE__";
}
}

bool Odds(Context& c, double chance)
{
	return (c.Random() * 100) <= chance;
}

bool DualOdds(Context& c, bool test, double trueChance, double falseChance)
{
	return test ? Odds(c, trueChance) : Odds(c, falseChance);
}

double Range(Context& c, double low, double high)
{
	return low + c.Random() * (high - low);
}

double Irange(Context& c, double low, double high)
{
	return std::floor(low + c.Random() * (high - low + 0.9999));
}

double RandInt(Context& c, double value)
{
	return std::floor(value + c.Random());
}

double Skew(Context& c, double mid, double dist)
{
	const double first = c.Random();
	const double raw = first - c.Random();
	return mid + raw * dist;
}

double Dir(Context& c)
{
	return Irange(c, 1, 4) * 2;
}

Value Sel(Context& c, double chance, const Value& yes, const Value& no)
{
	return (c.Random() * 100) <= chance ? yes : no;
}

Value Pick(Context& c, const Table* list)
{
	const size_t length = list->Length();
	if (length == 0) return {};
	return list->Get(Irange(c, 1, double(length)));
}

Table* Shuffle(Context& c, Table* t)
{
	const size_t length = t->Length();
	if (length > 1)
	{
		for (size_t i = 1; i <= length - 1; ++i)
		{
			const double k = Irange(c, double(i), double(t->Length()));
			const Value a = t->Get(double(i)), b = t->Get(k);
			t->Set(double(i), b);
			t->Set(k, a);
		}
	}
	return t;
}

size_t IndexByProbs(Context& c, std::span<const double> probs)
{
	if (probs.empty()) throw std::runtime_error("rand.index_by_probs: empty table");
	double total = 0;
	for (const double prob : probs) total = total + prob;
	if (total > 0)
	{
		double value = c.Random() * total;
		for (size_t idx = 0; idx < probs.size(); ++idx)
		{
			value = value - probs[idx];
			if (value <= 0) return idx + 1;
		}
	}
	return 1;
}

size_t IndexByProbs(Context& c, const Table* p)
{
	std::vector<double> probs;
	for (size_t i = 1; i <= p->Length(); ++i) probs.push_back(p->Get(double(i)).AsNumber());
	return IndexByProbs(c, probs);
}

Value KeyByProbs(Context& c, const Table* tab)
{
	std::vector<Value> keys;
	std::vector<double> probs;
	for (const auto& [key, prob] : Pairs("scripts/util.lua:775", tab))
	{
		keys.push_back(key);
		probs.push_back(prob.AsNumber());
	}
	return keys[IndexByProbs(c, probs) - 1];
}

std::pair<Value, Value> TablePair(Context& c, const Table* tab)
{
	const size_t count = Pairs("scripts/util.lua:787", tab).size();
	if (count == 0) return {};
	double index = Irange(c, 1, double(count));
	for (const auto& entry : Pairs("scripts/util.lua:792", tab))
	{
		if (index == 1) return entry;
		index = index - 1;
	}
	throw std::runtime_error("rand_table_kv: miscounted!");
}

// util.lua:270 table.size counts with pairs()
size_t Size(const Table* t)
{
	return Pairs("scripts/util.lua:272", t).size();
}

bool Empty(const Table* t)
{
	return t->Empty();
}

Value Last(const Table* t)
{
	return t->Get(double(t->Length()));
}

bool HasElem(const Table* t, const Value& v)
{
	for (size_t i = 1; i <= t->Length(); ++i)
		if (t->Get(double(i)) == v) return true;
	return false;
}

bool KillElem(Table* t, const Value& v)
{
	for (size_t i = 1; i <= t->Length(); ++i)
		if (t->Get(double(i)) == v)
		{
			t->Remove(i);
			return true;
		}
	return false;
}

void AddUnique(Table* t, const Value& v)
{
	if (!HasElem(t, v)) t->Insert(v);
}

Table* Append(Table* t1, const Table* t2)
{
	// ipairs: stops at the first nil
	for (double i = 1;; ++i)
	{
		const Value v = t2->Get(i);
		if (v.IsNil()) break;
		t1->Insert(v);
	}
	return t1;
}

void Reverse(Table* t)
{
	if (!t) return;
	const size_t length = t->Length();
	for (size_t x = 1; x <= size_t(Int(double(length) / 2)); ++x)
	{
		const size_t y = length - (x - 1);
		const Value a = t->Get(double(x)), b = t->Get(double(y));
		t->Set(double(x), b);
		t->Set(double(y), a);
	}
}

Table* Keys(Context& c, const Table* t)
{
	Table* keys = c.New();
	for (const auto& [key, value] : Pairs("scripts/util.lua:403", t)) keys->Insert(key);
	return keys;
}

Table* Merge(Context&, Table* dest, const Table* src)
{
	for (const auto& [k, v] : Pairs("scripts/util.lua:491", src))
		dest->Set(k, IsRemoveMe(v) ? Value{} : v);
	return dest;
}

Value Copy(Context& c, const Value& t)
{
	return t.IsTable() ? Value(Merge(c, c.New(), t.AsTable())) : t;
}

Table* MergeMissing(Table* dest, const Table* src)
{
	for (const auto& [k, v] : Pairs("scripts/util.lua:511", src))
		if (!Index(dest, k).Truthy()) dest->Set(k, v);
	return dest;
}

Table* DeepMerge(Context& c, Table* dest, const Table* src, int depth)
{
	if (depth > 10) throw std::runtime_error("deep_copy failure: loop detected");
	for (const auto& [k, v] : Pairs("scripts/util.lua:524", src))
	{
		if (IsRemoveMe(v)) dest->Set(k, Value{});
		else if (v.IsTable())
		{
			const Value existing = Index(dest, k);
			if (existing.IsTable() && v.AsTable()->Length() == 0 && existing.AsTable()->Length() == 0)
				DeepMerge(c, existing.AsTable(), v.AsTable(), depth + 1);
			else
				dest->Set(k, DeepMerge(c, c.New(), v.AsTable(), depth + 1));
		}
		else dest->Set(k, v);
	}
	return dest;
}

Value DeepCopy(Context& c, const Value& t)
{
	return t.IsTable() ? Value(DeepMerge(c, c.New(), t.AsTable())) : t;
}

Table* MergeWithCopy(Context& c, Table* dest, const Table* src)
{
	for (const auto& [k, v] : Pairs("scripts/util.lua:552", src))
	{
		if (IsRemoveMe(v)) dest->Set(k, Value{});
		else if (v.IsTable()) dest->Set(k, DeepMerge(c, c.New(), v.AsTable()));
		else dest->Set(k, v);
	}
	return dest;
}

void NameUp(const Table* t)
{
	for (const auto& [name, info] : Pairs("scripts/util.lua:566", t)) info.AsTable()->Set("name", name);
}

void IndexUp(const Table* t)
{
	for (const auto& [index, info] : Pairs("scripts/util.lua:572", t)) info.AsTable()->Set("id", index);
}

double Int(double value)
{
	return std::floor(value);
}

double Clamp(double low, double x, double high)
{
	if (x < low) return low;
	if (x > high) return high;
	return x;
}

double StyleSel(const Table* style, std::string_view name, double none, double few, double some, double heaps)
{
	const Value keyword = Index(style, Value(name));
	const std::string text = keyword.IsString() ? keyword.AsString() : std::string();
	if (text == "none") return none;
	if (text == "few") return few;
	if (text == "heaps") return heaps;
	if (text == "rare") return (none + few) / 2;
	if (text == "less") return (few + some) / 2;
	if (text == "more") return (some + heaps) / 2;
	if (text == "always") return heaps;
	return some;
}

namespace
{
// LuaJIT 2.1 lib_table.c auxsort, on a 1-based array.
void AuxSort(std::vector<Value>& a, int l, int u, const std::function<bool(const Value&, const Value&)>& lt)
{
	while (l < u)
	{
		if (lt(a[u], a[l])) std::swap(a[l], a[u]);
		if (u - l == 1) break;
		int i = (l + u) / 2;
		if (lt(a[i], a[l])) std::swap(a[i], a[l]);
		else if (lt(a[u], a[i])) std::swap(a[i], a[u]);
		if (u - l == 2) break;
		const Value P = a[i];
		std::swap(a[i], a[u - 1]);
		i = l;
		int j = u - 1;
		for (;;)
		{
			while (lt(a[++i], P))
				if (i >= u) throw std::runtime_error("invalid order function for sorting");
			while (lt(P, a[--j]))
				if (j <= l) throw std::runtime_error("invalid order function for sorting");
			if (j < i) break;
			std::swap(a[i], a[j]);
		}
		std::swap(a[u - 1], a[i]);
		if (i - l < u - i)
		{
			j = l; i = i - 1; l = i + 2;
		}
		else
		{
			j = i + 1; i = u; u = j - 2;
		}
		AuxSort(a, j, i, lt);
	}
}
}

void LuaSort(Table* t, const std::function<bool(const Value&, const Value&)>& less)
{
	const int n = int(t->Length());
	std::vector<Value> a(size_t(n) + 1);
	for (int i = 1; i <= n; ++i) a[size_t(i)] = t->Get(double(i));
	AuxSort(a, 1, n, less);
	for (int i = 1; i <= n; ++i) t->Set(double(i), a[size_t(i)]);
}

std::string ToString(const Value& v)
{
	switch (v.GetKind())
	{
	case Value::Kind::Nil: return "nil";
	case Value::Kind::Boolean: return v.AsBoolean() ? "true" : "false";
	case Value::Kind::Number: return NumberText(v.AsNumber());
	case Value::Kind::String: return v.AsString();
	case Value::Kind::Function: return "function";
	case Value::Kind::Table:
	{
		// INHERIT_META.__tostring returns t.name; plain tables print an address
		const Value name = v.AsTable()->metatable ? Index(v.AsTable(), "name") : Value{};
		return name.IsString() ? name.AsString() : std::string("table");
	}
	}
	return "?";
}

// util.lua:418
std::string Tostr(Context& c, const Value& t, int depth, const std::string& prefix)
{
	if (!t) return "NIL";
	Table* table = t.AsTable();
	if (Empty(table)) return "{}";

	// table.keys_sorted: table.keys, then sort by tostring
	Table* keyTable = Keys(c, table);
	std::vector<Value> keys;
	for (size_t i = 1; i <= keyTable->Length(); ++i) keys.push_back(keyTable->Get(double(i)));
	std::stable_sort(keys.begin(), keys.end(), [](const Value& a, const Value& b) { return ToString(a) < ToString(b); });

	std::string result = "{\n";
	for (const Value& k : keys)
	{
		const Value v = Index(table, k);
		result += prefix + "  " + ToString(k) + " = ";
		if (v.IsTable() && depth > 1) result += Tostr(c, v, depth - 1, prefix + "  ");
		else if (v.IsTable() && Index(v.AsTable(), "name")) result += ToString(Index(v.AsTable(), "name"));
		else result += ToString(v);
		result += "\n";
	}
	return result + prefix + "}";
}

std::string NumberText(double value)
{
	char buffer[64];
	std::snprintf(buffer, sizeof(buffer), "%.14g", value);
	return buffer;
}

namespace
{
std::string BackendQuote(const std::string& text)
{
	std::string out = "\"";
	for (const unsigned char ch : text)
	{
		if (ch == '"' || ch == '\\')
		{
			out += '\\';
			out += char(ch);
		}
		else if (ch < 32 || ch >= 127)
		{
			char buffer[8];
			std::snprintf(buffer, sizeof(buffer), "\\u%04x", ch);
			out += buffer;
		}
		else
			out += char(ch);
	}
	return out + "\"";
}

std::string BackendNumber(double n)
{
	if (n != n) return "{\"$n\":\"nan\"}";
	if (n == HUGE_VAL) return "{\"$n\":\"inf\"}";
	if (n == -HUGE_VAL) return "{\"$n\":\"-inf\"}";
	char buffer[40];
	if (n == std::floor(n) && std::fabs(n) < 9007199254740992.0) std::snprintf(buffer, sizeof(buffer), "%lld", (long long)n);
	else std::snprintf(buffer, sizeof(buffer), "%.17g", n);
	return buffer;
}
}

std::string BackendText(const Value& v)
{
	switch (v.GetKind())
	{
	case Value::Kind::Number: return BackendNumber(v.AsNumber());
	case Value::Kind::String: return BackendQuote(v.AsString());
	case Value::Kind::Boolean: return v.AsBoolean() ? "true" : "false";
	case Value::Kind::Table:
	{
		std::vector<std::pair<std::string, Value>> keys;
		for (const auto& [k, val] : v.AsTable()->Pairs())
		{
			std::string kt;
			if (k.IsNumber()) kt = BackendNumber(k.AsNumber());
			else if (k.IsString()) kt = k.AsString();
			else if (k.IsBoolean()) kt = k.AsBoolean() ? "true" : "false";
			else kt = "<table>";
			keys.emplace_back(kt, val);
		}
		std::sort(keys.begin(), keys.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
		std::string out = "{";
		for (size_t i = 0; i < keys.size(); ++i)
		{
			if (i) out += ',';
			out += BackendQuote(keys[i].first) + ':' + BackendText(keys[i].second);
		}
		return out + "}";
	}
	case Value::Kind::Nil: return BackendQuote("<nil>");
	case Value::Kind::Function: return BackendQuote("<function>");
	}
	return "?";
}
}
