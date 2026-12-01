// SPDX-License-Identifier: GPL-3.0-or-later
// Port of Obsidian v20 (cdb1b64d) scripts/room.lua:4235 (Room_build_all) and
// the steps it calls. Copyright (C) 2006-2017 Andrew Apted, 2018-2022
// MsrSgtShooterPerson and the Obsidian team. GPL-2.0-or-later, used under the
// GPLv3 option.
#include "v20_room.h"
#include "v20_render.h"
#include "v20_cave.h"

#include "v20_area.h"
#include "v20_director.h"

#include <functional>

namespace BloomProc::Obsidian::V20
{
using namespace Lua;

// area.lua:361
bool Area_is_indoor(const Value& A)
{
	if (Is(A["mode"], "scenic")) return false;
	if (!A["is_outdoor"]) return true;
	if (Is(A["mode"], "void")) return true;
	if (A["chunk"] && Is(A["chunk"]["kind"], "closet")) return true;
	if (A["chunk"] && Is(A["chunk"]["kind"], "joiner")) return true;
	return false;
}

// area.lua:1058
void Corner_detect_zone_diffs(Table* LEVEL)
{
	const Value corners = Get(LEVEL, "corners");
	auto has_zone_diff = [&](const Value& corner) {
		bool has_diff = false, has_outdoor = false;
		Table* areas = T(corner["areas"]);
		for (size_t i = 1; i <= areas->Length(); ++i)
			for (size_t k = i + 1; k <= areas->Length(); ++k)
			{
				const Value A1 = areas->Get(double(i)), A2 = areas->Get(double(k));
				if (A1["zone"] != A2["zone"]) has_diff = true;
				if (A1["is_outdoor"] || A2["is_outdoor"]) has_outdoor = true;
			}
		return has_diff && has_outdoor;
	};

	for (double cx = 1; cx <= N(corners["w"]); ++cx)
		for (double cy = 1; cy <= N(corners["h"]); ++cy)
		{
			const Value corner = corners[Value(cx)][Value(cy)];
			if (has_zone_diff(corner))
				for (const auto& [_, A] : Pairs("scripts/area.lua:1084", T(corner["areas"])))
					if (A["facade_group"]) T(A["facade_group"])->Set("zone_diff", B(true));
		}
}

// area.lua:2763
void Area_building_facades(Context& c, Table* LEVEL)
{
	auto new_group = [&]() {
		Table* GROUP = c.New();
		GROUP->Set("name", "FCGROUP_" + NumberText(AllocId(LEVEL, "facade_group")));
		return GROUP;
	};

	// v20: compares with the global 'Z', which is nil here
	auto is_straddling_joiner = [&](const Value& A) {
		if (A["chunk"] && Is(A["chunk"]["kind"], "joiner"))
			return A["chunk"]["from_area"]["zone"].IsNil() || A["chunk"]["dest_area"]["zone"].IsNil();
		return false;
	};

	auto kinda_in_zone = [&](const Value& A, const Value& Z) {
		if (A["zone"] == Z) return true;
		if (is_straddling_joiner(A)) return true;
		return false;
	};

	std::function<void(const Value&, const Value&)> spread_facade = [&](const Value& Z, const Value& A) {
		if (is_straddling_joiner(A)) T(A["facade_group"])->Set("zone_diff", B(true));
		for (const auto& [_, N_] : Pairs("scripts/area.lua:2818", T(A["corner_neighbors"])))
		{
			if (!N_["facade_group"] && kinda_in_zone(N_, Z) && Area_is_indoor(N_))
			{
				T(N_)->Set("facade_group", A["facade_group"]);
				spread_facade(Z, N_);
			}
		}
	};

	auto visit_zone = [&](const Value& Z) {
		for (const auto& [_, A] : Pairs("scripts/area.lua:2829", T(Get(LEVEL, "areas"))))
			if (!A["facade_group"] && kinda_in_zone(A, Z) && Area_is_indoor(A))
			{
				T(A)->Set("facade_group", new_group());
				spread_facade(Z, A);
			}

		Corner_detect_zone_diffs(LEVEL);

		for (const auto& [_, A] : Pairs("scripts/area.lua:2840", T(Get(LEVEL, "areas"))))
			if (A["facade_group"] && !A["facade_group"]["zone_diff"]) T(A)->Set("facade_crap", A["zone"]["other_facade"]);

		for (const auto& [_, A] : Pairs("scripts/area.lua:2847", T(Get(LEVEL, "areas")))) T(A)->Set("facade_group", Value{});
	};

	for (const auto& [_, Z] : Pairs("scripts/area.lua:2872", T(Get(LEVEL, "zones")))) visit_zone(Z);
}

// room.lua:4235
void Room_build_all(Context& c, Table* LEVEL, Table* SEEDS)
{
	c.Print("\n--==|  Build Rooms |==--\n\n");

	Area_building_facades(c, LEVEL);
	c.Reached("Area_building_facades(LEVEL)");

	Layout_place_all_importants(c, LEVEL, SEEDS);
	c.Reached("Layout_place_all_importants(LEVEL, SEEDS)");

	Layout_indoor_lighting(c, LEVEL);
	c.Reached("Layout_indoor_lighting(LEVEL)");
	// UZBloom director: light contrast and light on goals
	if (c.director) Director_after_lighting(c, LEVEL);

	Autodetail_get_level_svolume(c, LEVEL);
	c.Reached("Autodetail_get_level_svolume(LEVEL)");

	// this does traps, and may add switches which lock a door / joiner
	Layout_add_traps(c, LEVEL);
	c.Reached("Layout_add_traps(LEVEL)");

	Layout_decorate_rooms(c, LEVEL, 1, SEEDS);
	c.Reached("Layout_decorate_rooms(LEVEL, 1, SEEDS)");

	// do doors before floor heights, they may have a delta_h (esp. joiners)
	Room_reckon_door_tex(c, LEVEL);
	c.Reached("Room_reckon_door_tex(LEVEL)");
	Room_prepare_skies(c, LEVEL);
	c.Reached("Room_prepare_skies(LEVEL)");

	Room_reckon_doors(c, LEVEL);
	c.Reached("Room_reckon_doors(LEVEL)");
	Room_prepare_hallways(c, LEVEL);
	c.Reached("Room_prepare_hallways(LEVEL)");

	Room_floor_ceil_heights(c, LEVEL, SEEDS);
	c.Reached("Room_floor_ceil_heights(LEVEL, SEEDS)");

	Room_set_sky_heights(c, LEVEL);
	c.Reached("Room_set_sky_heights(LEVEL)");
	// UZBloom director: resolve the planned loops with the real heights
	if (c.director) Director_after_heights(c, LEVEL, SEEDS);

	// this does other stuff (crates, free-standing cages, etc..)
	Layout_decorate_rooms(c, LEVEL, 2, SEEDS);
	c.Reached("Layout_decorate_rooms(LEVEL, 2, SEEDS)");
	// UZBloom director: the monuments of the landmarks
	if (c.director) Director_after_decorate(c, LEVEL, SEEDS);

	Layout_scenic_vistas(c, LEVEL, SEEDS);
	c.Reached("Layout_scenic_vistas(LEVEL, SEEDS)");

	Room_border_up(c, LEVEL, SEEDS);
	c.Reached("Room_border_up(LEVEL, SEEDS)");
	if (c.director) Director_after_borders(c, LEVEL, SEEDS);

	Autodetail_plain_walls(c, LEVEL);
	c.Reached("Autodetail_plain_walls(LEVEL)");
	Autodetail_report(c, LEVEL);
	c.Reached("Autodetail_report(LEVEL)");

	Room_add_cage_rails(c, LEVEL);
	c.Reached("Room_add_cage_rails(LEVEL)");

	Layout_handle_corners(c, LEVEL);
	c.Reached("Layout_handle_corners(LEVEL)");
	Layout_outdoor_shadows(c, LEVEL, SEEDS);
	c.Reached("Layout_outdoor_shadows(LEVEL, SEEDS)");

	ob_invoke_hook_with_table(c, "level_layout_finished", LEVEL); //MSSP
	c.Reached("ob_invoke_hook_with_table(\"level_layout_finished\", LEVEL) --MSSP");

	// gui.at_level(LEVEL.name .. " (Fabs)", LEVEL.id, #GAME.levels): progress display only
	Render_set_all_properties(c, LEVEL);
	c.Reached("Render_set_all_properties(LEVEL)");

	Render_all_chunks(c, LEVEL, SEEDS);
	c.Reached("Render_all_chunks(LEVEL, SEEDS)");

	Render_all_areas(c, LEVEL, SEEDS);
	c.Reached("Render_all_areas(LEVEL, SEEDS)");

	Render_triggers(c, LEVEL);
	c.Reached("Render_triggers(LEVEL)");
	Render_determine_spots(c, LEVEL, SEEDS);
	c.Reached("Render_determine_spots(LEVEL, SEEDS)");

	Room_add_sun(c);
	c.Reached("Room_add_sun()");
	Room_add_camera(c);
	c.Reached("Room_add_camera()");
}
}
