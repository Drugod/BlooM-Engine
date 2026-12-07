// SPDX-License-Identifier: GPL-3.0-or-later
// Contract tests of the prefab assembler (FASE 1.5).
#include "../prefab/prefab_assembler.h"

#include <cmath>
#include <cstdio>
#include <sstream>
#include <string>
#include <tuple>
#include <vector>

using namespace BloomProc::Prefab;

namespace
{
int failures = 0;
void Expect(bool ok, const std::string& what)
{
	if (!ok)
	{
		++failures;
		std::printf("FAIL: %s\n", what.c_str());
	}
}

bool HasCode(const Prefab& p, const char* code)
{
	for (const auto& d : p.diags)
		if (d.code == code) return true;
	return false;
}

// A rectangular room: corners (0,0)-(w,h), connectors on the sides in conns
// ("N", "E", "S", "W"; lowercase: a door), with extra UDMF text appended.
std::string Room(const std::string& kind, const std::string& zone, int w, int h, const std::string& conns, int floor = 0, int ceil = 128,
	const std::string& extra = {}, const std::string& role = "any")
{
	std::ostringstream t;
	t << "namespace = \"zdoom\";\n";
	t << "thing { x = " << w / 2 << "; y = " << h / 2 << "; type = 32740; user_kind = \"" << kind << "\"; user_zone = \"" << zone << "\"; user_role = \"" << role
	  << "\"; }\n";
	t << "vertex { x = 0.0; y = 0.0; }\nvertex { x = 0.0; y = " << h << ".0; }\nvertex { x = " << w << ".0; y = " << h << ".0; }\nvertex { x = " << w
	  << ".0; y = 0.0; }\n";
	const char* side[4] = {"W", "N", "E", "S"};
	for (int i = 0; i < 4; ++i)
	{
		t << "linedef { v1 = " << i << "; v2 = " << (i + 1) % 4 << "; sidefront = " << i << "; blocking = true;";
		if (conns.find(side[i]) != std::string::npos) t << " user_conn = \"open\";";
		// a lowercase side: a door
		else if (conns.find(char(side[i][0] + 32)) != std::string::npos) t << " user_conn = \"door\";";
		t << " }\n";
	}
	for (int i = 0; i < 4; ++i) t << "sidedef { sector = 0; texturemiddle = \"WALL" << i << "\"; offsetx = 3; }\n";
	t << "sector { heightfloor = " << floor << "; heightceiling = " << ceil << "; texturefloor = \"FLOOR\"; textureceiling = \"CEIL\"; lightlevel = 160; }\n";
	t << extra;
	return t.str();
}

void TestUdmf()
{
	const std::string text = "namespace = \"zdoom\";\nvertex { x = 1.5; y = -2; user_foo = \"a\\\"b\"; zfloor = 8.0; }\n"
							 "linedef { v1 = 0; v2 = 0; sidefront = 0; strangefield = 0x10; dontpegtop = true; }\n// comment\n/* block */\n"
							 "sidedef { sector = 0; scalex_mid = 0.5; }\nsector { heightfloor = 0; heightceiling = 64; moreids = \"3 4\"; }\n";
	const UdmfDoc d = ParseUdmf(text);
	Expect(d.vertices.size() == 1 && d.lines.size() == 1 && d.sides.size() == 1 && d.sectors.size() == 1, "udmf: block counts");
	Expect(d.vertices[0].Str("user_foo") == "a\"b", "udmf: escaped string");
	Expect(d.lines[0].Num("strangefield") == 16, "udmf: hex number");
	const UdmfDoc e = ParseUdmf(WriteUdmf(d));
	Expect(WriteUdmf(e) == WriteUdmf(d), "udmf: write and read again keeps every field");
	Expect(e.sides[0].Num("scalex_mid") == 0.5 && e.vertices[0].Num("zfloor") == 8 && e.lines[0].Flag("dontpegtop"), "udmf: unknown and known fields kept");
	const auto wad = WriteWad({{"PF01", {}}, {"TEXTMAP", std::vector<uint8_t>(text.begin(), text.end())}, {"ENDMAP", {}}});
	const auto maps = UdmfMaps(ReadWad(wad));
	Expect(maps.size() == 1 && maps[0].first == "PF01" && maps[0].second == text, "wad: map round trip");
}

void TestValidator()
{
	const Prefab ok = MakePrefab("t", "OK", Room("room", "doom", 256, 256, "NS"), {});
	Expect(ok.valid && ok.usable && ok.conns.size() == 2, "validator: a plain room is valid with two connectors");
	{
		// "sideback = -1" written out (as Prefab Forge 0.6 did) is a one-sided line, not a second side
		std::string text = Room("room", "doom", 256, 256, "NS");
		for (size_t at = 0; (at = text.find("blocking = true;", at)) != std::string::npos; at += 32) text.replace(at, 16, "sideback = -1; blocking = true;");
		const Prefab minus = MakePrefab("t", "OKM", text, {});
		Expect(minus.valid && minus.conns.size() == 2 && !minus.doc.lines[0].Has("sideback"), "validator: sideback = -1 is a one-sided line");
	}
	if (ok.conns.size() == 2)
	{
		// the south connector (3 -> 0) faces down
		const auto& c = ok.conns[1];
		Expect(std::fabs(c.n.x) < 1e-9 && std::fabs(c.n.y + 1) < 1e-9, "validator: outward normal of the south connector");
	}
	std::string noInfo = Room("room", "doom", 256, 256, "N");
	noInfo.replace(noInfo.find("type = 32740"), 12, "type = 1");
	Expect(HasCode(MakePrefab("t", "A", noInfo, {}), "NoInfo"), "validator: missing info thing");
	Expect(HasCode(MakePrefab("t", "B", Room("room", "doom", 256, 256, ""), {}), "NoConnector"), "validator: room without connectors");
	// the connectors the author marks are respected: problems are warnings; the player needs 32 units to pass
	const Prefab narrow = MakePrefab("t", "C", Room("room", "doom", 256, 32, "E"), {});
	Expect(narrow.valid && HasCode(narrow, "NarrowConnector") && narrow.conns.size() == 1, "validator: a connector of 32 is a narrow joint (warning)");
	const Prefab tiny = MakePrefab("t", "C2", Room("room", "doom", 256, 16, "E"), {});
	Expect(HasCode(tiny, "NarrowConnector") && HasCode(tiny, "NoConnector") && tiny.conns.empty(), "validator: a connector of 16 stays marked but is not used");
	std::string withSpecial = Room("room", "doom", 256, 256, "N");
	withSpecial.replace(withSpecial.find("user_conn = \"open\";"), 19, "user_conn = \"open\"; special = 243; playeruse = true;");
	const Prefab sw = MakePrefab("t", "C3", withSpecial, {});
	Expect(sw.valid && HasCode(sw, "ConnectorSpecial") && sw.conns.size() == 1, "validator: a connector with a special is a warning");
	// headroom: under 72 a warning (the player crouches under 56), under the passage height an error
	const Prefab low = MakePrefab("t", "D", Room("room", "doom", 256, 256, "N", 0, 64), {});
	Expect(low.valid && HasCode(low, "LowConnector") && low.conns.size() == 1, "validator: a low connector (64) is a warning");
	const Prefab crouchOnly = MakePrefab("t", "D2", Room("room", "doom", 256, 256, "N", 0, 40), {});
	Expect(crouchOnly.valid && HasCode(crouchOnly, "LowConnector"), "validator: a connector of 40 is passable crouching");
	PrefabEnv standing;
	standing.crouch = false;
	const Prefab stand40 = MakePrefab("t", "D3", Room("room", "doom", 256, 256, "N", 0, 40), standing);
	Expect(HasCode(stand40, "LowConnector") && stand40.conns.empty() && HasCode(stand40, "NoConnector"), "validator: without crouching a connector of 40 stays marked but is not used");
	const Prefab low20 = MakePrefab("t", "D4", Room("room", "doom", 256, 256, "N", 0, 20), {});
	Expect(HasCode(low20, "LowConnector") && low20.conns.empty(), "validator: a connector of 20 stays marked but is not used");
	std::string poly = Room("room", "doom", 256, 256, "N");
	poly.replace(poly.find("blocking = true; }"), 18, "blocking = true; special = 1; arg0 = 1; }");
	// since FASE 1.6 part 2 polyobjects are supported: lines without their anchor and start spot are an error
	Expect(HasCode(MakePrefab("t", "E", poly, {}), "BadPolyobject"), "validator: polyobject lines without anchor and spot");
	std::string acs = Room("room", "doom", 256, 256, "N");
	acs.replace(acs.find("blocking = true; }"), 18, "blocking = true; special = 80; arg0 = 1; }");
	// since FASE 1.6 part 2 a piece runs its own scripts: without a BEHAVIOR the script is missing
	Expect(HasCode(MakePrefab("t", "F", acs, {}), "ScriptMissing"), "validator: ACS without BEHAVIOR");
	std::string dangling = Room("room", "doom", 256, 256, "N");
	dangling.replace(dangling.find("blocking = true; }"), 18, "blocking = true; special = 62; arg0 = 7; playeruse = true; }");
	Expect(HasCode(MakePrefab("t", "G", dangling, {}), "DanglingReference"), "validator: tag without sector");
	std::string unknownSpecial = Room("room", "doom", 256, 256, "N");
	unknownSpecial.replace(unknownSpecial.find("blocking = true; }"), 18, "blocking = true; special = 299; arg0 = 7; }");
	Expect(HasCode(MakePrefab("t", "H", unknownSpecial, {}), "UnsupportedSpecial"), "validator: unknown special refused");
	// two sectors, the second one 64 units up: its connector is unreachable
	const std::string two = "namespace = \"zdoom\";\nthing { x = 64; y = 64; type = 32740; user_kind = \"room\"; }\n"
							"vertex { x = 0.0; y = 0.0; }\nvertex { x = 0.0; y = 128.0; }\nvertex { x = 128.0; y = 128.0; }\nvertex { x = 128.0; y = 0.0; }\n"
							"vertex { x = 256.0; y = 128.0; }\nvertex { x = 256.0; y = 0.0; }\n"
							"linedef { v1 = 0; v2 = 1; sidefront = 0; user_conn = \"open\"; }\nlinedef { v1 = 1; v2 = 2; sidefront = 1; }\n"
							"linedef { v1 = 2; v2 = 3; sidefront = 2; sideback = 3; twosided = true; }\nlinedef { v1 = 3; v2 = 0; sidefront = 4; }\n"
							"linedef { v1 = 2; v2 = 4; sidefront = 5; }\nlinedef { v1 = 4; v2 = 5; sidefront = 6; user_conn = \"open\"; }\nlinedef { v1 = 5; v2 = 3; sidefront = 7; }\n"
							"sidedef { sector = 0; texturemiddle = \"W\"; }\nsidedef { sector = 0; texturemiddle = \"W\"; }\nsidedef { sector = 0; texturebottom = \"W\"; }\n"
							"sidedef { sector = 1; }\nsidedef { sector = 0; texturemiddle = \"W\"; }\nsidedef { sector = 1; texturemiddle = \"W\"; }\n"
							"sidedef { sector = 1; texturemiddle = \"W\"; }\nsidedef { sector = 1; texturemiddle = \"W\"; }\n"
							"sector { heightfloor = 0; heightceiling = 256; }\nsector { heightfloor = 64; heightceiling = 256; }\n";
	const Prefab up = MakePrefab("t", "I", two, {});
	// (2026-12-04) two groups of connectors: a warning; the piece is valid, the low connector is the start group
	Expect(up.valid && up.groups == 2 && HasCode(up, "ConnectorGroups") && !HasCode(up, "Unreachable") && up.conns.size() == 2 &&
			up.conns[0].group != up.conns[1].group,
		"validator: a ledge 64 units up: two groups of connectors (a warning)");
	std::string lift = two;
	lift.replace(lift.find("sector { heightfloor = 64; heightceiling = 256; }"), 49, "sector { heightfloor = 64; heightceiling = 256; id = 5; }");
	lift.replace(lift.find("linedef { v1 = 3; v2 = 0; sidefront = 4; }"), 42, "linedef { v1 = 3; v2 = 0; sidefront = 4; special = 62; arg0 = 5; playeruse = true; }");
	const Prefab withLift = MakePrefab("t", "J", lift, {});
	Expect(withLift.valid && withLift.groups == 1, "validator: a lift (Plat_DownWaitUpStay) makes the ledge reachable");

	// a chasm (Damage_InstantDeath, floor -216) between two floors: it kills on its own floor only, so a solid 3D
	// floor over it is a walkway (the bridges of BlooM)
	const std::string bridge = "vertex { x = 1000.0; y = 0.0; }\nvertex { x = 1000.0; y = 64.0; }\nvertex { x = 1064.0; y = 64.0; }\nvertex { x = 1064.0; y = 0.0; }\n"
							   "linedef { v1 = 8; v2 = 9; sidefront = 11; special = 160; arg0 = 9; arg1 = 1; }\nlinedef { v1 = 9; v2 = 10; sidefront = 12; }\n"
							   "linedef { v1 = 10; v2 = 11; sidefront = 13; }\nlinedef { v1 = 11; v2 = 8; sidefront = 14; }\n"
							   "sidedef { sector = 3; texturemiddle = \"W\"; }\nsidedef { sector = 3; }\nsidedef { sector = 3; }\nsidedef { sector = 3; }\n"
							   "sector { heightfloor = -8; heightceiling = 0; texturefloor = \"F\"; textureceiling = \"F\"; }\n";
	const std::string chasm = "namespace = \"zdoom\";\nthing { x = 64; y = 64; type = 32740; user_kind = \"room\"; }\n"
							  "vertex { x = 0.0; y = 0.0; }\nvertex { x = 0.0; y = 128.0; }\nvertex { x = 128.0; y = 128.0; }\nvertex { x = 128.0; y = 0.0; }\n"
							  "vertex { x = 256.0; y = 128.0; }\nvertex { x = 256.0; y = 0.0; }\nvertex { x = 384.0; y = 128.0; }\nvertex { x = 384.0; y = 0.0; }\n"
							  "linedef { v1 = 0; v2 = 1; sidefront = 0; user_conn = \"open\"; }\nlinedef { v1 = 1; v2 = 2; sidefront = 1; }\n"
							  "linedef { v1 = 2; v2 = 3; sidefront = 2; sideback = 3; twosided = true; }\nlinedef { v1 = 3; v2 = 0; sidefront = 4; }\n"
							  "linedef { v1 = 2; v2 = 4; sidefront = 5; }\nlinedef { v1 = 4; v2 = 5; sidefront = 6; sideback = 7; twosided = true; }\n"
							  "linedef { v1 = 5; v2 = 3; sidefront = 8; }\nlinedef { v1 = 4; v2 = 6; sidefront = 9; }\n"
							  "linedef { v1 = 6; v2 = 7; sidefront = 10; user_conn = \"open\"; }\nlinedef { v1 = 7; v2 = 5; sidefront = 11; }\n"
							  "sidedef { sector = 0; texturemiddle = \"W\"; }\nsidedef { sector = 0; texturemiddle = \"W\"; }\nsidedef { sector = 0; }\n"
							  "sidedef { sector = 1; }\nsidedef { sector = 0; texturemiddle = \"W\"; }\nsidedef { sector = 1; texturemiddle = \"W\"; }\n"
							  "sidedef { sector = 1; }\nsidedef { sector = 2; }\nsidedef { sector = 1; texturemiddle = \"W\"; }\nsidedef { sector = 2; texturemiddle = \"W\"; }\n"
							  "sidedef { sector = 2; texturemiddle = \"W\"; }\nsidedef { sector = 2; texturemiddle = \"W\"; }\n"
							  "sector { heightfloor = 0; heightceiling = 128; }\nsector { heightfloor = -216; heightceiling = 128; special = 115; id = 9; texturefloor = \"F_SKY1\"; }\n"
							  "sector { heightfloor = 0; heightceiling = 128; }\n";
	{
		const Prefab cut = MakePrefab("t", "K", chasm, {});
		Expect(cut.valid && cut.groups == 2 && HasCode(cut, "ConnectorGroups"), "validator: a deadly chasm cuts the way (two groups)");
	}
	std::string bridged = chasm + bridge;
	// the control sector takes sidedefs 12-15 and vertices 8-11 (after the 12 sidedefs of the room)
	for (const auto& [from, to] : std::vector<std::pair<std::string, std::string>>{{"sidefront = 11; special", "sidefront = 12; special"}, {"sidefront = 12; }\nlinedef { v1 = 10", "sidefront = 13; }\nlinedef { v1 = 10"}, {"sidefront = 13; }\nlinedef { v1 = 11; v2 = 8", "sidefront = 14; }\nlinedef { v1 = 11; v2 = 8"}, {"v1 = 11; v2 = 8; sidefront = 14; }", "v1 = 11; v2 = 8; sidefront = 15; }"}})
		bridged.replace(bridged.find(from), from.size(), to);
	const Prefab overChasm = MakePrefab("t", "L", bridged, {});
	Expect(overChasm.valid && overChasm.conns.size() == 2, "validator: a solid 3D floor over a deadly chasm is a walkway");
	// a connector in front of the chasm: refused without the walkway, accepted on it
	std::string pit = Room("room", "doom", 256, 256, "N", -216, 128);
	pit.replace(pit.find("lightlevel = 160; }"), 19, "lightlevel = 160; special = 115; id = 9; }");
	const Prefab bare = MakePrefab("t", "M", pit, {});
	Expect(HasCode(bare, "DeadlyConnector") && !HasCode(bare, "BadConnector"), "validator: a connector in front of a deadly pit is a warning (the author decides)");
	std::string walk = pit + "vertex { x = 1000.0; y = 0.0; }\nvertex { x = 1000.0; y = 64.0; }\nvertex { x = 1064.0; y = 64.0; }\nvertex { x = 1064.0; y = 0.0; }\n"
							 "linedef { v1 = 4; v2 = 5; sidefront = 4; special = 160; arg0 = 9; arg1 = 1; }\nlinedef { v1 = 5; v2 = 6; sidefront = 5; }\n"
							 "linedef { v1 = 6; v2 = 7; sidefront = 6; }\nlinedef { v1 = 7; v2 = 4; sidefront = 7; }\n"
							 "sidedef { sector = 1; texturemiddle = \"W\"; }\nsidedef { sector = 1; }\nsidedef { sector = 1; }\nsidedef { sector = 1; }\n"
							 "sector { heightfloor = -8; heightceiling = 0; }\n";
	const Prefab onWalk = MakePrefab("t", "N", walk, {});
	Expect(onWalk.valid && onWalk.conns.size() == 1 && std::fabs(onWalk.conns[0].floor) < 1e-9, "validator: a connector over a deadly pit stands on its walkway");
}

// texture coordinate of a flat at p (hw_flats.cpp): R(-angle) (x, -y) + panning
std::pair<double, double> FlatUV(double x, double y, double angle, double ox, double oy)
{
	const double phi = -angle * 3.14159265358979323846 / 180;
	const double fx = x, fy = -y;
	return {fx * std::cos(phi) - fy * std::sin(phi) + ox, fx * std::sin(phi) + fy * std::cos(phi) + oy};
}

void TestTransform()
{
	std::string text = Room("room", "doom", 256, 256, "N", 0, 128,
		"");
	text.replace(text.find("lightlevel = 160;"), 17, "lightlevel = 160; rotationfloor = 30; xpanningfloor = 5; ypanningfloor = -7; floorplane_a = 0.1; floorplane_b = 0.2; floorplane_c = 1; floorplane_d = -3;");
	const Prefab p = MakePrefab("t", "T", text, {});
	Expect(p.valid, "transform: test prefab valid");
	for (int rot = 0; rot < 4; ++rot)
	{
		Xform xf;
		xf.rot = rot;
		xf.dx = 1000.5;
		xf.dy = -337;
		xf.dz = 40;
		UdmfDoc out;
		IdAllocator ids;
		Instance(p, xf, ids, out);
		const Block& s0 = p.doc.sectors[0];
		const Block& s1 = out.sectors[0];
		for (const auto& q : {std::pair{10.0, 20.0}, std::pair{200.0, 7.0}})
		{
			const auto a = FlatUV(q.first, q.second, s0.Num("rotationfloor"), s0.Num("xpanningfloor"), s0.Num("ypanningfloor"));
			const Vec2 w = xf.Apply({q.first, q.second});
			const auto b = FlatUV(w.x, w.y, s1.Num("rotationfloor"), s1.Num("xpanningfloor"), s1.Num("ypanningfloor"));
			Expect(std::fabs(a.first - b.first) < 1e-3 && std::fabs(a.second - b.second) < 1e-3, "transform: flat stays aligned, rotation " + std::to_string(rot));
			// the plane gives the same height (+dz) at the moved point
			const double z0 = -(0.1 * q.first + 0.2 * q.second - 3) / 1;
			const double z1 = -(s1.Num("floorplane_a") * w.x + s1.Num("floorplane_b") * w.y + s1.Num("floorplane_d")) / s1.Num("floorplane_c");
			Expect(std::fabs(z1 - (z0 + 40)) < 1e-3, "transform: slope plane follows the prefab, rotation " + std::to_string(rot));
		}
		Expect(out.sectors[0].Num("heightfloor") == 40, "transform: height offset");
	}
}

Catalog TestCatalog()
{
	std::vector<Prefab> list;
	const std::string door = "";
	list.push_back(MakePrefab("t", "R1", Room("room", "doom", 256, 256, "NeSw"), {}));
	list.push_back(MakePrefab("t", "R2", Room("room", "blood", 384, 256, "NS", 32, 200), {}));
	list.push_back(MakePrefab("t", "R3", Room("room", "doom", 512, 384, "nEw", -24, 160), {}));
	list.push_back(MakePrefab("t", "R4", Room("room", "blood", 192, 320, "SE"), {}));
	list.push_back(MakePrefab("t", "R5", Room("section", "neutral", 448, 448, "NESW", 8, 256), {}));
	list.push_back(MakePrefab("t", "H1", Room("hallway", "neutral", 128, 384, "nS"), {}));
	list.push_back(MakePrefab("t", "J1", Room("junction", "neutral", 192, 192, "NeSw"), {}));
	// an exit room: exit switch on the north wall
	std::string exitRoom = Room("room", "doom", 256, 192, "S", 0, 128, "", "exit");
	exitRoom.replace(exitRoom.find("v1 = 1; v2 = 2; sidefront = 1; blocking = true;"), 47, "v1 = 1; v2 = 2; sidefront = 1; blocking = true; special = 243; playeruse = true;");
	list.push_back(MakePrefab("t", "X1", exitRoom, {}));
	// decor: an actor group and an island
	list.push_back(MakePrefab("t", "D1",
		"namespace = \"zdoom\";\nthing { x = 0; y = 0; type = 32740; user_kind = \"decor\"; user_zone = \"blood\"; user_target = \"doom\"; }\n"
		"thing { x = 8; y = 0; type = 2035; skill1 = true; skill2 = true; skill3 = true; skill4 = true; skill5 = true; single = true; }\n"
		"thing { x = -8; y = 8; type = 34; skill1 = true; skill2 = true; skill3 = true; skill4 = true; skill5 = true; single = true; }\n",
		{}));
	list.push_back(MakePrefab("t", "D2",
		"namespace = \"zdoom\";\nthing { x = 16; y = 16; type = 32740; user_kind = \"decor\"; user_zone = \"doom\"; user_target = \"blood\"; }\n"
		"vertex { x = 0.0; y = 0.0; }\nvertex { x = 0.0; y = 32.0; }\nvertex { x = 32.0; y = 32.0; }\nvertex { x = 32.0; y = 0.0; }\n"
		"linedef { v1 = 0; v2 = 1; sidefront = 0; }\nlinedef { v1 = 1; v2 = 2; sidefront = 1; }\nlinedef { v1 = 2; v2 = 3; sidefront = 2; }\nlinedef { v1 = 3; v2 = 0; sidefront = 3; }\n"
		"sidedef { sector = 0; texturemiddle = \"TOMB\"; }\nsidedef { sector = 0; texturemiddle = \"TOMB\"; }\nsidedef { sector = 0; texturemiddle = \"TOMB\"; }\nsidedef { sector = 0; texturemiddle = \"TOMB\"; }\n"
		"sector { heightfloor = 16; heightceiling = 128; texturefloor = \"TOMBTOP\"; }\n",
		{}));
	for (const auto& p : list)
		if (!p.valid)
			for (const auto& d : p.diags) std::printf("  %s: %s %s\n", p.id.c_str(), d.code.c_str(), d.message.c_str());
	return MakeCatalog(std::move(list));
}

void TestAssembler()
{
	const Catalog c = TestCatalog();
	Expect(c.usable == int(c.prefabs.size()), "assembler: every test prefab usable");
	AssembleOptions o = ParseAssembleOptions({{"zones", "doom:1,blood:1"}, {"keys", "5:2:DOORBLU,6:3:DOORYEL,13:1:DOORRED"}, {"door", "BIGDOOR2"},
		{"doortrack", "DOORTRAK"}, {"monsters", "3004:4,9:3,3001:4:2"}, {"items", "2011:3,2007:2"}, {"overlay.doom", "MIDVINE1,MIDVINE2"},
		{"overlay.blood", "MIDGRATE"}, {"overlaydensity", "0.5"}, {"exitwall", "STARTAN2"}, {"exitswitch", "SW1EXIT"}});
	bool threw = false;
	try
	{
		ParseAssembleOptions({{"bogus", "1"}});
	}
	catch (const std::exception&)
	{
		threw = true;
	}
	Expect(threw, "options: unknown option refused");
	int ok = 0, total = 0, closets = 0, locks = 0, overlays = 0, islands = 0, groups = 0, firstTry = 0;
	double ms = 0;
	for (uint64_t seed = 1; seed <= 150; ++seed)
		for (int level = 1; level <= 7; level += 3)
		{
			o.seed = seed;
			o.level = level;
			const auto a = Assemble(c, o);
			const auto b = Assemble(c, o);
			++total;
			ok += a.ok;
			firstTry += a.ok && a.attempt == 0;
			closets += a.stats.exitCloset;
			locks += a.stats.locks;
			overlays += a.stats.overlays;
			islands += a.stats.decorIslands;
			groups += a.stats.decorActors;
			ms += a.ms;
			Expect(WriteUdmf(a.doc) == WriteUdmf(b.doc), "assembler: deterministic, seed " + std::to_string(seed));
			if (!a.ok) std::printf("  seed %llu level %d: %s\n", static_cast<unsigned long long>(seed), level, a.report.c_str());
			// the output reads back as a valid UDMF map
			const UdmfDoc again = ParseUdmf(WriteUdmf(a.doc));
			Expect(again.lines.size() == a.doc.lines.size(), "assembler: output parses");
		}
	std::printf("assembler: %d/%d verified (%d first try), %.2f ms per map; locks %d, exit closets %d, overlays %d, decor %d groups + %d islands\n", ok,
		total, firstTry, ms / total, locks, closets, overlays, groups, islands);
	Expect(ok == total, "assembler: every map verified");
	Expect(locks > 0 && overlays > 0 && islands > 0 && groups > 0, "assembler: locks, overlays and decor are used");
	// a different seed gives a different map
	o.seed = 1;
	o.level = 1;
	const auto a = Assemble(c, o);
	o.seed = 2;
	const auto b = Assemble(c, o);
	Expect(WriteUdmf(a.doc) != WriteUdmf(b.doc), "assembler: seeds differ");
	std::printf("%s\n", a.report.c_str());
}

// Two sectors side by side (connector west in the low one, east in the high one), the second `rise` units higher
std::string Ledge(int rise, int ceil2)
{
	std::ostringstream t;
	t << "namespace = \"zdoom\";\nthing { x = 64; y = 128; type = 32740; user_kind = \"room\"; user_zone = \"doom\"; }\n"
		 "vertex { x = 0.0; y = 0.0; }\nvertex { x = 0.0; y = 256.0; }\nvertex { x = 128.0; y = 256.0; }\nvertex { x = 128.0; y = 0.0; }\n"
		 "vertex { x = 256.0; y = 256.0; }\nvertex { x = 256.0; y = 0.0; }\n"
		 "linedef { v1 = 0; v2 = 1; sidefront = 0; blocking = true; user_conn = \"open\"; }\n"
		 "linedef { v1 = 1; v2 = 2; sidefront = 1; blocking = true; }\n"
		 "linedef { v1 = 2; v2 = 3; sidefront = 2; sideback = 3; twosided = true; }\n"
		 "linedef { v1 = 3; v2 = 0; sidefront = 4; blocking = true; }\n"
		 "linedef { v1 = 2; v2 = 4; sidefront = 5; blocking = true; }\n"
		 "linedef { v1 = 4; v2 = 5; sidefront = 6; blocking = true; user_conn = \"open\"; }\n"
		 "linedef { v1 = 5; v2 = 3; sidefront = 7; blocking = true; }\n";
	for (int s : {0, 0, 0, 1, 0, 1, 1, 1}) t << "sidedef { sector = " << s << "; texturemiddle = \"WALL\"; }\n";
	t << "sector { heightfloor = 0; heightceiling = 256; texturefloor = \"FLOOR\"; textureceiling = \"CEIL\"; }\n";
	t << "sector { heightfloor = " << rise << "; heightceiling = " << ceil2 << "; texturefloor = \"FLOOR\"; textureceiling = \"CEIL\"; }\n";
	return t.str();
}

// Jumping: a ledge higher than a step is a way when the player can jump that high
void TestJump()
{
	PrefabEnv none, doom, bloom;
	none.jump = 0;
	bloom.jump = 48;
	// the way up is cut: the two connectors are two groups (2026-12-04: a warning, no longer an error)
	const auto ok = [](const Prefab& p) { return p.valid && p.groups == 1 && !HasCode(p, "ConnectorGroups"); };
	Expect(ok(MakePrefab("t", "J24", Ledge(24, 256), none)), "jump: a step of 24 needs no jump");
	Expect(!ok(MakePrefab("t", "J32", Ledge(32, 256), none)), "jump: without jumping a ledge of 32 cuts the way");
	Expect(ok(MakePrefab("t", "J32", Ledge(32, 256), doom)), "jump: Doom's jump (32) climbs a ledge of 32");
	Expect(!ok(MakePrefab("t", "J40", Ledge(40, 256), doom)), "jump: Doom's jump does not climb 40");
	Expect(ok(MakePrefab("t", "J48", Ledge(48, 256), bloom)), "jump: a jump of 48 climbs 48");
	Expect(!ok(MakePrefab("t", "J56", Ledge(56, 256), bloom)), "jump: a jump of 48 does not climb 56");
	Expect(!ok(MakePrefab("t", "JLOW", Ledge(32, 80), doom)), "jump: no jump onto a ledge without standing room");
	bool threw = false;
	try
	{
		ParseAssembleOptions({{"jump", "-1"}});
	}
	catch (const std::exception&)
	{
		threw = true;
	}
	Expect(threw && ParseAssembleOptions({{"jump", "48"}}).jump == 48 && ParseAssembleOptions({}).jump == 32, "jump: option parsed, default 32");
}

// Marked walls in a straight row are one connector: the south wall of Ledge is cut in two at x = 128 by the line
// between its two sectors; marking both pieces (one open, one door) gives one door connector of 256. Since
// 2026-12-05 only when their floors are at most 24 apart (a step): a ledge and a pit are two connectors.
std::string RowText(int rise)
{
	std::string text = Ledge(rise, 256);
	const auto mark = [&](const std::string& line, const char* conn) {
		const size_t at = text.find(line);
		Expect(at != std::string::npos, "row: line found");
		text.insert(at + line.size(), std::string(" user_conn = \"") + conn + "\";");
	};
	// only the south pieces are connectors
	for (size_t at; (at = text.find(" user_conn = \"open\";")) != std::string::npos;) text.erase(at, 20);
	mark("linedef { v1 = 3; v2 = 0; sidefront = 4; blocking = true;", "open");
	mark("linedef { v1 = 5; v2 = 3; sidefront = 7; blocking = true;", "door");
	return text;
}

void TestRowConnector()
{
	const std::string text = RowText(0);
	{
		const Prefab step = MakePrefab("t", "ROW24", RowText(24), {}), pit = MakePrefab("t", "ROW64", RowText(64), {});
		Expect(step.conns.size() == 1, "row: pieces with floors 24 apart (a step) are one connector");
		Expect(pit.conns.size() == 2, "row: pieces with floors 64 apart (a ledge) are two connectors");
	}
	const Prefab p = MakePrefab("t", "ROW", text, {});
	Expect(p.valid && p.conns.size() == 1, "row: two marked pieces in a row are one connector");
	if (p.conns.size() == 1)
	{
		const auto& k = p.conns[0];
		Expect(k.lines.size() == 2 && std::fabs(k.len - 256) < 0.01 && k.door, "row: 256 units, both pieces, a door because one piece is");
	}
	// a map whose only way from the start to the exit goes through that connector
	std::string exitRoom = Room("room", "doom", 256, 192, "S", 0, 128, "", "exit");
	exitRoom.replace(exitRoom.find("v1 = 1; v2 = 2; sidefront = 1; blocking = true;"), 47, "v1 = 1; v2 = 2; sidefront = 1; blocking = true; special = 243; playeruse = true;");
	const Catalog c = MakeCatalog({MakePrefab("t", "ROW", text, {}), MakePrefab("t", "X1", exitRoom, {})});
	AssembleOptions o = ParseAssembleOptions({{"rooms", "1-1"}, {"hallways", "0"}, {"corridors", "0"}, {"exitwall", "STARTAN2"}, {"exitswitch", "SW1EXIT"}});
	int ok = 0, opened = 0;
	for (uint64_t seed = 1; seed <= 20; ++seed)
	{
		o.seed = seed;
		const auto a = Assemble(c, o);
		ok += a.ok;
		// both pieces of the row were opened: two-sided lines with a door special on the side of the ROW room
		int doors = 0;
		for (const auto& l : a.doc.lines) doors += (l.Int("special") == 12 || l.Int("special") == 13) && l.Has("sideback");
		opened += doors >= 3;
		if (!a.ok) std::printf("  row seed %llu: %s\n", static_cast<unsigned long long>(seed), a.report.c_str());
	}
	Expect(ok == 20, "row: every map through the row connector verified");
	Expect(opened == 20, "row: the joint opens both pieces of the row (and the piece of the other room)");
}

// A connector under 72 (LowConnector, a warning) is used like any other: the only one of the start room, 71 high
// (as line 202 of the owner's MAP01 on 2026-12-07), and 40 high (crouching)
void TestLowConnector()
{
	for (int ceil : {71, 40})
	{
		std::vector<Prefab> list;
		list.push_back(MakePrefab("t", "S", Room("room", "doom", 256, 256, "N", 0, ceil, "", "start"), {}));
		list.push_back(MakePrefab("t", "R", Room("room", "doom", 256, 256, "NESW"), {}));
		list.push_back(MakePrefab("t", "Q", Room("room", "doom", 384, 256, "NS", 0, ceil), {}));
		const Catalog c = MakeCatalog(std::move(list));
		for (int corridors : {0, 1})
		{
			AssembleOptions o = ParseAssembleOptions({{"corridors", corridors ? "1" : "0"}, {"exitwall", "STARTAN2"}, {"exitswitch", "SW1EXIT"}});
			int ok = 0, grown = 0, halls = 0;
			for (uint64_t seed = 1; seed <= 30; ++seed)
			{
				o.seed = seed;
				const auto a = Assemble(c, o);
				ok += a.ok;
				grown += a.ok && a.stats.pieces.size() >= 3;
				halls += a.stats.corridors;
				if (!a.ok) std::printf("  low %d seed %llu: %s\n", ceil, static_cast<unsigned long long>(seed), a.report.c_str());
			}
			const std::string what = "low connector " + std::to_string(ceil) + (corridors ? " with hallways" : "") + ": ";
			Expect(ok == 30, what + "every map verified");
			Expect(grown == 30, what + "the map grows from the start room");
			if (corridors) std::printf("  %shallways %d\n", what.c_str(), halls);
		}
	}
}

// Doors only where the author marks them: a catalog of open connectors gives maps without any door (nor keys); in
// the test catalog every door line stands on a connector marked door
void TestDoorsAsMarked()
{
	std::vector<Prefab> open;
	open.push_back(MakePrefab("t", "O1", Room("room", "doom", 256, 256, "NESW"), {}));
	open.push_back(MakePrefab("t", "O2", Room("room", "blood", 384, 256, "NS", 32, 200), {}));
	open.push_back(MakePrefab("t", "O3", Room("room", "doom", 512, 384, "NEW", -24, 160), {}));
	open.push_back(MakePrefab("t", "O4", Room("hallway", "neutral", 128, 384, "NS"), {}));
	const Catalog c = MakeCatalog(std::move(open));
	AssembleOptions o = ParseAssembleOptions({{"keys", "5:2:DOORBLU,6:3:DOORYEL"}, {"door", "BIGDOOR2"}, {"doors", "1"}, {"exitwall", "STARTAN2"}, {"exitswitch", "SW1EXIT"}});
	int doorLines = 0, keys = 0, ok = 0;
	for (uint64_t seed = 1; seed <= 40; ++seed)
	{
		o.seed = seed;
		o.level = 5;
		const auto a = Assemble(c, o);
		ok += a.ok;
		keys += a.stats.keys;
		for (const auto& l : a.doc.lines) doorLines += l.Int("special") == 12 || l.Int("special") == 13;
	}
	Expect(ok == 40, "doors: maps of open connectors verified");
	Expect(doorLines == 0 && keys == 0, "doors: open connectors never get a door, so no lock and no key");
}

// exactwidths: a 64 connector joins only a 64 one; walls left by connectors take the texture of the wall beside them
void TestWidthsAndWalls()
{
	// the north wall of Room (line 1) continues line 0 (WALL0, offset 3, 256 long)
	Prefab r = MakePrefab("t", "W", Room("room", "doom", 256, 256, "N"), {});
	r.doc.sides[1].SetStr("texturemiddle", "STARTAN3");
	MatchWalls(r.doc, {1});
	Expect(r.doc.sides[1].Str("texturemiddle") == "WALL0" && r.doc.sides[1].Int("offsetx") == 259, "walls: a connector left as a wall continues the texture of the wall before it");
	Expect(MakePrefab("t", "W2", Room("room", "doom", 256, 256, "N"), {}).conns[0].wall == "WALL0", "walls: the joint takes the texture of the wall the connector continues");
	{
		// a long run: the north wall of a 2048 room cut into 64 lines of 32, all sealed;
		// and a closed outline: a pillar whose four sides are all sealed
		std::ostringstream t;
		t << "namespace = \"zdoom\";\nvertex { x = 0; y = 0; }\nvertex { x = 0; y = 256; }\n";
		for (int k = 1; k < 64; ++k) t << "vertex { x = " << 32 * k << "; y = 256; }\n";
		t << "vertex { x = 2048; y = 256; }\nvertex { x = 2048; y = 0; }\n";																	 // 65, 66
		t << "vertex { x = 128; y = 64; }\nvertex { x = 256; y = 64; }\nvertex { x = 256; y = 192; }\nvertex { x = 128; y = 192; }\n"; // 67-70
		int side = 0;
		auto line = [&](int a, int b, const char* tex, int off) {
			t << "linedef { v1 = " << a << "; v2 = " << b << "; sidefront = " << side++ << "; }\nsidedef { sector = 0; texturemiddle = \"" << tex
			  << "\"; offsetx = " << off << "; }\n";
		};
		line(0, 1, "WALL0", 3);
		for (int k = 1; k <= 64; ++k) line(k, k + 1, "STARTAN3", 0); // lines 1-64
		line(65, 66, "WALL2", 0);
		line(66, 0, "WALL3", 0);
		for (int k = 0; k < 4; ++k) line(67 + k, 67 + (k + 1) % 4, "STARTAN3", 0); // lines 67-70
		t << "sector { heightfloor = 0; heightceiling = 128; texturefloor = \"F\"; textureceiling = \"C\"; }\n";
		UdmfDoc d = ParseUdmf(t.str());
		std::vector<int> seal;
		for (int k = 1; k <= 64; ++k) seal.push_back(k);
		for (int k = 67; k <= 70; ++k) seal.push_back(k);
		MatchWalls(d, seal);
		Expect(d.sides[41].Str("texturemiddle") == "WALL0" && d.sides[41].Int("offsetx") == 3 + 256 + 32 * 40,
			"walls: a run of 64 sealed lines continues the wall before it, however long");
		bool pillar = true;
		for (int k = 0; k < 4; ++k)
			pillar = pillar && d.sides[size_t(67 + k)].Str("texturemiddle") == "WALL3" && d.sides[size_t(67 + k)].Int("offsetx") == 128 * k;
		Expect(pillar, "walls: a closed outline of sealed lines takes the wall texture its sector uses most, going on around it");
	}
	// a start room whose only way out is 64 wide, rooms with 128 connectors: with exactwidths they never join
	std::vector<Prefab> list;
	list.push_back(MakePrefab("t", "S64", Room("room", "doom", 64, 256, "N", 0, 128, "", "start"), {}));
	list.push_back(MakePrefab("t", "R128", Room("room", "doom", 128, 128, "NESW"), {}));
	list.push_back(MakePrefab("t", "Q128", Room("room", "blood", 128, 128, "NESW"), {}));
	const Catalog c = MakeCatalog(std::move(list));
	AssembleOptions o = ParseAssembleOptions({{"corridors", "0"}, {"exitwall", "STARTAN2"}, {"exitswitch", "SW1EXIT"}});
	AssembleOptions x = ParseAssembleOptions({{"corridors", "0"}, {"exactwidths", "64,128"}, {"exitwall", "STARTAN2"}, {"exitswitch", "SW1EXIT"}});
	Expect(x.exactWidths.size() == 2 && x.exactWidths[1] == 128, "widths: option parsed");
	int mixedBefore = 0, mixedAfter = 0;
	for (uint64_t seed = 1; seed <= 20; ++seed)
	{
		o.seed = x.seed = seed;
		for (const auto& n : Assemble(c, o).stats.pieces) mixedBefore += n != "S64";
		for (const auto& n : Assemble(c, x).stats.pieces) mixedAfter += n != "S64";
	}
	Expect(mixedBefore > 0, "widths: without the option the 64 connector joins 128 rooms");
	Expect(mixedAfter == 0, "widths: with exactwidths 64,128 it never does");
}

// Random events (FASE 1.6): a one-shot trigger with a named script in some rooms, map spots with its tid, a tag on
// the sectors of the room; without the option the maps do not change
void TestEvents()
{
	const Catalog c = TestCatalog();
	AssembleOptions o = ParseAssembleOptions({{"exitwall", "STARTAN2"}, {"exitswitch", "SW1EXIT"}});
	AssembleOptions e = ParseAssembleOptions({{"exitwall", "STARTAN2"}, {"exitswitch", "SW1EXIT"}, {"events", "UZB_Ambush:3,UZB_Quake:1:5"}, {"eventchance", "1"}});
	Expect(e.events.size() == 2 && e.events[1].minLevel == 5 && e.eventChance == 1, "events: option parsed");
	int maps = 0, triggers = 0, quakes = 0, good = 0, same = 0, ok = 0;
	for (uint64_t seed = 1; seed <= 30; ++seed)
	{
		o.seed = e.seed = seed;
		o.level = e.level = 2;
		const auto plain = Assemble(c, o);
		const auto a = Assemble(c, e);
		const auto again = Assemble(c, e);
		++maps;
		ok += a.ok;
		same += WriteUdmf(a.doc) == WriteUdmf(again.doc);
		Expect(plain.stats.events.empty(), "events: none without the option");
		for (const auto& t : a.doc.things)
		{
			if (t.Int("type") != 32743) continue;
			++triggers;
			quakes += t.Str("arg0str") == "UZB_Quake";
			int spots = 0;
			for (const auto& m : a.doc.things) spots += m.Int("type") == 9001 && m.Int("id") == t.Int("arg2");
			int tagged = 0;
			for (const auto& s : a.doc.sectors)
				tagged += s.Int("id") == t.Int("arg3") || (" " + s.Str("moreids") + " ").find(" " + std::to_string(t.Int("arg3")) + " ") != std::string::npos;
			good += t.Int("special") == 80 && spots > 0 && tagged > 0 && t.Int("arg4") == 2;
		}
	}
	Expect(ok == maps && same == maps, "events: maps verified and deterministic");
	Expect(triggers > 0 && good == triggers, "events: every trigger runs its script by name with its spots, its room tag and the level");
	Expect(quakes == 0, "events: an event of a later level (minlevel 5) does not appear in map 2");
	bool threw = false;
	try
	{
		ParseAssembleOptions({{"eventspots", "40"}});
	}
	catch (const std::exception&)
	{
		threw = true;
	}
	Expect(threw, "events: eventspots out of range refused");
}

// repeat = 1: no prefab twice in a map (smaller maps rather than repeated rooms); without the option rooms repeat
void TestRepeat()
{
	const Catalog c = TestCatalog();
	AssembleOptions o = ParseAssembleOptions({{"rooms", "10-12"}, {"exitwall", "STARTAN2"}, {"exitswitch", "SW1EXIT"}});
	const auto twice = [](const std::vector<std::string>& v) {
		std::set<std::string> seen;
		for (const auto& n : v)
			if (!seen.insert(n).second) return true;
		return false;
	};
	int repeatedBefore = 0, repeatedAfter = 0, ok = 0;
	for (uint64_t seed = 1; seed <= 60; ++seed)
	{
		o.seed = seed;
		o.maxRepeat = 0;
		repeatedBefore += twice(Assemble(c, o).stats.pieces);
		o.maxRepeat = 1;
		const auto a = Assemble(c, o);
		ok += a.ok;
		repeatedAfter += twice(a.stats.pieces);
	}
	Expect(repeatedBefore > 0, "repeat: without the option some map repeats a prefab");
	Expect(repeatedAfter == 0, "repeat: with repeat = 1 no map repeats a prefab");
	Expect(ok == 60, "repeat: those maps verified");
	Expect(ParseAssembleOptions({{"repeat", "2"}}).maxRepeat == 2, "repeat: option parsed");
}

// Vertex height things (1504/1505) hold absolute heights: they move up and down with the prefab, as its sectors
void TestVertexHeightThings()
{
	const std::string extra = "thing { x = 0; y = 0; type = 1504; height = 64; }\nthing { x = 256; y = 0; type = 1505; height = 200; }\n"
							  "thing { x = 128; y = 128; type = 2014; height = 8; }\n";
	const Prefab p = MakePrefab("t", "VZ", Room("room", "doom", 256, 256, "N", 0, 256, extra), {});
	UdmfDoc out;
	IdAllocator ids;
	Xform xf;
	xf.rot = 1;
	xf.dx = 1000;
	xf.dy = -500;
	xf.dz = 40;
	Instance(p, xf, ids, out);
	double floorZ = 0, ceilZ = 0, item = 0, heightfloor = 0;
	bool onVertex = false;
	for (const auto& t : out.things)
	{
		if (t.Int("type") == 1504)
		{
			floorZ = t.Num("height");
			for (const auto& v : out.vertices) onVertex |= v.Num("x") == t.Num("x") && v.Num("y") == t.Num("y");
		}
		if (t.Int("type") == 1505) ceilZ = t.Num("height");
		if (t.Int("type") == 2014) item = t.Num("height");
	}
	heightfloor = out.sectors[0].Num("heightfloor");
	Expect(floorZ == 104 && ceilZ == 240, "vertex heights: 1504 and 1505 move with the prefab (+40)");
	Expect(heightfloor == 40, "vertex heights: the sector moves the same");
	Expect(item == 8, "vertex heights: other things keep their height above the floor");
	Expect(onVertex, "vertex heights: the thing still stands exactly on its vertex after turning and moving");
}

// A skybox prefab: a closed scene with a SkyViewpoint, placed apart from the map
void TestSkybox()
{
	const std::string viewpoint = "thing { x = 128; y = 128; type = 9080; id = 7; height = 64; }\n"
								  "thing { x = 64; y = 64; type = 3001; skill1 = true; skill2 = true; skill3 = true; single = true; }\n"
								  "thing { x = 96; y = 64; type = 34; skill1 = true; skill2 = true; skill3 = true; single = true; }\n";
	const Prefab sky = MakePrefab("t", "SKY1", Room("skybox", "neutral", 256, 256, "", 0, 512, viewpoint), {});
	Expect(sky.valid && sky.usable && sky.IsSkybox(), "skybox: a closed scene with a SkyViewpoint is usable");
	const Prefab noCamera = MakePrefab("t", "SKY2", Room("skybox", "neutral", 256, 256, ""), {});
	Expect(!noCamera.valid && HasCode(noCamera, "NoSkyViewpoint"), "skybox: without a SkyViewpoint it is an error");
	const Prefab withConn = MakePrefab("t", "SKY3", Room("skybox", "neutral", 256, 256, "N", 0, 128, viewpoint), {});
	Expect(!withConn.valid && HasCode(withConn, "BadConnector"), "skybox: a connector is an error");

	Catalog base = TestCatalog();
	AssembleOptions o = ParseAssembleOptions({{"exitwall", "STARTAN2"}, {"exitswitch", "SW1EXIT"}});
	o.seed = 5;
	o.level = 2;
	const auto without = Assemble(base, o);
	Catalog c = base;
	c.prefabs.push_back(sky);
	++c.usable;
	const auto with = Assemble(c, o);
	Expect(with.ok && with.stats.skybox == "SKY1", "skybox: placed in a verified map");
	Expect(with.report.find("skybox SKY1") != std::string::npos, "skybox: named in the report");
	// the map itself does not change: the skybox is drawn last
	Expect(with.doc.lines.size() == without.doc.lines.size() + sky.doc.lines.size(), "skybox: only its lines are added");
	int cameras = 0, monsters = 0;
	double mapMaxX = -1e18, skyMinX = 1e18;
	for (const auto& t : with.doc.things)
	{
		if (t.Int("type") == 9080)
		{
			++cameras;
			Expect(!t.Has("id") || t.Int("id") == 0, "skybox: the SkyViewpoint has tid 0 (the skybox of the level)");
			skyMinX = t.Num("x");
		}
		monsters += t.Int("type") == 3001 && t.Num("x") >= skyMinX - 1;
	}
	for (size_t v = 0; v < without.doc.vertices.size(); ++v) mapMaxX = std::max(mapMaxX, without.doc.vertices[v].Num("x"));
	for (size_t v = without.doc.vertices.size(); v < with.doc.vertices.size(); ++v) skyMinX = std::min(skyMinX, with.doc.vertices[v].Num("x"));
	Expect(cameras == 1, "skybox: one SkyViewpoint");
	Expect(skyMinX >= mapMaxX + 1024 - 0.5, "skybox: 1024 units or more east of the map");
	// the monster of the scene is left out, its decoration stays
	int imps = 0, decor = 0;
	for (size_t k = 0; k < with.doc.things.size(); ++k)
	{
		const auto& t = with.doc.things[k];
		if (t.Num("x") < mapMaxX + 1024) continue;
		imps += t.Int("type") == 3001;
		decor += t.Int("type") == 34;
	}
	Expect(imps == 0 && decor == 1, "skybox: its monsters are left out, its decoration stays");
	(void)monsters;
	o.skybox = 0;
	const auto none = Assemble(c, o);
	Expect(none.stats.skybox.empty() && WriteUdmf(none.doc) == WriteUdmf(without.doc), "skybox: option skybox = 0 leaves the map as without skyboxes");
}
}

// a bare one-sided wall (a cut edge, or one with no middle texture) of a sector with a sky ceiling or floor gets
// Line_Horizon (9) and no texture, so it shows the sky; the same walls under a normal ceiling take a texture
void TestSkyWalls()
{
	auto skyRoom = [](const std::string& name, bool sky) {
		std::string t = Room("room", "doom", 256, 256, "NS");
		auto rep = [&](const std::string& a, const std::string& b) {
			const size_t at = t.find(a);
			Expect(at != std::string::npos, "sky walls: test room text");
			if (at != std::string::npos) t.replace(at, a.size(), b);
		};
		rep("linedef { v1 = 2; v2 = 3; sidefront = 2; blocking = true;", "linedef { v1 = 2; v2 = 3; sidefront = 2; blocking = true; user_cut = true;"); // east: a cut edge
		if (sky) rep("texturemiddle = \"WALL0\"; ", ""); // west: bare (only here: a bare wall elsewhere stays bare)
		if (sky) rep("textureceiling = \"CEIL\"", "textureceiling = \"F_SKY1\"");
		return MakePrefab("t", name, t, {});
	};
	std::vector<Prefab> list;
	list.push_back(MakePrefab("t", "S", Room("room", "doom", 256, 256, "N", 0, 128, "", "start"), {}));
	list.push_back(MakePrefab("t", "R", Room("room", "doom", 256, 256, "NESW"), {}));
	list.push_back(skyRoom("K", true));
	list.push_back(skyRoom("P", false));
	const Catalog c = MakeCatalog(std::move(list));
	AssembleOptions o = ParseAssembleOptions({{"corridors", "0"}, {"exitwall", "STARTAN2"}, {"exitswitch", "SW1EXIT"}});
	int withSky = 0, plain = 0, ok = 0, total = 0;
	bool onlySky = true, bare = true, counted = true, plainTextured = true;
	for (uint64_t seed = 1; seed <= 60; ++seed)
	{
		o.seed = seed;
		const auto a = Assemble(c, o);
		++total;
		ok += a.ok;
		if (!a.ok) continue;
		const bool k = std::count(a.stats.pieces.begin(), a.stats.pieces.end(), "K") > 0;
		const bool pl = std::count(a.stats.pieces.begin(), a.stats.pieces.end(), "P") > 0;
		int n = 0;
		for (const auto& l : a.doc.lines)
		{
			const long f = l.Int("sidefront", -1);
			const Block& side = a.doc.sides[size_t(f)];
			const Block& sec = a.doc.sectors[size_t(side.Int("sector"))];
			const std::string mid = side.Str("texturemiddle", "-");
			if (l.Int("special") == 9)
			{
				++n;
				onlySky = onlySky && sec.Str("textureceiling") == "F_SKY1";
				bare = bare && (mid.empty() || mid == "-");
			}
			else if (l.Int("sideback", -1) < 0 && sec.Str("textureceiling") == "CEIL")
				plainTextured = plainTextured && !(mid.empty() || mid == "-");
		}
		counted = counted && n == a.stats.horizons;
		if (k) withSky += n >= 2; // its cut edge and its bare wall at least
		else counted = counted && n == 0;
		plain += pl;
	}
	Expect(ok == total, "sky walls: every map verified");
	Expect(withSky > 0 && plain > 0, "sky walls: maps with the sky room and with the plain one");
	Expect(onlySky && bare && counted, "sky walls: Line_Horizon only on bare one-sided walls of sky sectors, without texture, counted");
	Expect(plainTextured, "sky walls: under a normal ceiling the cut edge and the bare wall take a texture");
	std::printf("sky walls: %d/%d verified, %d with the sky room, %d with the plain one\n", ok, total, withSky, plain);
}

// 2026-12-05: an unused connector keeps its own middle texture (one without it takes its neighbour's); a player start
// the author left is the start spot; an exit only walked over that a wall keeps the player off is an error
void TestAuthorChoices()
{
	auto room = [](const std::string& name, const std::string& north) {
		std::string t = Room("room", "doom", 256, 256, "NS");
		const size_t at = t.find("texturemiddle = \"WALL1\"; ");
		Expect(at != std::string::npos, "author choices: test room text");
		if (at != std::string::npos) t.replace(at, 25, north.empty() ? std::string() : "texturemiddle = \"" + north + "\"; ");
		return MakePrefab("t", name, t, {});
	};
	{
		std::vector<Prefab> list;
		list.push_back(MakePrefab("t", "S", Room("room", "doom", 256, 256, "N", 0, 128, "", "start"), {}));
		list.push_back(MakePrefab("t", "R", Room("room", "doom", 256, 256, "NESW"), {}));
		list.push_back(room("T", "CONNTEX"));
		list.push_back(room("U", ""));
		const Catalog c = MakeCatalog(std::move(list));
		AssembleOptions o = ParseAssembleOptions({{"corridors", "0"}, {"exitwall", "STARTAN2"}, {"exitswitch", "SW1EXIT"}});
		int ok = 0, kept = 0;
		bool filled = true;
		for (uint64_t seed = 1; seed <= 60; ++seed)
		{
			o.seed = seed;
			const auto a = Assemble(c, o);
			ok += a.ok;
			if (!a.ok) continue;
			for (const auto& l : a.doc.lines)
			{
				if (l.Int("sideback", -1) >= 0) continue;
				const std::string mid = a.doc.sides[size_t(l.Int("sidefront"))].Str("texturemiddle", "-");
				kept += mid == "CONNTEX";
				filled = filled && !(mid.empty() || mid == "-");
			}
		}
		Expect(ok == 60, "author choices: every map verified");
		Expect(kept > 0, "author choices: an unused connector keeps its own middle texture");
		Expect(filled, "author choices: an unused connector without one takes the texture of its neighbour");
		std::printf("author choices: %d/60 verified, %d unused connectors with their own texture\n", ok, kept);
	}
	{
		const Prefab p = MakePrefab("t", "P", Room("room", "doom", 256, 256, "N", 0, 128, "thing { x = 40; y = 50; angle = 90; type = 2; }\nthing { x = 60; y = 70; angle = 180; type = 1; }\n", "start"), {});
		int starts = 0;
		for (const auto& s : p.spots)
			if (s.kind == "start")
			{
				++starts;
				Expect(s.p.x == 60 && s.p.y == 70 && s.angle == 180, "author choices: the player 1 start is the start spot");
			}
		Expect(starts == 1 && HasCode(p, "RemovedThing") && p.valid, "author choices: one start spot from the player starts, which are still removed");
		const Prefab q = MakePrefab("t", "Q", Room("room", "doom", 256, 256, "N", 0, 128, "thing { x = 60; y = 70; type = 1; }\nthing { x = 200; y = 200; type = 32742; user_spot = \"start\"; }\n", "start"), {});
		starts = 0;
		for (const auto& s : q.spots) starts += s.kind == "start" && s.p.x == 200;
		Expect(starts == 1 && q.spots.size() == 1, "author choices: a start spot of the author wins over a player start");
	}
	{
		// a 4 x 64 pillar at x 100..104 and an exit line 1 unit in front of it (the case of a BlooM piece)
		auto exitRoom = [](const std::string& flags, int x) {
			std::ostringstream e;
			e << "vertex { x = 100; y = 100; }\nvertex { x = 100; y = 164; }\nvertex { x = 104; y = 164; }\nvertex { x = 104; y = 100; }\n";
			e << "vertex { x = " << x << "; y = 110; }\nvertex { x = " << x << "; y = 150; }\n";
			e << "linedef { v1 = 4; v2 = 7; sidefront = 4; blocking = true; }\nlinedef { v1 = 7; v2 = 6; sidefront = 5; blocking = true; }\n";
			e << "linedef { v1 = 6; v2 = 5; sidefront = 6; blocking = true; }\nlinedef { v1 = 5; v2 = 4; sidefront = 7; blocking = true; }\n";
			e << "linedef { v1 = 8; v2 = 9; sidefront = 8; sideback = 9; twosided = true; special = 243; " << flags << " }\n";
			for (int i = 0; i < 6; ++i) e << "sidedef { sector = 0;" << (i < 4 ? " texturemiddle = \"PILLAR\";" : "") << " }\n";
			return MakePrefab("t", "E", Room("room", "doom", 256, 256, "S", 0, 128, e.str(), "exit"), {});
		};
		const Prefab squeezed = exitRoom("playercross = true;", 99);
		Expect(HasCode(squeezed, "BlockedExit") && !squeezed.valid, "author choices: an exit walked over beside a pillar is an error");
		Expect(!HasCode(exitRoom("playercross = true; playeruse = true;", 99), "BlockedExit"), "author choices: the same exit also used is fine");
		const Prefab open = exitRoom("playercross = true;", 60);
		Expect(!HasCode(open, "BlockedExit") && open.valid, "author choices: an exit walked over in the open is fine");
	}
}

// Two rooms side by side that do not touch: room A (0..256) with connectors aw (the west, usually), room B (320..576)
// with connectors north, east and south (b); the case of a piece with one connector on one side and three on the
// other that do not reach each other. Connector letters as in Room (lowercase: a door). floorB: the floor of B (a pit
// below A when negative).
std::string Split(const std::string& aw, const std::string& b, int floorB = 0, int gap = 64)
{
	std::ostringstream t;
	t << "namespace = \"zdoom\";\nthing { x = 128; y = 128; type = 32740; user_kind = \"room\"; user_zone = \"doom\"; }\n";
	for (int x0 : {0, 256 + gap})
		t << "vertex { x = " << x0 << ".0; y = 0.0; }\nvertex { x = " << x0 << ".0; y = 256.0; }\nvertex { x = " << x0 + 256 << ".0; y = 256.0; }\nvertex { x = "
		  << x0 + 256 << ".0; y = 0.0; }\n";
	const char* side[4] = {"W", "N", "E", "S"};
	for (int r = 0; r < 2; ++r)
		for (int i = 0; i < 4; ++i)
		{
			const std::string& marks = r ? b : aw;
			t << "linedef { v1 = " << 4 * r + i << "; v2 = " << 4 * r + (i + 1) % 4 << "; sidefront = " << 4 * r + i << "; blocking = true;";
			if (marks.find(side[i]) != std::string::npos) t << " user_conn = \"open\";";
			else if (marks.find(char(side[i][0] + 32)) != std::string::npos) t << " user_conn = \"door\";";
			t << " }\n";
		}
	for (int i = 0; i < 8; ++i) t << "sidedef { sector = " << i / 4 << "; texturemiddle = \"WALL" << i % 4 << "\"; }\n";
	t << "sector { heightfloor = 0; heightceiling = 128; texturefloor = \"FLOOR\"; textureceiling = \"CEIL\"; lightlevel = 160; }\n";
	t << "sector { heightfloor = " << floorB << "; heightceiling = " << floorB + 128 << "; texturefloor = \"FLOOR\"; textureceiling = \"CEIL\"; lightlevel = 160; }\n";
	return t.str();
}

// The case of the user (2026-12-05): one room 512 x 256 with a ledge (0..256, floor 0) over a pit (256..512, floor
// -128), ceiling 256. The player drops from the ledge into the pit and does not climb back. Connectors: the ledge
// west and north, the pit north, east and south.
std::string LedgePit()
{
	std::ostringstream t;
	t << "namespace = \"zdoom\";\nthing { x = 128; y = 128; type = 32740; user_kind = \"room\"; user_zone = \"doom\"; }\n";
	for (auto [x, y] : {std::pair{0, 0}, {0, 256}, {256, 256}, {256, 0}, {512, 256}, {512, 0}}) t << "vertex { x = " << x << ".0; y = " << y << ".0; }\n";
	// v1, v2, front side, connector; the middle line (2 -> 3) has the ledge in front and the pit behind
	const struct
	{
		int v1, v2;
		bool conn;
	} lines[] = {{0, 1, true}, {1, 2, true}, {3, 0, false}, {2, 4, true}, {4, 5, true}, {5, 3, true}};
	for (int i = 0; i < 6; ++i)
		t << "linedef { v1 = " << lines[i].v1 << "; v2 = " << lines[i].v2 << "; sidefront = " << i << "; blocking = true;" << (lines[i].conn ? " user_conn = \"open\";" : "")
		  << " }\n";
	t << "linedef { v1 = 2; v2 = 3; sidefront = 6; sideback = 7; twosided = true; }\n";
	for (int i = 0; i < 6; ++i) t << "sidedef { sector = " << (i < 3 ? 0 : 1) << "; texturemiddle = \"WALL" << i % 4 << "\"; }\n";
	t << "sidedef { sector = 0; texturebottom = \"WALL0\"; }\nsidedef { sector = 1; texturebottom = \"WALL0\"; }\n";
	t << "sector { heightfloor = 0; heightceiling = 256; texturefloor = \"FLOOR\"; textureceiling = \"CEIL\"; lightlevel = 160; }\n";
	t << "sector { heightfloor = -128; heightceiling = 256; texturefloor = \"FLOOR\"; textureceiling = \"CEIL\"; lightlevel = 160; }\n";
	return t.str();
}

// The navigation model crosses line portals as UZDoom does: Line_SetPortal (156) of a crossing type (1-3) to a line
// with that id, with a sector behind it; an interactive portal keeps the height, a teleport portal aligned to the
// floors (arg3 1) does not.
void TestPortalNavigation()
{
	// two rooms apart (0..256 and 1000..1256), each with a small sector behind its east / west wall
	auto map = [](int type, int align, int floorB, bool behind) {
		std::ostringstream t;
		t << "namespace = \"zdoom\";\n";
		for (double x : {0.0, 256.0, 304.0, 1000.0, 952.0, 1256.0})
			t << "vertex { x = " << x << "; y = 0.0; }\nvertex { x = " << x << "; y = 256.0; }\n";
		// vertices: 0,1 x=0; 2,3 x=256; 4,5 x=304; 6,7 x=1000; 8,9 x=952; 10,11 x=1256
		auto line = [&](int v1, int v2, int front, int back, const std::string& more = {}) {
			t << "linedef { v1 = " << v1 << "; v2 = " << v2 << "; sidefront = " << front << ";";
			if (back >= 0) t << " sideback = " << back << "; twosided = true;";
			else t << " blocking = true;";
			t << more << " }\n";
		};
		const std::string pa = " special = 156; arg0 = 2; arg1 = 1; arg2 = " + std::to_string(type) + "; arg3 = " + std::to_string(align) + "; id = 1;";
		const std::string pb = " special = 156; arg0 = 1; arg1 = 2; arg2 = " + std::to_string(type) + "; arg3 = " + std::to_string(align) + "; id = 2;";
		// room A (sector 0): the portal on its east wall (v3 -> v2, room on the right), the sector behind it 2
		line(0, 1, 0, -1);
		line(1, 3, 1, -1);
		line(3, 2, 2, behind ? 3 : -1, pa);
		line(2, 0, 4, -1);
		// room B (sector 1): the portal on its west wall (v6 -> v7)
		line(6, 7, 5, behind ? 6 : -1, pb);
		line(7, 11, 7, -1);
		line(11, 10, 8, -1);
		line(10, 6, 9, -1);
		int sides = 10;
		if (behind)
		{
			// behind A (on the right of 3 -> 5 -> 4 -> 2); behind B (6 -> 8 -> 9 -> 7)
			line(3, 5, sides++, -1);
			line(5, 4, sides++, -1);
			line(4, 2, sides++, -1);
			line(6, 8, sides++, -1);
			line(8, 9, sides++, -1);
			line(9, 7, sides++, -1);
		}
		const int sectorOf[10] = {0, 0, 0, 2, 0, 1, 3, 1, 1, 1};
		for (int s : sectorOf) t << "sidedef { sector = " << s << "; texturemiddle = \"W\"; }\n";
		for (int i = 10; i < sides; ++i) t << "sidedef { sector = " << (i < 13 ? 2 : 3) << "; texturemiddle = \"W\"; }\n";
		t << "sector { heightfloor = 0; heightceiling = 128; }\nsector { heightfloor = " << floorB << "; heightceiling = " << floorB + 128 << "; }\n";
		t << "sector { heightfloor = 0; heightceiling = 128; }\nsector { heightfloor = " << floorB << "; heightceiling = " << floorB + 128 << "; }\n";
		return t.str();
	};
	auto crosses = [](const std::string& text, bool back) {
		const UdmfDoc d = ParseUdmf(text);
		const MapGeom g(d);
		const auto r = ExploreFrom(g, back ? 1 : 0, {});
		return r.startSector >= 0 && r.reached[back ? 0 : 1] && !r.reached[back ? 3 : 2];
	};
	Expect(crosses(map(2, 0, 0, true), false) && crosses(map(2, 0, 0, true), true), "portal model: an interactive portal leads both ways, the sector behind is not entered");
	Expect(!crosses(map(2, 0, 0, false), false), "portal model: without a sector behind, the portal is visual only");
	Expect(!crosses(map(0, 0, 0, true), false), "portal model: a visual portal is no way");
	Expect(!crosses(map(2, 0, 64, true), false) && crosses(map(2, 0, 64, true), true), "portal model: an interactive portal keeps the height (64 up: no way; 64 down: a drop)");
	Expect(crosses(map(1, 1, 64, true), false), "portal model: a teleport portal aligned to the floors climbs 64");
}

// Connector groups and portals in the assembler: the piece with one connector on one side and three on the other
// (Split) is valid with two groups; the player gets in by one and the assembler joins the other by a two-way
// interactive portal (or closes it when no free connector pairs with it)
void TestPortals()
{
	const Prefab split = MakePrefab("t", "P", Split("W", "NES"), {});
	Expect(split.valid && split.groups == 2 && HasCode(split, "ConnectorGroups") && split.conns.size() == 4, "groups: the split piece is valid with two groups");
	{
		int a = 0, b = 0;
		for (const auto& k : split.conns) (k.group == split.conns[0].group ? a : b) += 1;
		Expect(a == 1 && b == 3, "groups: one connector in one group, three in the other");
	}
	int own = 0, height = 0, traps = 0;
	auto run = [&own, &height, &traps](const Prefab& piece, int seeds, bool check, int& withPiece, int& portals, int& closed, int& ok) {
		std::vector<Prefab> list;
		list.push_back(MakePrefab("t", "S", Room("room", "doom", 256, 256, "N", 0, 128, "", "start"), {}));
		list.push_back(MakePrefab("t", "R", Room("room", "doom", 256, 256, "NESW"), {}));
		list.push_back(MakePrefab("t", "Q", Room("room", "doom", 256, 256, "NS"), {}));
		list.push_back(piece);
		list.back().weight = 3;
		const Catalog c = MakeCatalog(std::move(list));
		AssembleOptions o = ParseAssembleOptions({{"corridors", "0"}, {"exitwall", "STARTAN2"}, {"exitswitch", "SW1EXIT"}, {"monsters", "3004:1"}});
		bool pairs = true, reached = true, counted = true, same = true;
		for (uint64_t seed = 1; seed <= uint64_t(seeds); ++seed)
		{
			o.seed = seed;
			const auto r = Assemble(c, o);
			ok += r.ok;
			same = same && WriteUdmf(r.doc) == WriteUdmf(Assemble(c, o).doc);
			if (!r.ok || (getenv("UZB_TEST_DEBUG") && r.stats.closedGroups)) std::printf("  portals seed %llu: %s\n", static_cast<unsigned long long>(seed), r.report.c_str());
			withPiece += std::count(r.stats.pieces.begin(), r.stats.pieces.end(), piece.map) > 0;
			portals += r.stats.portals;
			closed += r.stats.closedGroups;
			own += r.stats.ownPortals;
			height += r.stats.heightPortals;
			if (!check || !r.ok) continue;
			// every portal line leads to one other portal line that leads back; both have a sector behind them at
			// the heights of the front; both fronts at the same floor height (an interactive portal, type 2), or at
			// different heights and then a teleport portal aligned to the floors (type 1, arg3 1; since recipe 9)
			std::vector<int> lines;
			for (size_t i = 0; i < r.doc.lines.size(); ++i)
				if (r.doc.lines[i].Int("special") == 156) lines.push_back(int(i));
			counted = counted && int(lines.size()) == 2 * r.stats.portals;
			auto sectorOf = [&](const Block& L, const char* side) { return r.doc.sides[size_t(L.Int(side))].Int("sector"); };
			for (int i : lines)
			{
				const Block& L = r.doc.lines[size_t(i)];
				int dest = -1, n = 0;
				for (int j : lines)
					if (j != i && r.doc.lines[size_t(j)].Int("id") == L.Int("arg0")) dest = j, ++n;
				if (n != 1 || !L.Has("sideback") || !L.Flag("twosided") || L.Flag("blocking"))
				{
					pairs = false;
					continue;
				}
				const Block& D = r.doc.lines[size_t(dest)];
				const Block& F = r.doc.sectors[size_t(sectorOf(L, "sidefront"))];
				const Block& H = r.doc.sectors[size_t(sectorOf(L, "sideback"))];
				const Block& G = r.doc.sectors[size_t(sectorOf(D, "sidefront"))];
				const bool level = std::fabs(F.Num("heightfloor") - G.Num("heightfloor")) < 0.01;
				const bool kind = level ? L.Int("arg2") == 2 && L.Int("arg3") == 0 : L.Int("arg2") == 1 && L.Int("arg3") == 1;
				pairs = pairs && kind && D.Int("arg0") == L.Int("id") && H.Num("heightfloor") == F.Num("heightfloor") && H.Num("heightceiling") == F.Num("heightceiling");
			}
			// the player reaches the front of every portal (the part of the piece behind it too) but never the sector behind
			const MapGeom g(r.doc);
			Vec2 start;
			for (const auto& t : r.doc.things)
				if (t.Int("type") == 1) start = {t.Num("x"), t.Num("y")};
			const auto e = Explore(g, start, {}, true);
			for (int i : lines)
			{
				const Block& L = r.doc.lines[size_t(i)];
				reached = reached && e.reached[size_t(sectorOf(L, "sidefront"))] && !e.reached[size_t(sectorOf(L, "sideback"))];
			}
			// no trap: from every sector the player gets to, the exit is reached (with every key)
			for (size_t s = 0; s < e.reached.size(); ++s)
				if (e.reached[s] && !ExploreFrom(g, int(s), {}, true).exit) ++traps;
		}
		Expect(pairs, "portals: every portal line is a two-way pair with a sector behind it at the same heights (interactive, or aligned to the floors when they differ)");
		Expect(reached, "portals: the player reaches both ends of every portal and never the sector behind");
		Expect(counted, "portals: two portal lines for each portal of the report");
		Expect(same, "portals: deterministic");
	};
	// since recipe 10 (2026-12-05, asked by the user: «the 1 and the 2 always joined») every group is joined to its
	// own piece, or the piece does not go there: no group is ever closed, every portal is within one piece
	int withPiece = 0, portals = 0, closed = 0, ok = 0;
	own = 0;
	run(split, 80, true, withPiece, portals, closed, ok);
	Expect(ok == 80, "portals: every map verified");
	Expect(withPiece > 20 && portals > 0, "portals: maps with the split piece and with portals");
	Expect(closed == 0 && own == portals, "portals: no group closed, every portal within its own piece");
	std::printf("portals: %d/80 verified, %d with the split piece, %d portals (%d in the same piece), %d groups closed\n", ok, withPiece, portals, own, closed);
	// the other group only has a door connector: no portal (a door needs its own sector), so the piece is never
	// placed (until recipe 9 it was, with that group closed)
	int w2 = 0, p2 = 0, c2 = 0, ok2 = 0;
	const Prefab doors = MakePrefab("t", "PD", Split("W", "n"), {});
	Expect(doors.valid && doors.groups == 2, "groups: a piece whose other group is a door");
	// the validator says so (UnjoinableGroups, a warning); a piece whose groups can be joined has no such warning
	Expect(HasCode(doors, "UnjoinableGroups") && doors.usable, "groups: a door group cannot be joined: UnjoinableGroups (a warning)");
	Expect(!HasCode(split, "UnjoinableGroups") && !HasCode(MakePrefab("t", "PIT", LedgePit(), {}), "UnjoinableGroups"), "groups: joinable pieces have no UnjoinableGroups");
	// one connector on each side: the way in takes the only connector of its group, nothing is left for the portal
	Expect(HasCode(MakePrefab("t", "P11", Split("W", "E"), {}), "UnjoinableGroups"), "groups: one connector in each group is never joined");
	// the room behind (2026-12-06): the second room 32 away, its only connector facing the first one. The pair is
	// good but the sector behind it would cross the wall of the first room: never joined, and the message says why
	{
		auto message = [](const Prefab& q) {
			for (const auto& d : q.diags)
				if (d.code == "UnjoinableGroups") return d.message;
			return std::string();
		};
		const Prefab near = MakePrefab("t", "PNEAR", Split("WN", "W", 0, 32), {}), far = MakePrefab("t", "PFAR", Split("WN", "W"), {});
		Expect(near.valid && near.groups == 2 && message(near).find("in the way") != std::string::npos, "groups: no room behind the portal: UnjoinableGroups says so");
		Expect(!HasCode(far, "UnjoinableGroups"), "groups: the same piece 64 apart has room behind");
		Expect(message(MakePrefab("t", "P11", Split("W", "E"), {})).find("in the way") == std::string::npos, "groups: no pair at all keeps the first message");
		// the assembler agrees: the near piece is picked but never placed (each time taken back, with no room behind a
		// portal), the far one goes in the verified maps; the counts per piece (AssembleResult::tries) say so
		std::string exitRoom = Room("room", "doom", 256, 192, "S", 0, 128, "", "exit");
		exitRoom.replace(exitRoom.find("v1 = 1; v2 = 2; sidefront = 1; blocking = true;"), 47, "v1 = 1; v2 = 2; sidefront = 1; blocking = true; special = 243; playeruse = true;");
		AssembleOptions o = ParseAssembleOptions({{"rooms", "3-3"}, {"hallways", "0"}, {"corridors", "0"}, {"exitwall", "STARTAN2"}, {"exitswitch", "SW1EXIT"}});
		int nearUsed = 0, farUsed = 0, verified = 0;
		PieceTries nearTries, farTries;
		for (const auto* name : {"PNEAR", "PFAR"})
		{
			const bool isNear = std::string(name) == "PNEAR";
			const Catalog cat = MakeCatalog({MakePrefab("t", name, Split("WN", "W", 0, isNear ? 32 : 64), {}), MakePrefab("t", "R1", Room("room", "doom", 256, 256, "WNES", 0, 128), {}),
				MakePrefab("t", "X1", exitRoom, {})});
			for (uint64_t seed = 1; seed <= 16; ++seed)
			{
				o.seed = seed;
				const auto a = Assemble(cat, o);
				verified += a.ok;
				if (a.ok)
					for (const auto& piece : a.stats.pieces) (isNear ? nearUsed : farUsed) += piece == name;
				if (a.tries.count(name))
				{
					PieceTries& t = isNear ? nearTries : farTries;
					t.picked += a.tries.at(name).picked;
					t.placed += a.tries.at(name).placed;
					t.groupsBack += a.tries.at(name).groupsBack;
					t.noRoomBehind += a.tries.at(name).noRoomBehind;
				}
			}
		}
		Expect(verified == 32, "groups: the maps with either piece are verified");
		Expect(nearUsed == 0 && farUsed > 0, "groups: the assembler never places the piece without room behind, and places the other");
		Expect(nearTries.picked > 0 && nearTries.placed == 0 && nearTries.groupsBack > 0 && nearTries.noRoomBehind == nearTries.groupsBack,
			"groups: the counts per piece: picked, never placed, every time taken back for want of room behind");
		Expect(farTries.placed > 0, "groups: the counts per piece: the far piece placed");
		std::printf("  room behind: %d verified maps; near piece picked %d, placed %d, taken back %d (no room behind %d); far piece picked %d, placed %d, "
					"%d copies in the maps\n",
			verified, nearTries.picked, nearTries.placed, nearTries.groupsBack, nearTries.noRoomBehind, farTries.picked, farTries.placed, farUsed);
	}
	run(doors, 40, false, w2, p2, c2, ok2);
	Expect(ok2 == 40 && w2 == 0 && c2 == 0, "portals: a piece whose groups cannot be joined is not placed; the maps verified");
	// the other group 64 units higher: until recipe 8 it was closed (no free connector at its height); since recipe 9
	// a teleport portal aligned to the floors joins it
	int w3 = 0, p3 = 0, c3 = 0, ok3 = 0;
	own = height = 0;
	run(MakePrefab("t", "PH", Split("W", "NES", 64), {}), 40, true, w3, p3, c3, ok3);
	Expect(ok3 == 40 && w3 > 0 && p3 > 0 && height > 0 && c3 == 0 && own == p3, "portals: a group at another height is joined to its piece by a portal aligned to the floors");
	std::printf("portals: doors %d/40 verified, %d with the piece; 64 up %d/40, %d portals (%d between heights), %d closed\n", ok2, w2, ok3, p3, height, c3);
	Expect(traps == 0, "portals: no sector the player gets to is a trap (split pieces)");
	// the case of the user (2026-12-05): a ledge with two connectors (W, N) over a pit 128 below with three (N, E, S);
	// the player drops into the pit and does not climb back. The ledge and the pit are always joined to each other
	// (by a portal aligned to the floors), whichever the player comes in by.
	int w4 = 0, p4 = 0, c4 = 0, ok4 = 0;
	own = height = traps = 0;
	const Prefab pit = MakePrefab("t", "PIT", LedgePit(), {});
	Expect(pit.valid && pit.groups == 2, "groups: the ledge over a pit is valid with two groups");
	{
		int a = 0, b = 0;
		for (const auto& k : pit.conns) (k.floor > -1 ? a : b) += 1;
		Expect(pit.conns.size() == 5 && a == 2 && b == 3, "groups: two connectors on the ledge, three in the pit");
	}
	run(pit, 80, true, w4, p4, c4, ok4);
	Expect(ok4 == 80 && w4 > 20, "portals: every map with the ledge over a pit verified");
	Expect(traps == 0, "portals: the player never drops into a pit with no way out");
	Expect(c4 == 0 && own == p4 && height == p4 && p4 > 0, "portals: the ledge and the pit always joined to each other, by a portal aligned to the floors");
	std::printf("portals: pit %d/80 verified, %d with the piece, %d portals (%d in the same piece, %d between heights), %d closed, %d traps\n", ok4, w4, p4, own,
		height, c4, traps);
}

// A compiled ACS object made by hand (FASE 1.6, part 2), in the ACSE format: one PCD_TERMINATE and the script
// directory. scripts: number (0 for a named one), name, type.
std::vector<uint8_t> MakeAcs(const std::vector<std::tuple<int, std::string, int>>& scripts)
{
	std::vector<uint8_t> b = {'A', 'C', 'S', 'E', 12, 0, 0, 0, 1, 0, 0, 0};
	auto u32 = [&](uint32_t v) {
		for (int i = 0; i < 4; ++i) b.push_back(uint8_t(v >> (8 * i)));
	};
	auto u16 = [&](uint16_t v) {
		b.push_back(uint8_t(v));
		b.push_back(uint8_t(v >> 8));
	};
	std::vector<std::string> names;
	b.insert(b.end(), {'S', 'P', 'T', 'R'});
	u32(uint32_t(12 * scripts.size()));
	for (const auto& [number, name, type] : scripts)
	{
		if (name.empty()) u16(uint16_t(number));
		else
		{
			names.push_back(name);
			u16(uint16_t(-int(names.size())));
		}
		u16(uint16_t(type));
		u32(8); // the PCD_TERMINATE
		u32(0);
	}
	if (!names.empty())
	{
		std::vector<uint8_t> data;
		size_t at = 4 + 4 * names.size();
		std::vector<uint32_t> offsets;
		std::string text;
		for (const auto& n : names)
		{
			offsets.push_back(uint32_t(at + text.size()));
			text += n + '\0';
		}
		b.insert(b.end(), {'S', 'N', 'A', 'M'});
		u32(uint32_t(at + text.size()));
		u32(uint32_t(names.size()));
		for (uint32_t o : offsets) u32(o);
		b.insert(b.end(), text.begin(), text.end());
	}
	return b;
}

// A room (0..256) that reaches an exit room (272..528) through a closed door sector (256..272, tag 5) that no line
// opens; a switch on the north wall of the first room runs script `script` (0: no special). Connector: west.
std::string ScriptDoorPiece(int script, int tag = 5)
{
	std::ostringstream t;
	t << "namespace = \"zdoom\";\nthing { x = 128; y = 128; type = 32740; user_kind = \"room\"; user_zone = \"doom\"; user_role = \"exit\"; }\n";
	for (auto [x, y] : {std::pair{0, 0}, {0, 256}, {256, 256}, {256, 160}, {256, 96}, {256, 0}, {272, 96}, {272, 160}, {272, 256}, {528, 256}, {528, 0}, {272, 0}})
		t << "vertex { x = " << x << ".0; y = " << y << ".0; }\n";
	int side = 0;
	auto line = [&](int v1, int v2, int front, int back, const std::string& more) {
		t << "linedef { v1 = " << v1 << "; v2 = " << v2 << "; sidefront = " << side++ << ";";
		if (back >= 0) t << " sideback = " << side++ << "; twosided = true;";
		else t << " blocking = true;";
		t << more << " }\n";
		t << "sidedef { sector = " << front << "; texturemiddle = \"" << (back >= 0 ? "-" : "WALL") << "\"; texturetop = \"WALL\"; texturebottom = \"WALL\"; }\n";
		if (back >= 0) t << "sidedef { sector = " << back << "; texturetop = \"WALL\"; texturebottom = \"WALL\"; }\n";
	};
	line(0, 1, 0, -1, " user_conn = \"open\";");
	line(1, 2, 0, -1, script ? " special = 80; arg0 = " + std::to_string(script) + "; playeruse = true;" : std::string());
	line(2, 3, 0, -1, "");
	line(3, 4, 0, 1, "");
	line(4, 5, 0, -1, "");
	line(5, 0, 0, -1, "");
	line(3, 7, 1, -1, "");
	line(7, 6, 1, 2, "");
	line(6, 4, 1, -1, "");
	line(11, 6, 2, -1, "");
	line(7, 8, 2, -1, "");
	line(8, 9, 2, -1, "");
	line(9, 10, 2, -1, " special = 243; playeruse = true;");
	line(10, 11, 2, -1, "");
	t << "sector { heightfloor = 0; heightceiling = 128; texturefloor = \"FLOOR\"; textureceiling = \"CEIL\"; lightlevel = 160; }\n";
	t << "sector { heightfloor = 0; heightceiling = 0; texturefloor = \"FLOOR\"; textureceiling = \"CEIL\"; lightlevel = 160; id = " << tag << "; }\n";
	t << "sector { heightfloor = 0; heightceiling = 128; texturefloor = \"FLOOR\"; textureceiling = \"CEIL\"; lightlevel = 160; }\n";
	return t.str();
}

// The scripts of the pieces (FASE 1.6, part 2): the script directory, the rules of the validator, the copies with
// their own numbers, polyobjects and the progression check through a door only a script opens.
void TestPieceScripts()
{
	const auto beh = MakeAcs({{1, "", 0}, {5, "", 0}, {0, "OpenGate", 0}, {7, "", 1}});
	const AcsObject o = ReadAcsObject(beh);
	Expect(o.ok && o.scripts.size() == 4 && o.Find(5) && o.Find("opengate") && o.Find(7) && o.Find(7)->type == 1 && !o.Find(2), "acs: the script directory");
	Expect(!ReadAcsObject(std::vector<uint8_t>(40, 0)).ok, "acs: not an ACS object");

	// rules of the validator
	auto withSpecial = [](const std::string& more) {
		std::string r = Room("room", "doom", 256, 256, "N");
		r.replace(r.find("blocking = true; }"), 18, "blocking = true;" + more + " }");
		return r;
	};
	const Prefab ok = MakePrefab("t", "S1", withSpecial(" special = 80; arg0 = 5; playeruse = true;"), {}, &beh);
	Expect(ok.valid && ok.HasScripts() && !HasCode(ok, "ScriptMissing") && HasCode(ok, "ScriptNotStarted"), "acs: a line runs script 5 of the piece; the OPEN script is a warning");
	Expect(HasCode(MakePrefab("t", "S2", withSpecial(" special = 80; arg0 = 9;"), {}, &beh), "ScriptMissing"), "acs: script 9 is not in the piece");
	Expect(HasCode(MakePrefab("t", "S3", withSpecial(" special = 80; arg0 = 5; arg1 = 3;"), {}, &beh), "ScriptOtherMap"), "acs: a script of another map");
	Expect(MakePrefab("t", "S4", withSpecial(" special = 80; arg0str = \"OPENGATE\";"), {}, &beh).valid, "acs: a named script, in any case");
	Expect(HasCode(MakePrefab("t", "S5", withSpecial(" special = 80; arg0str = \"nope\";"), {}, &beh), "ScriptMissing"), "acs: a name that is not in the piece");
	Expect(HasCode(MakePrefab("t", "S6", withSpecial(" special = 158; arg0 = 1;"), {}, &beh), "UnsupportedSpecial"), "acs: FraggleScript is still refused");
	std::string high = Room("room", "doom", 256, 256, "N");
	high.replace(high.find("lightlevel = 160;"), 17, "lightlevel = 160; id = 10000;");
	Expect(HasCode(MakePrefab("t", "S7", high, {}, &beh), "IdTooHigh") && !HasCode(MakePrefab("t", "S8", high, {}), "IdTooHigh"), "acs: a tag of 10000 only in a piece with scripts");
	const auto reserved = MakeAcs({{20001, "", 0}});
	Expect(HasCode(MakePrefab("t", "S10", withSpecial(""), {}, &reserved), "ScriptNumber"), "acs: script numbers from 20000 are reserved");

	// polyobjects: anchor, start spot and lines with the same number
	std::string polyRoom = Room("room", "doom", 256, 256, "N", 0, 128,
		"vertex { x = 300.0; y = 0.0; }\nvertex { x = 300.0; y = 32.0; }\nvertex { x = 332.0; y = 32.0; }\nvertex { x = 332.0; y = 0.0; }\n"
		"linedef { v1 = 4; v2 = 5; sidefront = 4; blocking = true; special = 1; arg0 = 3; }\nlinedef { v1 = 5; v2 = 6; sidefront = 5; blocking = true; }\n"
		"linedef { v1 = 6; v2 = 7; sidefront = 6; blocking = true; }\nlinedef { v1 = 7; v2 = 4; sidefront = 7; blocking = true; }\n"
		"sidedef { sector = 1; texturemiddle = \"POLY\"; }\nsidedef { sector = 1; texturemiddle = \"POLY\"; }\nsidedef { sector = 1; texturemiddle = \"POLY\"; }\n"
		"sidedef { sector = 1; texturemiddle = \"POLY\"; }\n"
		"sector { heightfloor = 0; heightceiling = 128; texturefloor = \"FLOOR\"; textureceiling = \"CEIL\"; lightlevel = 160; }\n"
		"thing { x = 316.0; y = 16.0; type = 9300; angle = 3; }\nthing { x = 128.0; y = 200.0; type = 9301; angle = 3; }\n"
		"thing { x = 64.0; y = 64.0; type = 9081; arg0 = 4; }\nthing { x = 32.0; y = 32.0; type = 9080; id = 4; }\n");
	const Prefab poly = MakePrefab("t", "PO", polyRoom, {});
	Expect(poly.valid && !HasCode(poly, "BadPolyobject") && !HasCode(poly, "UnsupportedThing"), "polyobject: anchor, spot and lines");
	std::string noSpot = polyRoom;
	noSpot.replace(noSpot.find("type = 9301; angle = 3;"), 23, "type = 9301; angle = 4;");
	Expect(HasCode(MakePrefab("t", "PO2", noSpot, {}), "BadPolyobject"), "polyobject: a spot with another number");

	// copies: each copy its own script numbers (in the order of the directory: 1, 5, 7), names and polyobjects, the
	// piece's numbers kept as keys. The special is on the first line (west).
	std::string scripted = withSpecial(" special = 80; arg0 = 5; playeruse = true;");
	scripted.replace(scripted.find("lightlevel = 160;"), 17, "lightlevel = 160; id = 7;");
	scripted += "linedef { v1 = 0; v2 = 2; sidefront = 0; special = 80; arg0str = \"opengate\"; }\n";
	const Prefab sp = MakePrefab("t", "SC", scripted, {}, &beh);
	IdAllocator ids;
	UdmfDoc out;
	Xform xf;
	xf.rot = 1;
	const InstanceInfo a = Instance(sp, xf, ids, out), b = Instance(sp, Xform{}, ids, out);
	Expect(a.acs && b.acs && a.acs->copy == 1 && b.acs->copy == 2, "copies: one per placement");
	if (a.acs && b.acs)
	{
		Expect(a.acs->scripts.at(5) == AcsScriptBase + 1 && b.acs->scripts.at(5) == AcsScriptBase + 4 && a.acs->scripts.at(1) == AcsScriptBase, "copies: scripts renumbered from 20000");
		Expect(a.acs->names.at("OPENGATE") == "OpenGate@1" && b.acs->names.at("OPENGATE") == "OpenGate@2", "copies: named scripts renamed");
		Expect(a.acs->tags.at(7) >= AssembledIdBase && a.acs->tags.at(7) != b.acs->tags.at(7), "copies: tags from 10000, different in each copy");
		Expect(out.lines[a.line].Int("arg0") == AcsScriptBase + 1 && out.lines[b.line].Int("arg0") == AcsScriptBase + 4, "copies: the lines run the scripts of their copy");
		Expect(out.lines[a.line + 4].Str("arg0str") == "OpenGate@1" && out.lines[b.line + 4].Str("arg0str") == "OpenGate@2", "copies: the lines name the scripts of their copy");
		Expect(out.lines[a.line].Int("user_uzbacs") == 1 && out.sectors[a.sector].Int("user_uzbacs") == 1 && out.sectors[b.sector].Int("user_uzbacs") == 2, "copies: lines and tagged sectors marked with their copy");
	}
	UdmfDoc pout;
	IdAllocator pids;
	const InstanceInfo pa = Instance(poly, xf, pids, pout), pb = Instance(poly, xf, pids, pout);
	auto thingOf = [&](const InstanceInfo& in, int type) -> const Block* {
		for (size_t i = in.thing; i < pout.things.size(); ++i)
			if (pout.things[i].Int("type") == type) return &pout.things[i];
		return nullptr;
	};
	const Block *anchorA = thingOf(pa, 9300), *anchorB = thingOf(pb, 9300), *spotA = thingOf(pa, 9301), *picker = thingOf(pa, 9081), *view = thingOf(pa, 9080);
	Expect(anchorA && anchorB && spotA && anchorA->Int("angle") == AssembledPolyBase && spotA->Int("angle") == AssembledPolyBase && anchorB->Int("angle") == AssembledPolyBase + 1,
		"polyobject: renumbered in each copy, and not turned with the piece");
	Expect(pout.lines[pa.line + 4].Int("arg0") == AssembledPolyBase && pout.lines[pb.line + 4].Int("arg0") == AssembledPolyBase + 1, "polyobject: its lines follow");
	Expect(picker && view && picker->Int("arg0") == view->Int("id") && view->Int("id") >= AssembledIdBase, "SkyPicker: its SkyViewpoint renumbered with it");
	{
		// Polyobj_MoveTo: the point moves with the piece
		std::string moveTo = polyRoom;
		moveTo.replace(moveTo.find("blocking = true; }"), 18, "blocking = true; special = 88; arg0 = 3; arg1 = 8; arg2 = 100; arg3 = 20; }");
		UdmfDoc mout;
		IdAllocator mids;
		Xform mx;
		mx.rot = 1;
		mx.dx = 1000;
		const InstanceInfo m = Instance(MakePrefab("t", "PM", moveTo, {}), mx, mids, mout);
		const Vec2 q = mx.Apply({100, 20});
		Expect(mout.lines[m.line].Int("arg2") == std::lround(q.x) && mout.lines[m.line].Int("arg3") == std::lround(q.y), "polyobject: Polyobj_MoveTo point moved with the piece");
	}

	// progression: an exit behind a door only a script opens
	const auto door = MakeAcs({{1, "", 0}});
	const Prefab opened = MakePrefab("t", "SD", ScriptDoorPiece(1), {}, &door), closed = MakePrefab("t", "SD0", ScriptDoorPiece(0), {});
	Expect(opened.valid && opened.hasExit && !opened.conns.empty() && opened.conns[0].exit, "progression: a script of the piece may open the door to the exit");
	Expect(closed.conns.empty() || !closed.conns[0].exit, "progression: without the script the exit is not reached");
	// assembled: every copy of the piece gets a module, and the map is verified through the scripted door
	const Catalog cat = MakeCatalog({MakePrefab("t", "R1", Room("room", "doom", 256, 256, "ES"), {}), MakePrefab("t", "SD", ScriptDoorPiece(1), {}, &door)});
	AssembleOptions ao = ParseAssembleOptions({{"rooms", "2-2"}, {"hallways", "0"}, {"corridors", "0"}});
	int verified = 0, modules = 0;
	for (uint64_t seed = 1; seed <= 12; ++seed)
	{
		ao.seed = seed;
		const auto r = Assemble(cat, ao);
		verified += r.ok;
		int copies = 0;
		for (const auto& piece : r.stats.pieces) copies += piece == "SD";
		modules += int(r.acs.size());
		Expect(int(r.acs.size()) == copies, "assembled: one module per copy of the piece with scripts");
		for (const auto& c : r.acs) Expect(c->behavior && !c->scripts.empty() && c->scripts.begin()->second >= AcsScriptBase, "assembled: the copy carries its BEHAVIOR and numbers");
	}
	Expect(verified == 12 && modules >= 12, "assembled: maps verified through the door a script opens");
	std::printf("  piece scripts: %d of 12 maps verified, %d copies with scripts\n", verified, modules);
}

int main()
{
	TestUdmf();
	TestPieceScripts();
	TestValidator();
	TestTransform();
	TestAssembler();
	TestSkybox();
	TestJump();
	TestRowConnector();
	TestVertexHeightThings();
	TestDoorsAsMarked();
	TestLowConnector();
	TestRepeat();
	TestEvents();
	TestWidthsAndWalls();
	TestSkyWalls();
	TestPortalNavigation();
	TestPortals();
	TestAuthorChoices();
	if (failures) std::printf("%d failures\n", failures);
	else std::puts("prefab tests passed");
	return failures ? 1 : 0;
}
