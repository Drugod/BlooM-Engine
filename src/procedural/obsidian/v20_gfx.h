// SPDX-License-Identifier: GPL-3.0-or-later
// Generated graphics of Obsidian v20 (cdb1b64d): the picture and flat
// writers and the gui.wad_logo_gfx / gui.wad_name_gfx painters of
// source_files/obsidian_main/dm_extra.cc. Copyright (C) 2006-2017 Andrew
// Apted, 2018-2022 the Obsidian team. GPL-2.0-or-later, used under the GPLv3
// option.
#pragma once

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace BloomProc::Obsidian::V20::Sky
{
struct State;
}

namespace BloomProc::Obsidian::V20::Gfx
{
// A lump of the output WAD. section is 'P' (PP_START..PP_END) or 'F'
// (FF_START..F_END) for Doom::AddSectionLump, or 0 for a lump written in
// place with Doom::WriteLump.
struct Lump
{
	char section = 0;
	std::string name;
	std::vector<uint8_t> data;
};

// Doom::CreatePatch: a Doom picture of new_W x new_H from W x H palette
// pixels (row major; tiled when the picture is larger). trans_p >= 0 makes
// that palette index transparent.
std::vector<uint8_t> CreatePatch(int new_W, int new_H, int ofs_X, int ofs_Y, const uint8_t* pixels, int W, int H, int trans_p = -1);
// Doom::CreateFlat
std::vector<uint8_t> CreateFlat(int new_W, int new_H, const uint8_t* pixels, int W, int H);

// gui.wad_logo_gfx(lump, kind, image, W, H, colmap)
Lump LogoGfx(const Sky::State& s, const std::string& lump, const std::string& kind, const std::string& image, int W, int H, int map_id);
// gui.wad_name_gfx(patch, text, colmap)
Lump NameGfx(const Sky::State& s, const std::string& patch, const std::string& text, int map_id);

// lib_tga.h colors: MAKE_RGBA(r, g, b, a) = r << 24 | g << 16 | b << 8 | a
using rgb_color_t = uint32_t;
constexpr rgb_color_t MakeRGBA(uint32_t r, uint32_t g, uint32_t b, uint32_t a) { return (r << 24) | (g << 16) | (b << 8) | a; }

// lib_tga.cc tga_image_c / TGA_LoadImage
struct TgaImage
{
	int width = 0, height = 0;
	std::vector<rgb_color_t> pixels;
};
// nullptr when the file cannot be read; throws on a malformed file
std::shared_ptr<TgaImage> LoadTga(const std::string& path);

// The title picture painter of dm_extra.cc (gui.title_*): an RGB canvas at
// three times the final resolution, converted to the palette on write.
class TitleCanvas
{
public:
	// root: directory that the image paths (data/bg/...) are relative to
	explicit TitleCanvas(std::string root) : root(std::move(root)) {}

	// gui.title_create(W, H, bg) / gui.title_free()
	void Create(int W, int H, rgb_color_t bg);
	void Free();
	bool Active() const { return !pix.empty(); }
	int Width() const { return W; }
	int Height() const { return H; }
	// gui.title_set_palette: 256 colors
	void SetPalette(const std::vector<rgb_color_t>& colors);
	// gui.title_prop(name, value)
	void Reset();
	void SetColor(int index, rgb_color_t color); // color1 .. color4 (0..3)
	void SetBoxW(int v) { box_w = v; }
	void SetBoxH(int v) { box_h = v; }
	void SetGradY1(int v) { grad_y1 = v; }
	void SetGradY2(int v) { grad_y2 = v; }
	void SetPenType(const std::string& what);
	void SetRenderMode(const std::string& what);
	void SetTexture(const std::string& filename); // throws when missing
	// gui.title_draw_rect / title_draw_disc / title_draw_line (title pixels)
	void DrawRect(int x, int y, int w, int h);
	void DrawDisc(int x, int y, int w, int h);
	void DrawLine(int x1, int y1, int x2, int y2);
	// gui.title_load_image(x, y, filename): throws when missing
	void LoadImage(int x, int y, const std::string& filename);
	// gui.title_draw_clouds after TX_SpectralSynth filled synth (size x size)
	void DrawClouds(const std::vector<float>& synth, int size, rgb_color_t hue1, rgb_color_t hue2, rgb_color_t hue3, double thresh);
	// gui.title_write(lumpname [, format]): "tga", "raw" or a Doom patch
	Lump Write(const std::string& lumpname, const std::string& format) const;

private:
	enum RenderMode
	{
		REND_Solid = 0,
		REND_Additive,
		REND_Subtract,
		REND_Multiply,
		REND_Textured,
		REND_Gradient,
		REND_Gradient3,
		REND_Random
	};
	enum PenType
	{
		PEN_Circle = 0,
		PEN_Box,
		PEN_Slash,
		PEN_Slash2
	};

	bool CacheImage(const std::string& filename);
	rgb_color_t AveragePixel(int x, int y) const;
	std::vector<uint8_t> Convert() const;
	rgb_color_t CalcGradient(float along) const;
	rgb_color_t CalcPixel(int x, int y) const;
	void TDraw_Box(int x, int y, int w, int h);
	void TDraw_Slash(int x, int y, int w, int dir);
	void TDraw_Circle(int x, int y, int w, int h);
	void TDraw_LinePart(int x, int y);
	int CalcOutcode(int x, int y) const;
	void TDraw_Line(int x1, int y1, int x2, int y2);
	void TDraw_Image(int x, int y, const TgaImage& img);

	std::string root;
	int W = 0, H = 0, W3 = 0, H3 = 0;
	std::vector<rgb_color_t> pix;
	rgb_color_t palette[256] = {};
	// the drawing context
	PenType pen_type = PEN_Circle;
	RenderMode render_mode = REND_Solid;
	rgb_color_t color[4] = {};
	int box_w = 1, box_h = 1;
	int grad_y1 = 0, grad_y2 = 0;
	// simple cache for image loading
	std::shared_ptr<TgaImage> last_tga;
	std::string last_filename;
};
}
