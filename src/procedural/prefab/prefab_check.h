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
// behavior: the compiled scripts of the piece (BEHAVIOR), when it has them (FASE 1.6, part 2)
std::string CheckJson(const std::string& name, const std::string& textmap, const PrefabEnv& env = {},
	const std::vector<uint8_t>* behavior = nullptr);
}
