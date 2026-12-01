// SPDX-License-Identifier: GPL-3.0-or-later
// UZBloom automated playtest (FASE 1.4.5): plays a procedural map with the
// player's own controls (move, turn, use, fire), under the normal rules of
// the game: no cheats, no teleporting the player, no rule changes.
#pragma once

struct usercmd_t;

namespace BloomProc
{
// -procautoplay (or uzb_autoplay 1): fills the ticcmd of the console player
// while a procedural map is being played; true when it did
bool AutoplayTiccmd(usercmd_t* cmd);
}
