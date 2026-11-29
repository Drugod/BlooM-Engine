// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "proc_provider.h"
namespace BloomProc
{
bool PrepareSession(const char* iwadAutoname);
void ResetSession();
WadHandle FindPreparedMap(const char* name);
const MapDescriptor* PreparedDescriptor(const char* name);
bool PrepareTransition(const char* from, const char* to);
bool RejectUnsupported(const char* operation);
bool Enabled();
const char* StartupMap();
}
