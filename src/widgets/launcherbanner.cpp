/*
** launcherbanner.cpp
**
**
**
**---------------------------------------------------------------------------
**
** Copyright 2024 Magnus Norddahl
** Copyright 2025 GZDoom Maintainers and Contributors
** Copyright 2025-2026 UZDoom Maintainers and Contributors
**
** SPDX-License-Identifier: GPL-3.0-or-later
**
**---------------------------------------------------------------------------
**
*/

// UZBloom (2026-12-05, asked by the project owner): the flag colours of the banner (-pride, ui_colors and
// ui_color_mix) were taken out; the banner is the logo on the background of the theme.

#include <zwidget/core/image.h>
#include <zwidget/widgets/imagebox/imagebox.h>

#include "launcherbanner.h"
#include "themedata.h"

LauncherBanner::LauncherBanner(Widget* parent) : Widget(parent)
{
	auto bg = Theme::getHeader(COLOR_BACKGROUND);
	Logo = new ImageBox(this);
	auto imgsrc = Theme::getMode() == LIGHT ? "ui/banner-light.png" : "ui/banner-dark.png";
	Logo->SetImage(Image::LoadResource(imgsrc));
	Logo->SetImageAnchor(Theme::getAnchor());
	Logo->SetImageScale(Theme::getScale());
	this->SetStyleColor("background-color", bg);
}

double LauncherBanner::GetPreferredHeight()
{
	return Logo->GetPreferredHeight();
}

void LauncherBanner::OnGeometryChanged()
{
	Logo->SetFrameGeometry(0, 0, GetWidth(), GetPreferredHeight());
}
