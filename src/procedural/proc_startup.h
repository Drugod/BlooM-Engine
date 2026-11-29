// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <string>
namespace BloomProc
{
// Empty when disabled. Called only after the original IWAD selection has succeeded.
std::string PrepareStartup(const char* iwadAutoname);
void ValidateLoadedResources();
bool Enabled();
const char* StartupMap();
}
