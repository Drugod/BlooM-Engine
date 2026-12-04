// SPDX-License-Identifier: GPL-3.0-or-later
// The prefab validator of the engine compiled to WebAssembly for Prefab Forge
// (FASE 1.5): one entry point that takes a map name and a TEXTMAP and returns
// the verdict as JSON, exactly as uzb_prefab serve (prefab_check.cpp). Built and
// embedded in prefabforge/index.html by src/procedural/tests/build_prefab_wasm.py.
#include "prefab_check.h"

#include <exception>
#include <string>

// jump: the highest ledge the player climbs by jumping, as PROCINFO jump (0: no jumping)
extern "C" const char* uzb_check(const char* name, const char* textmap, int jump)
{
	static std::string out;
	try
	{
		BloomProc::Prefab::PrefabEnv env;
		env.jump = jump;
		out = BloomProc::Prefab::CheckJson(name, textmap, env);
	}
	catch (const std::exception& e)
	{
		out = "{\"error\":" + BloomProc::Prefab::JsonString(e.what()) + "}";
	}
	return out.c_str();
}
