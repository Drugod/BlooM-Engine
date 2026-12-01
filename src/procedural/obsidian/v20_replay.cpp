// SPDX-License-Identifier: GPL-3.0-or-later
#include "v20_replay.h"

#include <cmath>
#include <sstream>
#include <stdexcept>
#include <unordered_map>

#include "rapidjson_config.h"

namespace BloomProc::Obsidian::V20
{
namespace
{
rapidjson::Document Section(const Store& dump, std::string_view name)
{
	rapidjson::Document document;
	const auto json = dump.Section(name);
	document.Parse<rapidjson::kParseFullPrecisionFlag>(json.data(), json.size());
	if (json.empty() || document.HasParseError()) throw std::runtime_error("v20 dump has no section " + std::string(name));
	return document;
}

double AsLua(uint64_t value) { return double(int64_t(value)); } // lua_pushinteger
}

uint64_t DumpSeed(const Store& dump)
{
	return std::stoull(std::string(Section(dump, "rng")["seed"].GetString()));
}

std::vector<double> Samples(const Store& dump)
{
	const auto rng = Section(dump, "rng");
	std::vector<double> samples;
	for (const auto& sample : rng["samples"].GetArray()) samples.push_back(sample.GetDouble());
	if (samples.size() != 3) throw std::runtime_error("v20 dump needs three RNG samples");
	return samples;
}

uint64_t LocateSamples(const Store& dump)
{
	const auto samples = Samples(dump);
	V20Random random(DumpSeed(dump));
	double window[3] = { AsLua(random.Unsigned()), AsLua(random.Unsigned()), AsLua(random.Unsigned()) };
	for (uint64_t steps = 0; steps < 400'000'000; ++steps)
	{
		if (window[0] == samples[0] && window[1] == samples[1] && window[2] == samples[2]) return steps;
		window[0] = window[1];
		window[1] = window[2];
		window[2] = AsLua(random.Unsigned());
	}
	throw std::runtime_error("v20 RNG position not found");
}

std::unique_ptr<Context> ContextFromData(const Store& data, uint64_t seed)
{
	auto c = std::make_unique<Context>(seed);
	c->globals = c->New();
	for (const auto& [name, value] : data.Roots()) c->SetGlobal(name, value);
	const auto scalars = Section(data, "scalars");
	if (scalars.IsObject())
		for (const auto& member : scalars.GetObject())
		{
			const std::string_view name(member.name.GetString(), member.name.GetStringLength());
			if (member.value.IsString()) c->SetGlobal(name, Value(std::string_view(member.value.GetString(), member.value.GetStringLength())));
			else if (member.value.IsBool()) c->SetGlobal(name, Value::Boolean(member.value.GetBool()));
			else if (member.value.IsNumber()) c->SetGlobal(name, member.value.GetDouble());
		}
	return c;
}

std::unique_ptr<Context> ContextFromDump(const Store& entry)
{
	auto c = std::make_unique<Context>(DumpSeed(entry));
	const uint64_t steps = LocateSamples(entry) + 3;
	for (uint64_t i = 0; i < steps; ++i) c->random.Word();
	c->globals = c->New();
	for (const auto& [name, value] : entry.Roots()) c->SetGlobal(name, value);
	// Share the dump's table.INHERIT_META with objects created by the port.
	if (const Value S = c->Global("SEEDS")[Value(1)][Value(1)]; S.IsTable()) c->inheritMeta = S.AsTable()->metatable;
	const auto scalars = Section(entry, "scalars");
	for (const auto& member : scalars.GetObject())
	{
		const std::string_view name(member.name.GetString(), member.name.GetStringLength());
		if (member.value.IsString()) c->SetGlobal(name, Value(std::string_view(member.value.GetString(), member.value.GetStringLength())));
		else if (member.value.IsBool()) c->SetGlobal(name, Value::Boolean(member.value.GetBool()));
		else if (member.value.IsNumber()) c->SetGlobal(name, member.value.GetDouble());
	}
	return c;
}

ReplayOrder::ReplayOrder(std::string_view log, const Store& entry) : entry(entry)
{
	std::map<std::string_view, size_t> interned; // keyed by the key text of a line
	while (!log.empty())
	{
		const size_t end = log.find('\n');
		std::string_view line = log.substr(0, end);
		if (!line.empty() && line.back() == '\r') line.remove_suffix(1);
		if (!line.empty())
		{
			const size_t firstSpace = line.find(' ');
			const std::string site(line.substr(0, firstSpace));
			const std::string_view keys = firstSpace == std::string_view::npos ? std::string_view() : line.substr(firstSpace + 1);
			auto found = interned.find(keys);
			size_t sequence;
			if (found != interned.end()) sequence = found->second;
			else
			{
				std::vector<std::string> tokens;
				size_t start = 0;
				while (!keys.empty() && start <= keys.size())
				{
					const size_t space = keys.find(' ', start);
					tokens.emplace_back(keys.substr(start, space == std::string_view::npos ? std::string_view::npos : space - start));
					if (space == std::string_view::npos) break;
					start = space + 1;
				}
				sequence = sequences.size();
				sequences.push_back(std::move(tokens));
				interned.emplace(keys, sequence);
			}
			auto& queue = calls[site];
			if (!queue.empty() && queue.back().sequence == sequence) ++queue.back().count;
			else queue.push_back({ sequence, 1 });
		}
		if (end == std::string_view::npos) break;
		log.remove_prefix(end + 1);
	}
}

Value ReplayOrder::Resolve(const std::string& token, const Table& table) const
{
	if (token.empty()) throw std::runtime_error("empty v20 pairs key");
	const std::string body = token.substr(1);
	switch (token[0])
	{
	case 's':
	{
		std::string text;
		for (size_t i = 0; i < body.size(); ++i)
		{
			if (body[i] == '\\' && i + 2 < body.size())
			{
				text += char(std::stoi(body.substr(i + 1, 2), nullptr, 16));
				i += 2;
			}
			else text += body[i];
		}
		return Value(std::string_view(text));
	}
	case 'n': return std::stod(body);
	case 'b': return Value::Boolean(body == "1");
	case 't': return Value(entry.ById(std::stoul(body)));
	case 'o':
		for (const auto& [key, value] : table.Pairs())
			if (key.IsTable() && key.AsTable()->Get("id").IsNumber() &&
				NumberText(key.AsTable()->Get("id").AsNumber()) == body) return key;
		throw std::runtime_error("v20 replay: no table key with id " + body);
	case 'c':
	{
		// tables without id (cave blobs): cell bounding box cx1,cy1,cx2,cy2
		Value found;
		for (const auto& [key, value] : table.Pairs())
		{
			if (!key.IsTable()) continue;
			const Table* k = key.AsTable();
			const std::string text = ToString(k->Get("cx1")) + "," + ToString(k->Get("cy1")) + "," +
				ToString(k->Get("cx2")) + "," + ToString(k->Get("cy2"));
			if (text != body) continue;
			if (found) throw std::runtime_error("v20 replay: ambiguous table key " + token);
			found = key;
		}
		if (!found) throw std::runtime_error("v20 replay: no table key with bbox " + body);
		return found;
	}
	}
	throw std::runtime_error("unknown v20 pairs key " + token);
}

Entries ReplayOrder::Pairs(std::string_view site, const Table& table)
{
	const auto found = calls.find(site);
	if (found == calls.end() || found->second.empty())
		throw std::runtime_error("v20 replay: no recorded pairs() at " + std::string(site));
	const auto& tokens = sequences[found->second.front().sequence];
	if (--found->second.front().count == 0) found->second.pop_front();
	++consumed;
	Entries result;
	for (const auto& token : tokens)
	{
		const Value key = Resolve(token, table);
		const Value value = table.Get(key);
		if (value.IsNil())
			throw std::runtime_error("v20 replay divergence at " + std::string(site) + ": key " + token + " is missing (native size " + std::to_string(table.Size()) + ", length " + std::to_string(table.Length()) + ", call " + std::to_string(consumed) + ", recorded:" + [&] { std::string r; for (size_t i = 0; i < tokens.size() && i < 12; ++i) r += " " + tokens[i]; return r; }() + ", native:" + [&] { std::string r; size_t i = 0; for (const auto& [k, v] : table.Pairs()) { if (i++ >= 12) break; r += " " + (k.IsNumber() ? NumberText(k.AsNumber()) : (k.IsString() ? k.AsString() : std::string("?"))); } return r; }() + ")");
		result.emplace_back(key, value);
	}
	if (result.size() != table.Size())
		throw std::runtime_error("v20 replay divergence at " + std::string(site) + ": " + std::to_string(table.Size()) +
			" keys, recorded " + std::to_string(result.size()));
	return result;
}

void ReplayOrder::Skip(std::string_view site)
{
	const auto found = calls.find(site);
	if (found == calls.end() || found->second.empty())
		throw std::runtime_error("v20 replay: no recorded pairs() to skip at " + std::string(site));
	if (--found->second.front().count == 0) found->second.pop_front();
	++consumed;
}

std::map<std::string, size_t> ReplayOrder::Unconsumed() const
{
	std::map<std::string, size_t> result;
	for (const auto& [site, queue] : calls)
	{
		// Plain sequences (n1..nk) iterate in index order; a port may loop
		// over them directly without consuming the record.
		size_t count = 0;
		for (const Run& run : queue)
		{
			const auto& keys = sequences[run.sequence];
			bool plain = true;
			for (size_t i = 0; i < keys.size() && plain; ++i) plain = keys[i] == "n" + std::to_string(i + 1);
			if (!plain) count += run.count;
		}
		if (count) result[site] = count;
	}
	return result;
}

namespace
{
std::string KeyText(const Value& key)
{
	switch (key.GetKind())
	{
	case Value::Kind::String: return '"' + key.AsString() + '"';
	case Value::Kind::Number: return NumberText(key.AsNumber());
	case Value::Kind::Boolean: return key.AsBoolean() ? "true" : "false";
	case Value::Kind::Table: return "<table>";
	default: return "?";
	}
}

std::string ValueText(const Value& value)
{
	switch (value.GetKind())
	{
	case Value::Kind::Nil: return "nil";
	case Value::Kind::String: return '"' + value.AsString() + '"';
	case Value::Kind::Number:
	{
		std::ostringstream text;
		text.precision(17);
		text << value.AsNumber();
		return text.str();
	}
	case Value::Kind::Boolean: return value.AsBoolean() ? "true" : "false";
	case Value::Kind::Table: return "table";
	case Value::Kind::Function: return "function " + value.AsString();
	}
	return "?";
}

struct Comparer
{
	size_t limit;
	std::vector<std::string> differences;
	std::unordered_map<const Table*, const Table*> forward, backward;

	void Report(const std::string& path, const std::string& what)
	{
		if (differences.size() < limit) differences.push_back(path + ": " + what);
	}

	void Compare(const Value& native, const Value& reference, const std::string& path)
	{
		if (differences.size() >= limit) return;
		if (native.GetKind() != reference.GetKind() ||
			(native.IsNumber() && !(native.AsNumber() == reference.AsNumber() ||
				(std::isnan(native.AsNumber()) && std::isnan(reference.AsNumber())))) ||
			(!native.IsTable() && !native.IsNumber() && !(native == reference)))
		{
			Report(path, "native " + ValueText(native) + ", v20 " + ValueText(reference));
			return;
		}
		if (!native.IsTable()) return;
		const Table* a = native.AsTable();
		const Table* b = reference.AsTable();
		const auto f = forward.find(a);
		const auto r = backward.find(b);
		if (f != forward.end() || r != backward.end())
		{
			if (f == forward.end() || f->second != b || r == backward.end() || r->second != a)
				Report(path, "table identity differs");
			return;
		}
		forward[a] = b;
		backward[b] = a;
		if ((a->metatable != nullptr) != (b->metatable != nullptr)) Report(path, "metatable presence differs");
		if (a->Size() != b->Size())
			Report(path, "native has " + std::to_string(a->Size()) + " keys, v20 " + std::to_string(b->Size()));
		for (const auto& [key, value] : b->Pairs())
		{
			if (key.IsTable()) continue; // matched through identity of values
			Compare(a->Get(key), value, path + "[" + KeyText(key) + "]");
		}
		for (const auto& [key, value] : a->Pairs())
			if (!key.IsTable() && b->Get(key).IsNil()) Report(path + "[" + KeyText(key) + "]", "only in native");
	}
};
}

std::vector<std::string> CompareWithDump(const Context& c, const Store& exit, size_t limit)
{
	Comparer comparer{ limit };
	for (const auto& [name, value] : exit.Roots())
	{
		// A root that is not visible at the cut (for example SEEDS inside
		// quest.lua) is dumped as nil and cannot be compared.
		if (value.IsString() && value.AsString() == "<userdata:nil>") continue;
		comparer.Compare(c.Global(name), value, name);
	}
	return comparer.differences;
}
}
