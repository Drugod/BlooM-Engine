// SPDX-License-Identifier: GPL-3.0-or-later
// Port of the geom.* direction helpers of Obsidian v20 scripts/util.lua
// (lines 988-1350). Copyright (C) 2006-2017 Andrew Apted and the Obsidian team.
// GPL-2.0-or-later, used under the GPLv3 option. Directions use the numeric
// keypad layout (1..9).
#pragma once

#include <array>
#include <cmath>
#include <stdexcept>
#include <string>
#include <utility>

namespace BloomProc::Obsidian::V20::Geom
{
// geom.ROTATE[k][dir]
inline int Rotate(int k, int dir)
{
	static constexpr int table[8][9] = {
		{ 1,2,3, 4,5,6, 7,8,9 }, { 4,1,2, 7,5,3, 8,9,6 }, { 7,4,1, 8,5,2, 9,6,3 }, { 8,7,4, 9,5,1, 6,3,2 },
		{ 9,8,7, 6,5,4, 3,2,1 }, { 6,9,8, 3,5,7, 2,1,4 }, { 3,6,9, 2,5,8, 1,4,7 }, { 2,3,6, 1,5,9, 4,7,8 },
	};
	if (k < 0 || k > 7 || dir < 1 || dir > 9) throw std::runtime_error("geom.ROTATE: bad index");
	return table[k][dir - 1];
}
inline int Right(int dir) { return Rotate(2, dir); }
inline int Left(int dir) { return Rotate(6, dir); }
inline int Right45(int dir) { return Rotate(1, dir); }
inline int Left45(int dir) { return Rotate(7, dir); }

constexpr std::array<int, 4> SIDES{ 2, 4, 6, 8 };
constexpr std::array<int, 4> CORNERS{ 1, 3, 7, 9 };
constexpr std::array<int, 8> ALL_DIRS{ 1, 2, 3, 4, 6, 7, 8, 9 };
inline int MirrorX(int dir) { static constexpr int t[9] = { 3,2,1, 6,5,4, 9,8,7 }; return t[dir - 1]; }
inline int MirrorY(int dir) { static constexpr int t[9] = { 7,8,9, 4,5,6, 1,2,3 }; return t[dir - 1]; }
inline int Transpose(int dir) { static constexpr int t[9] = { 1,4,7, 2,5,8, 3,6,9 }; return t[dir - 1]; }
inline int Trans37(int dir) { static constexpr int t[9] = { 9,6,7, 8,5,2, 3,4,1 }; return t[dir - 1]; }

// geom.delta
inline std::pair<int, int> Delta(int dir)
{
	switch (dir)
	{
	case 1: return { -1, -1 }; case 2: return { 0, -1 }; case 3: return { 1, -1 };
	case 4: return { -1, 0 };  case 5: return { 0, 0 };  case 6: return { 1, 0 };
	case 7: return { -1, 1 };  case 8: return { 0, 1 };  case 9: return { 1, 1 };
	}
	throw std::runtime_error("geom.delta: bad dir: " + std::to_string(dir));
}
// geom.nudge
inline std::pair<double, double> Nudge(double x, double y, int dir, double dist = 1)
{
	const auto [dx, dy] = Delta(dir);
	return { x + dx * dist, y + dy * dist };
}
inline bool IsHoriz(int dir) { return dir == 4 || dir == 6; }
inline bool IsVert(int dir) { return dir == 2 || dir == 8; }
inline bool IsCorner(int dir) { return dir == 1 || dir == 3 || dir == 7 || dir == 9; }
inline bool IsStraight(int dir) { return dir == 2 || dir == 4 || dir == 6 || dir == 8; }
template<class V> V VertSel(int dir, V v, V h) { return IsVert(dir) ? v : h; }
inline bool IsParallel(int a, int b) { return a == b || a + b == 10; }
inline bool IsPerpendic(int a, int b) { return Right(a) == b || Left(a) == b; }
inline std::pair<double, double> BoxMid(double x1, double y1, double x2, double y2)
{
	return { std::floor((x1 + x2) / 2), std::floor((y1 + y2) / 2) };
}
inline std::pair<double, double> GroupSize(double x1, double y1, double x2, double y2) { return { x2 - x1 + 1, y2 - y1 + 1 }; }
inline bool InsideBox(double x, double y, double bx1, double by1, double bx2, double by2)
{
	return bx1 <= x && x <= bx2 && by1 <= y && y <= by2;
}
inline double BoxDist(double ax1, double ay1, double ax2, double ay2, double bx1, double by1, double bx2, double by2)
{
	double x_dist = 0, y_dist = 0;
	if (bx1 > ax2) x_dist = bx1 - ax2; else if (ax1 > bx2) x_dist = ax1 - bx2;
	if (by1 > ay2) y_dist = by1 - ay2; else if (ay1 > by2) y_dist = ay1 - by2;
	return std::sqrt(x_dist * x_dist + y_dist * y_dist);
}
inline std::pair<double, double> LongDeep(double w, double h, int dir)
{
	if (dir == 2 || dir == 8) return { w, h };
	if (dir == 4 || dir == 6) return { h, w };
	throw std::runtime_error("geom.long_deep: bad dir: " + std::to_string(dir));
}
}
