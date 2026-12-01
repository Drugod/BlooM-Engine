// SPDX-License-Identifier: GPL-3.0-or-later
// Port of Obsidian v20 (cdb1b64d) scripts/connect.lua and the edge helpers
// seed.lua:1141-1164, 1481-1488. Copyright (C) 2006-2017 Andrew Apted,
// 2018-2022 MsrSgtShooterPerson and the Obsidian team. GPL-2.0-or-later, used
// under the GPLv3 option.
#include "v20_connect.h"

#include "v20_area.h"
#include "v20_geom.h"
#include "v20_seed.h"

namespace BloomProc::Obsidian::V20
{
using namespace Lua;

// seed.lua:1141
std::pair<Table*, Table*> Edge_new_pair(Context& c, const Value& kind1, const Value& kind2, Table* S, int dir, double long_, Table* LEVEL, const Value& SEEDS)
{
	Table* E1 = Edge_new(c, kind1, S, dir, long_, LEVEL, SEEDS);
	Table* E2 = Edge_new_opposite(c, kind2, S, dir, long_, LEVEL, SEEDS);
	E1->Set("peer", E2);
	E2->Set("peer", E1);
	return { E1, E2 };
}

// seed.lua:1152
void Edge_mark_walk(Context& c, Table* E, const Value& SEEDS)
{
	Value S = Get(E, "S");
	const int dir = int(N(Get(E, "dir")));
	for (double i = 1; i <= N(Get(E, "long")); ++i)
	{
		if (!S) throw std::runtime_error("assertion failed: S");
		T(S)->Set("must_walk", B(true));
		S = Seed_neighbor(c, T(S), Geom::Right(dir), {}, SEEDS);
	}
}

// seed.lua:1481
std::pair<Table*, Table*> Chunk_create_edge_pair(Context& c, Table* chunk, Table* LEVEL, const Value& kind1, int side, const Value& SEEDS)
{
	Table* E1 = T(Chunk_create_edge(c, chunk, LEVEL, kind1, side, SEEDS));
	Table* E2 = Edge_new_opposite(c, "nothing", T(Get(E1, "S")), int(N(Get(E1, "dir"))), N(Get(E1, "long")), LEVEL, SEEDS);
	return { E1, E2 };
}

// connect.lua: CONN_CLASS.new
Table* Conn_new(Context& c, Table* LEVEL, const Value& kind, const Value& R1, const Value& R2)
{
	Table* C = c.New();
	C->Set("kind", kind);
	C->Set("id", AllocId(LEVEL, "conn"));
	C->Set("R1", R1);
	C->Set("R2", R2);
	C->Set("name", "CONN_" + NumberText(N(C->Get("id"))));
	SetClass(c, C, c.Global("CONN_CLASS"));
	T(Get(LEVEL, "conns"))->Insert(C);
	return C;
}

// connect.lua: Lock_new
Table* Lock_new(Context& c, Table* LEVEL, const Value& kind, const Value& conn)
{
	Table* LOCK = c.New();
	LOCK->Set("id", AllocId(LEVEL, "lock"));
	LOCK->Set("kind", kind);
	LOCK->Set("conn", conn);
	LOCK->Set("name", "LOCK_" + kind.AsString() + "_" + NumberText(N(LOCK->Get("id"))));
	if (conn) T(conn)->Set("lock", LOCK);
	return LOCK;
}

// connect.lua: Connect_directly
void Connect_directly(Context& c, const Value& P, Table* LEVEL, const Value& SEEDS)
{
	const Value kind = P["kind"];
	Table* C = Conn_new(c, LEVEL, kind, P["R1"], P["R2"]);
	T(Get(C, "R1")["conns"])->Insert(C);
	T(Get(C, "R2")["conns"])->Insert(C);

	const double long_ = P["long"] ? N(P["long"]) : 0;
	Table* E1 = nullptr;
	Table* E2 = nullptr;

	if (Is(kind, "edge"))
		std::tie(E1, E2) = Edge_new_pair(c, "doorway", "nothing", T(P["S"]), int(N(P["dir"])), long_, LEVEL, SEEDS);
	else if (Is(kind, "joiner"))
	{
		if (!P["chunk"]) throw std::runtime_error("assertion failed: P.chunk");
		C->Set("joiner_chunk", P["chunk"]);
		T(P["chunk"])->Set("conn", C);
		Table* chunk = T(P["chunk"]);
		if (!Get(chunk, "from_dir")) throw std::runtime_error("assertion failed: P.chunk.from_dir");
		if (!Get(chunk, "dest_dir")) throw std::runtime_error("assertion failed: P.chunk.dest_dir");
		E1 = T(Chunk_create_edge(c, chunk, LEVEL, "nothing", int(N(Get(chunk, "from_dir"))), SEEDS));
		E2 = T(Chunk_create_edge(c, chunk, LEVEL, "nothing", int(N(Get(chunk, "dest_dir"))), SEEDS));
		if (Is(Get(chunk, "shape"), "I"))
		{
			E1->Set("is_wallish", B(true));
			E2->Set("is_wallish", B(true));
		}
	}
	else if (Is(kind, "terminator"))
	{
		Table* chunk = T(P["chunk"]);
		C->Set("terminator_chunk", chunk);
		chunk->Set("conn", C);
		if (Get(C, "R1")["is_hallway"]) Chunk_flip(chunk);
		if (!Get(chunk, "from_dir")) throw std::runtime_error("assertion failed: P.chunk.from_dir");
		const int dir1 = int(N(Get(chunk, "from_dir")));
		std::tie(E1, E2) = Chunk_create_edge_pair(c, chunk, LEVEL, "nothing", dir1, SEEDS);
		if (Get(C, "R1")["is_hallway"]) std::swap(E1, E2);
		E1->Set("is_wallish", B(true));
		E2->Set("is_wallish", B(true));
	}
	else throw std::runtime_error("Connect_directly: unknown kind: " + ToString(kind));

	C->Set("E1", E1); E1->Set("conn", C);
	C->Set("E2", E2); E2->Set("conn", C);

	if (!Get(E1, "S")["area"]) throw std::runtime_error("assertion failed: E1.S.area");
	if (!Get(E2, "S")["area"]) throw std::runtime_error("assertion failed: E2.S.area");
	C->Set("A1", Get(E1, "S")["area"]);
	C->Set("A2", Get(E2, "S")["area"]);

	if (Get(C, "A1")["room"] != Get(C, "R1") || Get(C, "A2")["room"] != Get(C, "R2"))
	{
		c.Print("Invalid connection between \n");
		if (Get(C, "R1")) c.Print(Tostr(c, Get(C, "R1")));
		if (Get(C, "R2")) c.Print(Tostr(c, Get(C, "R2")));
	}
	if (Get(C, "A1")["room"] != Get(C, "R1")) throw std::runtime_error("assertion failed: C.A1.room == C.R1");
	if (Get(C, "A2")["room"] != Get(C, "R2")) throw std::runtime_error("assertion failed: C.A2.room == C.R2");

	Edge_mark_walk(c, E1, SEEDS);
	Edge_mark_walk(c, E2, SEEDS);
}

// connect.lua: Connect_teleporter_rooms
void Connect_teleporter_rooms(Context& c, const Value& P, Table* LEVEL)
{
	const Value R1 = P["R1"], R2 = P["R2"];
	c.Print("Teleporter connection: " + R1["name"].AsString() + " --> " + R2["name"].AsString() + "\n");

	Table* C = Conn_new(c, LEVEL, "teleporter", R1, R2);
	T(R1["conns"])->Insert(C);
	T(R2["conns"])->Insert(C);
	T(R1["teleporters"])->Insert(C);
	T(R2["teleporters"])->Insert(C);

	C->Set("tele_tag1", AllocId(LEVEL, "tag"));
	C->Set("tele_tag2", AllocId(LEVEL, "tag"));

	T(R1)->Set("used_chunks", N(R1["used_chunks"]) + 1);
	T(R2)->Set("used_chunks", N(R2["used_chunks"]) + 1);
}

// connect.lua: Connect_finalize
void Connect_finalize(Context& c, Table* LEVEL, const Value& SEEDS)
{
	for (const auto& [_, P] : Pairs("scripts/connect.lua:332", T(Get(LEVEL, "prelim_conns"))))
	{
		if (!P["kind"]) throw std::runtime_error("assertion failed: P.kind");
		if (Is(P["kind"], "teleporter")) Connect_teleporter_rooms(c, P, LEVEL);
		else Connect_directly(c, P, LEVEL, SEEDS);
	}
}
}
