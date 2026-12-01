// SPDX-License-Identifier: GPL-3.0-or-later
// UZBloom Advanced Level Design Director (FASE 1.4.5): evaluation of the
// finished Doom map, for both profiles (the classic profile runs it as an
// analysis, without changing its map). See v20_director.h.
//
// Mandatory constraints: valid geometry for the loader, a realisable
// progression (keys taken and switches used in order until the exit), no
// region where the player can be stranded, every key and the exit reachable.
// Determinism and the loader itself are checked by the test tools.
//
// Weighted criteria, each with its geometric evidence: meaningful loops,
// reuse of rooms, returns from other entrances and heights, shortcuts,
// goals seen before they can be reached (ray tests on the map), landmark
// visibility, spatial and light contrast, constructive coherence (floor
// texture changes without a height change), route variety and pacing
// (monsters per room along the progression). The number of sectors or lines
// is never a criterion.
#include "v20_director.h"
#include "v20_director_nav.h"

#include "v20_quest.h"
#include "v20_seed.h"
#include "v20_geom.h"
#include "v20_util.h"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cmath>
#include <cstring>
#include <map>
#include <queue>
#include <set>
#include <sstream>
#include <unordered_map>

namespace BloomProc::Obsidian::V20
{
using namespace Lua;
using namespace DirectorNav;

namespace
{
Table* TT(const Value& v) { return v.IsTable() ? v.AsTable() : nullptr; }

std::vector<Table*> Seq(const Value& list)
{
	std::vector<Table*> out;
	if (!list.IsTable()) return out;
	const Table* t = list.AsTable();
	for (size_t i = 1; i <= t->Length(); ++i)
		if (Table* x = TT(t->Get(double(i)))) out.push_back(x);
	return out;
}

std::string Name8(const std::array<char, 8>& a) { return std::string(a.data(), strnlen(a.data(), 8)); }

bool IsLiquidFlat(const std::string& f)
{
	for (const char* p : { "NUKAGE", "FWATER", "LAVA", "BLOOD", "SLIME", "SWATER", "F_SKY" })
		if (f.rfind(p, 0) == 0) return true;
	return false;
}

struct Sample
{
	double x, y;
	int sector;
	Table* room;
};
} // namespace

int Director_guard_pits(Context& c, Csg::Doom::MapOutput& map, DirectorReport& rep)
{
	(void)c;
	int guarded = 0;
	for (int round = 0; round < 6; ++round)
	{
		Nav nav(map);
		int startRegion = -1;
		for (const auto& t : map.things)
			if (t.type == 1) startRegion = nav.RegionAt(t.x, t.y);
		const std::vector<Stage> stages = nav.Progress({ startRegion });
		if (!nav.ExitIn(stages.back().nreach)) return guarded; // nothing proven to protect
		std::set<int> lines;
		std::set<int> done;
		for (size_t k = 0; k < stages.size(); ++k)
		{
			nav.SetState(stages[k].keys, stages[k].tags);
			const auto back = nav.ReachRegionsBack({ startRegion });
			const auto& nr = stages[k].nreach;
			for (size_t r = 0; r < nr.size(); ++r)
			{
				if (!nr[r] || back[r] || done.count(int(r))) continue;
				std::vector<std::pair<int, int>> entries; // (from region, line)
				for (auto [o, line] : nav.nodeLinks[r])
					if (nr[o] && back[o] && nav.Pass(nav.nodeSector[o], nav.nodeSector[r], line)) entries.push_back({ o, line });
				if (entries.empty()) continue;
				done.insert(int(r));
				const auto from = nav.Progress({ int(r) }, stages[k].keys, stages[k].tags);
				nav.SetState(stages[k].keys, stages[k].tags);
				if (nav.ExitIn(from.back().nreach)) continue;
				// a dead end: guard every one-way way in from the region that can return
				const auto& fr = from.back().nreach;
				for (size_t q = 0; q < fr.size(); ++q)
				{
					if (!fr[q]) continue;
					for (auto [o, line] : nav.nodeLinks[q])
						if (back[o] && !fr[o] && nav.Pass(nav.nodeSector[o], nav.nodeSector[q], line)) lines.insert(line);
				}
				++rep.pitRegions;
			}
		}
		if (lines.empty()) return guarded;
		for (int li : lines)
		{
			auto& l = map.linedefs[li];
			l.flags |= 1; // impassable
			for (uint16_t* sdp : { &l.sidedef1, &l.sidedef2 })
			{
				if (*sdp >= map.sidedefs.size()) continue;
				const std::string mid(map.sidedefs[*sdp].mid_tex.data(), strnlen(map.sidedefs[*sdp].mid_tex.data(), 8));
				if (!(mid.empty() || mid == "-") || map.sidedefs.size() >= 65000) continue;
				// sidedefs may be shared by several lines: this line gets its own
				raw_sidedef_t side = map.sidedefs[*sdp];
				side.mid_tex.fill(0);
				std::memcpy(side.mid_tex.data(), "MIDBARS3", 8);
				map.sidedefs.push_back(side);
				*sdp = uint16_t(map.sidedefs.size() - 1);
			}
			++guarded;
			++rep.pitGuards;
		}
	}
	return guarded;
}

std::string DirectorEval::Text() const
{
	std::ostringstream o;
	o << "  evaluation: geometry " << (geometryValid ? "valid" : "INVALID") << " (" << geometryEvidence << "), progression "
	  << (progression ? "proven" : "not proven by the model") << " in " << stages << " stages" << (keyOrder.empty() ? "" : " (" + keyOrder + ")")
	  << ", stranding " << (!progression ? "not evaluated" : noSoftlock ? "none" : "FOUND") << " (" << strandedFailures << " of " << strandedChecked
	  << " one-way regions checked, " << strandedRegions << " found), objectives " << (objectives ? "reachable" : "not all reached by the model") << "\n";
	o << "  anticipation: goals seen before reached " << goalsAnticipated << "/" << goals << ", locked doors seen from afar before their key "
	  << lockedSeenFar << "/" << locked << ", monsters seen before reached " << monstersSeenEarly << "/" << monstersSampled << ", landmark rooms "
	  << landmarkRooms << " seen from " << landmarkViews << " rooms (of " << roomsMeasured << "), exteriors seen but unreachable "
	  << exteriorsVisibleUnreachable << "/" << exteriorsChecked << "\n";
	o << "  contrast: light " << lightTransitions << "/" << transitions << ", space " << spaceTransitions << "/" << transitions
	  << ", goal rooms brighter than the room before " << goalLight << "/" << goalLightOf << "; floor texture changes without height change "
	  << unjustifiedFloor << " of " << twoSided << " two-sided lines; secret sectors " << secretSectors << " (" << secretsReachable << " reachable)\n";
	o << "  transformations on the map: " << transformations << " mechanisms that change an area visited in an earlier stage; director encounters "
	  << directorEncountersVerified << "/" << directorEncounters << " verified (open in a later stage next to an area visited before)\n";
	o << "  routes: rooms " << routeRooms << ", connections " << routeConns << ", independent cycles " << cyclomatic << ", rooms with several entrances "
	  << multiEntryRooms << "; pacing: " << pacingRooms << " rooms, " << pacingChanges << " changes of intensity, goal rooms at or above the median "
	  << peaksAtGoals << "\n";
	char line[160];
	std::snprintf(line, sizeof line, "  quality %.1f/100 (%.0f ms):", quality, millis);
	o << line;
	for (const auto& k : criteria)
	{
		std::snprintf(line, sizeof line, " %s %.2f;", k.name.c_str(), k.value);
		o << line;
	}
	o << "\n";
	for (const auto& k : criteria) o << "    " << k.name << " (weight " << k.weight << "): " << k.evidence << "\n";
	return o.str();
}

void Director_evaluate(Context& c, Table* LEVEL, const Csg::Doom::MapOutput& map, DirectorReport& rep)
{
	const auto t0 = std::chrono::steady_clock::now();
	DirectorState& d = *c.director;
	DirectorEval& ev = rep.eval;
	ev = DirectorEval{};
	Nav nav(map);
	const size_t ns = map.sectors.size();

	// ---------------------------------------------------------------- geometry
	{
		bool ok = !map.sectors.empty() && !map.linedefs.empty();
		int bad = 0, starts = 0;
		for (const auto& l : map.linedefs)
		{
			if (l.start >= map.vertexes.size() || l.end >= map.vertexes.size()) ++bad;
			if (l.sidedef1 >= map.sidedefs.size()) ++bad;
			if (l.sidedef2 != 0xFFFF && l.sidedef2 >= map.sidedefs.size()) ++bad;
		}
		for (const auto& sd : map.sidedefs)
			if (sd.sector >= ns) ++bad;
		for (const auto& t : map.things)
			if (t.type == 1) ++starts;
		const bool limits = map.vertexes.size() < 65535 && map.sidedefs.size() < 65535 && map.linedefs.size() < 65535 && ns < 65535;
		ok = ok && bad == 0 && starts == 1 && limits;
		ev.geometryValid = ok;
		std::ostringstream g;
		g << map.vertexes.size() << " vertexes, " << map.linedefs.size() << " lines, " << map.sidedefs.size() << " sides, " << ns << " sectors, "
		  << map.things.size() << " things; bad references " << bad << ", player starts " << starts << (limits ? "" : ", over the binary format limits");
		ev.geometryEvidence = g.str();
	}

	int startSector = -1, startRegion = -1;
	for (const auto& t : map.things)
		if (t.type == 1) startSector = nav.SectorAt(t.x, t.y), startRegion = nav.RegionAt(t.x, t.y);

	// ---------------------------------------------------------------- progression
	std::vector<Stage> stages = nav.Progress({ startRegion });
	ev.stages = int(stages.size());
	const Stage& last = stages.back();
	std::vector<int> stageOf(ns, -1);
	for (int i = int(stages.size()) - 1; i >= 0; --i)
		for (size_t s = 0; s < ns; ++s)
			if (stages[i].reach[s]) stageOf[s] = i;
	{
		static const char* const names[] = { "red", "blue", "yellow" };
		std::string order;
		for (size_t i = 1; i < stages.size(); ++i)
			for (int k = 0; k < 3; ++k)
				if (stages[i].keys.have[k] && !stages[i - 1].keys.have[k]) order += std::string(order.empty() ? "" : ", ") + names[k] + " in stage " + std::to_string(i);
		ev.keyOrder = order;
	}
	int keyThings = 0, keysReached = 0;
	for (const auto& t : map.things)
		if (KeyOfThing(t.type) != KeyNone)
		{
			++keyThings;
			if (nav.Touchable(t.x, t.y, last.nreach)) ++keysReached;
		}
	const bool exitOk = nav.ExitIn(last.nreach);
	if (const char* path = std::getenv("UZB_EVAL_REACH"))
		if (FILE* f = std::fopen(path, "wb"))
		{
			// one character per sector: the stage in which it is first reached
			for (size_t s = 0; s < ns; ++s) std::fputc(stageOf[s] < 0 ? '0' : char('1' + std::min(stageOf[s], 8)), f);
			std::fclose(f);
		}
	if (const char* sv = std::getenv("UZB_EVAL_SECTOR"))
	{
		// every region of a sector and its links in the last stage
		nav.SetState(last.keys, last.tags);
		const int sq = std::atoi(sv);
		for (int r : nav.sectorNodes[sq])
		{
			std::fprintf(stderr, "sector %d region %d reached %d (floor %g..%g ceil %g)\n", sq, r, int(last.nreach[r]), nav.floor[sq], nav.floorHi[sq], nav.ceil[sq]);
			for (auto [o, li] : nav.nodeLinks[r])
			{
				const int so = nav.nodeSector[o];
				const auto& l = map.linedefs[li];
				const auto& v = map.vertexes[l.start];
				std::fprintf(stderr, "   -> region %d sector %d reached %d (floor %g..%g ceil %g) line %d flags %d type %d at (%d,%d) pass in %d out %d\n", o, so, int(last.nreach[o]), nav.floor[so],
							 nav.floorHi[so], nav.ceil[so], li, l.flags, l.type, v.x, v.y, int(nav.Pass(so, sq, li)), int(nav.Pass(sq, so, li)));
			}
		}
	}
	if (std::getenv("UZB_EVAL_DIAG") && !exitOk)
	{
		// why the walk stops: the border of the last stage, by cause
		nav.SetState(last.keys, last.tags);
		std::map<std::string, int> causes;
		std::set<int> movers;
		const auto& nr = last.nreach;
		for (size_t r = 0; r < nr.size(); ++r)
		{
			if (!nr[r]) continue;
			for (auto [o, li] : nav.nodeLinks[r])
			{
				if (nr[o]) continue;
				const int a1 = nav.nodeSector[r], b1 = nav.nodeSector[o];
				const auto& l = map.linedefs[li];
				std::string why;
				if (l.flags & 1) why = "impassable";
				else if (nav.floor0[b1] <= -8000 || nav.ceil0[b1] >= 8000) why = "control";
				else if (!nav.openers[b1].empty() && nav.ceil[b1] - nav.floor[b1] < PlayerHeight) { why = "closed mover"; movers.insert(b1); }
				else if (nav.floor[b1] - nav.floorHi[a1] > MaxStep)
				{
					const double dz = nav.floor[b1] - nav.floorHi[a1];
					why = !nav.openers[b1].empty() ? "mover step" : dz <= 32 ? "step 25-32" : dz <= 64 ? "step 33-64" : "step >64";
					if (!nav.openers[b1].empty()) movers.insert(b1);
				}
				else if (nav.ceil[b1] - nav.floor[b1] < PlayerHeight) why = "low sector";
				else why = "headroom";
				++causes[why];
			}
		}
		// v20's own intent: each connection and each stair/lift chunk
		// joins two areas; report those the model crosses from one side only
		auto areaPoint = [&](const Value& A, double& x, double& y) {
			if (!A.IsTable()) return false;
			for (Table* S : Seq(A["seeds"]))
			{
				x = (N(Get(S, "x1")) + N(Get(S, "x2"))) / 2;
				y = (N(Get(S, "y1")) + N(Get(S, "y2"))) / 2;
				if (nav.SectorAt(x, y) >= 0) return true;
			}
			return false;
		};
		auto regionReached = [&](const Value& A) -> int {
			double x, y;
			if (!areaPoint(A, x, y)) return -1;
			const int r = nav.RegionAt(x, y);
			return r < 0 ? -1 : int(nr[r]);
		};
		auto fabName = [](const Value& def) { return def.IsTable() && def["name"].IsString() ? def["name"].AsString() : std::string("-"); };
		for (Table* C : Seq(Get(LEVEL, "conns")))
		{
			const int a1 = regionReached(Get(C, "A1")), a2 = regionReached(Get(C, "A2"));
			if (a1 < 0 || a2 < 0 || a1 == a2) continue;
			const Value E1 = Get(C, "E1");
			std::string fab = E1.IsTable() ? fabName(E1["prefab_def"]) : "-";
			if (fab == "-" && E1.IsTable() && E1["peer"].IsTable()) fab = fabName(E1["peer"]["prefab_def"]);
			if (Get(C, "joiner_chunk").IsTable()) fab = fabName(Get(C, "joiner_chunk")["prefab_def"]);
			const Value L = Get(C, "lock");
			double x = 0, y = 0;
			if (E1.IsTable() && E1["S"].IsTable())
			{
				const auto [mx, my] = Seed_edge_mid_coord(T(E1["S"]), int(N(E1["dir"])));
				x = mx, y = my;
			}
			else if (Get(C, "joiner_chunk").IsTable()) x = N(Get(C, "joiner_chunk")["mx"]), y = N(Get(C, "joiner_chunk")["my"]);
			std::fprintf(stderr, "diag:  blocked conn %s %s (%s) kind %s lock %s%s%s fab %s at (%g,%g), reached side %d\n", Get(C, "R1")["name"].IsString() ? Get(C, "R1")["name"].AsString().c_str() : "?",
						 Get(C, "R2")["name"].IsString() ? Get(C, "R2")["name"].AsString().c_str() : "?", Get(C, "uzb_cycle").IsString() ? "director" : "v20",
						 Get(C, "kind").IsString() ? Get(C, "kind").AsString().c_str() : "?", L.IsTable() && L["kind"].IsString() ? L["kind"].AsString().c_str() : "none",
						 L.IsTable() && L["goals"].IsTable() && T(L["goals"])->Get(1.0)["item"].IsString() ? (" " + T(L["goals"])->Get(1.0)["item"].AsString()).c_str() : "",
						 Get(C, "is_secret").Truthy() ? " secret" : "", fab.c_str(), x, y, a1 ? 1 : 2);
		}
		for (Table* R : Seq(Get(LEVEL, "rooms")))
			for (Table* ck : Seq(Get(R, "stairs")))
			{
				const int a1 = regionReached(Get(ck, "from_area")), a2 = regionReached(Get(ck, "dest_area"));
				if (a1 < 0 || a2 < 0 || a1 == a2) continue;
				std::fprintf(stderr, "diag:  blocked stair %s fab %s at (%g,%g), reached %s\n", Get(R, "name").IsString() ? Get(R, "name").AsString().c_str() : "?",
							 fabName(Get(ck, "prefab_def")).c_str(), N(Get(ck, "mx")), N(Get(ck, "my")), a1 ? "from" : "dest");
			}
		std::fprintf(stderr, "diag: stages %zu, keys", stages.size());
		for (int k = 0; k < 3; ++k) std::fprintf(stderr, " %d", int(last.keys.have[k]));
		std::fprintf(stderr, ", key things %d/%d;", keysReached, keyThings);
		for (const auto& [w, n] : causes) std::fprintf(stderr, " %s %d;", w.c_str(), n);
		std::fprintf(stderr, "\n");
		int shown = 0;
		for (int m : movers)
		{
			if (shown++ >= 12) break;
			std::fprintf(stderr, "diag:  mover %d (floor %g..%g ceil %g, moved %g..%g ceil %g):", m, nav.floor0[m], nav.floor0[m], nav.ceil0[m], nav.floorM[m], nav.floorHiM[m], nav.ceilM[m]);
			for (const auto& op : nav.openers[m])
			{
				std::fprintf(stderr, " [tag %d key %d", op.tag, op.key);
				if (op.tag)
				{
					auto it = nav.activators.find(op.tag);
					if (it != nav.activators.end())
						for (const auto& ac : it->second)
						{
							const auto& al = map.linedefs[ac.line];
							std::fprintf(stderr, " act line %d type %d front %d back %d usable %d", ac.line, al.type, nav.FrontSector(al), nav.BackSector(al), int(nav.Usable(ac.line, nr)));
						}
				}
				std::fprintf(stderr, "]");
			}
			std::fprintf(stderr, "\n");
		}
	}
	if (std::getenv("UZB_EVAL_DEBUG"))
	{
		// the border of the final reach
		int shown = 0;
		std::fprintf(stderr, "eval: start sector %d, final reach %d sectors\n", startSector, int(std::count(last.reach.begin(), last.reach.end(), 1)));
		for (size_t s = 0; s < ns && shown < 80; ++s)
			if (last.reach[s])
				for (auto [t2, li] : nav.links[s])
					if (!last.reach[t2] && shown++ < 80)
					{
						const auto& l = map.linedefs[li];
						const auto& v = map.vertexes[l.start];
						std::fprintf(stderr, "  border %zu (%g..%g c%g) -> %d (%g..%g c%g; moved %g..%g c%g; openers %d) line %d flags %d type %d tag %d at (%d,%d)\n", s, nav.floor[s],
									 nav.floorHi[s], nav.ceil[s], t2, nav.floor[t2], nav.floorHi[t2], nav.ceil[t2], nav.floorM[t2], nav.floorHiM[t2], nav.ceilM[t2],
									 int(nav.openers[t2].size()), li, l.flags, l.type, l.tag, v.x, v.y);
					}
		// unreached keys: the border of the final reach near them
		for (const auto& t : map.things)
		{
			if (KeyOfThing(t.type) == KeyNone) continue;
			const int ks = nav.SectorAt(t.x, t.y);
			if (nav.Touchable(t.x, t.y, last.nreach)) continue;
			std::fprintf(stderr, "eval: key %d at (%d,%d) sector %d not reached\n", t.type, t.x, t.y, ks);
			for (size_t s = 0; s < ns; ++s)
			{
				if (!last.reach[s]) continue;
				for (auto [t2, li] : nav.links[s])
				{
					if (last.reach[t2]) continue;
					const auto& l = map.linedefs[li];
					const auto& v = map.vertexes[l.start];
					if (std::hypot(v.x - t.x, v.y - t.y) > 1200) continue;
					std::fprintf(stderr, "  %zu (%g..%g c%g) -> %d (%g..%g c%g; static %g/%g) line %d flags %d type %d tag %d at (%d,%d)\n", s, nav.floor[s], nav.floorHi[s], nav.ceil[s], t2,
								 nav.floor[t2], nav.floorHi[t2], nav.ceil[t2], nav.floor0[t2], nav.ceil0[t2], li, l.flags, l.type, l.tag, v.x, v.y);
				}
			}
		}
	}
	ev.objectives = exitOk && keysReached == keyThings;
	ev.progression = exitOk;

	// stranding: in each stage, regions entered one way (a drop) from which
	// the start cannot be reached again must still lead to the exit (only
	// meaningful when the model reaches the exit from the start)
	if (exitOk)
	{
		constexpr int Budget = 24;
		std::set<int> checked;
		for (size_t k = 0; k < stages.size(); ++k)
		{
			nav.SetState(stages[k].keys, stages[k].tags);
			const auto back = nav.ReachRegionsBack({ startRegion });
			const auto& nr = stages[k].nreach;
			for (size_t r = 0; r < nr.size(); ++r)
			{
				if (!nr[r] || back[r]) continue;
				// an entry: a one-way step from the region that can return
				bool entry = false;
				for (auto [o, line] : nav.nodeLinks[r])
					if (nr[o] && back[o] && nav.Pass(nav.nodeSector[o], nav.nodeSector[r], line)) entry = true;
				if (!entry || checked.count(int(r))) continue;
				checked.insert(int(r));
				++ev.strandedRegions;
				if (ev.strandedChecked >= Budget) continue;
				++ev.strandedChecked;
				const auto from = nav.Progress({ int(r) }, stages[k].keys, stages[k].tags);
				if (!nav.ExitIn(from.back().nreach))
				{
					++ev.strandedFailures;
					if (std::getenv("UZB_EVAL_DEBUG"))
					{
						const int sct = nav.nodeSector[r];
						const auto& fr = from.back().nreach;
						std::fprintf(stderr, "eval: stranded in region %zu of sector %d (floor %g, flat %s, special %d, area %g) in stage %zu, %d regions from there\n", r, sct, nav.floor0[sct],
									 Name8(map.sectors[sct].floor_tex).c_str(), map.sectors[sct].special, nav.regionArea[r], k, int(std::count(fr.begin(), fr.end(), 1)));
						for (size_t q = 0; q < fr.size(); ++q)
							if (fr[q])
								for (auto [t2, li] : nav.nodeLinks[q])
									if (!fr[t2] && nr[t2])
									{
										const int a1 = nav.nodeSector[q], b1 = nav.nodeSector[t2];
										const auto& v = map.vertexes[map.linedefs[li].start];
										std::fprintf(stderr, "  %d (%g..%g c%g) -> %d (%g..%g c%g) line %d flags %d type %d at (%d,%d)\n", a1, nav.floor[a1], nav.floorHi[a1], nav.ceil[a1], b1,
													 nav.floor[b1], nav.floorHi[b1], nav.ceil[b1], li, map.linedefs[li].flags, map.linedefs[li].type, v.x, v.y);
									}
					}
				}
				nav.SetState(stages[k].keys, stages[k].tags);
			}
		}
		ev.noSoftlock = ev.strandedFailures == 0;
	}
	nav.SetState(last.keys, last.tags);

	// transformations: a tag first usable in stage k > 0 whose movers lie in
	// (or next to) a region reached before stage k
	{
		std::unordered_map<int, size_t> firstStage;
		for (size_t k = 0; k < stages.size(); ++k)
			for (int t : stages[k].tags)
				if (!firstStage.count(t)) firstStage[t] = k;
		std::vector<int> regionStage(nav.nodeSector.size(), -1);
		for (int k = int(stages.size()) - 1; k >= 0; --k)
			for (size_t r = 0; r < regionStage.size(); ++r)
				if (stages[k].nreach[r]) regionStage[r] = k;
		for (const auto& [tag, k] : firstStage)
		{
			if (k == 0) continue;
			bool earlier = false;
			for (size_t s = 0; s < ns && !earlier; ++s)
			{
				bool moved = false;
				for (const auto& op : nav.openers[s])
					if (op.tag == tag) moved = true;
				if (!moved) continue;
				for (int r : nav.sectorNodes[s])
				{
					if (regionStage[r] >= 0 && regionStage[r] < int(k)) earlier = true;
					for (auto [o, li] : nav.nodeLinks[r])
						if (regionStage[o] >= 0 && regionStage[o] < int(k)) earlier = true;
				}
			}
			if (earlier) ++ev.transformations;
		}
		// the director's encounters: the trap opens in a later stage, next to
		// a region reached before
		for (int tag : rep.encounterTags)
		{
			++ev.directorEncounters;
			auto it = firstStage.find(tag);
			if (it == firstStage.end() || it->second == 0) continue;
			bool earlier = false;
			for (size_t s = 0; s < ns && !earlier; ++s)
			{
				if (map.sectors[s].tag != tag) continue;
				for (int r : nav.sectorNodes[s])
					for (auto [o, li] : nav.nodeLinks[r])
						if (regionStage[o] >= 0 && regionStage[o] < int(it->second)) earlier = true;
			}
			if (earlier) ++ev.directorEncountersVerified;
		}
	}

	// ---------------------------------------------------------------- samples
	const Value SEEDS = c.Global("SEEDS");
	std::vector<Sample> samples;
	std::vector<double> cx(ns, 0), cy(ns, 0), cn(ns, 0);
	for (double y = nav.minY + 16; y < nav.maxY; y += 32)
		for (double x = nav.minX + 16; x < nav.maxX; x += 32)
		{
			const int s = nav.SectorAt(x, y);
			if (s < 0) continue;
			Table* R = nullptr;
			if (SEEDS.IsTable())
			{
				const Value S = Seed_from_coord(c, x, y, SEEDS);
				if (S.IsTable()) R = TT(S["room"]) ? TT(S["room"]) : (S["area"].IsTable() ? TT(S["area"]["room"]) : nullptr);
			}
			samples.push_back({ x, y, s, R });
			cx[s] += x;
			cy[s] += y;
			cn[s] += 1;
		}
	for (size_t s = 0; s < ns; ++s)
		if (cn[s] > 0) cx[s] /= cn[s], cy[s] /= cn[s];
	// viewpoints: every other sample, where a player can stand
	std::vector<const Sample*> views;
	for (const auto& sm : samples)
		if ((int((sm.x - nav.minX) / 32) % 2 == 0) && (int((sm.y - nav.minY) / 32) % 2 == 0) && nav.ceil0[sm.sector] - nav.floor0[sm.sector] >= PlayerHeight)
			views.push_back(&sm);

	// walking distance over the sector graph (final state), from a sector
	auto walk_from = [&](int from) {
		std::vector<double> dist(ns, 1e18);
		if (from < 0) return dist;
		using QE = std::pair<double, int>;
		std::priority_queue<QE, std::vector<QE>, std::greater<QE>> q;
		dist[from] = 0;
		q.push({ 0, from });
		while (!q.empty())
		{
			auto [dv, s] = q.top();
			q.pop();
			if (dv > dist[s]) continue;
			for (auto [t, line] : nav.links[s])
			{
				if (!(nav.Pass(s, t, line) || nav.Pass(t, s, line))) continue;
				const double ax = cn[s] ? cx[s] : map.vertexes[map.linedefs[line].start].x, ay = cn[s] ? cy[s] : map.vertexes[map.linedefs[line].start].y;
				const double bx = cn[t] ? cx[t] : ax, by = cn[t] ? cy[t] : ay;
				const double w = std::hypot(bx - ax, by - ay) + 1;
				if (dv + w < dist[t]) { dist[t] = dv + w; q.push({ dv + w, t }); }
			}
			for (int t : nav.teleports[s])
				if (dv + 1 < dist[t]) { dist[t] = dv + 1; q.push({ dv + 1, t }); }
		}
		return dist;
	};
	// seen before it can be reached: from an earlier stage, or from a place
	// that needs a detour (walking at least twice the straight distance)
	auto anticipated = [&](double x, double y, double z, int sector, int ignoreLine, int maxStage, double minDist, bool needDetour = true) {
		if (sector < 0) return false;
		const int goalStage = stageOf[sector];
		const auto walk = walk_from(sector);
		int tests = 0;
		for (const Sample* v : views)
		{
			const int vs = v->sector;
			const int st = stageOf[vs];
			if (st < 0 || st > maxStage) continue;
			const double straight = std::hypot(v->x - x, v->y - y);
			if (straight < minDist || straight > 4096) continue;
			const bool earlier = goalStage < 0 || st < goalStage;
			if (needDetour && !earlier && !(walk[vs] >= std::max(1024.0, 2 * straight))) continue;
			if (++tests > 1500) break;
			if (nav.Sight(v->x, v->y, nav.floor0[vs] + 41, x, y, z, ignoreLine)) return true;
		}
		return false;
	};

	// ---------------------------------------------------------------- anticipation
	for (const auto& t : map.things)
	{
		if (KeyOfThing(t.type) == KeyNone) continue;
		const int s = nav.SectorAt(t.x, t.y);
		++ev.goals;
		if (anticipated(t.x, t.y, (s >= 0 ? nav.floor0[s] : 0) + 16, s, -1, 99, 0)) ++ev.goalsAnticipated;
	}
	for (size_t li = 0; li < map.linedefs.size(); ++li)
	{
		const auto& l = map.linedefs[li];
		if (!IsIn(l.type, Exits)) continue;
		const int f = nav.FrontSector(l);
		if (f < 0) continue;
		const auto& a = map.vertexes[l.start];
		const auto& b = map.vertexes[l.end];
		// a point just in front of the switch, on the front side (right of the line)
		const double mx = (a.x + b.x) / 2.0, my = (a.y + b.y) / 2.0;
		const double len = std::hypot(b.x - a.x, b.y - a.y) + 1e-9;
		const double nx = (b.y - a.y) / len, ny = -(b.x - a.x) / len;
		++ev.goals;
		if (anticipated(mx + nx * 2, my + ny * 2, nav.floor0[f] + 48, f, int(li), 99, 0)) ++ev.goalsAnticipated;
		break; // one exit
	}
	{
		std::set<int> doors;
		for (size_t li = 0; li < map.linedefs.size(); ++li)
		{
			const auto& l = map.linedefs[li];
			const int key = KeyOfLine(l.type);
			if (key == KeyNone || key == KeyAny || key == KeyAll) continue;
			const int f = nav.FrontSector(l), b = nav.BackSector(l);
			if (f < 0 || b < 0 || doors.count(b)) continue;
			doors.insert(b);
			++ev.locked;
			// the last stage without that key
			int maxStage = -1;
			for (size_t k = 0; k < stages.size(); ++k)
				if (!stages[k].keys.have[key]) maxStage = int(k);
			if (maxStage < 0) continue;
			const auto& a = map.vertexes[l.start];
			const auto& e = map.vertexes[l.end];
			const double mx = (a.x + e.x) / 2.0, my = (a.y + e.y) / 2.0;
			const double len = std::hypot(e.x - a.x, e.y - a.y) + 1e-9;
			const double nx = (e.y - a.y) / len, ny = -(e.x - a.x) / len;
			// both faces of the door: the point on the reached side
			for (double sgn : { 1.0, -1.0 })
			{
				const double px = mx + nx * 2 * sgn, py = my + ny * 2 * sgn;
				const int ps = nav.SectorAt(px, py);
				if (ps < 0 || ps == b) continue;
				if (anticipated(px, py, nav.floor0[ps] + 48, ps, int(li), maxStage, 512, false)) { ++ev.lockedSeenFar; break; }
			}
		}
	}
	{
		std::vector<const raw_thing_t*> mons;
		for (const auto& t : map.things)
			if (IsIn(t.type, Monsters) && (t.options & MTF_Medium)) mons.push_back(&t);
		const size_t step = std::max<size_t>(1, mons.size() / 40);
		for (size_t i = 0; i < mons.size(); i += step)
		{
			const int s = nav.SectorAt(mons[i]->x, mons[i]->y);
			if (s < 0 || stageOf[s] < 0) continue;
			++ev.monstersSampled;
			if (anticipated(mons[i]->x, mons[i]->y, nav.floor0[s] + 32, s, -1, 99, 256)) ++ev.monstersSeenEarly;
		}
	}

	// ---------------------------------------------------------------- rooms
	struct RoomStat
	{
		double n = 0, light = 0, height = 0;
		int monsters = 0;
	};
	std::unordered_map<Table*, RoomStat> stat;
	for (const auto& sm : samples)
	{
		if (!sm.room) continue;
		RoomStat& r = stat[sm.room];
		r.n += 1;
		r.light += map.sectors[sm.sector].light;
		r.height += map.sectors[sm.sector].ceil_h - map.sectors[sm.sector].floor_h;
	}
	for (const auto& t : map.things)
	{
		if (!IsIn(t.type, Monsters) || !(t.options & MTF_Medium) || !SEEDS.IsTable()) continue;
		const Value S = Seed_from_coord(c, t.x, t.y, SEEDS);
		Table* R = S.IsTable() ? (TT(S["room"]) ? TT(S["room"]) : (S["area"].IsTable() ? TT(S["area"]["room"]) : nullptr)) : nullptr;
		if (R && stat.count(R)) ++stat[R].monsters;
	}
	ev.roomsMeasured = int(stat.size());
	auto mean = [&](Table* R, double RoomStat::*f) { return stat[R].n > 0 ? stat[R].*f / stat[R].n : 0.0; };

	// landmarks: the director's, or (classic) the largest room for reference
	std::vector<std::tuple<Table*, double, double, double>> marks;
	for (Table* L : d.landmarks)
	{
		if (!stat.count(L)) continue;
		// measured as the classic reference is: from the middle of the room
		{
			double x = 0, y = 0, n = 0, z = 0;
			for (const auto& sm : samples)
				if (sm.room == L) x += sm.x, y += sm.y, z += nav.floor0[sm.sector], n += 1;
			if (n > 0) marks.push_back({ L, x / n, y / n, z / n + 64 });
		}
	}
	if (marks.empty())
	{
		Table* big = nullptr;
		for (auto& [R, s] : stat)
			if (!Get(R, "is_hallway").Truthy() && (!big || s.n > stat[big].n || (s.n == stat[big].n && N(Get(R, "id")) < N(Get(big, "id"))))) big = R;
		if (big)
		{
			double x = 0, y = 0, n = 0, z = 0;
			for (const auto& sm : samples)
				if (sm.room == big) x += sm.x, y += sm.y, z += nav.floor0[sm.sector], n += 1;
			if (n > 0) marks.push_back({ big, x / n, y / n, z / n + 64 });
		}
	}
	ev.landmarkRooms = int(marks.size());
	for (auto& [L, x, y, z] : marks)
	{
		const int ls = nav.SectorAt(x, y);
		std::set<Table*> seenFrom;
		int tests = 0;
		for (const Sample* v : views)
		{
			if (!v->room || v->room == L || seenFrom.count(v->room)) continue;
			if (std::hypot(v->x - x, v->y - y) > 4096) continue;
			if (++tests > 3000) break;
			if (nav.Sight(v->x, v->y, nav.floor0[v->sector] + 41, x, y, z) || (ls >= 0 && nav.Sight(v->x, v->y, nav.floor0[v->sector] + 41, x, y, nav.ceil0[ls] - 8)))
				seenFrom.insert(v->room);
		}
		ev.landmarkViews += int(seenFrom.size());
	}

	// exteriors seen but unreachable
	{
		int checked = 0;
		for (size_t s = 0; s < ns && checked < 60; ++s)
		{
			if (Name8(map.sectors[s].ceil_tex) != "F_SKY1" || last.reach[s] || cn[s] < 4) continue;
			if (nav.ceil0[s] - nav.floor0[s] < PlayerHeight) continue;
			++checked;
			const double x = cx[s], y = cy[s], z = nav.floor0[s] + 32;
			int tests = 0;
			for (const Sample* v : views)
			{
				if (!last.reach[v->sector] || std::hypot(v->x - x, v->y - y) > 3072) continue;
				if (++tests > 400) break;
				if (nav.Sight(v->x, v->y, nav.floor0[v->sector] + 41, x, y, z)) { ++ev.exteriorsVisibleUnreachable; break; }
			}
		}
		ev.exteriorsChecked = checked;
	}

	// ---------------------------------------------------------------- contrast
	auto roomOf = [&](const Value& R) { return TT(R) && stat.count(TT(R)) ? TT(R) : nullptr; };
	std::set<std::pair<Table*, Table*>> seenPairs;
	std::unordered_map<Table*, int> degree, cycleEnds;
	for (Table* C : Seq(Get(LEVEL, "conns")))
	{
		if (Get(C, "is_secret").Truthy()) continue;
		Table* R1 = roomOf(Get(C, "R1"));
		Table* R2 = roomOf(Get(C, "R2"));
		if (!R1 || !R2 || R1 == R2) continue;
		++degree[R1];
		++degree[R2];
		if (Get(C, "is_cycle").Truthy()) ++cycleEnds[R1], ++cycleEnds[R2];
		if (!seenPairs.insert({ std::min(R1, R2), std::max(R1, R2) }).second) continue;
		++ev.routeConns;
		++ev.transitions;
		const double l1 = mean(R1, &RoomStat::light), l2 = mean(R2, &RoomStat::light);
		const double h1 = mean(R1, &RoomStat::height), h2 = mean(R2, &RoomStat::height);
		const double a1 = stat[R1].n, a2 = stat[R2].n;
		if (std::fabs(l1 - l2) >= 16) ++ev.lightTransitions;
		if (std::max(h1, h2) >= 1.3 * std::max(1.0, std::min(h1, h2)) || std::max(a1, a2) >= 2 * std::max(1.0, std::min(a1, a2))) ++ev.spaceTransitions;
	}
	ev.routeRooms = int(degree.size());
	ev.cyclomatic = std::max(0, ev.routeConns - ev.routeRooms + 1);
	for (auto& [R, n] : cycleEnds)
		if (n > 0 && degree[R] >= 2) ++ev.multiEntryRooms;
	Table* exitRoom = TT(Get(LEVEL, "exit_room"));
	auto hasGoal = [&](Table* R) {
		if (R == exitRoom) return true;
		for (Table* G : Seq(Get(R, "goals")))
			if (!Is(Get(G, "kind"), "START")) return true;
		return false;
	};
	for (auto& [R, s] : stat)
	{
		if (!hasGoal(R)) continue;
		const Value E = Get(R, "entry_conn");
		if (!E.IsTable()) continue;
		Table* P = roomOf(Conn_other_room(E, Value(R)));
		if (!P) continue;
		++ev.goalLightOf;
		if (mean(R, &RoomStat::light) >= mean(P, &RoomStat::light) + 8) ++ev.goalLight;
	}
	for (const auto& l : map.linedefs)
	{
		const int f = nav.FrontSector(l), b = nav.BackSector(l);
		if (f < 0 || b < 0 || f == b) continue;
		++ev.twoSided;
		const auto& F = map.sectors[f];
		const auto& Bk = map.sectors[b];
		if (F.floor_h != Bk.floor_h || F.floor_tex == Bk.floor_tex) continue;
		if (!nav.openers[f].empty() || !nav.openers[b].empty() || F.tag || Bk.tag) continue;
		if (IsLiquidFlat(Name8(F.floor_tex)) || IsLiquidFlat(Name8(Bk.floor_tex))) continue;
		if (F.ceil_h - F.floor_h <= 0 || Bk.ceil_h - Bk.floor_h <= 0) continue;
		++ev.unjustifiedFloor;
	}
	for (size_t s = 0; s < ns; ++s)
		if (map.sectors[s].special == 9 || (map.sectors[s].special & 0x80))
		{
			++ev.secretSectors;
			if (last.reach[s]) ++ev.secretsReachable;
		}

	// ---------------------------------------------------------------- pacing
	{
		std::vector<std::pair<double, Table*>> order;
		for (auto& [R, s] : stat)
			if (!Get(R, "is_hallway").Truthy() && !Get(R, "is_secret").Truthy() && s.n >= 4) order.push_back({ N(Or(Get(R, "lev_along"), Value(0))), R });
		std::sort(order.begin(), order.end(), [](const auto& a, const auto& b) { return a.first < b.first || (a.first == b.first && N(Get(a.second, "id")) < N(Get(b.second, "id"))); });
		auto density = [&](Table* R) { return stat[R].monsters / (stat[R].n * 1024.0 / 65536.0); };
		auto cls = [&](double v) { return v < 0.5 ? 0 : v < 1.5 ? 1 : 2; };
		std::vector<double> ds;
		for (auto& [a, R] : order) ds.push_back(density(R));
		ev.pacingRooms = int(order.size());
		for (size_t i = 1; i < order.size(); ++i)
			if (cls(ds[i]) != cls(ds[i - 1])) ++ev.pacingChanges;
		std::vector<double> sorted = ds;
		std::sort(sorted.begin(), sorted.end());
		const double median = sorted.empty() ? 0 : sorted[sorted.size() / 2];
		int goals = 0;
		for (size_t i = 0; i < order.size(); ++i)
			if (hasGoal(order[i].second) && !Get(order[i].second, "is_start").Truthy())
			{
				++goals;
				if (ds[i] >= median) ++ev.peaksAtGoals;
			}
		// per-room record for the report
		for (auto& [a, R] : order)
		{
			DirectorRoom info;
			info.name = Get(R, "name").IsString() ? Get(R, "name").AsString() : "?";
			info.along = a;
			info.role = Get(R, "uzb_role").IsString() ? Get(R, "uzb_role").AsString() : "";
			info.pressure = Get(R, "pressure").IsString() ? Get(R, "pressure").AsString() : "";
			info.light = Get(R, "light_level").IsString() ? Get(R, "light_level").AsString() : "";
			info.height = Get(R, "height_style").IsString() ? Get(R, "height_style").AsString() : "";
			info.landmark = Get(R, "uzb_landmark").Truthy();
			info.monsters = stat[R].monsters;
			info.meanLight = mean(R, &RoomStat::light);
			info.meanHeight = mean(R, &RoomStat::height);
			info.area = stat[R].n * 1024;
			rep.roomInfo.push_back(info);
		}
		(void)goals;
	}

	// ---------------------------------------------------------------- criteria
	int meaningful = 0, heightReturns = 0, shortcutRooms = 0, closedRooms = 0;
	for (const auto& cy : rep.cycles)
	{
		if (!cy.verified) continue;
		if (cy.treeDistance >= 3) ++meaningful;
		if (cy.result == "drop" || cy.result == "steps") ++heightReturns;
		if (cy.result == "shortcut" || cy.result == "keyed" || cy.result == "loop" || cy.result == "steps") shortcutRooms += std::max(0, cy.treeDistance - 2);
		closedRooms += cy.treeDistance;
	}
	std::set<std::string> walls, flats;
	for (const auto& sd : map.sidedefs)
		for (const auto* tex : { &sd.mid_tex, &sd.upper_tex, &sd.lower_tex })
		{
			const std::string n = Name8(*tex);
			if (!n.empty() && n != "-") walls.insert(n);
		}
	for (const auto& s : map.sectors) flats.insert(Name8(s.floor_tex)), flats.insert(Name8(s.ceil_tex));
	const double perRoom = ev.roomsMeasured ? double(ns) / ev.roomsMeasured : 0;
	auto frac = [](double a, double b) { return b > 0 ? std::clamp(a / b, 0.0, 1.0) : 0.0; };
	auto add = [&](const char* name, double w, double v, const std::string& evidence) { ev.criteria.push_back({ name, w, std::clamp(v, 0.0, 1.0), evidence }); };
	auto num = [](double v) { std::ostringstream o; o << v; return o.str(); };
	add("loops", 3, frac(meaningful, 3), num(meaningful) + " verified closures over 3 or more rooms of the original route");
	add("reuse", 2, frac(closedRooms, std::max(3, int(stat.size()) / 2)), num(closedRooms) + " rooms on closed routes of " + num(stat.size()) + " measured rooms");
	add("other_entrances", 2, frac(ev.multiEntryRooms, 3), num(ev.multiEntryRooms) + " rooms entered again through a second connection");
	add("other_heights", 1.5, frac(heightReturns, 2), num(heightReturns) + " verified returns over a height difference (drops, steps)");
	add("shortcuts", 1.5, frac(shortcutRooms, 6), num(shortcutRooms) + " rooms of walking saved by closures (route length minus two)");
	add("anticipation", 2, frac(ev.goalsAnticipated + 0.5 * ev.lockedSeenFar, ev.goals + 0.5 * ev.locked),
		num(ev.goalsAnticipated) + "/" + num(ev.goals) + " keys and exit seen before reached, " + num(ev.lockedSeenFar) + "/" + num(ev.locked) + " locked doors seen from 512+ units before their key");
	add("landmarks", 1.5, ev.landmarkRooms ? frac(double(ev.landmarkViews) / ev.landmarkRooms, std::min(6, std::max(1, ev.roomsMeasured - 1))) : 0,
		num(ev.landmarkRooms) + (d.landmarks.empty() ? " reference room (largest)" : " landmarks") + " seen from " + num(ev.landmarkViews) + " rooms");
	add("space_contrast", 1, frac(ev.spaceTransitions, ev.transitions), num(ev.spaceTransitions) + "/" + num(ev.transitions) + " connections between rooms differing 30% in ceiling height or 2x in area");
	add("light_contrast", 1, 0.7 * frac(ev.lightTransitions, ev.transitions) + 0.3 * frac(ev.goalLight, ev.goalLightOf),
		num(ev.lightTransitions) + "/" + num(ev.transitions) + " connections with 16+ light difference, " + num(ev.goalLight) + "/" + num(ev.goalLightOf) + " goal rooms brighter than the room before");
	add("coherence", 1, 1 - frac(ev.unjustifiedFloor * 20.0, ev.twoSided), num(ev.unjustifiedFloor) + " floor texture changes without a height change on " + num(ev.twoSided) + " two-sided lines");
	add("route_variety", 1, frac(ev.cyclomatic, 4), num(ev.cyclomatic) + " independent cycles in the room graph");
	add("pacing", 1.5, 0.6 * frac(ev.pacingChanges, std::max(1, ev.pacingRooms - 1)) * 1.5 + 0.4 * frac(ev.peaksAtGoals, std::max(1, ev.goalLightOf)),
		num(ev.pacingChanges) + " intensity changes over " + num(ev.pacingRooms) + " rooms, " + num(ev.peaksAtGoals) + " goal rooms at or above the median monster density");
	add("architecture", 1, 0.5 * frac(walls.size(), 40) + 0.5 * frac(perRoom, 40),
		num(walls.size()) + " wall textures, " + num(flats.size()) + " flats, " + num(int(perRoom)) + " sectors per room (proxy of detail, not a quality judgement)");
	double sw = 0, sv = 0;
	for (const auto& k : ev.criteria) sw += k.weight, sv += k.weight * k.value;
	ev.quality = sw > 0 ? 100 * sv / sw : 0;
	ev.millis = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
}
}
