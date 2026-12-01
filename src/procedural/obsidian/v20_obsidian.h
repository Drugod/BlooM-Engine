// SPDX-License-Identifier: GPL-3.0-or-later
// C++ port of the matching helpers of Obsidian v20 scripts/obsidian.lua.
// Copyright (C) 2006-2017 Andrew Apted and the Obsidian team.
// GPL-2.0-or-later, used under the GPLv3 option.
#pragma once

#include "v20_util.h"

namespace BloomProc::Obsidian::V20
{
bool ob_match_word_or_table(const Value& tab, const Value& conf);
bool ob_match_game(Context& c, Table* T);
bool ob_match_engine(Context& c, Table* T);
bool ob_match_port(Context& c, Table* T);
bool ob_match_level_theme(Context& c, Table* LEVEL, Table* T, const Value& override = {});
bool ob_match_feature(Context& c, Table* T);
}
