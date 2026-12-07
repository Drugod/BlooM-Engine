// SPDX-License-Identifier: GPL-3.0-or-later
// The verdict of the prefab validator as JSON (FASE 1.5), shared by the HTTP
// validator of uzb_prefab and the WebAssembly validator embedded in Prefab
// Forge, so both answer exactly as the engine.
#include "prefab_check.h"
#include "prefab.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <sstream>
#include <vector>

namespace BloomProc::Prefab
{
std::string JsonString(const std::string& s)
{
	std::string o = "\"";
	for (unsigned char c : s)
	{
		if (c == '"' || c == '\\') o += '\\', o += char(c);
		else if (c == '\n') o += "\\n";
		else if (c < 0x20)
		{
			char b[8];
			std::snprintf(b, sizeof(b), "\\u%04x", c);
			o += b;
		}
		else o += char(c);
	}
	return o + "\"";
}

// The verdict of the engine on one prefab, plus what Prefab Forge draws: the
// connectors the validator accepted, the control sectors, and the lines between
// the sectors reached from the first connector and the rest.
std::string CheckJson(const std::string& name, const std::string& textmap, const PrefabEnv& env, const std::vector<uint8_t>* behavior)
{
	const Prefab p = MakePrefab("forge", name, textmap, env, behavior);
	std::ostringstream j;
	j << "{\"valid\":" << (p.valid ? "true" : "false") << ",\"usable\":" << (p.usable ? "true" : "false") << ",\"kind\":" << JsonString(p.kind)
	  << ",\"zone\":" << JsonString(p.zone) << ",\"diags\":[";
	for (size_t i = 0; i < p.diags.size(); ++i)
	{
		const auto& d = p.diags[i];
		j << (i ? "," : "") << "{\"error\":" << (d.error ? "true" : "false") << ",\"code\":" << JsonString(d.code) << ",\"message\":" << JsonString(d.message) << "}";
	}
	j << "],\"connectors\":[";
	for (size_t i = 0; i < p.conns.size(); ++i) j << (i ? "," : "") << p.conns[i].line;
	// the pieces of each connector (marked walls in a straight row are one connector)
	j << "],\"groups\":[";
	for (size_t i = 0; i < p.conns.size(); ++i)
	{
		j << (i ? "," : "") << "[";
		const auto& lines = p.conns[i].lines.empty() ? std::vector<int>{p.conns[i].line} : p.conns[i].lines;
		for (size_t k = 0; k < lines.size(); ++k) j << (k ? "," : "") << lines[k];
		j << "]";
	}
	// the connector group of each connector (2026-12-04): connectors that reach one another both ways; the player gets
	// in by one group and the assembler joins the others to the piece by portals
	j << "],\"connGroups\":[";
	for (size_t i = 0; i < p.conns.size(); ++i) j << (i ? "," : "") << p.conns[i].group;
	j << "],\"startGroup\":" << p.startGroup << ",\"controlSectors\":[";
	for (size_t i = 0; i < p.controlSectors.size(); ++i) j << (i ? "," : "") << p.controlSectors[i];
	std::vector<int> unreached, boundary;
	// reach[i]: the connectors reached from connector i, with the rule of the validator (MakePrefab: connector k is
	// reached from connector f when exploring from the sector of f reaches the sector of k). Prefab Forge keeps the
	// biggest group of connectors that reach one another and offers to unmark the rest.
	std::vector<std::vector<int>> reach;
	// area[i]: the percentage of the floor reached from connector i, as the UnreachableArea warning measures it
	std::vector<double> area;
	if (!p.conns.empty() && !p.doc.lines.empty())
	{
		const MapGeom g(p.doc, env.crouch ? 28 : 56, env.jump);
		double total = 0;
		for (const auto& s : g.sectors) total += s.area;
		for (const auto& from : p.conns)
		{
			const auto rf = ExploreFrom(g, from.sector, {});
			std::vector<int> to;
			double reached = 0;
			for (size_t k = 0; k < p.conns.size(); ++k)
				if (rf.startSector >= 0 && rf.reached[size_t(p.conns[k].sector)]) to.push_back(int(k));
			for (size_t s = 0; s < g.sectors.size() && rf.startSector >= 0; ++s)
				if (rf.reached[s]) reached += g.sectors[s].area;
			reach.push_back(std::move(to));
			area.push_back(total > 0 ? std::floor(1000 * reached / total) / 10 : 0);
		}
		const auto r = ExploreFrom(g, p.conns[0].sector, {});
		auto control = [&](int s) { return std::binary_search(p.controlSectors.begin(), p.controlSectors.end(), s); };
		if (r.startSector >= 0)
		{
			for (size_t s = 0; s < g.sectors.size(); ++s)
				if (!r.reached[s] && !control(int(s))) unreached.push_back(int(s));
			for (size_t i = 0; i < g.lines.size() && boundary.size() < 200; ++i)
			{
				const auto& l = g.lines[i];
				if (l.front < 0 || l.back < 0 || control(l.front) || control(l.back)) continue;
				if (r.reached[size_t(l.front)] != r.reached[size_t(l.back)]) boundary.push_back(int(i));
			}
		}
	}
	j << "],\"unreached\":[";
	for (size_t i = 0; i < unreached.size(); ++i) j << (i ? "," : "") << unreached[i];
	j << "],\"boundary\":[";
	for (size_t i = 0; i < boundary.size(); ++i) j << (i ? "," : "") << boundary[i];
	j << "],\"reach\":[";
	for (size_t i = 0; i < reach.size(); ++i)
	{
		j << (i ? ",[" : "[");
		for (size_t k = 0; k < reach[i].size(); ++k) j << (k ? "," : "") << reach[i][k];
		j << "]";
	}
	j << "],\"area\":[";
	for (size_t i = 0; i < area.size(); ++i) j << (i ? "," : "") << area[i];
	j << "]}";
	return j.str();
}

}
