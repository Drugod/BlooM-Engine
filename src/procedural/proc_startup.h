// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "proc_provider.h"
#include <string>
#include <vector>
namespace BloomProc
{
// Resource WADs the session needs at file system initialisation (the data
// sections Obsidian v20 merges into its output in DOOM.all_done).
std::vector<std::string> SessionResourceFiles();
bool PrepareSession(const char* iwadAutoname);
void ResetSession();
WadHandle FindPreparedMap(const char* name);
const MapDescriptor* PreparedDescriptor(const char* name);
bool PrepareTransition(const char* from, const char* to);
bool RejectUnsupported(const char* operation);
bool Enabled();
const char* StartupMap();
}
