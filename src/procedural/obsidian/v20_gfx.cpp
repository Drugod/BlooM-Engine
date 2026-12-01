// SPDX-License-Identifier: GPL-3.0-or-later
// Port of the graphics writers of Obsidian v20 (cdb1b64d)
// source_files/obsidian_main/dm_extra.cc. Copyright (C) 2006-2017 Andrew
// Apted, 2018-2022 the Obsidian team. GPL-2.0-or-later, used under the GPLv3
// option.
#include "v20_gfx.h"

#include "v20_sky.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstring>
#include <fstream>
#include <iterator>
#include <stdexcept>

namespace BloomProc::Obsidian::V20::Gfx
{
namespace
{
using byte = uint8_t;

struct logo_image_t
{
	const char* name;
	int width;
	int height;
	const byte* data;
};

#include "v20_images.inc"

void Check(bool ok, const char* what)
{
	if (!ok) throw std::runtime_error(what);
}

constexpr int MAX_POST_LEN = 200;

void Append(std::vector<uint8_t>& lump, const byte* data, size_t len) { lump.insert(lump.end(), data, data + len); }

// AddPost / EndOfPost: CUR_PIXEL(py) reads column `pixels` (already
// advanced to the column) with the height wrapped
void AddPost(std::vector<uint8_t>& lump, int y, int len, const byte* pixels, int W, int H)
{
	if (len <= 0) return;
	auto CUR_PIXEL = [&](int py) { return pixels[size_t((py % H) * W)]; };

	byte buffer[512];
	byte* dest = buffer;

	*dest++ = byte(y);   // Y-OFFSET
	*dest++ = byte(len); // # PIXELS

	*dest++ = CUR_PIXEL(y); // TOP-PADDING

	for (; len > 0; len--, y++) *dest++ = CUR_PIXEL(y);

	*dest++ = CUR_PIXEL(y - 1); // BOTTOM-PADDING

	Append(lump, buffer, size_t(dest - buffer));
}

void EndOfPost(std::vector<uint8_t>& lump) { lump.push_back(255); }

// Flat_Realign
std::vector<byte> Flat_Realign(const byte* pixels, int W, int H, int dx = 32, int dy = 32)
{
	std::vector<byte> new_pix(size_t(W * H));
	for (int y = 0; y < H; y++)
		for (int x = 0; x < W; x++)
		{
			const int nx = (x + dx + W) % W;
			const int ny = (y + dy + H) % H;
			new_pix[size_t(ny * W + nx)] = pixels[y * W + x];
		}
	return new_pix;
}

const logo_image_t* FindLogo(const std::string& image)
{
	auto same = [&](const char* name) {
		if (image.size() != std::strlen(name)) return false;
		for (size_t i = 0; i < image.size(); ++i)
			if (std::toupper(static_cast<unsigned char>(image[i])) != std::toupper(static_cast<unsigned char>(name[i]))) return false;
		return true;
	};
	// find the requested image (TODO: look in a table)
	if (same(logo_BOLT.name)) return &logo_BOLT;
	if (same(logo_PILL.name)) return &logo_PILL;
	if (same(logo_CARVE.name)) return &logo_CARVE;
	if (same(logo_RELIEF.name)) return &logo_RELIEF;
	return nullptr;
}

int FontIndexForChar(char ch)
{
	ch = char(std::toupper(static_cast<unsigned char>(ch)));

	if (ch == ' ') return 0;
	if ('A' <= ch && ch <= 'Z') return 12 + (ch - 'A');
	if ('0' <= ch && ch <= '9') return 1 + (ch - '0');

	switch (ch)
	{
	case ':':
	case ';':
	case '=':
		return 11;
	case '-':
	case '_':
		return 38;
	case '.':
	case ',':
		return 39;
	case '!':
		return 40;
	case '?':
		return 41;
	case '\'':
	case '`':
	case '"':
		return 42;
	case '&':
		return 43;
	case '\\':
	case '/':
		return 44;
	// does not exist
	default:
		return -1;
	}
}

void BlastFontChar(int index, int x, int y, byte* pixels, int W, int H, const logo_image_t* font, int fw, int fh, const Sky::ColorMapping* map, int thresh)
{
	Check(0 <= index && index < 44, "BlastFontChar: bad index");

	const int fx = fw * (index % 11);
	const int fy = fh * (index / 11);

	Check(0 <= fx && fx + fw <= font->width, "BlastFontChar: bad font x");
	Check(0 <= fy && fy + fh <= font->height, "BlastFontChar: bad font y");
	Check(0 <= x && x + fw <= W, "BlastFontChar: bad x");
	Check(0 <= y && y + fh <= H, "BlastFontChar: bad y");

	for (int dy = 0; dy < fh; dy++)
		for (int dx = 0; dx < fw; dx++)
		{
			byte pix = font->data[(fy + dy) * font->width + (fx + dx)];
			if (pix < thresh) continue;

			// map pixel
			pix = map->colors[size_t(map->size * (pix - thresh) / (256 - thresh))];

			pixels[(y + dy) * W + (x + dx)] = pix;
		}
}
}

std::vector<uint8_t> CreatePatch(int new_W, int new_H, int ofs_X, int ofs_Y, const uint8_t* pixels, int W, int H, int trans_p)
{
	Check(W <= new_W && W > 0 && H > 0, "CreatePatch: bad size");
	std::vector<uint8_t> lump;

	std::vector<uint32_t> offsets(static_cast<size_t>(new_W));
	const uint32_t beginning = uint32_t(8 + new_W * 4); // sizeof(raw_patch_header_t)

	auto CUR_PIXEL = [&](int py) { return pixels[size_t((py % H) * W)]; };

	for (int x = 0; x < W; x++, pixels++)
	{
		offsets[size_t(x)] = beginning + uint32_t(lump.size());

		for (int y = 0; y < new_H;)
		{
			if (trans_p >= 0 && CUR_PIXEL(y) == trans_p)
			{
				y++;
				continue;
			}

			int len = 1;

			while ((y + len) < new_H && len < MAX_POST_LEN && !(trans_p >= 0 && CUR_PIXEL(y + len) == trans_p)) len++;

			if (y <= 252) AddPost(lump, y, len, pixels, W, H);

			y = y + len;
		}

		EndOfPost(lump);
	}

	for (int x = W; x < new_W; x++) offsets[size_t(x)] = offsets[size_t(x % W)];

	std::vector<uint8_t> out;
	out.reserve(8 + offsets.size() * 4 + lump.size());
	auto put16 = [&](int v) {
		out.push_back(uint8_t(v));
		out.push_back(uint8_t(v >> 8));
	};
	put16(new_W);
	put16(new_H);
	put16(ofs_X);
	put16(ofs_Y);
	for (const uint32_t o : offsets)
		for (int k = 0; k < 4; ++k) out.push_back(uint8_t(o >> (8 * k)));
	out.insert(out.end(), lump.begin(), lump.end());
	return out;
}

std::vector<uint8_t> CreateFlat(int new_W, int new_H, const uint8_t* pixels, int W, int H)
{
	std::vector<uint8_t> lump;

	// create a skewed but working flat when original is 128x32
	if (W != new_W && W == new_W * 2 && H * 2 == new_H)
	{
		for (int y = 0; y < new_H; y++)
			for (int x = 0; x < new_W; x++)
			{
				const int oy = (y + x / 2) % new_H;
				const int ox = x + ((oy >= H) ? W / 2 : 0);

				lump.push_back(pixels[(oy % H) * W + (ox % W)]);
			}
		return lump;
	}

	for (int y = 0; y < new_H; y++)
		for (int x = 0; x < new_W; x += W)
		{
			const int span = std::min(W, new_W - x);
			Check(span > 0, "CreateFlat: bad span");
			Append(lump, &pixels[(y % H) * W + (x % W)], size_t(span));
		}

	return lump;
}

Lump LogoGfx(const Sky::State& s, const std::string& patch, const std::string& kind, const std::string& image, int new_W, int new_H, int map_id)
{
	bool is_flat = false;
	bool realign = false;

	if (kind.find('p') != std::string::npos)
		is_flat = false;
	else if (kind.find('f') != std::string::npos)
		is_flat = true;
	else
		throw std::runtime_error("wad_logo_gfx: unknown kind");

	if (kind.find('m') != std::string::npos) realign = true;

	Check(new_W >= 1, "wad_logo_gfx: bad width");
	Check(new_H >= 1, "wad_logo_gfx: bad height");
	Check(map_id >= 1 && map_id <= Sky::MAX_COLOR_MAPS, "wad_logo_gfx: colmap value out of range");

	const logo_image_t* logo = FindLogo(image);
	Check(logo != nullptr, "wad_logo_gfx: unknown image name");

	// colorize logo
	const Sky::ColorMapping& map = s.color_mappings[size_t(map_id - 1)];
	Check(map.size >= 2, "wad_logo_gfx: colormap too small");

	std::vector<byte> pixels(size_t(logo->width * logo->height));
	const byte* src = logo->data;
	for (byte& dest : pixels)
	{
		const int idx = ((*src++) * map.size) >> 8;
		dest = map.colors[size_t(idx)];
	}

	if (realign) pixels = Flat_Realign(pixels.data(), logo->width, logo->height);

	// splosh it into the wad
	Lump out;
	out.name = patch;
	if (is_flat)
	{
		out.section = 'F';
		out.data = CreateFlat(new_W, new_H, pixels.data(), logo->width, logo->height);
	}
	else
	{
		out.section = 'P';
		out.data = CreatePatch(new_W, new_H, 0, 0, pixels.data(), logo->width, logo->height);
	}
	return out;
}

Lump NameGfx(const Sky::State& s, const std::string& patch, const std::string& text, int map_id)
{
	Check(map_id >= 1 && map_id <= Sky::MAX_COLOR_MAPS, "wad_name_gfx: colmap value out of range");
	const logo_image_t* font = &font_CWILV;
	const Sky::ColorMapping* map = &s.color_mappings[size_t(map_id - 1)];

	// TODO: adjustable threshhold
	const int thresh = 16;

	const int font_w = font->width / 11;
	const int font_h = font->height / 4;

	int buffer[64];
	int length = 0;

	// Convert string to font indexes (0 = space, 1+ = index)
	for (size_t i = 0; i < text.size() && length < 60; ++i)
	{
		const int idx = FontIndexForChar(text[i]);
		if (idx >= 0) buffer[length++] = idx;
	}

	if (length == 0)
	{
		buffer[length++] = 41;
		buffer[length++] = 41;
	}

	const int W = font_w * length;
	const int H = font_h;

	std::vector<byte> pixels(size_t(W * H), 255);

	for (int p = 0; p < length; p++)
	{
		if (buffer[p] <= 0) continue;
		BlastFontChar(buffer[p] - 1, p * font_w, 0, pixels.data(), W, H, font, font_w, font_h, map, thresh);
	}

	Lump out;
	out.name = patch;
	out.data = CreatePatch(W, H, 0, 0, pixels.data(), W, H, 255);
	return out;
}

//------------------------------------------------------------------------
//  lib_tga.cc (based on the TGA loading code from Quake 2)
//------------------------------------------------------------------------

std::shared_ptr<TgaImage> LoadTga(const std::string& path)
{
	std::ifstream in(path, std::ios::binary);
	if (!in) return nullptr;
	const std::vector<uint8_t> buffer((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
	size_t at = 0;
	auto next = [&]() -> uint8_t {
		Check(at < buffer.size(), "Bad tga file: truncated");
		return buffer[at++];
	};
	auto next16 = [&]() {
		const int lo = next();
		const int hi = next();
		return lo | (hi << 8);
	};

	enum
	{
		TGA_INDEXED = 1,
		TGA_INDEXED_RLE = 9,
		TGA_RGB = 2,
		TGA_RGB_RLE = 10,
	};

	// decode the TGA header
	const int id_length = next();
	const int colormap_type = next();
	const int image_type = next();
	const int colormap_start = next16();
	const int colormap_length = next16();
	const int colormap_bits = next();
	next16(); // x_origin
	next16(); // y_origin
	const int width = next16();
	const int height = next16();
	const int pixel_bits = next();
	next(); // attributes

	at += size_t(id_length); // skip TARGA image comment

	if (image_type != TGA_INDEXED && image_type != TGA_INDEXED_RLE && image_type != TGA_RGB && image_type != TGA_RGB_RLE)
		throw std::runtime_error("Bad tga file: type is not supported");
	if (width == 0 || height == 0) throw std::runtime_error("Bad tga file: width or height is zero");

	auto img = std::make_shared<TgaImage>();
	img->width = width;
	img->height = height;
	img->pixels.assign(size_t(width) * size_t(height), 0);

	// decode the palette, if any
	rgb_color_t palette[256];

	if (image_type == TGA_INDEXED || image_type == TGA_INDEXED_RLE)
	{
		Check(colormap_type == 1, "Bad tga file: colormap type != 1");
		Check(colormap_length <= 256, "Bad tga file: too many colors (over 256)");
		Check(pixel_bits == 8 && colormap_bits >= 24, "Bad tga file: unsupported colormap size");

		std::memset(palette, 255, sizeof(palette));

		const int cm_start = colormap_start;
		const int cm_end = cm_start + colormap_length;
		Check(cm_end <= 256, "Bad tga file: colormap range");

		for (int n = cm_start; n < cm_end; n++)
		{
			const uint8_t b = next();
			const uint8_t g = next();
			const uint8_t r = next();
			uint8_t a = 255;
			if (colormap_bits == 32) a = next();
			palette[n] = MakeRGBA(r, g, b, a);
		}
	}

	// decode the pixel stream
	rgb_color_t* dest = img->pixels.data();
	rgb_color_t* p;

	if (image_type == TGA_RGB) // Uncompressed, RGB images
	{
		Check(pixel_bits == 24 || pixel_bits == 32, "Bad tga file: only 24 or 32 bit images supported");
		for (int y = height - 1; y >= 0; y--)
		{
			p = dest + y * width;
			for (int x = 0; x < width; x++)
			{
				const uint8_t b = next();
				const uint8_t g = next();
				const uint8_t r = next();
				uint8_t a = 255;
				if (pixel_bits == 32) a = next();
				*p++ = MakeRGBA(r, g, b, a);
			}
		}
	}
	else if (image_type == TGA_RGB_RLE) // Runlength encoded RGB images
	{
		Check(pixel_bits == 24 || pixel_bits == 32, "Bad tga file: only 24 or 32 bit images supported");
		uint8_t r = 0, g = 0, b = 0, a = 0;
		for (int y = height - 1; y >= 0; y--)
		{
			p = dest + y * width;
			for (int x = 0; x < width;)
			{
				const uint8_t packet_header = next();
				const int packet_size = 1 + (packet_header & 0x7f);

				if (packet_header & 0x80) // run-length packet
				{
					b = next();
					g = next();
					r = next();
					a = 255;
					if (pixel_bits == 32) a = next();

					for (int j = 0; j < packet_size; j++)
					{
						*p++ = MakeRGBA(r, g, b, a);
						x++;
						if (x == width) // run spans across edge
						{
							x = 0;
							if (y > 0)
								y--;
							else
								goto breakOut;
							p = dest + y * width;
						}
					}
				}
				else // not a run-length packet
				{
					for (int j = 0; j < packet_size; j++)
					{
						b = next();
						g = next();
						r = next();
						a = 255;
						if (pixel_bits == 32) a = next();
						*p++ = MakeRGBA(r, g, b, a);
						x++;
						if (x == width) // pixel packet run spans across edge
						{
							x = 0;
							if (y > 0)
								y--;
							else
								goto breakOut;
							p = dest + y * width;
						}
					}
				}
			}
		breakOut:;
		}
	}
	else if (image_type == TGA_INDEXED) // Uncompressed, colormapped images
	{
		for (int y = height - 1; y >= 0; y--)
		{
			p = dest + y * width;
			for (int x = 0; x < width; x++) *p++ = palette[next()];
		}
	}
	else if (image_type == TGA_INDEXED_RLE) // Runlength encoded colormapped image
	{
		for (int y = height - 1; y >= 0; y--)
		{
			p = dest + y * width;
			for (int x = 0; x < width;)
			{
				const uint8_t packet_header = next();
				const int packet_size = 1 + (packet_header & 0x7f);

				if (packet_header & 0x80) // run-length packet
				{
					const rgb_color_t col = palette[next()];
					for (int j = 0; j < packet_size; j++)
					{
						*p++ = col;
						x++;
						if (x == width) // run spans across edge
						{
							x = 0;
							if (y > 0)
								y--;
							else
								goto breakOut2;
							p = dest + y * width;
						}
					}
				}
				else // not a run-length packet
				{
					for (int j = 0; j < packet_size; j++)
					{
						*p++ = palette[next()];
						x++;
						if (x == width) // pixel packet run spans across edge
						{
							x = 0;
							if (y > 0)
								y--;
							else
								goto breakOut2;
							p = dest + y * width;
						}
					}
				}
			}
		breakOut2:;
		}
	}

	return img;
}

//------------------------------------------------------------------------
//  TITLE DRAWING (dm_extra.cc)
//------------------------------------------------------------------------

namespace
{
constexpr uint32_t RGB_RED(rgb_color_t col) { return (col >> 24) & 255; }
constexpr uint32_t RGB_GREEN(rgb_color_t col) { return (col >> 16) & 255; }
constexpr uint32_t RGB_BLUE(rgb_color_t col) { return (col >> 8) & 255; }
constexpr uint32_t RGB_ALPHA(rgb_color_t col) { return col & 255; }

// lib_util.cc
uint32_t IntHash(uint32_t key)
{
	key += ~(key << 15);
	key ^= (key >> 10);
	key += (key << 3);
	key ^= (key >> 6);
	key += ~(key << 11);
	key ^= (key >> 16);
	return key;
}

// sys_macro.h CLAMP(low, x, high), with the type of x
template <typename T, typename L, typename U>
constexpr T CLAMP(L low, T x, U high)
{
	if (x < low) return static_cast<T>(low);
	if (x > high) return static_cast<T>(high);
	return x;
}

uint8_t PaletteLookup(rgb_color_t col, const rgb_color_t* palette)
{
	const int r = int(RGB_RED(col));
	const int g = int(RGB_GREEN(col));
	const int b = int(RGB_BLUE(col));

	int best = 0;
	int best_dist = (1 << 30);

	// ignore the very last color
	for (int c = 0; c < 255; c++)
	{
		const int dr = r - int(RGB_RED(palette[c]));
		const int dg = g - int(RGB_GREEN(palette[c]));
		const int db = b - int(RGB_BLUE(palette[c]));

		const int dist = dr * dr + dg * dg + db * db;

		if (dist < best_dist)
		{
			best = c;
			best_dist = dist;
		}
	}
	return uint8_t(best);
}

rgb_color_t CalcAlphaBlend(rgb_color_t C1, rgb_color_t C2, int alpha)
{
	if (alpha == 255) return C2;
	if (alpha == 0) return C1;

	int r = int(RGB_RED(C1)) * (256 - alpha) + int(RGB_RED(C2)) * alpha;
	int g = int(RGB_GREEN(C1)) * (256 - alpha) + int(RGB_GREEN(C2)) * alpha;
	int b = int(RGB_BLUE(C1)) * (256 - alpha) + int(RGB_BLUE(C2)) * alpha;

	r >>= 8;
	g >>= 8;
	b >>= 8;

	return MakeRGBA(uint32_t(r), uint32_t(g), uint32_t(b), 255);
}

rgb_color_t CalcAdditive(rgb_color_t C1, rgb_color_t C2)
{
	const int r = std::min(int(RGB_RED(C1) + RGB_RED(C2)), 255);
	const int g = std::min(int(RGB_GREEN(C1) + RGB_GREEN(C2)), 255);
	const int b = std::min(int(RGB_BLUE(C1) + RGB_BLUE(C2)), 255);
	return MakeRGBA(uint32_t(r), uint32_t(g), uint32_t(b), 255);
}

rgb_color_t CalcSubtract(rgb_color_t C1, rgb_color_t C2)
{
	const int r = std::max(int(RGB_RED(C1)) - int(RGB_RED(C2)), 0);
	const int g = std::max(int(RGB_GREEN(C1)) - int(RGB_GREEN(C2)), 0);
	const int b = std::max(int(RGB_BLUE(C1)) - int(RGB_BLUE(C2)), 0);
	return MakeRGBA(uint32_t(r), uint32_t(g), uint32_t(b), 255);
}

rgb_color_t CalcMultiply(rgb_color_t C1, rgb_color_t C2)
{
	const int r = int(RGB_RED(C1) * (RGB_RED(C2) + 1)) >> 8;
	const int g = int(RGB_GREEN(C1) * (RGB_GREEN(C2) + 1)) >> 8;
	const int b = int(RGB_BLUE(C1) * (RGB_BLUE(C2) + 1)) >> 8;
	return MakeRGBA(uint32_t(r), uint32_t(g), uint32_t(b), 255);
}
}

void TitleCanvas::Create(int width, int height, rgb_color_t bg)
{
	Check(width >= 16 && width <= 1024, "title_create: bad width");
	Check(height >= 16 && height <= 256, "title_create: bad height");
	W = width;
	H = height;
	W3 = W * 3;
	H3 = H * 3;
	pix.assign(size_t(W) * size_t(H) * 9, bg);
	Reset();
}

void TitleCanvas::Free()
{
	pix.clear();
	last_tga.reset();
	last_filename.clear();
}

void TitleCanvas::SetPalette(const std::vector<rgb_color_t>& colors)
{
	Check(colors.size() >= 256, "bad palette");
	for (int c = 0; c < 256; c++) palette[c] = colors[size_t(c)];
}

void TitleCanvas::Reset()
{
	pen_type = PEN_Circle;
	render_mode = REND_Solid;
	for (auto& c : color) c = MakeRGBA(0, 0, 0, 255);
	box_w = 1;
	box_h = 1;
}

void TitleCanvas::SetColor(int index, rgb_color_t c)
{
	Check(index >= 0 && index < 4, "title_prop: bad color index");
	color[index] = c;
}

void TitleCanvas::SetPenType(const std::string& what)
{
	if (what == "circle")
		pen_type = PEN_Circle;
	else if (what == "box")
		pen_type = PEN_Box;
	else if (what == "slash")
		pen_type = PEN_Slash;
	else if (what == "slash2")
		pen_type = PEN_Slash2;
}

void TitleCanvas::SetRenderMode(const std::string& what)
{
	// Note: REND_Textured is handled differently
	if (what == "solid")
		render_mode = REND_Solid;
	else if (what == "additive")
		render_mode = REND_Additive;
	else if (what == "subtract")
		render_mode = REND_Subtract;
	else if (what == "multiply")
		render_mode = REND_Multiply;
	else if (what == "gradient")
		render_mode = REND_Gradient;
	else if (what == "gradient3")
		render_mode = REND_Gradient3;
	else if (what == "random")
		render_mode = REND_Random;
}

bool TitleCanvas::CacheImage(const std::string& filename)
{
	// keep the last image cached in memory
	if (last_filename != filename)
	{
		if (last_tga)
		{
			last_tga.reset();
			last_filename.clear();
		}
		last_tga = LoadTga(root.empty() ? filename : root + "/" + filename);
		if (!last_tga) return false;
		last_filename = filename;
	}
	return true;
}

void TitleCanvas::SetTexture(const std::string& filename)
{
	if (!CacheImage(filename)) throw std::runtime_error("title_prop: no such image: " + filename);
	render_mode = REND_Textured;
}

rgb_color_t TitleCanvas::AveragePixel(int x, int y) const
{
	x *= 3;
	y *= 3;

	// compute average
	int r = 0, g = 0, b = 0;
	for (int ky = 0; ky < 3; ky++)
		for (int kx = 0; kx < 3; kx++)
		{
			const rgb_color_t c = pix[size_t((y + ky) * W3 + (x + kx))];
			r += int(RGB_RED(c));
			g += int(RGB_GREEN(c));
			b += int(RGB_BLUE(c));
		}

	r = r / 9;
	g = g / 9;
	b = b / 9;

	return MakeRGBA(uint32_t(r), uint32_t(g), uint32_t(b), 255);
}

std::vector<uint8_t> TitleCanvas::Convert() const
{
	// convert image to the palette  [ this is very slow! ]
	std::vector<uint8_t> conv(size_t(W) * size_t(H));
	for (int y = 0; y < H; y++)
		for (int x = 0; x < W; x++) conv[size_t(y * W + x)] = PaletteLookup(AveragePixel(x, y), palette);
	return conv;
}

Lump TitleCanvas::Write(const std::string& lumpname, const std::string& format) const
{
	Check(Active(), "title_write: no title");
	auto same = [&](const char* text) {
		if (format.size() != std::strlen(text)) return false;
		for (size_t i = 0; i < format.size(); ++i)
			if (std::tolower(static_cast<unsigned char>(format[i])) != text[i]) return false;
		return true;
	};
	Lump out;
	out.name = lumpname;
	if (same("tga"))
	{
		auto& lump = out.data;
		lump = { 0, 0, 2, 0, 0, 0, 0, 0, 0, 0, 0, 0 };
		lump.push_back(uint8_t(W & 255)); // width
		lump.push_back(uint8_t(W >> 8));
		lump.push_back(uint8_t(H & 255)); // height
		lump.push_back(uint8_t(H >> 8));
		lump.push_back(24); // pixel_bits
		lump.push_back(0);	// attributes
		for (int y = H - 1; y >= 0; y--)
			for (int x = 0; x < W; x++)
			{
				const rgb_color_t col = AveragePixel(x, y);
				lump.push_back(uint8_t(RGB_BLUE(col)));
				lump.push_back(uint8_t(RGB_GREEN(col)));
				lump.push_back(uint8_t(RGB_RED(col)));
			}
	}
	else if (same("raw"))
		out.data = Convert();
	else
	{
		const auto conv = Convert();
		out.data = CreatePatch(W, H, 0, 0, conv.data(), W, H);
	}
	return out;
}

rgb_color_t TitleCanvas::CalcGradient(float along) const
{
	if (along < 0) along = 0;
	if (along > 1) along = 1;

	rgb_color_t col1 = color[0];
	rgb_color_t col2 = color[1];

	if (render_mode == REND_Gradient3)
	{
		along = float(along * 2.0);
		if (along > 1)
		{
			along = along - 1;
			col1 = col2;
			col2 = color[2];
		}
	}
	else
	{
		// this assumes top color is brigher than bottom color
		along = float(std::pow(double(along), 0.75));
	}

	const int r = int(float(RGB_RED(col1)) * (1 - along) + float(RGB_RED(col2)) * along);
	const int g = int(float(RGB_GREEN(col1)) * (1 - along) + float(RGB_GREEN(col2)) * along);
	const int b = int(float(RGB_BLUE(col1)) * (1 - along) + float(RGB_BLUE(col2)) * along);

	return MakeRGBA(uint32_t(r), uint32_t(g), uint32_t(b), 255);
}

rgb_color_t TitleCanvas::CalcPixel(int x, int y) const
{
	float along = 0;

	switch (render_mode)
	{
	case REND_Solid:
		break;

	case REND_Additive:
		return CalcAdditive(pix[size_t(y * W3 + x)], color[0]);

	case REND_Subtract:
		return CalcSubtract(pix[size_t(y * W3 + x)], color[0]);

	case REND_Multiply:
		return CalcMultiply(pix[size_t(y * W3 + x)], color[0]);

	case REND_Textured:
	{
		if (!last_tga) return MakeRGBA(0, 255, 255, 255);
		const int px = (x / 3) % last_tga->width;
		const int py = (y / 3) % last_tga->height;
		return last_tga->pixels[size_t(py * last_tga->width + px)];
	}

	case REND_Gradient:
	case REND_Gradient3:
		if (grad_y2 > grad_y1) along = float(y - 3 * grad_y1) / float(3 * grad_y2 - 3 * grad_y1);
		return CalcGradient(along);

	case REND_Random:
	{
		x = x | 1;
		y = y | 1;
		const uint32_t hash = (IntHash(uint32_t((y << 16) | x)) >> 8) & 3;
		return color[hash];
	}
	}

	return color[0];
}

void TitleCanvas::TDraw_Box(int x, int y, int w, int h)
{
	// clip the box
	int x1 = x;
	int y1 = y;
	int x2 = x + w;
	int y2 = y + h;

	x1 = std::max(x1, 0);
	y1 = std::max(y1, 0);

	x2 = std::min(x2, W3);
	y2 = std::min(y2, H3);

	if (x1 > x2 || y1 > y2) return;

	for (int py = y1; py < y2; py++)
		for (int px = x1; px < x2; px++) pix[size_t(py * W3 + px)] = CalcPixel(px, py);
}

void TitleCanvas::TDraw_Slash(int x, int y, int w, int dir)
{
	if (!dir) y = y + w;

	const int box_size = box_h * 3;

	for (int i = 0; i <= w; i++)
	{
		TDraw_Box(x, y, box_size, box_size);
		x += 1;
		y += dir ? 1 : -1;
	}
}

void TitleCanvas::TDraw_Circle(int x, int y, int w, int h)
{
	const int bmx = x + w / 2;
	const int bmy = y + h / 2;

	// clip the box
	int x1 = x;
	int y1 = y;
	int x2 = x + w;
	int y2 = y + h;

	x1 = std::max(x1, 0);
	y1 = std::max(y1, 0);

	x2 = std::min(x2, W3);
	y2 = std::min(y2, H3);

	if (x1 > x2 || y1 > y2) return;

	for (int py = y1; py < y2; py++)
		for (int px = x1; px < x2; px++)
		{
			const float dx = float(px - bmx) / float(w);
			const float dy = float(py - bmy) / float(h);

			if (dx * dx + dy * dy > 0.25) continue;

			pix[size_t(py * W3 + px)] = CalcPixel(px, py);
		}
}

void TitleCanvas::TDraw_LinePart(int x, int y)
{
	switch (pen_type)
	{
	case PEN_Circle:
		TDraw_Circle(x, y, box_w * 3, box_w * 3);
		break;
	case PEN_Box:
		TDraw_Box(x, y, box_w * 3, box_h * 3);
		break;
	case PEN_Slash:
		TDraw_Slash(x, y, box_w * 3, 0);
		break;
	case PEN_Slash2:
		TDraw_Slash(x, y, box_w * 3, 1);
		break;
	}
}

namespace
{
enum title_outcodes_e
{
	O_TOP = 1,
	O_BOTTOM = 2,
	O_LEFT = 4,
	O_RIGHT = 8,
};
}

int TitleCanvas::CalcOutcode(int x, int y) const
{
	return ((y < 0) ? O_BOTTOM : 0) | ((y >= H3) ? O_TOP : 0) | ((x < 0) ? O_LEFT : 0) | ((x >= W3) ? O_RIGHT : 0);
}

void TitleCanvas::TDraw_Line(int x1, int y1, int x2, int y2)
{
	int out1 = CalcOutcode(x1, y1);
	int out2 = CalcOutcode(x2, y2);

	if (out1 & out2) return;

	// handle simple (but common) cases of horiz/vert lines

	if (y1 == y2)
	{
		if (x1 > x2) std::swap(x1, x2);

		x1 = std::max(0, x1);
		x2 = std::min(W3 - 1, x2);

		for (; x1 <= x2; x1++) TDraw_LinePart(x1, y1);
		return;
	}

	if (x1 == x2)
	{
		if (y1 > y2) std::swap(y1, y2);

		y1 = std::max(0, y1);
		y2 = std::min(H3 - 1, y2);

		for (; y1 <= y2; y1++) TDraw_LinePart(x1, y1);
		return;
	}

	// clip diagonal line to the map
	// (this is the Cohen-Sutherland clipping algorithm)

	while (out1 | out2)
	{
		// may be partially inside box, find an outside point
		const int outside = (out1 ? out1 : out2);

		const int dx = x2 - x1;
		const int dy = y2 - y1;

		// this almost certainly cannot happen, but for the sake of
		// robustness we check anyway (just in case)
		if (dx == 0 && dy == 0) return;

		int new_x, new_y;

		// clip to each side
		if (outside & O_BOTTOM)
		{
			new_y = 0;
			new_x = x1 + dx * (new_y - y1) / dy;
		}
		else if (outside & O_TOP)
		{
			new_y = H3 - 1;
			new_x = x1 + dx * (new_y - y1) / dy;
		}
		else if (outside & O_LEFT)
		{
			new_x = 0;
			new_y = y1 + dy * (new_x - x1) / dx;
		}
		else
		{
			Check((outside & O_RIGHT) != 0, "TDraw_Line: outcode");
			new_x = W3 - 1;
			new_y = y1 + dy * (new_x - x1) / dx;
		}

		if (out1)
		{
			x1 = new_x;
			y1 = new_y;
			out1 = CalcOutcode(x1, y1);
		}
		else
		{
			x2 = new_x;
			y2 = new_y;
			out2 = CalcOutcode(x2, y2);
		}

		if (out1 & out2) return;
	}

	// this is the Bresenham line drawing algorithm
	// (based on code from am_map.c in the GPL DOOM source)

	const int dx = x2 - x1;
	const int dy = y2 - y1;

	const int ax = 2 * (dx < 0 ? -dx : dx);
	const int ay = 2 * (dy < 0 ? -dy : dy);

	const int sx = dx < 0 ? -1 : 1;
	const int sy = dy < 0 ? -1 : 1;

	int x = x1;
	int y = y1;

	if (ax > ay) // horizontal stepping
	{
		int d = ay - ax / 2;
		TDraw_LinePart(x, y);
		while (x != x2)
		{
			if (d >= 0)
			{
				y += sy;
				d -= ax;
			}
			x += sx;
			d += ay;
			TDraw_LinePart(x, y);
		}
	}
	else // vertical stepping
	{
		int d = ax - ay / 2;
		TDraw_LinePart(x, y);
		while (y != y2)
		{
			if (d >= 0)
			{
				x += sx;
				d -= ay;
			}
			y += sy;
			d += ax;
			TDraw_LinePart(x, y);
		}
	}
}

void TitleCanvas::TDraw_Image(int x, int y, const TgaImage& img)
{
	for (int dy = 0; dy < img.height; dy++, y++)
	{
		if (y < 0) continue;
		if (y >= H) break;

		for (int dx = 0; dx < img.width; dx++)
		{
			const int nx = x + dx;

			if (nx < 0) continue;
			if (nx >= W) break;

			const rgb_color_t p = img.pixels[size_t(dy * img.width + dx)];

			const int alpha = int(RGB_ALPHA(p));
			if (alpha == 0) continue;

			for (int ky = 0; ky < 3; ky++)
				for (int kx = 0; kx < 3; kx++)
				{
					const size_t pos = size_t((y * 3 + ky) * W3 + nx * 3 + kx);
					if (alpha == 255)
						pix[pos] = p;
					else
						pix[pos] = CalcAlphaBlend(pix[pos], p, alpha);
				}
		}
	}
}

void TitleCanvas::DrawRect(int x, int y, int w, int h)
{
	Check(Active(), "title_draw_rect: no title");
	TDraw_Box(x * 3, y * 3, w * 3, h * 3);
}

void TitleCanvas::DrawDisc(int x, int y, int w, int h)
{
	Check(Active(), "title_draw_disc: no title");
	TDraw_Circle(x * 3, y * 3, w * 3, h * 3);
}

void TitleCanvas::DrawLine(int x1, int y1, int x2, int y2) { TDraw_Line(x1 * 3, y1 * 3, x2 * 3, y2 * 3); }

void TitleCanvas::LoadImage(int x, int y, const std::string& filename)
{
	if (!CacheImage(filename)) throw std::runtime_error("title_load_image: no such file: " + filename);
	TDraw_Image(x, y, *last_tga);
}

void TitleCanvas::DrawClouds(const std::vector<float>& synth, int size, rgb_color_t hue1, rgb_color_t hue2, rgb_color_t hue3, double thresh)
{
	Check(Active() && W > 0, "title_draw_clouds: no title");

	for (int y = 0; y < H; y++)
		for (int x = 0; x < W; x++)
		{
			float src = synth[size_t(y * size + x)];

			if (src < thresh) continue;

			src = float((src - thresh) * 2 / (1.0 - thresh));

			float r, g, b;

			if (src < 1.0)
			{
				r = float(float(RGB_RED(hue2)) * src + RGB_RED(hue1) * (1.0 - src));
				g = float(float(RGB_GREEN(hue2)) * src + RGB_GREEN(hue1) * (1.0 - src));
				b = float(float(RGB_BLUE(hue2)) * src + RGB_BLUE(hue1) * (1.0 - src));
			}
			else
			{
				src = float(src - 1.0);

				r = float(float(RGB_RED(hue3)) * src + RGB_RED(hue2) * (1.0 - src));
				g = float(float(RGB_GREEN(hue3)) * src + RGB_GREEN(hue2) * (1.0 - src));
				b = float(float(RGB_BLUE(hue3)) * src + RGB_BLUE(hue2) * (1.0 - src));
			}

			const int r2 = int(CLAMP(0, r, 255));
			const int g2 = int(CLAMP(0, g, 255));
			const int b2 = int(CLAMP(0, b, 255));

			const rgb_color_t col = MakeRGBA(uint32_t(r2), uint32_t(g2), uint32_t(b2), 255);

			for (int dy = 0; dy < 3; dy++)
				for (int dx = 0; dx < 3; dx++) pix[size_t((y * 3 + dy) * W3 + (x * 3 + dx))] = col;
		}
}
}
