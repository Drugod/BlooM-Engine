// SPDX-License-Identifier: GPL-3.0-or-later
// Port of Obsidian v20 (cdb1b64d) scripts/title_gen.lua (title and
// intermission pictures). Copyright (C) 2014-2017 Andrew Apted, 2018-2022
// the Obsidian team. GPL-2.0-or-later, used under the GPLv3 option.
//
// Every decision of the generator (random draws, table traversals, state
// changes, the font preprocessing and the fractal clouds of
// gui.title_draw_clouds, which draw from the generator stream) and the
// drawing itself: the gui.title_* calls go to Gfx::TitleCanvas, the port of
// the dm_extra.cc painter, and gui.title_write produces the INTERPIC and
// TITLEPIC lumps. Context::drawTitles = false keeps the decisions and skips
// the pixels (the drawing draws no random numbers).
#include "v20_prepare.h"

#include "v20_level.h"
#include "v20_luastr.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <memory>
#include <optional>
#include <stdexcept>
#include <tuple>
#include <vector>

namespace BloomProc::Obsidian::V20
{
namespace
{
Table* T(const Value& v) { return v.AsTable(); }
double N(const Value& v) { return v.AsNumber(); }
bool Is(const Value& v, std::string_view text) { return v.IsString() && v.AsString() == text; }
void Assert(bool ok)
{
	if (!ok) throw std::runtime_error("assertion failed!");
}
Value Or(const Value& v, const Value& fallback) { return v ? v : fallback; }
// geom.dist (util.lua:1023)
double Dist(double x1, double y1, double x2, double y2) { return std::sqrt((x1 - x2) * (x1 - x2) + (y1 - y2) * (y1 - y2)); }
double Clamp(double low, double x, double high)
{
	if (x < low) return low;
	if (x > high) return high;
	return x;
}
// int() of util.lua: math.floor
double Floor(double v) { return std::floor(v); }
// luaL_checkinteger of LuaJIT on x64: (lua_Integer)n, stored in a C int
int GI(double v)
{
	int64_t i = INT64_MIN; // cvttsd2si of NaN / out of range
	if (!std::isnan(v) && v > -9.2e18 && v < 9.2e18) i = int64_t(v);
	return int(uint32_t(uint64_t(i)));
}

// dm_extra.cc Grab_Color: "#RGB", "#RRGGBB" or { r, g, b }
Gfx::rgb_color_t Color(const Value& v)
{
	if (v.IsString())
	{
		const std::string name = v.AsString();
		if (name.empty() || name[0] != '#') throw std::runtime_error("bad color string (missing #)");
		const long raw_hex = std::strtol(name.c_str() + 1, nullptr, 16);
		uint32_t r = 0, g = 0, b = 0;
		if (name.size() == 4)
		{
			r = uint32_t(((raw_hex >> 8) & 0x0f) * 17);
			g = uint32_t(((raw_hex >> 4) & 0x0f) * 17);
			b = uint32_t(((raw_hex)&0x0f) * 17);
		}
		else if (name.size() == 7)
		{
			r = uint32_t((raw_hex >> 16) & 0xff);
			g = uint32_t((raw_hex >> 8) & 0xff);
			b = uint32_t((raw_hex)&0xff);
		}
		else
			throw std::runtime_error("bad color string");
		return Gfx::MakeRGBA(r, g, b, 255);
	}
	if (v.IsTable())
	{
		const Value r = v[1], g = v[2], b = v[3];
		if (!r.IsNumber() || !g.IsNumber() || !b.IsNumber()) throw std::runtime_error("bad color table");
		return Gfx::MakeRGBA(uint32_t(GI(N(r))), uint32_t(GI(N(g))), uint32_t(GI(N(b))), 255);
	}
	throw std::runtime_error("bad color value (not a string or table)");
}

struct Title
{
	Context& c;
	Gfx::TitleCanvas* cv; // nullptr: decisions only
	int title_W = 0, title_H = 0;

	//--------------------------------------------------------------------
	// gui.title_* glue
	//--------------------------------------------------------------------

	// gui.title_create(W, H, bg)
	void create(int W, int H, const Value& bg)
	{
		if (W < 16 || W > 1024) throw std::runtime_error("title_create: bad width");
		if (H < 16 || H > 256) throw std::runtime_error("title_create: bad height");
		title_W = W;
		title_H = H;
		if (cv) cv->Create(W, H, Color(bg));
	}
	// gui.title_set_palette(GAME.PALETTES.normal)
	void set_palette(const Value& pal)
	{
		if (!cv) return;
		std::vector<Gfx::rgb_color_t> colors;
		for (int i = 0; i < 256; ++i)
		{
			const Value r = pal[i * 3 + 1], g = pal[i * 3 + 2], b = pal[i * 3 + 3];
			if (!r.IsNumber() || !g.IsNumber() || !b.IsNumber()) throw std::runtime_error("bad palette");
			colors.push_back(Gfx::MakeRGBA(uint32_t(GI(N(r))), uint32_t(GI(N(g))), uint32_t(GI(N(b))), 255));
		}
		cv->SetPalette(colors);
	}
	void prop_reset()
	{
		if (cv) cv->Reset();
	}
	void prop_color(int k, const Value& col)
	{
		if (cv) cv->SetColor(k - 1, Color(col));
	}
	void prop_color(int k, double r, double g, double b)
	{
		if (cv) cv->SetColor(k - 1, Gfx::MakeRGBA(uint32_t(GI(r)), uint32_t(GI(g)), uint32_t(GI(b)), 255));
	}
	void prop_render_mode(const std::string& mode)
	{
		if (cv) cv->SetRenderMode(mode);
	}
	void prop_pen_type(const std::string& pen)
	{
		if (cv) cv->SetPenType(pen);
	}
	void prop_texture(const std::string& file)
	{
		if (cv) cv->SetTexture(file);
	}
	void prop_box(double w, double h)
	{
		if (!cv) return;
		cv->SetBoxW(GI(w));
		cv->SetBoxH(GI(h));
	}
	void prop_grad(double y1, double y2)
	{
		if (!cv) return;
		cv->SetGradY1(GI(y1));
		cv->SetGradY2(GI(y2));
	}
	void draw_rect(double x, double y, double w, double h)
	{
		if (cv) cv->DrawRect(GI(x), GI(y), GI(w), GI(h));
	}
	void draw_disc(double x, double y, double w, double h)
	{
		if (cv) cv->DrawDisc(GI(x), GI(y), GI(w), GI(h));
	}
	void draw_line(double x1, double y1, double x2, double y2)
	{
		if (cv) cv->DrawLine(GI(x1), GI(y1), GI(x2), GI(y2));
	}
	void load_image(double x, double y, const std::string& file)
	{
		if (cv) cv->LoadImage(GI(x), GI(y), file);
	}
	// gui.title_write(lump, format) and gui.title_free()
	void write_and_free(const Value& lump, const Value& fmt)
	{
		if (!cv) return;
		c.gfxLumps.push_back(cv->Write(lump.AsString(), fmt.IsString() ? fmt.AsString() : std::string()));
		cv->Free();
	}

	// gui.title_draw_clouds(seed, hue1, hue2, hue3, thresh, power, fracdim):
	// the height field is a square power of two (dm_extra.cc)
	void draw_clouds(const Value& style)
	{
		const double thresh = N(Or(style["thresh"], 0));
		const double powscale = N(Or(style["power"], 1));
		const double fracdim = N(Or(style["fracdim"], 2.4));
		// Grab_Color of the hues comes before the range checks
		Gfx::rgb_color_t hue1 = 0, hue2 = 0, hue3 = 0;
		if (cv)
		{
			hue1 = Color(style["hue1"]);
			hue2 = Color(style["hue2"]);
			hue3 = Color(style["hue3"]);
		}
		if (thresh > 0.98) throw std::runtime_error("title_draw_clouds: bad thresh value");
		if (powscale < 0.01) throw std::runtime_error("title_draw_clouds: bad power value");
		if (fracdim > 2.99 || fracdim < 0.2) throw std::runtime_error("title_draw_clouds: bad fracdim value");
		Assert(title_W > 0);

		int W = std::max(title_W, title_H) - 1;
		for (int k = 0; k < 30; k++) W |= (W >> 1);
		W += 1;

		std::vector<float> synth(size_t(W) * size_t(W));
		Sky::SpectralSynth(c.random, synth.data(), W, fracdim, powscale);
		if (cv) cv->DrawClouds(synth, W, hue1, hue2, hue3, thresh);
	}

	//--------------------------------------------------------------------
	// title_gen.lua:812 transforms and strings
	//--------------------------------------------------------------------

	enum class Geometry
	{
		straight,
		italics,
		perspective,
		fat_top,
		fat_bottom
	};
	static Geometry GeometryOf(const std::string& name)
	{
		if (name == "straight") return Geometry::straight;
		if (name == "italics") return Geometry::italics;
		if (name == "perspective") return Geometry::perspective;
		if (name == "fat_top") return Geometry::fat_top;
		if (name == "fat_bottom") return Geometry::fat_bottom;
		throw std::runtime_error("unknown title geometry " + name);
	}

	// the transform table T of title_gen.lua
	struct Xform
	{
		Geometry func = Geometry::straight;
		double fw = 0, fh = 0, spacing = 0, thick = 0;
		double x = 0, y = 0, along = 0, max_along = 0, ofs_x = 0, ofs_y = 0;
		std::optional<std::string> pen_type;
	};

	static std::pair<double, double> Apply(const Xform& t, double x, double y)
	{
		switch (t.func)
		{
		case Geometry::straight:
			// simplest transform: a pure translation
			return { t.x + x * t.fw, t.y - y * t.fh };
		case Geometry::italics:
			return { t.x + x * t.fw + (y - 0.5) * t.fh * 0.3, t.y - y * t.fh };
		case Geometry::perspective:
		{
			double m = x / t.max_along;
			m = std::pow(m, 0.7);
			x = m * t.max_along;
			m = 1.2 - m * 0.6;
			const double n = (1.0 - m) / 2;
			return { t.x + x * t.fw, t.y - (y * m + n) * t.fh };
		}
		case Geometry::fat_top:
		{
			double m = x / t.max_along;
			m = (1 - (m * 2)) / 3;
			return { t.x + x * t.fw + (1 - y) * m * t.fh, t.y - y * t.fh };
		}
		case Geometry::fat_bottom:
		{
			double m = x / t.max_along;
			m = (1 - (m * 2)) / 3;
			return { t.x + x * t.fw + y * m * t.fh, t.y - y * t.fh };
		}
		}
		return { x, y };
	}

	// Title_make_stroke
	void make_stroke(const Xform& t, double x1, double y1, double x2, double y2)
	{
		std::tie(x1, y1) = Apply(t, x1, y1);
		std::tie(x2, y2) = Apply(t, x2, y2);
		draw_line(Floor(x1 + t.ofs_x), Floor(y1 + t.ofs_y), Floor(x2 + t.ofs_x), Floor(y2 + t.ofs_y));
	}

	static bool IsLower(char ch) { return ch >= 'a' && ch <= 'z'; }

	// Title_draw_char
	void draw_char(Xform& t, char ch)
	{
		// we draw lowercase characters as smaller uppercase ones
		double local_w = 1.0;
		double local_h = 1.0;
		if (IsLower(ch))
		{
			local_w = 0.8;
			local_h = 0.7;
			ch = char(ch - 'a' + 'A');
		}

		const Value info = c.Global("TITLE_LETTER_SHAPES")[std::string(1, ch)];
		// ignore any unknown characters
		if (!info) return;

		// draw the lines --
		const Value points = info["points"];
		const double count = double(T(points)->Length());
		for (double i = 1; i <= count - 1; ++i)
		{
			const Value P1 = points[i], P2 = points[i + 1];
			Value x1 = P1["x"], y1 = P1["y"], x2 = P2["x"], y2 = P2["y"];
			if (!x1 || !x2) continue;
			const double X1 = t.along + N(x1) * local_w, Y1 = N(y1) * local_h;
			const double X2 = t.along + N(x2) * local_w, Y2 = N(y2) * local_h;
			make_stroke(t, X1, Y1, X2, Y2);
		}

		// advance horizontally for next character
		t.along = t.along + local_w * N(info["width"]) + t.spacing;
	}

	// Title_measure_char
	double measure_char(char ch, double spacing)
	{
		double local_w = 1.0;
		if (IsLower(ch))
		{
			local_w = 0.8;
			ch = char(ch - 'a' + 'A');
		}
		const Value info = c.Global("TITLE_LETTER_SHAPES")[std::string(1, ch)];
		if (!info) return 0;
		return local_w * N(info["width"]) + spacing;
	}

	// Title_draw_string
	void draw_string(Xform& t, const std::string& text)
	{
		t.along = 0;
		for (const char ch : text) draw_char(t, ch);
	}

	// Title_measure_string
	double measure_string(const std::string& text, double spacing)
	{
		double width = 0;
		for (size_t i = 0; i < text.size(); ++i)
		{
			// do not include the spacing on the final letter
			if (i + 1 == text.size()) spacing = 0;
			width = width + measure_char(text[i], spacing);
		}
		return width;
	}

	// Title_centered_string
	void centered_string(Xform& t, double mx, double my, const std::string& text, const Value& style)
	{
		Assert(bool(style["mode"]));

		// do not create really tall letters
		if (t.fh / t.fw > 2.5) t.fh = t.fw * 2.5;

		// measure string and set position --
		double width = measure_string(text, t.spacing);
		t.max_along = width;
		width = width * t.fw;

		t.x = mx - width * 0.5;
		t.y = my + t.fh * 0.5;

		const double base_ofs = 0 - t.thick / 2;
		double thick = 0;

		prop_pen_type(t.pen_type ? *t.pen_type : std::string("circle"));

		// do the outlines --
		const Value outlines = style["outlines"];
		if (outlines)
		{
			prop_render_mode("solid");
			for (double i = double(T(outlines)->Length()); i >= 1; --i)
			{
				prop_color(1, outlines[i]);
				const Value mode = style["outline_mode"];
				if (Is(mode, "shadow"))
				{
					thick = t.thick + i;
					t.ofs_x = base_ofs;
					t.ofs_y = base_ofs;
				}
				else if (Is(mode, "shadow2"))
				{
					thick = t.thick + i;
					t.ofs_x = base_ofs - i;
					t.ofs_y = base_ofs;
				}
				else if (Is(mode, "zoom"))
				{
					thick = t.thick + i;
					t.ofs_x = base_ofs - i / 2;
					t.ofs_y = base_ofs + i * 1.5;
				}
				else // the normal "surround" mode
				{
					thick = t.thick + i * 2;
					t.ofs_x = base_ofs - i;
					t.ofs_y = base_ofs - i;
				}
				prop_box(Floor(thick), Floor(thick));
				draw_string(t, text);
			}
		}

		// do central part of text --
		const Value mode = style["mode"];
		if (Is(mode, "texture"))
			prop_texture("data/masks/" + style["texture"].AsString() + ".tga");
		else
		{
			prop_render_mode(mode.AsString());
			for (int k = 1; k <= 4; k++)
				if (style["colors"][k]) prop_color(k, style["colors"][k]);
		}

		if (Is(mode, "gradient") || Is(mode, "gradient3")) prop_grad(Floor(t.y - t.fh + 1), Floor(t.y - 1));

		prop_box(Floor(t.thick), Floor(t.thick));

		t.ofs_x = base_ofs;
		t.ofs_y = base_ofs;

		draw_string(t, text);
	}

	// Title_widest_size_to_fit
	double widest_size_to_fit(const std::string& text, double box_w, double max_w, double spacing)
	{
		for (double w = max_w; w >= 11; --w)
			if (w * measure_string(text, spacing) <= box_w) return w;
		return 10;
	}

	// Title_draw_lit_box (hue2 may be nil)
	void draw_lit_box(double x, double y, double w, double h, const Value& hue1, const Value& hue2, const Value& hue3)
	{
		if (hue2)
		{
			prop_color(1, hue2);
			draw_rect(x, y, w, h);
		}
		prop_color(1, hue3);
		draw_rect(x, y, w, 1);
		draw_rect(x, y, 1, h);
		prop_color(1, hue1);
		draw_rect(x, y + h - 1, w, 1);
		draw_rect(x + w - 1, y, 1, h);
	}

	// Title_interp_color(list, ity, out)
	static void interp_color(const Value& list, double ity, double out[3])
	{
		const double n = double(T(list)->Length());
		ity = Clamp(0, ity, 1);
		ity = ity * (n - 1);
		for (double pos = 1; pos <= n - 1; ++pos)
		{
			if (ity <= 1)
			{
				const Value A = list[pos], B = list[pos + 1];
				for (int k = 0; k < 3; ++k) out[k] = Floor(N(A[k + 1]) * (1 - ity) + N(B[k + 1]) * ity);
				return;
			}
			ity = ity - 1;
		}
		const Value L = list[n];
		for (int k = 0; k < 3; ++k) out[k] = N(L[k + 1]);
	}

	// title_gen.lua:2276
	Value pick_style(const Value& style_tab)
	{
		Table* tab = c.New();
		for (const auto& [name, def] : Pairs("scripts/title_gen.lua:2284", T(style_tab))) tab->Set(name, Or(def["prob"], 50));
		if (Empty(tab)) throw std::runtime_error("No title styles matching requirements");
		const Value name = KeyByProbs(c, tab);
		return style_tab[name];
	}

	//--------------------------------------------------------------------
	// backgrounds
	//--------------------------------------------------------------------

	// title_gen.lua:1660
	void gen_space_scene()
	{
		const Value style = pick_style(c.Global("TITLE_SPACE_STYLES"));
		const double density = N(Pick(c, c.List({ 40, 70, 100 })));
		Table* big_stars = c.New();

		auto distance_to_big_star = [&](double mx, double my, double r, double x, double y) {
			// account for the curvey-cross shape of big stars
			double dx = std::fabs(x - mx);
			double dy = std::fabs(y - my);
			if (dy >= dx) std::swap(dx, dy);

			double best_d = 9e9;
			// LuaJIT numeric for with a fractional step: idx = idx + step
			for (double i = 0; i <= 1; i += 0.05)
			{
				const double px = i * r;
				const double py = (1 - i) * 0.4;
				best_d = std::min(best_d, Dist(px, py, dx, dy));
			}
			return best_d;
		};

		auto nearest_big_star = [&](double x, double y) {
			// avoid the logo too
			double near_d = Dist(315, 195, x, y);
			for (const auto& [_, B] : Pairs("scripts/title_gen.lua:1698", big_stars))
				near_d = std::min(near_d, distance_to_big_star(N(B["mx"]), N(B["my"]), N(B["r"]), x, y));
			return near_d;
		};

		auto draw_big_star = [&](double mx, double my, double r) {
			if (!cv) return;
			const double r2 = Floor(r * 1.2);
			const double DD = 0.09;
			for (double y = my - r; y <= my + r; ++y)
				for (double x = mx - r2; x <= mx + r2; ++x)
				{
					const double dx = (x - mx) / r2;
					const double dy = (y - my) / r;

					double ity = 1.0 / (std::fabs(dx) + DD) + 1.0 / (std::fabs(dy) + DD);
					ity = ity / (1.0 / DD);
					ity = std::pow(ity, 3.2);
					ity = ity * (1.0 - Dist(0, 0, dx, dy));
					ity = 240 * Clamp(0, ity, 1);

					if (ity < 50) continue;

					ity = Floor(ity);
					prop_color(1, ity, ity, ity);
					draw_rect(x, y, 1, 1);
				}
		};

		auto location_for_big_star = [&](double r) -> std::pair<double, double> {
			double mx = 0, my = 0;
			bool found = false;
			double best_d = -1;
			for (int loop = 1; loop <= 9; ++loop)
			{
				const double tx = Irange(c, r + 2, 320 - (r + 2));
				const double ty = Irange(c, r + 2, 200 - (r + 2));
				const double d = nearest_big_star(tx, ty);
				if (d > best_d)
				{
					best_d = d;
					mx = tx;
					my = ty;
					found = true;
				}
			}
			Assert(found);
			return { mx, my };
		};

		auto add_big_stars = [&]() {
			prop_render_mode("additive");
			Table* BIG_SIZES = c.List({ 56, 36, 16 });
			for (const auto& [_, rv] : Pairs("scripts/title_gen.lua:1764", BIG_SIZES))
			{
				if (Odds(c, 50))
				{
					const double r = N(rv);
					const auto [mx, my] = location_for_big_star(r);
					Table* star = c.New();
					star->Set("mx", mx);
					star->Set("my", my);
					star->Set("r", r);
					big_stars->Insert(star);
					draw_big_star(mx, my, r);
				}
			}
		};

		double col[3] = { 0, 0, 0 };
		auto draw_small_star = [&](double mx, double my, double size) {
			// determine brightness
			const double ity = N(Pick(c, c.List({ 64, 96, 120, 144, 160, 224 })));
			col[0] = col[1] = col[2] = ity;
			prop_color(1, col[0], col[1], col[2]);
			if (size == 1)
				draw_rect(mx, my, 1, 1);
			else if (size == 2)
				draw_rect(mx, my, 2, 2);
			else
			{
				draw_rect(mx, my, 1, 1);
				for (double& k : col) k = Floor(k * 0.6);
				prop_color(1, col[0], col[1], col[2]);
				draw_rect(mx - 1, my, 1, 1);
				draw_rect(mx + 1, my, 1, 1);
				draw_rect(mx, my - 1, 1, 1);
				draw_rect(mx, my + 1, 1, 1);
			}
		};

		auto add_little_stars = [&]() {
			prop_render_mode("additive");
			for (double x = 0; x <= 319; ++x)
			{
				// begin somewhere off-screen
				double y = Irange(c, -300, -500);
				while (y < 200)
				{
					if (y >= 0)
					{
						double size = 1;
						if (Odds(c, 15)) size = 3;
						if (Odds(c, 3)) size = 2;
						if (nearest_big_star(x, y) >= 7) draw_small_star(x, y, size);
					}
					y = y + Irange(c, density / 2, density * 2);
				}
			}
		};

		draw_clouds(style);
		add_big_stars();
		add_little_stars();
	}

	// title_gen.lua:1844
	void gen_ray_burst()
	{
		const double mx = N(Pick(c, c.List({ 30, 270, 160, 160 })));
		const double my = N(Pick(c, c.List({ -10, 160, 80, 90, 100, 100, 110, 120 })));
		const double step = N(Pick(c, c.List({ 20, 24, 30, 36 })));

		Table* ray_colors = c.New();
		ray_colors->Set("blue_white", 60);
		ray_colors->Set("blue", 30);
		ray_colors->Set("red_white", 30);
		ray_colors->Set("orange_white", 30);
		ray_colors->Set("brown_yellow", 30);
		ray_colors->Set("dark_grey", 30);
		ray_colors->Set("red", 10);
		ray_colors->Set("pink", 10);
		ray_colors->Set("light_brown", 10);

		const Value color_name = KeyByProbs(c, ray_colors);
		const Value color_list = c.Global("TITLE_COLOR_RAMPS")[color_name];
		Assert(bool(color_list));
		if (!cv) return;

		const double pi = 3.141592653589793; // math.pi
		auto coord = [&](double angle, double dist) {
			const double x = mx + std::sin(angle * pi / 180) * dist * 1.2;
			const double y = my + std::cos(angle * pi / 180) * dist;
			return std::pair<double, double>{ x, y };
		};

		auto draw_ray = [&](double angle, double thick) {
			double col[3] = { 0, 0, 0 };
			for (int side = 0; side <= 1; ++side)
				for (double m = thick; m >= 0; m += -0.1)
				{
					const double da = (side > 0 ? -1 : 1) * m;
					const auto [x1, y1] = coord(angle + da, 380);
					double ity = 1.0 - m / thick;
					ity = std::pow(ity, 1.4) * 0.8;
					interp_color(color_list, ity, col);
					prop_color(1, col[0], col[1], col[2]);
					draw_line(mx, my, Floor(x1), Floor(y1));
				}
		};

		// draw each ray
		for (double angle = step / 2; angle <= 361 - step / 2; angle += step) draw_ray(angle, step * 0.4);
	}

	// title_gen.lua:1911
	void gen_wall_scene()
	{
		double lamp_y;
		std::string lamp_sprite;
		Table* tex_list;
		if (Odds(c, 37))
		{
			// tech lamp
			lamp_y = 154;
			lamp_sprite = "lamp2";
			tex_list = c.List({ "airduct", "cement" });
		}
		else
		{
			if (Odds(c, 50))
			{
				// standing lamp
				lamp_y = 130;
				lamp_sprite = "lamp1";
			}
			else
			{
				// wall-mounted torch
				lamp_y = 80;
				lamp_sprite = "lamp3";
			}
			tex_list = c.List({ "block1", "block2", "bodiesc", "bricks08", "bricks09", "bronze5", "darkf03", "goth6", "goth10", "goth36", "goth50",
								"goth51", "graymet2", "helmet1", "helmet2", "helwal1", "rdrok1" });
		}

		// draw the texture over the whole screen
		const Value tex = Pick(c, tex_list);
		prop_texture("data/bg/" + tex.AsString() + ".tga");
		draw_rect(0, 0, 320, 200);

		// decide # of lamps
		double lamp_num = 2;
		if (Odds(c, 25)) lamp_num = 1;
		if (Odds(c, 25)) lamp_num = 3;

		Table* lights = c.New();
		for (double i = 1; i <= lamp_num; ++i)
		{
			double x = 150;
			if (lamp_num >= 2 && i == 1) x = 35;
			if (lamp_num >= 2 && i == lamp_num) x = 265;
			Table* L = c.New();
			L->Set("x", x);
			L->Set("y", lamp_y);
			lights->Insert(L);
		}

		// apply lighting effect
		prop_render_mode("multiply");

		double xf = 1.0;
		if (lamp_num == 1) xf = 0.7;
		if (lamp_num == 3) xf = 1.6;

		for (double x = 0; x <= 319; ++x)
			for (double y = 0; y <= 199; ++y)
			{
				double d = 9e9;
				for (const auto& [_, L] : Pairs("scripts/title_gen.lua:1976", lights)) d = std::min(d, Dist(N(L["x"]) * xf, N(L["y"]), x * xf, y));
				if (!cv) continue;

				double ity = std::exp(-d / 50) * 255;
				ity = Clamp(0, ity, 255);
				ity = Floor(ity);
				prop_color(1, ity, ity, ity);
				draw_rect(x, y, 1, 1);
			}

		// draw each lamp
		for (const auto& [_, L] : Pairs("scripts/title_gen.lua:1995", lights))
			load_image(N(L["x"]) - 10, N(L["y"]) - 16, "data/bg/" + lamp_sprite + ".tga");
	}

	// title_gen.lua:2002
	void gen_cave_scene()
	{
		const double factor = std::sqrt(6.0);
		double sun_x = 2 / factor;
		const double sun_y = 1 / factor;
		const double sun_z = 1 / factor;

		if (Odds(c, 50)) sun_x = -sun_x;

		const bool tall_mode = Odds(c, 35);

		Table* cave_colors = c.New();
		cave_colors->Set("light_brown", 60);
		cave_colors->Set("brown_yellow", 60);
		cave_colors->Set("red_white", 30);
		cave_colors->Set("orange_white", 30);
		cave_colors->Set("light_grey", 30);
		cave_colors->Set("blue_white", 10);
		cave_colors->Set("pink", 10);
		cave_colors->Set("green", 10);

		const Value color_name = KeyByProbs(c, cave_colors);
		const Value color_list = c.Global("TITLE_COLOR_RAMPS")[color_name];
		Assert(bool(color_list));

		auto intensity = [&](double mx, double r, double sx, double sy) {
			// compute the normal vector
			double z = (sy - 99.5) / 99.5;
			if (tall_mode) z = std::pow(sy / 190, 1.4);

			double x = (sx - mx) / (r + 1);
			x = x * x * (x < 0 ? -1 : 1);

			double y = std::sqrt(1 - x * x);

			// normalize
			const double len = std::sqrt(x * x + y * y + z * z);
			x = x / len;
			y = y / len;
			z = z / len;

			return x * sun_x + y * sun_y + z * sun_z;
		};

		auto draw_cone = [&](double mx, double dist) {
			if (!cv) return;
			double col[3] = { 0, 0, 0 };
			const double dist_factor = 1.4 / (1 + std::log(dist + 0.5));
			for (double y = 0; y <= 199; ++y)
			{
				// calc radius at this point
				double r = std::fabs(y - 99.5);
				r = 3 + std::pow(r, 1.6) / 24;

				if (dist < 5) r = r + (5 - dist);

				if (tall_mode)
				{
					r = (y - (dist - 1) * 3) * 0.5;
					if (r < 0) continue;
					r = 1.2 + std::pow(r, 2.2) / 240;
				}

				for (double x = mx - r; x <= mx + r; x += 1)
				{
					double ity = intensity(mx, r, x, y);
					ity = std::pow(Clamp(0, ity, 1), 0.7);
					ity = ity * dist_factor;
					interp_color(color_list, ity, col);
					prop_color(1, col[0], col[1], col[2]);
					draw_rect(Floor(x), Floor(y), 1, 1);
				}
			}
		};

		// cave scene --
		if (Odds(c, 50) && !tall_mode)
		{
			prop_color(1, Value("#ffa"));
			draw_rect(0, 0, 320, 200);
		}

		for (int dist = 30; dist >= 1; --dist)
		{
			const double mx = Irange(c, 5, 315);
			draw_cone(mx, dist);
		}
	}

	// title_gen.lua:2109
	void gen_tunnel_scene()
	{
		double mx = 60;
		const double my = 60;
		double x_mul = 0.75;
		const double y_mul = 0.25;

		if (Odds(c, 50))
		{
			mx = 320 - mx;
			x_mul = 1.0 - x_mul;
		}

		Table* tunnel_colors = c.New();
		tunnel_colors->Set("blue_white", 30);
		tunnel_colors->Set("red_white", 20);
		tunnel_colors->Set("brown_yellow", 10);
		tunnel_colors->Set("mid_green", 10);
		tunnel_colors->Set("mid_grey", 10);

		const Value color_name = KeyByProbs(c, tunnel_colors);
		const Value color_list = c.Global("TITLE_COLOR_RAMPS")[color_name];
		Assert(bool(color_list));

		double col[3] = { 0, 0, 0 };
		for (double r = 1202; r >= 2; r -= 2)
		{
			const double bump = std::pow(c.Random(), 5) * 0.7;
			double ity = Clamp(0.0, r / 1200, 0.9) + bump;
			ity = ity * (1.0 - r / 900);
			if (!cv) continue;
			interp_color(color_list, ity, col);
			prop_color(1, col[0], col[1], col[2]);
			draw_disc(Floor(mx - r * x_mul), Floor(my - r * y_mul), Floor(r * 1.2), Floor(r));
		}
	}

	//--------------------------------------------------------------------
	// the title text
	//--------------------------------------------------------------------

	// title_gen.lua:2153: returns line1, line2, mid_line, top_line (nil = empty optional)
	struct Lines
	{
		std::optional<std::string> line1, line2, mid_line, top_line;
	};

	Lines split_into_lines()
	{
		const std::string title = c.Global("GAME")["title"].AsString();
		std::vector<std::string> words;
		for (const auto& caps : LuaStr::Gmatch(title, "%S+")) words.push_back(caps[0].text);

		Lines out;
		std::optional<std::string> top_line;

		if (!words.empty() && (words[0] == "The" || words[0] == "A" || words[0] == "An"))
		{
			top_line = words[0];
			words.erase(words.begin());
		}

		// handle titles like "X of the Y",
		if (words.size() >= 4 && words.size() <= 5)
		{
			words[1] = words[1] + " " + words[2];
			words[2] = words[3];
			if (words.size() >= 5) words[2] = words[2] + " " + words[4];
		}

		// no choice?
		if (words.size() < 2)
		{
			out.line1 = title;
			return out;
		}

		double split_prob = 70;
		if (title.size() <= 12) split_prob = 30;
		if (title.size() >= 17) split_prob = 100;

		if (!Odds(c, split_prob))
		{
			out.line1 = title;
			return out;
		}

		// multiple lines
		if (words.size() >= 6)
		{
			out.line1 = words[0];
			out.line2 = words[3] + " " + words[4] + " " + words[5];
			out.mid_line = words[1] + " " + words[2];
			out.top_line = top_line;
			return out;
		}

		if (words.size() >= 3)
		{
			out.line1 = words[0];
			out.line2 = words[2];
			out.mid_line = words[1];
		}
		else
		{
			out.line1 = words[0];
			out.line2 = words[1];
		}
		out.top_line = top_line;
		return out;
	}

	// Title_calc_max_thickness
	static double calc_max_thickness(double fw, double fh)
	{
		fw = std::min(fw, fh);
		fw = Floor(fw / 5 + 0.5);
		if (fw < 1) return 1;
		return fw;
	}

	// title_gen.lua:2301
	void add_title()
	{
		const Value GAME = c.Global("GAME");
		prop_reset();

		// determine if we have one or two main lines
		Lines lines = split_into_lines();
		if (lines.line1) lines.line1 = LuaStr::Upper(*lines.line1);
		if (lines.line2) lines.line2 = LuaStr::Upper(*lines.line2);
		if (lines.mid_line) lines.mid_line = LuaStr::Upper(*lines.mid_line);

		// determine what kind of sub-title we will draw (if any)
		std::optional<std::string> sub_title, bottom_line;
		const Value gst = GAME["sub_title"];
		if (Odds(c, 50) && gst)
		{
			const std::string s = gst.AsString();
			if (s.size() <= 4 && LuaStr::Upper(s) == s)
				bottom_line = s; // this will be part of main title (a "version" string)
			else
				sub_title = s;
		}

		const double main_lines = 1 + (lines.line2 ? 1 : 0);
		const double other_lines = (lines.top_line ? 1 : 0) + (lines.mid_line ? 1 : 0) + (bottom_line ? 1 : 0);
		const double num_lines = main_lines + other_lines;

		// figure out sizes of main area and sub-title area
		double bb_main_w = 280, bb_sub_w = 240;
		double bb_main_h = 110 + num_lines * 5;
		double bb_sub_h = 50 - num_lines * 5;
		double bb_main_x = (320 - bb_main_w) / 2;
		double bb_main_y = 20;
		double bb_sub_y = 190 - bb_sub_h;

		if (!sub_title)
		{
			bb_main_w = 260;
			bb_main_x = (320 - bb_main_w) / 2;
			bb_main_h = bottom_line ? 145 : 135;
			bb_main_y = bottom_line ? 20 : 22;
			// dummy values (not used)
			bb_sub_h = 5;
			bb_sub_y = 195;
		}
		(void)bb_main_x;
		(void)bb_sub_w;

		if (lines.top_line)
		{
			bb_main_y = bb_main_y - 5;
			bb_main_h = bb_main_h + 5;
		}

		// pick the styles to use
		const Value style = pick_style(c.Global("TITLE_MAIN_STYLES"));
		const Value mid_style = Or(style["alt"], style);

		// vertical sizing of the main title
		const double line_h = bb_main_h / (main_lines * 2 + other_lines);

		// choose font sizes for the main lines
		double w1, w2;
		const double spacing = 0.45;
		if (!lines.line2)
		{
			w1 = widest_size_to_fit(*lines.line1, bb_main_w, 50, spacing);
			w2 = w1;
		}
		else
		{
			w1 = widest_size_to_fit(*lines.line1, bb_main_w - 30, 50, spacing);
			w2 = widest_size_to_fit(*lines.line2, bb_main_w, 50, spacing);
		}

		const double w3 = std::min(w1, w2) * 0.6;
		const double h1 = line_h * 1.2;
		const double h2 = line_h * 1.4;
		const double h3 = line_h * 0.7;

		// decide geometry for major parts --
		Xform line1_T, line2_T, mid_T;
		line1_T.fw = w1;
		line1_T.fh = h1;
		line1_T.spacing = spacing;
		line2_T.fw = w2;
		line2_T.fh = h2;
		line2_T.spacing = spacing;
		mid_T.fw = w3;
		mid_T.fh = h3;
		mid_T.spacing = spacing;

		Table* GEOMETRIES = c.New();
		GEOMETRIES->Set("straight", 60);
		GEOMETRIES->Set("italics", 30);
		GEOMETRIES->Set("perspective", 20);
		GEOMETRIES->Set("fat_bottom", 20);
		GEOMETRIES->Set("fat_top", 10);

		const Value geometry1 = KeyByProbs(c, GEOMETRIES);
		const Geometry g1 = GeometryOf(geometry1.AsString());
		line1_T.func = line2_T.func = mid_T.func = g1;

		if (Odds(c, 50) || Is(geometry1, "perspective"))
			mid_T.func = Is(geometry1, "straight") ? Geometry::italics : Geometry::straight;

		line2_T.thick = calc_max_thickness(line2_T.fw, line2_T.fh) * N(Or(style["narrow"], 1));
		line1_T.thick = line2_T.thick;
		mid_T.thick = calc_max_thickness(mid_T.fw, mid_T.fh) * N(Or(mid_style["narrow"], 1));

		// decide pen type
		Table* PEN_TYPES = c.New();
		PEN_TYPES->Set("circle", 50);
		PEN_TYPES->Set("box", 50);
		if (!style["texture"] && N(Or(style["narrow"], 1)) < 0.62) PEN_TYPES->Set("slash", 50);
		line1_T.pen_type = KeyByProbs(c, PEN_TYPES).AsString();
		line2_T.pen_type = line1_T.pen_type;

		//--- draw main title lines ---
		const double mx = 160;
		double my = bb_main_y;

		if (lines.top_line)
		{
			centered_string(mid_T, mx, my + line_h / 2, *lines.top_line, mid_style);
			my = my + line_h;
		}
		if (lines.line1)
		{
			centered_string(line1_T, mx, my + line_h, *lines.line1, style);
			my = my + line_h * 2;
		}
		if (lines.mid_line)
		{
			centered_string(mid_T, mx, my + line_h / 2 + 1, *lines.mid_line, mid_style);
			my = my + line_h;
		}
		if (lines.line2)
		{
			centered_string(line2_T, mx, my + line_h, *lines.line2, style);
			my = my + line_h * 2;
		}
		if (bottom_line)
		{
			mid_T.fw = mid_T.fw * 2;
			mid_T.fh = mid_T.fh * 1.4;
			my = my + 10;
			centered_string(mid_T, mx, my + line_h / 2, *bottom_line, mid_style);
		}

		//--- draw the sub-title ---
		if (sub_title)
		{
			// create the transform
			Xform sub_T;
			sub_T.func = Geometry::straight;

			const double smx = 160;
			double smy = bb_sub_y + bb_sub_h / 2;

			const Value sub_style = pick_style(c.Global("TITLE_SUB_STYLES"));

			sub_T.fw = N(Sel(c, 25, 13, 11));
			sub_T.fh = 13;
			sub_T.spacing = N(Sel(c, 50, 0.3, 0.4));
			sub_T.thick = calc_max_thickness(sub_T.fw, sub_T.fh);

			// adjust for a mix of upper/lower case
			const std::string s = GAME["sub_title"].AsString();
			if (LuaStr::Upper(s) != s) smy = smy - sub_T.fh / 8;

			centered_string(sub_T, smx, smy, s, sub_style);
		}
	}

	// title_gen.lua:2531
	void add_credit()
	{
		prop_reset();
		prop_color(1, Value("#000"));
		draw_rect(310, 190, 10, 10);
		load_image(285, 163, "data/logo1.tga");
	}

	// title_gen.lua:2542
	void process_raw_fonts()
	{
		const Value SHAPES = c.Global("TITLE_LETTER_SHAPES");
		auto update = [&](Table* CH) {
			for (const auto& [_, P] : Pairs("scripts/title_gen.lua:2551", T(CH->Get("points"))))
			{
				const Value px = P["x"], py = P["y"];
				if (px.IsNil() && py.IsNil()) continue;

				const Value rx = CH->Get("rx"), ry = CH->Get("ry");
				double x = (N(px) - N(rx[1])) / (N(rx[2]) - N(rx[1]));
				const double y = (N(py) - N(ry[1])) / (N(ry[2]) - N(ry[1]));
				x = x * 0.6;
				T(P)->Set("x", x);
				T(P)->Set("y", y);
			}
			CH->Set("rx", Value{});
			CH->Set("ry", Value{});
		};

		Table* keys = Keys(c, T(SHAPES));
		LuaSort(keys, [](const Value& a, const Value& b) {
			if (a.IsString() && b.IsString()) return a.AsString() < b.AsString();
			if (a.IsNumber() && b.IsNumber()) return a.AsNumber() < b.AsNumber();
			throw std::runtime_error("attempt to compare mixed keys");
		});

		for (const auto& [_, let] : Pairs("scripts/title_gen.lua:2581", keys))
		{
			const Value CH = SHAPES[let];
			if (CH["rx"]) update(T(CH));
		}
	}

	// title_gen.lua:2592
	void make_interpic()
	{
		const Value PARAM = c.Global("PARAM");
		if (!PARAM["interpic_lump"]) return;

		create(320, 200, Value("#000"));
		set_palette(c.Global("GAME")["PALETTES"]["normal"]);

		const Value style = pick_style(c.Global("TITLE_INTERMISSION_STYLES"));
		draw_clouds(style);

		const double BW = 32;
		const double BH = 25;
		const bool bricky = Odds(c, 30);

		for (double bx = 0; bx <= 10; ++bx)
			for (double by = 0; by <= 8; ++by)
			{
				double ofs = 0;
				if (bricky) ofs = std::fmod(by, 2) * (BW / 2);
				draw_lit_box(bx * BW - ofs, by * BH, BW, BH, style["hue1"], Value{}, style["hue3"]);
			}

		Value format = PARAM["interpic_format"];
		if (PARAM["tga_images"]) format = Value("tga");
		write_and_free(PARAM["interpic_lump"], format);
	}

	// title_gen.lua:2631
	void add_background()
	{
		const char* scene;
		if (Odds(c, 12))
			gen_ray_burst(), scene = "ray_burst";
		else if (Odds(c, 12))
			gen_tunnel_scene(), scene = "tunnel";
		else if (Odds(c, 6))
			gen_cave_scene(), scene = "cave";
		else if (Odds(c, 35))
			gen_wall_scene(), scene = "wall";
		else
			gen_space_scene(), scene = "space";
		c.Print(std::string("title background: ") + scene);
	}

	// title_gen.lua:2647
	void make_titlepic()
	{
		const Value PARAM = c.Global("PARAM");
		if (!PARAM["titlepic_lump"]) return;

		create(320, 200, Value("#000"));
		set_palette(c.Global("GAME")["PALETTES"]["normal"]);

		add_background();
		add_credit();
		add_title();

		Value format = PARAM["titlepic_format"];
		if (PARAM["tga_images"]) format = Value("tga");
		write_and_free(PARAM["titlepic_lump"], format);
	}
};
}

// title_gen.lua:2668
void Title_generate(Context& c)
{
	const Value GAME = c.Global("GAME");
	Assert(bool(GAME["title"]));
	Assert(bool(GAME["PALETTES"]));
	Assert(bool(GAME["PALETTES"]["normal"]));

	std::unique_ptr<Gfx::TitleCanvas> canvas;
	if (c.drawTitles) canvas = std::make_unique<Gfx::TitleCanvas>(c.resourceRoot);
	Title t{ c, canvas.get() };
	t.process_raw_fonts();

	c.SetGlobal("TITLE_SEED", c.RandomInt());

	t.make_interpic();
	t.make_titlepic();
}
}
