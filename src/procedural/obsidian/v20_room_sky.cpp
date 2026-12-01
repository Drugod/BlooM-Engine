// SPDX-License-Identifier: GPL-3.0-or-later
// Port of Obsidian v20 (cdb1b64d) scripts/room.lua:696 (get_highest_ceiling)
// and 3792-3892 (Room_set_sky_heights), plus area.lua:781
// (Junction_calc_fence_z). Copyright (C) 2006-2017 Andrew Apted, 2018-2022
// MsrSgtShooterPerson and the Obsidian team. GPL-2.0-or-later, used under the
// GPLv3 option.
#include "v20_room.h"

#include <algorithm>

namespace BloomProc::Obsidian::V20
{
using namespace Lua;

// room.lua:696
double Room_get_highest_ceiling(Context& c, const Value& R)
{
	double h = -N(c.Global("EXTREME_H"));
	for (const auto& [_, A] : Pairs("scripts/room.lua:697", T(R["areas"])))
		if (A["ceil_h"] && N(A["ceil_h"]) > h) h = N(A["ceil_h"]);
	return h;
}

// area.lua:781
double Junction_calc_fence_z(Context& c, const Value& A1, const Value& A2)
{
	Value z1 = A1["floor_h"];
	Value z2 = A2["floor_h"];
	if (A1["podium_h"]) z1 = N(z1) + N(A1["podium_h"]);
	if (A2["podium_h"]) z2 = N(z2) + N(A2["podium_h"]);
	if (!(z2 || A2["room"]["max_floor_h"])) throw std::runtime_error("assertion failed: z2 or A2.room.max_floor_h");
	if (!(z1 || A2["room"]["max_floor_h"])) throw std::runtime_error("assertion failed: z1 or A2.room.max_floor_h");
	if (A1["room"]) z1 = std::max(N(z1), N(A1["room"]["max_floor_h"]));
	if (A2["room"]) z2 = std::max(N(z2), N(A2["room"]["max_floor_h"]));

	const double max_z = std::max(N(z1), N(z2));
	const double per_area_z = std::max(N(A1["floor_h"]), N(A2["floor_h"]));
	double top_z = per_area_z;

	if ((A1["room"] && A1["room"]["is_park"]) || (A2["room"] && A2["room"]["is_park"])) top_z = max_z;

	if (A1["is_porch"] || A2["is_porch"])
	{
		if (!A1["room"]["is_outdoor"] || !A2["room"]["is_outdoor"]) top_z = per_area_z;
		if (A1["room"]["is_outdoor"] || A2["room"]["is_outdoor"])
			if (A1["floor_h"] == A2["floor_h"]) top_z = N(A1["floor_h"]);
	}

	for (const Value& A : { A1, A2 })
		if (A["chunk"] && Is(A["chunk"]["kind"], "stair"))
		{
			const double tmp_z = std::max(N(A["chunk"]["from_area"]["floor_h"]), N(A["chunk"]["dest_area"]["floor_h"]));
			top_z = std::max(tmp_z, top_z);
		}

	return top_z + N(c.Global("PARAM")["jump_height"]) + 8;
}

// room.lua:3792
void Room_set_sky_heights(Context& c, Table* LEVEL)
{
	const double EXTREME_H = N(c.Global("EXTREME_H"));

	for (const auto& [_, Z] : Pairs("scripts/room.lua:3816", T(Get(LEVEL, "zones"))))
	{
		T(Z)->Set("sky_h", -EXTREME_H);
		for (const auto& [_2, R] : Pairs("scripts/room.lua:3818", T(Z["rooms"])))
			if (R["max_ceil_h"]) T(Z)->Set("sky_h", std::max(N(Z["sky_h"]), N(R["max_ceil_h"])));
	}

	for (const auto& [_, C] : Pairs("scripts/room.lua:3828", T(Get(LEVEL, "conns"))))
	{
		const Value R1 = C["R1"], R2 = C["R2"];
		if (R1["zone"] == R2["zone"]) continue;
		Table* Z1 = T(R1["zone"]);
		Table* Z2 = T(R2["zone"]);
		if (R1["is_outdoor"] && R2["is_outdoor"])
		{
			Z1->Set("sky_h", std::max(N(Z1->Get("sky_h")), N(Z2->Get("sky_h"))));
			Z2->Set("sky_h", std::max(N(Z1->Get("sky_h")), N(Z2->Get("sky_h"))));
		}
		if (!R1["is_outdoor"] && R2["is_outdoor"])
		{
			const double from_room_max_height = Room_get_highest_ceiling(c, R1);
			if (from_room_max_height > N(Z2->Get("sky_h"))) Z2->Set("sky_h", from_room_max_height);
		}
		if (R1["is_outdoor"] && !R2["is_outdoor"])
		{
			const double dest_room_max_height = Room_get_highest_ceiling(c, R2);
			if (dest_room_max_height > N(Z1->Get("sky_h"))) Z1->Set("sky_h", dest_room_max_height);
		}
	}

	// v20: "not A.mode ~= 'scenic'" compares a boolean with a string, so it is always true
	for (const auto& [_, A] : Pairs("scripts/room.lua:3853", T(Get(LEVEL, "areas"))))
		if (A["floor_h"] && A["is_outdoor"])
		{
			const double sky_h = N(Or(A["max_floor_h"], A["floor_h"])) + N(A["zone"]["sky_add_h"]);
			const Value cur = A["zone"]["sky_h"];
			T(A["zone"])->Set("sky_h", cur.IsNil() ? sky_h : std::max(N(cur), sky_h));
		}

	for (const auto& [_, Z] : Pairs("scripts/room.lua:3869", T(Get(LEVEL, "zones"))))
		if (!Z["sky_h"])
		{
			T(Z)->Set("sky_h", 0);
			T(Z)->Set("no_outdoors", B(true));
		}

	for (const auto& [_, A] : Pairs("scripts/room.lua:3879", T(Get(LEVEL, "areas"))))
		if (A["floor_h"] && A["zone"] && A["is_outdoor"] && !A["is_porch"])
			T(A)->Set("ceil_h", N(A["zone"]["sky_h"]) + 16);

	for (const auto& [_, R] : Pairs("scripts/room.lua:3886", T(Get(LEVEL, "rooms"))))
		for (const auto& [_2, E] : Pairs("scripts/room.lua:3887", T(R["locked_fences"])))
		{
			if (!E["peer"]) throw std::runtime_error("assertion failed: E.peer");
			T(E)->Set("fence_top_z", Junction_calc_fence_z(c, E["area"], E["peer"]["area"]));
		}
}
}
