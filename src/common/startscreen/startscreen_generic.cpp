/*
** startscreen_generic.cpp
**
** Generic startup screen
**
**---------------------------------------------------------------------------
**
** Copyright 2022 Christoph Oelckers
** Copyright 2022-2025 GZDoom Maintainers and Contributors
** Copyright 2025-2026 UZDoom Maintainers and Contributors
**
** SPDX-License-Identifier: GPL-3.0-or-later
**
**---------------------------------------------------------------------------
**
** Code written prior to 2026 is also licensed under:
**
** SPDX-License-Identifier: BSD-3-Clause
**
**---------------------------------------------------------------------------
**
*/

#include "startscreen.h"
#include "filesystem.h"
#include "printf.h"
#include "startupinfo.h"
#include "image.h"
#include "texturemanager.h"
#include "widgets/themedata.h"
#include "utf8.h"

#include <vector>

uint8_t* GetHexChar(int codepoint);

// Hexen startup screen
#define ST_PROGRESS_X			64			// Start of notches x screen pos.
#define ST_PROGRESS_Y			441			// Start of notches y screen pos.


class FGenericStartScreen : public FStartScreen
{
	FBitmap Background;
	int NotchPos = 0;
	// UZBloom: the status line above the progress bar and the pixels it covers
	static constexpr int StatusScale = 2;
	static constexpr int StatusHeight = 16 * StatusScale + 8;
	static constexpr int StatusTop = 480 * 2 - 30 - 12 - StatusHeight;
	std::vector<RgbQuad> StatusBackground;

public:
	FGenericStartScreen(int max_progress);

	bool DoProgress(int) override;
	void LoadingStatus(const char *message, int colors) override;
};


//==========================================================================
//
// FGenericStartScreen Constructor
//
// Shows the Hexen startup screen. If the screen doesn't appear to be
// valid, it sets hr for a failure.
//
// The startup graphic is a planar, 4-bit 640x480 graphic preceded by a
// 16 entry (48 byte) VGA palette.
//
//==========================================================================

FGenericStartScreen::FGenericStartScreen(int max_progress)
	: FStartScreen(max_progress)
{
	// at this point we do not have a working texture manager yet, so we have to do the lookup via the file system
	int startup_lump = fileSystem.CheckNumForName("BOOTLOGO", FileSys::ns_graphics);

	StartupBitmap.Create(640 * 2, 480 * 2);
	ClearBlock(StartupBitmap, { 0, 0, 0, 255 }, 0, 0, 640 * 2, 480 * 2);
	// This also needs to work if the lump turns out to be unusable.
	if (startup_lump != -1)
	{
		auto iBackground = FImageSource::GetImage(startup_lump, false);
		if (iBackground)
		{
			Background = iBackground->GetCachedBitmap(nullptr, FImageSource::normal);
			if (Background.GetWidth() < 640 * 2 || Background.GetHeight() < 480 * 2)
				StartupBitmap.Blit(320 * 2 - Background.GetWidth()/2, 220 * 2 - Background.GetHeight() / 2, Background);
			else
				StartupBitmap.Blit(0, 0, Background, 640 * 2, 480 * 2);

		}
	}
	// keep what lies under the status line to redraw it between messages
	const int pitch = StartupBitmap.GetWidth();
	const auto pixels = (const RgbQuad*)StartupBitmap.GetPixels();
	StatusBackground.assign(pixels + StatusTop * pitch, pixels + (StatusTop + StatusHeight) * pitch);
}

//==========================================================================
//
// FGenericStartScreen :: LoadingStatus (UZBloom)
//
// Writes what is being loaded, centred above the progress bar.
//
//==========================================================================

void FGenericStartScreen::LoadingStatus(const char *message, int colors)
{
	const int pitch = StartupBitmap.GetWidth();
	auto pixels = (RgbQuad*)StartupBitmap.GetPixels();
	std::copy(StatusBackground.begin(), StatusBackground.end(), pixels + StatusTop * pitch);

	// width of the text in font pixels (the console font is 8 or 16 wide)
	int width = 0;
	const uint8_t *text = (const uint8_t*)message;
	while (int code = GetCharFromString(text))
	{
		const uint8_t *glyph = GetHexChar(code);
		width += (glyph && *glyph == 32) ? 16 : 8;
	}
	int x = (pitch - width * StatusScale) / 2;
	if (x < 0) x = 0;
	const int y = StatusTop + 4;
	const RgbQuad fg = { 0xd8, 0xd8, 0xd8, 255 };

	text = (const uint8_t*)message;
	while (int code = GetCharFromString(text))
	{
		const uint8_t *glyph = GetHexChar(code);
		if (!glyph) { x += 8 * StatusScale; continue; }
		const int bytes = *glyph++ == 32 ? 2 : 1;
		const int glyphwidth = 8 * bytes;
		if (x + glyphwidth * StatusScale > pitch) break;
		for (int row = 0; row < 16; ++row)
		{
			for (int col = 0; col < glyphwidth; ++col)
			{
				const uint8_t bits = glyph[row * bytes + col / 8];
				if (!(bits & (0x80 >> (col % 8)))) continue;
				for (int sy = 0; sy < StatusScale; ++sy)
					for (int sx = 0; sx < StatusScale; ++sx)
						pixels[(y + row * StatusScale + sy) * pitch + x + col * StatusScale + sx] = fg;
			}
		}
		x += glyphwidth * StatusScale;
	}
	if (StartupTexture)
		StartupTexture->CleanHardwareData(true);
}

//==========================================================================
//
// FGenericStartScreen :: Progress
//
// Bumps the progress meter one notch.
//
//==========================================================================

bool FGenericStartScreen::DoProgress(int advance)
{
	static auto argb = 0;
	static RgbQuad bcolor = { 255, 255, 255, 255 };
	if (!argb && bcolor.rgbReserved)
	{
		argb = Theme::getAccent().toBgra8();
		bcolor.rgbRed      = static_cast<unsigned char>(0xff&(argb>>16));
		bcolor.rgbGreen    = static_cast<unsigned char>(0xff&(argb>>8));
		bcolor.rgbBlue     = static_cast<unsigned char>(0xff&(argb>>0));
		bcolor.rgbReserved = static_cast<unsigned char>(0xff&(argb>>24));
	}

	if (CurPos < MaxPos)
	{
		int numnotches = 200 * 2;
		int notch_pos = ((CurPos + 1) * numnotches) / MaxPos;
		if (notch_pos != NotchPos)
		{ // Time to draw another notch.
			ClearBlock(StartupBitmap, bcolor, (320 - 100) * 2, 480 * 2 - 30, notch_pos, 4 * 2);
			NotchPos = notch_pos;
			if (StartupTexture)
				StartupTexture->CleanHardwareData(true);
		}
	}
	return FStartScreen::DoProgress(advance);
}


FStartScreen* CreateGenericStartScreen(int max_progress)
{
	return new FGenericStartScreen(max_progress);
}
