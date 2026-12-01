// SPDX-License-Identifier: GPL-3.0-or-later
// C++ port of Obsidian v20 GRID_CLASS (scripts/automata.lua). The grids stay
// Lua-shaped tables (grid[x][y], w, h, regions, flood) because they are part
// of the level state. Copyright (C) 2009-2017 Andrew Apted, 2018-2022
// MsrSgtShooterPerson and the Obsidian team. GPL-2.0-or-later, used under the
// GPLv3 option.
#pragma once

#include "v20_lua.h"

#include <optional>
#include <utility>

namespace BloomProc::Obsidian::V20::Grid
{
// table.array_2D (util.lua:635)
Table* Array2D(Context& c, double w, double h);
Table* New(Context& c, double w, double h);
Table* BlankCopy(Context& c, Table* grid);
Table* Copy(Context& c, Table* grid);
bool Valid(const Table* grid, double x, double y);
Value Cell(const Table* grid, double x, double y);
void SetCell(Table* grid, double x, double y, const Value& value);
void Fill(Table* grid, double cx1, double cy1, double cx2, double cy2, const Value& value);
void FloodFill(Context& c, Table* grid);
Table* CreateBlobs(Context& c, Table* grid, int step_x, int step_y);
void MergeTwoBlobs(Table* grid, const Value& id1, const Value& id2);
void MergeSmallBlobs(Context& c, Table* grid, double min_size);
void WalkifyBlobs(Table* grid, Table* walk_rects);
void MergeDiagonalBlobs(Table* grid, Table* diagonals);
void ExtentOfBlobs(Table* grid);
std::optional<std::pair<double, double>> RandomBlobCell(Context& c, Table* grid, const Value& id, bool req_four);
void NeighborsOfBlobs(Context& c, Table* grid);
void DumpBlobs(Table* grid);
void SetAll(Table* grid, const Value& value);
Table* Negate(Table* grid);
void SwapData(Table* grid, Table* other);
Table* GenerateCave(Context& c, Table* grid, double solid_prob);
Table* GenEmptyCave(Context& c, Table* grid);
void SolidifyPockets(Context& c, Table* grid, const Value& walk_id);
void RemoveDots(Table* grid);
void Shrink8(Context& c, Table* grid, bool keep_edges);
}
