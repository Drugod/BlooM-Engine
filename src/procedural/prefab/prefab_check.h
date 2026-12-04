// SPDX-License-Identifier: GPL-3.0-or-later
// The verdict of the prefab validator as JSON (FASE 1.5): the diagnostics of
// MakePrefab plus what Prefab Forge draws (accepted connectors, control
// sectors, sectors not reached from the first connector and the lines between).
#pragma once

#include "prefab.h"

#include <string>

namespace BloomProc::Prefab
{
std::string JsonString(const std::string& s);
std::string CheckJson(const std::string& name, const std::string& textmap, const PrefabEnv& env = {});
}
