// SPDX-License-Identifier: GPL-3.0-or-later
// Contract tests of the prefab assembler (FASE 1.5).
#include "../prefab/prefab_assembler.h"

#include <cmath>
#include <cstdio>
#include <sstream>
#include <string>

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
// ("N", "E", "S", "W"), with extra UDMF text appended.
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
	Expect(HasCode(MakePrefab("t", "E", poly, {}), "UnsupportedSpecial"), "validator: polyobject refused");
	std::string acs = Room("room", "doom", 256, 256, "N");
	acs.replace(acs.find("blocking = true; }"), 18, "blocking = true; special = 80; arg0 = 1; }");
	Expect(HasCode(MakePrefab("t", "F", acs, {}), "UnsupportedSpecial"), "validator: ACS refused");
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
	Expect(HasCode(up, "Unreachable"), "validator: a ledge 64 units up is unreachable");
	std::string lift = two;
	lift.replace(lift.find("sector { heightfloor = 64; heightceiling = 256; }"), 49, "sector { heightfloor = 64; heightceiling = 256; id = 5; }");
	lift.replace(lift.find("linedef { v1 = 3; v2 = 0; sidefront = 4; }"), 42, "linedef { v1 = 3; v2 = 0; sidefront = 4; special = 62; arg0 = 5; playeruse = true; }");
	const Prefab withLift = MakePrefab("t", "J", lift, {});
	Expect(withLift.valid, "validator: a lift (Plat_DownWaitUpStay) makes the ledge reachable");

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
	Expect(HasCode(MakePrefab("t", "K", chasm, {}), "Unreachable"), "validator: a deadly chasm cuts the way");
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
	list.push_back(MakePrefab("t", "R1", Room("room", "doom", 256, 256, "NESW"), {}));
	list.push_back(MakePrefab("t", "R2", Room("room", "blood", 384, 256, "NS", 32, 200), {}));
	list.push_back(MakePrefab("t", "R3", Room("room", "doom", 512, 384, "NEW", -24, 160), {}));
	list.push_back(MakePrefab("t", "R4", Room("room", "blood", 192, 320, "SE"), {}));
	list.push_back(MakePrefab("t", "R5", Room("section", "neutral", 448, 448, "NESW", 8, 256), {}));
	list.push_back(MakePrefab("t", "H1", Room("hallway", "neutral", 128, 384, "NS"), {}));
	list.push_back(MakePrefab("t", "J1", Room("junction", "neutral", 192, 192, "NESW"), {}));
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
}

int main()
{
	TestUdmf();
	TestValidator();
	TestTransform();
	TestAssembler();
	if (failures) std::printf("%d failures\n", failures);
	else std::puts("prefab tests passed");
	return failures ? 1 : 0;
}
