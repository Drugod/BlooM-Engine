// SPDX-License-Identifier: GPL-3.0-or-later
// The prefab validator of the engine compiled to WebAssembly for Prefab Forge
// (FASE 1.5): one entry point that takes a map name and a TEXTMAP and returns
// the verdict as JSON, exactly as uzb_prefab serve (prefab_check.cpp). Built and
// embedded in prefabforge/index.html by src/procedural/tests/build_prefab_wasm.py.
#include "prefab_check.h"

#include <exception>
#include <string>
#include <vector>

// jump: the highest ledge the player climbs by jumping, as PROCINFO jump (0: no jumping)
// behavior, size: the compiled scripts of the piece (BEHAVIOR; FASE 1.6, part 2), or none (null, 0)
extern "C" const char* uzb_check_scripts(const char* name, const char* textmap, int jump, const unsigned char* behavior, int size)
{
	static std::string out;
	try
	{
		BloomProc::Prefab::PrefabEnv env;
		env.jump = jump;
		const std::vector<uint8_t> bytes = behavior && size > 0 ? std::vector<uint8_t>(behavior, behavior + size) : std::vector<uint8_t>{};
		out = BloomProc::Prefab::CheckJson(name, textmap, env, behavior && size > 0 ? &bytes : nullptr);
	}
	catch (const std::exception& e)
	{
		out = "{\"error\":" + BloomProc::Prefab::JsonString(e.what()) + "}";
	}
	return out.c_str();
}

extern "C" const char* uzb_check(const char* name, const char* textmap, int jump)
{
	return uzb_check_scripts(name, textmap, jump, nullptr, 0);
}
