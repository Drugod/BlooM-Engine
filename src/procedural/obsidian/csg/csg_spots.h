// SPDX-License-Identifier: GPL-3.0-or-later
// Spot finding of Obsidian v20 (csg_spots.cc), the gui.spots_* functions.
// Copyright (C) 2010-2017 Andrew Apted, 2018-2022 the OBSIDIAN Team.
// GPL-2.0-or-later, used under the GPLv3 option.
#pragma once

#include "../v20_lua.h"

namespace BloomProc::Obsidian::V20::Csg
{
void SPOT_begin(double min_x, double min_y, double max_x, double max_y, int floor_h, int content);
void SPOT_draw_line(double x1, double y1, double x2, double y2, int content);
void SPOT_fill_poly(const Table *polygon, int content);
void SPOT_fill_box(int x1, int y1, int x2, int y2, int content);
void SPOT_apply_brushes();
void SPOT_get_mons(V20::Context &c, Table *list);
void SPOT_get_items(V20::Context &c, Table *list);
void SPOT_end();
}
