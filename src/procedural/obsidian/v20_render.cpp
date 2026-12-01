// SPDX-License-Identifier: GPL-3.0-or-later
// Port of Obsidian v20 (cdb1b64d) scripts/render.lua. Copyright (C) 2006-2017
// Andrew Apted, 2018-2022 MsrSgtShooterPerson and the Obsidian team.
// GPL-2.0-or-later, used under the GPLv3 option.
#include "v20_room.h"

namespace BloomProc::Obsidian::V20
{
using namespace Lua;

// render.lua:3719
void Render_properties_for_area(Context& c, Table* LEVEL, const Value& A)
{
	(void)c;
	Table* a = T(A);
	const Value R = A["room"];

	if (Is(A["mode"], "nature") || Is(A["mode"], "scenic"))
	{
		if (!A["lighting"])
		{
			if (R && R["is_cave"]) a->Set("lighting", A["base_light"]);
			else a->Set("lighting", Get(LEVEL, "sky_light"));
		}
		return;
	}

	if (Is(A["mode"], "void"))
	{
		a->Set("lighting", 144);
		return;
	}

	if (!A["lighting"])
	{
		if (A["is_outdoor"])
		{
			a->Set("lighting", Get(LEVEL, "sky_light"));
			if (A["is_porch"]) a->Set("lighting", N(A["lighting"]) - N(Get(LEVEL, "sky_shadow")));
		}
		else if (A["room"] && A["room"]["is_outdoor"])
			a->Set("lighting", N(Get(LEVEL, "sky_light")) - N(Get(LEVEL, "sky_shadow")));
		else
		{
			a->Set("lighting", Or(A["base_light"], 144));
			a->Set("lighting", N(A["lighting"]) + N(Or(A["bump_light"], 0)));
		}
	}

	if (!A["floor_h"]) a->Set("floor_h", -7);

	if (!R) a->Set("floor_mat", "_ERROR");
	if (Is(A["mode"], "liquid")) a->Set("floor_mat", "_LIQUID");
	if (A["is_outdoor"] && !A["is_porch"]) a->Set("ceil_mat", "_SKY");

	a->Set("floor_mat", Or(A["floor_mat"], R["main_tex"]));
	a->Set("ceil_mat", Or(A["ceil_mat"], R["main_tex"]));
}

// render.lua:3793
void Render_set_all_properties(Context& c, Table* LEVEL)
{
	for (const auto& [_, A] : Pairs("scripts/render.lua:3794", T(Get(LEVEL, "areas")))) Render_properties_for_area(c, LEVEL, A);
}
}
