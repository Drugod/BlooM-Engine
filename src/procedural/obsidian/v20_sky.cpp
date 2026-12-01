// SPDX-License-Identifier: GPL-3.0-or-later
// Port of Obsidian v20 (cdb1b64d) tx_forge.cc and the cloud, star and hill
// painters of tx_skies.cc, with the gui.fsky_* glue of dm_extra.cc.
//
// tx_forge.cc: "Fractal forgery generator for the PPM toolkit", designed and
// implemented in December 1989 by John Walker (http://www.fourmilab.ch/),
// released without conditions; ripped apart for OBLIGE by Andrew Apted,
// October 2008. tx_skies.cc / dm_extra.cc: Copyright (C) 2008-2017 Andrew
// Apted, 2018-2022 the Obsidian team, GPL-2.0-or-later, used under the GPLv3
// option. The algorithms and the order of the random draws are unchanged.
#include "v20_sky.h"

#include "v20_gfx.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <stdexcept>

namespace BloomProc::Obsidian::V20::Sky
{
namespace
{
constexpr double PI = 3.14159265358979323846;

void Check(bool ok, const char* what)
{
	if (!ok) throw std::runtime_error(std::string("sky: ") + what);
}

//------------------------------------------------------------------------
// tx_forge.cc
//------------------------------------------------------------------------

struct Forge
{
	V20Random& rng;
	std::vector<float> mesh_a;
	int meshsize = 0;
	double gauss_add = 0, gauss_mul = 0;

	float& Real(int x, int y) { return mesh_a[1 + ((x * meshsize) + y) * 2]; }
	float& Imag(int x, int y) { return mesh_a[2 + ((x * meshsize) + y) * 2]; }

	void create_mesh(int width)
	{
		meshsize = width;
		const int total_elem = (meshsize * meshsize + 1) * 2;
		mesh_a.assign(size_t(total_elem), 0.0f); // clear it to zeros
	}

	// FOURN -- Multi-dimensional fast Fourier transform (Numerical Recipes
	// in C, section 12.11), data indexed from one.
	static void fourn(float data[], int nn[], int ndim, int isign)
	{
		int i1, i2, i3;
		int i2rev, i3rev, ip1, ip2, ip3, ifp1, ifp2;
		int ibit, idim, k1, k2, n, nprev, nrem, ntot;
		float tempi, tempr;
		double theta, wi, wpi, wpr, wr, wtemp;

		ntot = 1;
		for (idim = 1; idim <= ndim; idim++) ntot *= nn[idim];
		nprev = 1;
		for (idim = ndim; idim >= 1; idim--)
		{
			n = nn[idim];
			nrem = ntot / (n * nprev);
			ip1 = nprev << 1;
			ip2 = ip1 * n;
			ip3 = ip2 * nrem;
			i2rev = 1;
			for (i2 = 1; i2 <= ip2; i2 += ip1)
			{
				if (i2 < i2rev)
				{
					for (i1 = i2; i1 <= i2 + ip1 - 2; i1 += 2)
					{
						for (i3 = i1; i3 <= ip3; i3 += ip2)
						{
							i3rev = i2rev + i3 - i2;
							tempr = data[i3];
							data[i3] = data[i3rev];
							data[i3rev] = tempr;
							tempr = data[i3 + 1];
							data[i3 + 1] = data[i3rev + 1];
							data[i3rev + 1] = tempr;
						}
					}
				}
				ibit = ip2 >> 1;
				while (ibit >= ip1 && i2rev > ibit)
				{
					i2rev -= ibit;
					ibit >>= 1;
				}
				i2rev += ibit;
			}
			ifp1 = ip1;
			while (ifp1 < ip2)
			{
				ifp2 = ifp1 << 1;
				theta = isign * (PI * 2) / (ifp2 / ip1);
				wtemp = std::sin(0.5 * theta);
				wpr = -2.0 * wtemp * wtemp;
				wpi = std::sin(theta);
				wr = 1.0;
				wi = 0.0;
				for (i3 = 1; i3 <= ifp1; i3 += ip1)
				{
					for (i1 = i3; i1 <= i3 + ip1 - 2; i1 += 2)
					{
						for (i2 = i1; i2 <= ip3; i2 += ifp2)
						{
							k1 = i2;
							k2 = k1 + ifp1;
							tempr = float(wr * data[k2] - wi * data[k2 + 1]);
							tempi = float(wr * data[k2 + 1] + wi * data[k2]);
							data[k2] = data[k1] - tempr;
							data[k2 + 1] = data[k1 + 1] - tempi;
							data[k1] += tempr;
							data[k1 + 1] += tempi;
						}
					}
					wr = (wtemp = wr) * wpr - wi * wpi + wr;
					wi = wi * wpr + wtemp * wpi + wi;
				}
				ifp1 = ifp2;
			}
			nprev *= n;
		}
	}

	// INITGAUSS -- Peitgen & Saupe, page 77
	static constexpr int NRAND = 4; // Gauss() sample count

	void init_gauss()
	{
		gauss_add = std::sqrt(3.0 * NRAND);
		gauss_mul = 2 * gauss_add / (NRAND * double(0xFFFF));
	}

	// GAUSS -- Peitgen & Saupe, page 77
	double rand_gauss()
	{
		double sum = 0.0;
		for (int i = 0; i < NRAND; i++) sum += double(rng.Unsigned() & 0xFFFF);
		return sum * gauss_mul - gauss_add;
	}

	double rand_phase() { return 2 * PI * rng.Unit(); }

	// SPECTRALSYNTH -- SpectralSynthesisFM2D, Peitgen & Saupe page 108
	void spectral_synth(int n, double h)
	{
		int i, j;

		for (i = 0; i <= n / 2; i++)
		{
			for (j = 0; j <= n / 2; j++)
			{
				const double phase = rand_phase();
				double rad;

				if (i == 0 && j == 0)
					rad = 0;
				else
					rad = std::pow(double(i * i + j * j), -(h + 1) / 2) * rand_gauss();

				const double rcos = rad * std::cos(phase);
				const double rsin = rad * std::sin(phase);

				const int i0 = (i == 0) ? 0 : n - i;
				const int j0 = (j == 0) ? 0 : n - j;

				Real(i, j) = float(rcos);
				Imag(i, j) = float(rsin);
				Real(i0, j0) = float(rcos);
				Imag(i0, j0) = float(-rsin);
			}
		}

		Imag(n / 2, 0) = 0;
		Imag(0, n / 2) = 0;
		Imag(n / 2, n / 2) = 0;

		for (i = 1; i <= n / 2 - 1; i++)
		{
			for (j = 1; j <= n / 2 - 1; j++)
			{
				const double phase = rand_phase();
				const double rad = std::pow(double(i * i + j * j), -(h + 1) / 2) * rand_gauss();

				const double rcos = rad * std::cos(phase);
				const double rsin = rad * std::sin(phase);

				Real(i, n - j) = float(rcos);
				Imag(i, n - j) = float(rsin);
				Real(n - i, j) = float(rcos);
				Imag(n - i, j) = float(-rsin);
			}
		}

		int nsize[3];
		nsize[0] = 0;
		nsize[1] = nsize[2] = n; // Dimension of frequency domain array

		fourn(mesh_a.data(), nsize, 2, -1); // Take inverse 2D Fourier transform
	}

	void copy_and_scale(float* buf)
	{
		// Compute extrema for autoscaling.
		double rmin = 1e30;
		double rmax = -1e30;

		for (int i = 0; i < meshsize; i++)
			for (int j = 0; j < meshsize; j++)
			{
				const double r = Real(i, j);
				rmin = std::min(rmin, r);
				rmax = std::max(rmax, r);
			}

		double range = (rmax - rmin);
		if (std::fabs(range) < 0.0001) range = 0.0001;

		for (int i = 0; i < meshsize; i++)
			for (int j = 0; j < meshsize; j++) *buf++ = float((Real(i, j) - rmin) / range);
	}

	void power_law_scale(float* buf, double powscale)
	{
		float* buf_end = buf + (meshsize * meshsize);
		for (; buf < buf_end; buf++) *buf = float(std::pow(*buf, powscale));
	}
};

}

// TX_SpectralSynth (the seed argument is unused in v20)
void SpectralSynth(V20Random& rng, float* buf, int width, double fracdim, double powscale)
{
	Check(width > 0 && (width & 1) == 0, "SpectralSynth width");
	Check(0 < fracdim && fracdim < 4.0, "SpectralSynth fracdim");
	Check(powscale > 0, "SpectralSynth powscale");

	// NOTE : width *must* be a power of two
	for (int test = width; test > 1; test >>= 1) Check(!(test & 1), "TX_SpectralSynth: width is not a power of two");

	Forge f{ rng };
	f.init_gauss();
	f.create_mesh(width);
	f.spectral_synth(width, 3.0 - fracdim);
	f.copy_and_scale(buf);
	if (std::fabs(powscale - 1.0) > 0.01) f.power_law_scale(buf, powscale);
}

namespace
{
const ColorMapping& Map(const State& s, int map_id)
{
	Check(map_id >= 1 && map_id <= MAX_COLOR_MAPS, "colmap value out of range");
	return s.color_mappings[size_t(map_id - 1)];
}
}

void SetColormap(State& s, int map_id, const std::vector<int>& colors)
{
	Check(map_id >= 1 && map_id <= MAX_COLOR_MAPS, "colmap value out of range");
	ColorMapping& map = s.color_mappings[size_t(map_id - 1)];
	map.size = 0;
	for (int i = 0; i < MAX_COLORS_PER_MAP && i < int(colors.size()); i++)
	{
		map.colors[size_t(i)] = uint8_t(colors[size_t(i)]);
		map.size = i + 1;
	}
}

void Create(State& s, int W, int H, int bg)
{
	s.sky_final_W = W;
	Check(W == 256, "fsky_create: bad width");
	Check(H >= 128 && H <= 256, "fsky_create: bad height");
	s.sky_W = W;
	s.sky_H = H;
	s.sky_pixels.assign(size_t(W * H), uint8_t(bg));
}

// tx_skies.cc SKY_AddClouds
void AddClouds(V20Random& rng, State& s, int map_id, double powscale, double thresh, double fracdim, double squish)
{
	Check(!s.sky_pixels.empty(), "fsky_add_clouds: no sky");
	const ColorMapping& map = Map(s, map_id);
	Check(powscale >= 0.01, "fsky_add_clouds: bad power value");
	Check(thresh <= 0.98, "fsky_add_clouds: bad thresh value");
	Check(!(fracdim > 2.99 || fracdim < 0.2), "fsky_add_clouds: bad fracdim value");
	Check(!(squish > 4.1 || squish < 0.24), "fsky_add_clouds: bad squish value");

	const int W = s.sky_W, H = s.sky_H;
	Check(W >= H && map.size > 0 && squish > 0 && powscale > 0, "SKY_AddClouds");

	std::vector<float> synth(size_t(W * W));
	SpectralSynth(rng, synth.data(), W, fracdim, powscale);

	for (int y = 0; y < H; y++)
	{
		const int sy = int(y * squish) & (W - 1); // yes 'W'
		const float* src = &synth[size_t(sy * W)];
		uint8_t* dest = &s.sky_pixels[size_t(y * W)];
		uint8_t* d_end = dest + W;

		while (dest < d_end)
		{
			float v = *src++;
			if (v < thresh)
			{
				dest++;
				continue;
			}
			v = float((v - thresh) / (1.0 - thresh));
			int idx = int(v * map.size);
			idx = std::clamp(idx, 0, map.size - 1);
			*dest++ = map.colors[size_t(idx)];
		}
	}
}

// tx_skies.cc SKY_AddStars
void AddStars(V20Random& rng, State& s, int map_id, double powscale, double thresh)
{
	Check(!s.sky_pixels.empty(), "fsky_add_stars: no sky");
	const ColorMapping& map = Map(s, map_id);
	Check(powscale >= 0.01, "fsky_add_stars: bad power value");
	Check(thresh <= 0.98, "fsky_add_stars: bad thresh value");
	Check(map.size >= 1 && thresh < 0.99, "SKY_AddStars");

	const int W = s.sky_W, H = s.sky_H;
	for (int y = 0; y < H; y++)
	{
		uint8_t* dest = &s.sky_pixels[size_t(y * W)];
		uint8_t* d_end = dest + W;

		while (dest < d_end)
		{
			double v = rng.Unit();
			v *= rng.Unit();
			v *= rng.Unit();

			v = std::pow(v, powscale);

			if (v < thresh)
			{
				dest++;
				continue;
			}

			v = (v - thresh) / (1.0 - thresh);
			int idx = int(v * map.size);
			idx = std::clamp(idx, 0, map.size - 1);
			*dest++ = map.colors[size_t(idx)];
		}
	}
}

// tx_skies.cc SKY_AddHills
void AddHills(V20Random& rng, State& s, int map_id, double min_h, double max_h, double powscale, double fracdim)
{
	Check(!s.sky_pixels.empty(), "fsky_add_hills: no sky");
	const ColorMapping& map = Map(s, map_id);
	Check(!(min_h >= max_h || max_h <= 0.0), "fsky_add_hills: bad height range");
	Check(powscale >= 0.01, "fsky_add_hills: bad power value");
	Check(!(fracdim > 2.99 || fracdim < 0.2), "fsky_add_hills: bad fracdim value");
	Check(map.size >= 2, "SKY_AddHills");

	const int W = s.sky_W, H = s.sky_H;
	uint8_t* pixels = s.sky_pixels.data();
	std::vector<float> height_map(size_t(W * W));

	SpectralSynth(rng, height_map.data(), W, fracdim, powscale);

	const bool use_slope_z = (rng.Unsigned() & 255) < 20;

	// convert range from 0.0 .. 1.0 to min_h . max_h
	int x, z;
	for (z = 0; z < W; z++)
		for (x = 0; x < W; x++)
		{
			float& f = height_map[size_t(z * W + x)];
			f = float(min_h + f * (max_h - min_h));
		}

	// modify heightmap so that all values at Z=0 are negative
	float z0_max_h = -99;
	for (x = 0; x < W; x++) z0_max_h = std::max(z0_max_h, height_map[size_t(x)]);

	if (z0_max_h > -0.05)
	{
		z0_max_h = float((z0_max_h + 0.10) * 1.1);
		for (z = 0; z < W; z++)
		{
			const float factor = (W - z) / float(W);
			const float sub_h = factor * factor * z0_max_h;
			for (x = 0; x < W; x++)
			{
				float& f = height_map[size_t(z * W + x)];
				f = f - sub_h;
			}
		}
	}

	// -- render each column --
	for (x = 0; x < W; x++)
	{
		// remember the highest span for this column
		int high_span = 0;

		int x2 = x + 1;
		if (x2 >= W) x2 = 0;

		for (int zz = 0; zz < W - 1; zz++)
		{
			const float f = height_map[size_t(zz * W + x)];
			int span = int(f * H);

			// hidden by previous spans?
			if (span <= high_span) continue;
			if (span >= H) span = H - 1;

			// determine slopes at current point
			const float slope_x = height_map[size_t(zz * W + x2)] - f;
			const float slope_z = height_map[size_t((zz + 1) * W + x)] - f;

			float ity = float(0.75 - (max_h - f));
			if (use_slope_z)
				ity += float(std::fabs(slope_z) * 60 - 0.25);
			else
				ity += slope_x * 50;

			int col_idx = int(ity * map.size);
			col_idx = std::clamp(col_idx, 0, map.size - 1);
			const uint8_t col = map.colors[size_t(col_idx)];

			for (int y = high_span; y < span; y++) pixels[size_t((H - 1 - y) * W + x)] = col;

			high_span = span;
		}
	}
}

std::vector<uint8_t> DoomPatch(const Patch& patch)
{
	Check(patch.width > 0 && patch.height > 0, "DoomPatch size");
	// fsky_write: CreatePatch(sky_final_W, sky_H, 0, 0, sky_pixels, sky_W, sky_H)
	return Gfx::CreatePatch(patch.width, patch.height, 0, 0, patch.pixels.data(), patch.width, patch.height);
}

void Write(State& s, const std::string& patch)
{
	Check(!s.sky_pixels.empty(), "fsky_write: no sky");
	Patch p;
	p.name = patch;
	p.width = s.sky_final_W;
	p.height = s.sky_H;
	p.pixels = s.sky_pixels; // sky_final_W == sky_W (fsky_create checks 256)
	s.patches.push_back(std::move(p));
}
}
