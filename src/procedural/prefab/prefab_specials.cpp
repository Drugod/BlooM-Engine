// SPDX-License-Identifier: GPL-3.0-or-later
// Numbers and names from src/playsim/actionspecials.h; argument meanings
// from the ZDoom action specials reference.
#include "prefab_specials.h"

#include <array>

namespace BloomProc::Prefab
{
namespace
{
constexpr Ref N = Ref::None, S = Ref::Tag, L = Ref::Line, T = Ref::Tid, A = Ref::Script, P = Ref::Poly;

struct Table
{
	std::array<SpecialInfo, 320> info{};

	void Add(Effect effect, Ref a0, Ref a1, Ref a2, Ref a3, Ref a4, std::initializer_list<int> numbers)
	{
		for (int n : numbers)
		{
			auto& i = info[size_t(n)];
			i.number = n;
			i.effect = effect;
			i.support = Support::Yes;
			i.args[0] = a0;
			i.args[1] = a1;
			i.args[2] = a2;
			i.args[3] = a3;
			i.args[4] = a4;
		}
	}
	void Refuse(Support why, std::initializer_list<int> numbers)
	{
		for (int n : numbers)
		{
			info[size_t(n)].number = n;
			info[size_t(n)].support = why;
		}
	}

	Table()
	{
		for (size_t n = 0; n < info.size(); ++n) info[n].number = int(n);
		info[0].support = Support::Yes;

		// doors
		Add(Effect::Door, S, N, N, N, N, {10, 11, 12, 13, 14, 105, 106, 202, 249, 274});
		info[13].lockArg = 3;
		info[202].lockArg = 4;
		// floors, ceilings, lifts, stairs, pillars, elevators, crushers
		Add(Effect::Move, S, N, N, N, N,
			{20, 21, 22, 23, 24, 25, 26, 27, 28, 29, 30, 31, 32, 35, 36, 37, 38, 40, 41, 42, 43, 44, 45, 46, 47, 60, 61, 62, 63, 64, 65,
				66, 67, 68, 69, 94, 95, 96, 97, 99, 104, 138, 168, 169, 172, 192, 193, 194, 195, 196, 197, 198, 199, 200, 201, 203, 204,
				205, 206, 207, 217, 228, 230, 231, 238, 239, 240, 241, 242, 245, 246, 247, 250, 251, 252, 253, 254, 255, 256, 257, 258,
				259, 260, 261, 262, 263, 264, 265, 266, 267, 268, 269, 270, 271, 272, 273, 275, 276, 279, 280, 284});
		info[37].heightArg = 2, info[37].heightNeg = 3;
		info[47].heightArg = 2, info[47].heightNeg = 3;
		info[68].heightArg = 2, info[68].heightNeg = 3, info[68].heightScale = 8;
		info[69].heightArg = 2, info[69].heightNeg = 3, info[69].heightScale = 8;
		info[279].heightArg = 2;
		info[280].heightArg = 2;
		// sector effects with a tag
		Add(Effect::None, S, N, N, N, N,
			{50, 54, 98, 110, 111, 112, 113, 114, 115, 116, 117, 140, 151, 159, 160, 170, 171, 185, 186, 187, 188, 189, 190, 209,
				210, 211, 212, 213, 214, 216, 218, 219, 220, 223, 224, 232, 233, 234, 277, 278, 34});
		Add(Effect::None, S, S, S, S, N, {118}); // Plane_Copy
		Add(Effect::None, L, S, N, N, N, {48});	 // Sector_Attach3dMidtex
		Add(Effect::None, S, T, N, N, N, {227}); // PointPush_SetForce
		// line effects with a line id
		Add(Effect::None, L, N, N, N, N, {16, 52, 53, 55, 56, 121, 150, 183, 184, 208, 221, 222, 281, 282});
		Add(Effect::None, L, L, N, N, N, {107, 156}); // portal targets
		// no references
		Add(Effect::None, N, N, N, N, N, {9, 15, 33, 49, 73, 109, 100, 101, 102, 103, 120, 157, 179, 181, 182, 191, 225, 248});
		info[120].args[4] = T; // Radius_Quake(..., tid)
		// things
		Add(Effect::None, T, N, N, N, N, {17, 18, 19, 79, 119, 127, 128, 130, 131, 132, 133, 134, 136, 175, 178, 180, 237});
		info[134].args[4] = T, info[136].args[4] = T, info[175].args[4] = T, info[178].args[4] = T;
		Add(Effect::None, T, N, N, T, N, {135, 137}); // Thing_Spawn(NoFog)(tid, type, angle, newtid)
		info[139] = info[135];
		info[139].number = 139; // Thing_SpawnFacing(tid, type, nofog, newtid)
		Add(Effect::None, T, T, N, N, N, {125, 176, 177, 229, 173});
		Add(Effect::None, N, N, N, T, N, {72}); // ThrustThing(angle, force, nolimit, tid)
		// teleports
		Add(Effect::Teleport, T, S, N, N, N, {70});
		info[70].tidArg = 0, info[70].tagArg = 1;
		Add(Effect::Teleport, T, N, S, N, N, {71});
		info[71].tidArg = 0, info[71].tagArg = 2;
		Add(Effect::Teleport, T, S, N, N, N, {154});
		info[154].tidArg = 0, info[154].tagArg = 1;
		Add(Effect::Teleport, T, S, N, N, N, {39});
		info[39].tidArg = 0, info[39].tagArg = 1;
		Add(Effect::None, T, T, N, N, N, {76});
		Add(Effect::None, T, T, T, N, N, {77});
		Add(Effect::None, S, T, T, N, T, {78});
		Add(Effect::Teleport, L, L, N, N, N, {215}); // Teleport_Line: same distance, not modelled as a jump
		info[215].effect = Effect::None;
		// exits
		Add(Effect::Exit, N, N, N, N, N, {74, 75, 243, 244});

		// polyobjects (FASE 1.6, part 2): their numbers are renumbered in each copy like tags
		Add(Effect::None, P, P, N, L, N, {1});				 // Polyobj_StartLine(po, mirror, sound, lineid)
		Add(Effect::None, P, N, P, N, L, {5});				 // Polyobj_ExplicitLine(po, order, mirror, sound, lineid)
		Add(Effect::None, P, N, N, N, N, {2, 3, 4, 6, 7, 8, 87, 90, 91, 92, 93, 283});
		Add(Effect::None, P, N, T, N, N, {59, 86});			 // Polyobj_(OR_)MoveToSpot(po, speed, tid)
		Add(Effect::None, P, N, N, N, N, {88, 89});			 // Polyobj_(OR_)MoveTo(po, speed, x, y)
		info[88].pointArg = 2, info[89].pointArg = 2;
		// ACS scripts of the piece (FASE 1.6, part 2): the script number (or the name in arg0str) and the map
		Add(Effect::None, A, N, N, N, N, {80, 81, 82, 83, 84, 85, 226});
		for (int n : {80, 81, 82, 83, 85, 226}) info[size_t(n)].mapArg = 1;
		for (int n : {80, 83, 84, 85, 226}) info[size_t(n)].effect = Effect::Script;
		info[83].lockArg = 4, info[85].lockArg = 4;
		Refuse(Support::Acs, {158}); // FS_Execute (FraggleScript)
		Refuse(Support::Portal, {51, 57, 301});
	}
};

const Table& Specials()
{
	static const Table table;
	return table;
}
}

const SpecialInfo& FindSpecial(int number)
{
	static const SpecialInfo unknown{};
	if (number < 0 || size_t(number) >= Specials().info.size()) return unknown;
	return Specials().info[size_t(number)];
}

const char* SupportName(Support support)
{
	switch (support)
	{
	case Support::Yes: return "supported";
	case Support::Polyobject: return "polyobject";
	case Support::Acs: return "ACS";
	case Support::Portal: return "portal";
	default: return "unknown";
	}
}
}
