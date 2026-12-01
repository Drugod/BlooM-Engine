// SPDX-License-Identifier: GPL-3.0-or-later
// Helpers the Obsidian v20 CSG code takes from lib_util, sys_macro and
// csg_quake (source_files/obsidian_main). Copyright (C) 2006-2017 Andrew
// Apted, 2018-2022 the OBSIDIAN Team. GPL-2.0-or-later, used under the GPLv3
// option.
#pragma once

#include <algorithm>
#include <iterator>
#include <cstddef>
#include <cctype>
#include <charconv>
#include <cmath>
#include <cstdint>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>

namespace BloomProc::Obsidian::V20::Csg
{
using byte = uint8_t;
using u8_t = uint8_t;
using u16_t = uint16_t;

#define CSG_ASSERT(cond) \
	do \
	{ \
		if (!(cond)) throw std::runtime_error("CSG assertion failed: " #cond); \
	} while (0)

// sys_macro.h: the result has the type of the first argument
template <typename A, typename B> constexpr A CSG_MIN(A a, B b) { return a < b ? a : static_cast<A>(b); }
template <typename A, typename B> constexpr A CSG_MAX(A a, B b) { return a > b ? a : static_cast<A>(b); }
template <typename T, typename L, typename U> constexpr T CLAMP(L low, T x, U high)
{
	if (x < low) return static_cast<T>(low);
	if (x > high) return static_cast<T>(high);
	return x;
}
constexpr double ANG_EPSILON = 1.0 / 1024.0;

// sys_macro.h
template <typename T> constexpr int I_ROUND(T x) { return int(x < 0 ? x - 0.5 : x + 0.5); }

// lib_util.cc
inline int StringCaseCmp(std::string_view a, std::string_view b)
{
	const bool equal = a.size() == b.size() &&
		std::equal(a.begin(), a.end(), b.begin(), [](char x, char y) { return std::tolower(x) == std::tolower(y); });
	return equal ? 0 : a < b ? -1 : 1;
}

inline int StringToInt(const std::string& value)
{
	int actual_number = 0;
	static_cast<void>(std::from_chars(value.data(), value.data() + value.size(), actual_number));
	return actual_number;
}

inline double StringToDouble(const std::string& value) { return std::stod(value); }

inline double PerpDist(double x, double y, double x1, double y1, double x2, double y2)
{
	x -= x1;
	y -= y1;
	x2 -= x1;
	y2 -= y1;
	const double len = std::sqrt(x2 * x2 + y2 * y2);
	CSG_ASSERT(len > 0);
	return (x * y2 - y * x2) / len;
}

inline double AlongDist(double x, double y, double x1, double y1, double x2, double y2)
{
	x -= x1;
	y -= y1;
	x2 -= x1;
	y2 -= y1;
	const double len = std::sqrt(x2 * x2 + y2 * y2);
	CSG_ASSERT(len > 0);
	return (x * x2 + y * y2) / len;
}

inline double ComputeDist(double sx, double sy, double ex, double ey) { return std::sqrt((ex - sx) * (ex - sx) + (ey - sy) * (ey - sy)); }
inline double ComputeDist(double sx, double sy, double sz, double ex, double ey, double ez)
{
	return std::sqrt((ex - sx) * (ex - sx) + (ey - sy) * (ey - sy) + (ez - sz) * (ez - sz));
}

inline double PointLineDist(double x, double y, double x1, double y1, double x2, double y2)
{
	x -= x1;
	y -= y1;
	x2 -= x1;
	y2 -= y1;
	const double len_squared = (x2 * x2 + y2 * y2);
	CSG_ASSERT(len_squared > 0);
	const double along_frac = (x * x2 + y * y2) / len_squared;
	if (along_frac <= 0) return std::sqrt(x * x + y * y);
	if (along_frac >= 1) return ComputeDist(x, y, x2, y2);
	return std::fabs(x * y2 - y * x2) / std::sqrt(len_squared);
}

inline void CalcIntersection(double nx1, double ny1, double nx2, double ny2, double px1, double py1, double px2, double py2, double* x, double* y)
{
	const double a = PerpDist(nx1, ny1, px1, py1, px2, py2);
	const double b = PerpDist(nx2, ny2, px1, py1, px2, py2);
	CSG_ASSERT(std::fabs(a - b) > 1e-6);
	const double along = a / (a - b);
	*x = nx1 + along * (nx2 - nx1);
	*y = ny1 + along * (ny2 - ny1);
}

inline std::pair<double, double> AlongCoord(const double along, const double px1, const double py1, const double px2, const double py2)
{
	const double len = ComputeDist(px1, py1, px2, py2);
	return { px1 + along * (px2 - px1) / len, py1 + along * (py2 - py1) / len };
}

inline bool VectorSameDir(const double dx1, const double dy1, const double dx2, const double dy2) { return dx1 * dx2 + dy1 * dy2 >= 0; }

inline double CalcAngle(double sx, double sy, double ex, double ey)
{
	ex -= sx;
	ey -= sy;
	if (std::fabs(ex) < 0.0001) return (ey > 0) ? 90.0 : 270.0;
	if (std::fabs(ey) < 0.0001) return (ex > 0) ? 0.0 : 180.0;
	double angle = std::atan2(ey, ex) * 180.0 / 3.14159265358979323846;
	if (angle < 0) angle += 360.0;
	return angle;
}

template <typename... Args> inline void DebugPrintf(Args&&...) {}
template <typename... Args> inline void LogPrintf(Args&&...) {}
template <typename... Args> inline void CSG_Print(Args&&...) {}
template <typename... Args> [[noreturn]] inline void CSG_FatalError(const char* message, Args&&...) { throw std::runtime_error(message); }
using s16_t = int16_t;
using u32_t = uint32_t;
using s32_t = int32_t;


// std::sort of libstdc++ (GCC 14, used to build the v20 reference): the same
// introsort, so elements that compare equal end in the same order as in v20.
namespace gnu_sort
{
constexpr std::ptrdiff_t S_threshold = 16;

template <typename It, typename Cmp> void move_median_to_first(It result, It a, It b, It c, Cmp& comp)
{
	if (comp(*a, *b))
	{
		if (comp(*b, *c)) std::iter_swap(result, b);
		else if (comp(*a, *c)) std::iter_swap(result, c);
		else std::iter_swap(result, a);
	}
	else if (comp(*a, *c)) std::iter_swap(result, a);
	else if (comp(*b, *c)) std::iter_swap(result, c);
	else std::iter_swap(result, b);
}

template <typename It, typename Cmp> It unguarded_partition(It first, It last, It pivot, Cmp& comp)
{
	while (true)
	{
		while (comp(*first, *pivot)) ++first;
		--last;
		while (comp(*pivot, *last)) --last;
		if (!(first < last)) return first;
		std::iter_swap(first, last);
		++first;
	}
}

template <typename It, typename Cmp> void push_heap(It first, std::ptrdiff_t holeIndex, std::ptrdiff_t topIndex, typename std::iterator_traits<It>::value_type value, Cmp& comp)
{
	std::ptrdiff_t parent = (holeIndex - 1) / 2;
	while (holeIndex > topIndex && comp(*(first + parent), value))
	{
		*(first + holeIndex) = std::move(*(first + parent));
		holeIndex = parent;
		parent = (holeIndex - 1) / 2;
	}
	*(first + holeIndex) = std::move(value);
}

template <typename It, typename Cmp> void adjust_heap(It first, std::ptrdiff_t holeIndex, std::ptrdiff_t len, typename std::iterator_traits<It>::value_type value, Cmp& comp)
{
	const std::ptrdiff_t topIndex = holeIndex;
	std::ptrdiff_t secondChild = holeIndex;
	while (secondChild < (len - 1) / 2)
	{
		secondChild = 2 * (secondChild + 1);
		if (comp(*(first + secondChild), *(first + (secondChild - 1)))) secondChild--;
		*(first + holeIndex) = std::move(*(first + secondChild));
		holeIndex = secondChild;
	}
	if ((len & 1) == 0 && secondChild == (len - 2) / 2)
	{
		secondChild = 2 * (secondChild + 1);
		*(first + holeIndex) = std::move(*(first + (secondChild - 1)));
		holeIndex = secondChild - 1;
	}
	push_heap(first, holeIndex, topIndex, std::move(value), comp);
}

template <typename It, typename Cmp> void heap_sort(It first, It last, Cmp& comp)
{
	const std::ptrdiff_t len = last - first;
	if (len >= 2)
	{
		std::ptrdiff_t parent = (len - 2) / 2;
		while (true)
		{
			auto value = std::move(*(first + parent));
			adjust_heap(first, parent, len, std::move(value), comp);
			if (parent == 0) break;
			parent--;
		}
	}
	while (last - first > 1)
	{
		--last;
		auto value = std::move(*last);
		*last = std::move(*first);
		adjust_heap(first, std::ptrdiff_t(0), last - first, std::move(value), comp);
	}
}

template <typename It, typename Cmp> void introsort_loop(It first, It last, std::ptrdiff_t depth_limit, Cmp& comp)
{
	while (last - first > S_threshold)
	{
		if (depth_limit == 0)
		{
			heap_sort(first, last, comp);
			return;
		}
		--depth_limit;
		It mid = first + (last - first) / 2;
		move_median_to_first(first, first + 1, mid, last - 1, comp);
		It cut = unguarded_partition(first + 1, last, first, comp);
		introsort_loop(cut, last, depth_limit, comp);
		last = cut;
	}
}

template <typename It, typename Cmp> void unguarded_linear_insert(It last, Cmp& comp)
{
	auto val = std::move(*last);
	It next = last;
	--next;
	while (comp(val, *next))
	{
		*last = std::move(*next);
		last = next;
		--next;
	}
	*last = std::move(val);
}

template <typename It, typename Cmp> void insertion_sort(It first, It last, Cmp& comp)
{
	if (first == last) return;
	for (It i = first + 1; i != last; ++i)
	{
		if (comp(*i, *first))
		{
			auto val = std::move(*i);
			std::move_backward(first, i, i + 1);
			*first = std::move(val);
		}
		else
			unguarded_linear_insert(i, comp);
	}
}

template <typename It, typename Cmp> void sort(It first, It last, Cmp comp)
{
	if (first == last) return;
	std::ptrdiff_t n = last - first, lg = 0;
	while (n > 1)
	{
		n >>= 1;
		++lg;
	}
	introsort_loop(first, last, lg * 2, comp);
	if (last - first > S_threshold)
	{
		insertion_sort(first, first + S_threshold, comp);
		for (It i = first + S_threshold; i != last; ++i) unguarded_linear_insert(i, comp);
	}
	else
		insertion_sort(first, last, comp);
}
}

// csg_quake.h
typedef enum
{
	MEDIUM_AIR = 0,
	MEDIUM_WATER,
	MEDIUM_SLIME,
	MEDIUM_LAVA,
	MEDIUM_SOLID,
} quake_medium_e;

class csg_brush_c;

class quake_plane_c
{
public:
	float x, y, z;
	float nx, ny, nz;

public:
	quake_plane_c() : x(0), y(0), z(0), nx(0), ny(0), nz(0) {}

	void SetPos(double ax, double ay, double az)
	{
		x = float(ax);
		y = float(ay);
		z = float(az);
	}
	double CalcDist() const { return (x * (double)nx) + (y * (double)ny) + (z * (double)nz); }
	void Flip()
	{
		nx = -nx;
		ny = -ny;
		nz = -nz;
	}
	void Normalize()
	{
		const double len = std::sqrt(nx * nx + ny * ny + nz * nz);
		if (len > 0.000001)
		{
			nx = float(nx / len);
			ny = float(ny / len);
			nz = float(nz / len);
		}
	}
	float PointDist(float ax, float ay, float az) const { return (ax - x) * nx + (ay - y) * ny + (az - z) * nz; }
	double CalcZ(double ax, double ay) const;
};
}
