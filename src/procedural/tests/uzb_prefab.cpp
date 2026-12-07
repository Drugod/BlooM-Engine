// SPDX-License-Identifier: GPL-3.0-or-later
// uzb_prefab: the prefab tools of UZBloom (FASE 1.5) outside the engine.
//
//   uzb_prefab check [--jump J] <wad|dir>...
//       validates every prefab (PREFAB_SPEC.md) and lists errors and warnings
//   uzb_prefab assemble --procinfo <file> [--episode E] [--map M] --seed S --out <wad> <wad|dir>...
//       builds one map with the generator options of a PROCINFO episode
//   uzb_prefab mass --procinfo <file> [--episode E] --seeds N [--maps M] [--first F] [--report <md>] <wad|dir>...
//       builds N seeds x M maps twice and reports verification, causes of
//       rejected attempts, times and determinism
//   uzb_prefab json [--jump J] <wad>...
//       the verdict of each prefab as JSON, one line per map (as uzb_prefab serve
//       and the WebAssembly validator of Prefab Forge answer)
//   --jump J: the highest ledge the player climbs by jumping (PROCINFO jump;
//       default 32; 0: no jumping). assemble and mass take it from the PROCINFO
//   uzb_prefab serve [--port 8765] [--root <dir>] [--resource <wad|pk3>]...
//       the validator for Prefab Forge: an HTTP server on 127.0.0.1 only that
//       serves the files of <dir> (index.html...) and answers POST /check?name=M
//       (body: a TEXTMAP) with the verdict of the engine as JSON. The resources
//       (IWAD, mod) are listed at GET /resources and read at GET /resource/N,
//       with HTTP byte ranges, for the textures of the 3D view
#include "../proc_info.h"
#include "../prefab/prefab_assembler.h"
#include "../prefab/prefab_check.h"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <map>
#include <set>
#include <sstream>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#define WIN32_LEAN_AND_MEAN
#include <winsock2.h>
#include <ws2tcpip.h>
using Socket = SOCKET;
#else
#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <unistd.h>
using Socket = int;
#define INVALID_SOCKET (-1)
#define closesocket close
#endif

using BloomProc::ProcInfo;
using BloomProc::ParseProcInfo;
using namespace BloomProc::Prefab;
namespace fs = std::filesystem;

namespace
{
std::vector<uint8_t> ReadFile(const fs::path& p)
{
	std::ifstream in(p, std::ios::binary);
	return std::vector<uint8_t>((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
}

std::vector<fs::path> Inputs(const std::vector<std::string>& args)
{
	std::vector<fs::path> out;
	for (const auto& a : args)
	{
		if (fs::is_directory(a))
		{
			std::vector<fs::path> found;
			for (const auto& e : fs::recursive_directory_iterator(a))
			{
				std::string ext = e.path().extension().string();
				for (auto& c : ext) c = char(tolower(c));
				if (e.is_regular_file() && ext == ".wad") found.push_back(e.path());
			}
			std::sort(found.begin(), found.end());
			out.insert(out.end(), found.begin(), found.end());
		}
		else
			out.push_back(a);
	}
	return out;
}

Catalog Load(const std::vector<fs::path>& files, bool print, const BloomProc::Prefab::PrefabEnv& env = {})
{
	std::vector<BloomProc::Prefab::Prefab> all;
	for (const auto& f : files)
	{
		try
		{
			for (auto& p : LoadPrefabWad(ReadFile(f), f.filename().string(), env))
			{
				if (print)
				{
					for (const auto& d : p.diags)
						std::printf("%s %s [%s] %s\n", d.error ? "ERROR" : "warning", d.prefab.c_str(), d.code.c_str(), d.message.c_str());
				}
				all.push_back(std::move(p));
			}
		}
		catch (const std::exception& e)
		{
			std::printf("ERROR %s: %s\n", f.string().c_str(), e.what());
		}
	}
	return MakeCatalog(std::move(all));
}

std::string Option(std::vector<std::string>& args, const char* name, const char* fallback)
{
	for (size_t i = 0; i + 1 < args.size(); ++i)
		if (args[i] == name)
		{
			std::string v = args[i + 1];
			args.erase(args.begin() + long(i), args.begin() + long(i) + 2);
			return v;
		}
	return fallback ? fallback : "";
}

BloomProc::Prefab::PrefabEnv EnvOf(const AssembleOptions& o)
{
	BloomProc::Prefab::PrefabEnv env;
	env.crouch = o.crouch;
	env.jump = o.jump;
	return env;
}

BloomProc::Prefab::PrefabEnv JumpEnv(std::vector<std::string>& args)
{
	BloomProc::Prefab::PrefabEnv env;
	env.jump = std::stod(Option(args, "--jump", "32"));
	return env;
}

AssembleOptions EpisodeOptions(const std::string& procinfo, int episode)
{
	std::ifstream in(procinfo, std::ios::binary);
	std::stringstream text;
	text << in.rdbuf();
	const ProcInfo info = ParseProcInfo(text.str(), procinfo);
	if (episode < 1 || episode > int(info.episodes.size())) throw std::runtime_error("no episode " + std::to_string(episode) + " in " + procinfo);
	std::vector<std::string> unknown;
	return ParseAssembleOptions(info.Config(episode), &unknown);
}

std::string Hex(uint64_t v)
{
	char b[20];
	std::snprintf(b, sizeof(b), "%016llx", static_cast<unsigned long long>(v));
	return b;
}

int Check(std::vector<std::string> args)
{
	const auto env = JumpEnv(args);
	const Catalog c = Load(Inputs(args), true, env);
	int errors = 0, valid = 0;
	std::map<std::string, int> kinds;
	for (const auto& p : c.prefabs)
	{
		if (p.valid) ++valid;
		else ++errors;
		++kinds[(p.kind.empty() ? "?" : p.kind) + (p.zone.empty() ? "" : "/" + p.zone)];
	}
	std::printf("%zu prefabs: %d valid, %d with errors, %d usable by the assembler; digest %s\n", c.prefabs.size(), valid, errors, c.usable,
		Hex(c.digest).c_str());
	for (const auto& [k, n] : kinds) std::printf("  %s: %d\n", k.c_str(), n);
	return errors ? 1 : 0;
}

int AssembleOne(std::vector<std::string> args)
{
	const std::string procinfo = Option(args, "--procinfo", nullptr);
	const int episode = std::stoi(Option(args, "--episode", "1"));
	const int map = std::stoi(Option(args, "--map", "1"));
	const uint64_t seed = std::stoull(Option(args, "--seed", "1"));
	const std::string outPath = Option(args, "--out", "assembled.wad");
	const std::string mapName = Option(args, "--name", "MAP01");
	const int attempts = std::stoi(Option(args, "--attempts", "16"));
	AssembleOptions o = EpisodeOptions(procinfo, episode);
	o.seed = seed;
	o.level = map;
	o.attempts = attempts;
	const auto t0 = std::chrono::steady_clock::now();
	const Catalog c = Load(Inputs(args), false, EnvOf(o));
	const double loadMs = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
	const auto r = Assemble(c, o);
	const auto wad = AssembledWad(r.doc, mapName);
	std::ofstream(outPath, std::ios::binary).write(reinterpret_cast<const char*>(wad.data()), std::streamsize(wad.size()));
	std::printf("%s\ncatalog %zu prefabs (%d usable) loaded in %.1f ms; assembled in %.1f ms; %zu bytes -> %s\n", r.report.c_str(), c.prefabs.size(),
		c.usable, loadMs, r.ms, wad.size(), outPath.c_str());
	return r.ok ? 0 : 1;
}

// Repairs the marks of a prefab for tests: drops the connectors the validator
// refuses, keeps the largest group of connectors reachable from each other,
// and drops the spots outside that group. The geometry is not touched.
std::string FixPrefab(const std::string& map, std::string text, std::string& note)
{
	for (int round = 0; round < 6; ++round)
	{
		const auto p = MakePrefab("fix", map, text, {});
		if (p.valid || p.doc.ns.empty()) break;
		UdmfDoc doc = ParseUdmf(text);
		std::set<int> drop;
		for (const auto& d : p.diags)
			if (d.code == "BadConnector")
			{
				const auto at = d.message.find("connector line ");
				if (at != std::string::npos) drop.insert(std::atoi(d.message.c_str() + at + 15));
			}
		// mutual reachability between the remaining connectors
		const MapGeom g(p.doc);
		std::vector<std::vector<char>> reach;
		for (const auto& c : p.conns) reach.push_back(ExploreFrom(g, c.sector, {}).reached);
		size_t best = 0, bestCount = 0;
		for (size_t i = 0; i < p.conns.size(); ++i)
		{
			size_t n = 0;
			for (size_t j = 0; j < p.conns.size(); ++j) n += reach[i][size_t(p.conns[j].sector)] && reach[j][size_t(p.conns[i].sector)];
			if (n > bestCount) best = i, bestCount = n;
		}
		for (size_t j = 0; j < p.conns.size(); ++j)
			if (!(reach[best][size_t(p.conns[j].sector)] && reach[j][size_t(p.conns[best].sector)])) drop.insert(p.conns[j].line);
		for (int l : drop)
			if (l >= 0 && size_t(l) < doc.lines.size()) doc.lines[size_t(l)].Erase("user_conn");
		// spots outside the group
		std::vector<Block> things;
		for (auto& t : doc.things)
		{
			if (t.Int("type") == SpotThing && !p.conns.empty())
			{
				const int s = g.SectorAt(t.Num("x"), t.Num("y"));
				if (s < 0 || !reach[best][size_t(s)]) continue;
			}
			things.push_back(t);
		}
		doc.things = std::move(things);
		const std::string next = WriteUdmf(doc);
		if (next == text) break;
		text = next;
		note += " round " + std::to_string(round) + ": " + std::to_string(drop.size()) + " connectors dropped;";
	}
	return text;
}

int Fix(std::vector<std::string> args)
{
	if (args.size() < 2) throw std::runtime_error("fix <in.wad> <out.wad>");
	auto lumps = ReadWad(ReadFile(args[0]));
	int fixed = 0, valid = 0, total = 0;
	for (size_t i = 0; i + 1 < lumps.size(); ++i)
		if (lumps[i + 1].name == "TEXTMAP")
		{
			std::string note;
			const std::string text(lumps[i + 1].data.begin(), lumps[i + 1].data.end());
			const std::string out = FixPrefab(lumps[i].name, text, note);
			++total;
			if (out != text) ++fixed;
			if (MakePrefab("fix", lumps[i].name, out, {}).valid) ++valid;
			lumps[i + 1].data.assign(out.begin(), out.end());
		}
	const auto bytes = WriteWad(lumps);
	std::ofstream(args[1], std::ios::binary).write(reinterpret_cast<const char*>(bytes.data()), std::streamsize(bytes.size()));
	std::printf("%s: %d prefabs, %d repaired, %d valid\n", args[0].c_str(), total, fixed, valid);
	return 0;
}

// why a prefab is not valid: for each connector the boundary between the
// sectors it reaches and the rest, with the heights at each blocking line
int Explain(std::vector<std::string> args)
{
	const auto env = JumpEnv(args);
	if (args.size() < 2) throw std::runtime_error("explain [--jump J] <wad> <map>");
	for (auto& p : LoadPrefabWad(ReadFile(args[0]), fs::path(args[0]).filename().string(), env))
	{
		if (p.map != args[1]) continue;
		for (const auto& d : p.diags) std::printf("%s [%s] %s\n", d.error ? "ERROR" : "warning", d.code.c_str(), d.message.c_str());
		const MapGeom g(p.doc, env.crouch ? 28 : 56, env.jump);
		std::printf("control sectors:");
		for (int cs : p.controlSectors) std::printf(" %d", cs);
		std::printf(" (%zu vertices); segments %zu of %zu lines\n", p.controlVertices.size(), p.segments.size(), p.doc.lines.size());
		for (size_t k = 0; k < p.conns.size(); ++k)
		{
			const auto& c = p.conns[k];
			const Vec2 in{(c.a.x + c.b.x) / 2 - c.n.x * 16, (c.a.y + c.b.y) / 2 - c.n.y * 16};
			(void)in;
			const auto r = ExploreFrom(g, c.sector, {});
			int reached = 0;
			for (char x : r.reached) reached += x;
			std::string missing;
			for (const auto& o : p.conns)
				if (!r.reached[size_t(o.sector)]) missing += " " + std::to_string(o.line);
			std::printf("connector line %d (sector %d): reaches %d of %zu sectors; misses connectors%s\n", c.line, r.startSector, reached, g.sectors.size(),
				missing.empty() ? " none" : missing.c_str());
			// the lines where the way from this connector stops (for every connector that misses others)
			if (missing.empty()) continue;
			int shown = 0;
			for (size_t i = 0; i < g.lines.size() && shown < 25; ++i)
			{
				const auto& l = g.lines[i];
				if (l.front < 0 || l.back < 0) continue;
				if (r.reached[size_t(l.front)] == r.reached[size_t(l.back)]) continue;
				++shown;
				std::printf("  line %zu: sectors %d%s/%d%s floor %.0f/%.0f ceil %.0f/%.0f sector floors %.0f/%.0f%s special %d\n", i, l.front,
					r.reached[size_t(l.front)] ? "*" : "", l.back, r.reached[size_t(l.back)] ? "*" : "", l.floorF, l.floorB, l.ceilF, l.ceilB,
					g.sectors[size_t(l.front)].floor, g.sectors[size_t(l.back)].floor, l.blocking ? " blocking" : "", l.special);
			}
		}
	}
	return 0;
}

// --- serve: the validator of Prefab Forge -----------------------------------

bool SendAll(Socket s, const std::string& data)
{
	for (size_t at = 0; at < data.size();)
	{
		const int n = send(s, data.data() + at, int(std::min<size_t>(data.size() - at, 1 << 20)), 0);
		if (n <= 0) return false;
		at += size_t(n);
	}
	return true;
}

void Reply(Socket s, int status, const char* reason, const std::string& type, const std::string& body)
{
	std::ostringstream h;
	h << "HTTP/1.1 " << status << " " << reason << "\r\nContent-Type: " << type << "\r\nContent-Length: " << body.size()
	  << "\r\nCache-Control: no-store\r\nConnection: close\r\n\r\n";
	SendAll(s, h.str() + body);
}

// One request: GET of a file of the root folder (no subfolders), GET /ping,
// POST /check. Requests for another host are refused (DNS rebinding).
// A file, whole or one byte range, streamed in blocks of 1 MB (a PK3 of hundreds of MB is never held in memory).
void SendFile(Socket s, const fs::path& file, const std::string& range)
{
	std::error_code error;
	const uint64_t total = fs::file_size(file, error);
	if (error) return Reply(s, 404, "Not Found", "text/plain", "not found");
	uint64_t from = 0, to = total ? total - 1 : 0;
	const bool partial = range.rfind("bytes=", 0) == 0;
	if (partial)
	{
		const size_t dash = range.find('-', 6);
		try
		{
			from = std::stoull(range.substr(6, dash - 6));
			if (dash != std::string::npos && dash + 1 < range.size()) to = std::min<uint64_t>(to, std::stoull(range.substr(dash + 1)));
		}
		catch (const std::exception&)
		{
			return Reply(s, 416, "Range Not Satisfiable", "text/plain", "bad range");
		}
		if (from >= total || from > to) return Reply(s, 416, "Range Not Satisfiable", "text/plain", "bad range");
	}
	uint64_t count = total ? to - from + 1 : 0;
	std::ostringstream h;
	h << "HTTP/1.1 " << (partial ? "206 Partial Content" : "200 OK") << "\r\nContent-Type: application/octet-stream\r\nContent-Length: " << count
	  << "\r\nAccept-Ranges: bytes\r\n";
	if (partial) h << "Content-Range: bytes " << from << "-" << to << "/" << total << "\r\n";
	h << "Cache-Control: no-store\r\nConnection: close\r\n\r\n";
	if (!SendAll(s, h.str())) return;
	std::ifstream in(file, std::ios::binary);
	in.seekg(std::streamoff(from));
	std::vector<char> block(1 << 20);
	while (count > 0 && in)
	{
		in.read(block.data(), std::streamsize(std::min<uint64_t>(count, block.size())));
		const size_t got = size_t(in.gcount());
		if (!got || !SendAll(s, std::string(block.data(), got))) return;
		count -= got;
	}
}

void Handle(Socket s, const fs::path& root, const std::vector<fs::path>& resources, int port)
{
	std::string in;
	char buf[65536];
	size_t head = std::string::npos;
	while ((head = in.find("\r\n\r\n")) == std::string::npos)
	{
		const int n = recv(s, buf, sizeof(buf), 0);
		if (n <= 0 || in.size() > (1 << 16)) return;
		in.append(buf, size_t(n));
	}
	std::istringstream lines(in.substr(0, head));
	std::string method, target, line;
	lines >> method >> target;
	std::getline(lines, line);
	size_t length = 0;
	std::string host, range;
	while (std::getline(lines, line))
	{
		if (!line.empty() && line.back() == '\r') line.pop_back();
		const size_t colon = line.find(':');
		if (colon == std::string::npos) continue;
		std::string key = line.substr(0, colon), value = line.substr(colon + 1);
		for (auto& c : key) c = char(tolower(c));
		value.erase(0, value.find_first_not_of(' '));
		if (key == "content-length") length = size_t(std::stoull(value));
		if (key == "host") host = value;
		if (key == "range") range = value;
	}
	if (host != "127.0.0.1:" + std::to_string(port) && host != "localhost:" + std::to_string(port))
		return Reply(s, 403, "Forbidden", "text/plain", "only http://127.0.0.1:" + std::to_string(port) + "/");
	if (length > (64u << 20)) return Reply(s, 413, "Payload Too Large", "text/plain", "too large");
	std::string body = in.substr(head + 4);
	while (body.size() < length)
	{
		const int n = recv(s, buf, sizeof(buf), 0);
		if (n <= 0) return;
		body.append(buf, size_t(n));
	}
	const size_t q = target.find('?');
	const std::string path = target.substr(0, q), query = q == std::string::npos ? "" : target.substr(q + 1);
	if (method == "POST" && path == "/check")
	{
		std::string name = "PREFAB";
		if (query.rfind("name=", 0) == 0)
		{
			name.clear();
			for (char c : query.substr(5))
				if (isalnum(static_cast<unsigned char>(c)) || c == '_') name += char(toupper(static_cast<unsigned char>(c)));
		}
		return Reply(s, 200, "OK", "application/json", CheckJson(name.substr(0, 8), body));
	}
	if (method == "GET" && path == "/resources")
	{
		std::ostringstream j;
		j << "[";
		for (size_t i = 0; i < resources.size(); ++i)
		{
			std::error_code error;
			j << (i ? "," : "") << "{\"name\":" << JsonString(resources[i].filename().string()) << ",\"size\":" << fs::file_size(resources[i], error) << "}";
		}
		j << "]";
		return Reply(s, 200, "OK", "application/json", j.str());
	}
	if (method == "GET" && path.rfind("/resource/", 0) == 0)
	{
		const std::string index = path.substr(10);
		if (!index.empty() && index.size() < 4 && std::all_of(index.begin(), index.end(), [](char c) { return c >= '0' && c <= '9'; }) &&
			std::stoul(index) < resources.size())
			return SendFile(s, resources[std::stoul(index)], range);
		return Reply(s, 404, "Not Found", "text/plain", "not found");
	}
	if (method == "GET" && path == "/ping") return Reply(s, 200, "OK", "application/json", "{\"validator\":\"uzb_prefab\",\"recipe\":" + std::to_string(AssemblerRecipe) + "}");
	if (method == "GET")
	{
		const std::string file = path == "/" ? "index.html" : path.substr(1);
		const bool plain = !file.empty() && file.find("..") == std::string::npos &&
						   std::all_of(file.begin(), file.end(), [](char c) { return isalnum(static_cast<unsigned char>(c)) || c == '.' || c == '_' || c == '-'; });
		if (plain && fs::is_regular_file(root / file))
		{
			const auto bytes = ReadFile(root / file);
			const std::string ext = fs::path(file).extension().string();
			const std::string type = ext == ".html" ? "text/html; charset=utf-8" : ext == ".js" ? "text/javascript" : ext == ".css" ? "text/css"
								   : ext == ".md" || ext == ".txt" ? "text/plain; charset=utf-8" : ext == ".png" ? "image/png" : "application/octet-stream";
			return Reply(s, 200, "OK", type, std::string(bytes.begin(), bytes.end()));
		}
	}
	Reply(s, 404, "Not Found", "text/plain", "not found");
}

int JsonVerdicts(std::vector<std::string> args)
{
	const auto env = JumpEnv(args);
	for (const auto& f : Inputs(args))
	{
		const auto lumps = ReadWad(ReadFile(f));
		for (size_t i = 0; i + 1 < lumps.size(); ++i)
		{
			if (lumps[i + 1].name != "TEXTMAP") continue;
			// the BEHAVIOR of the map, up to ENDMAP (FASE 1.6, part 2), as LoadPrefabWad
			const std::vector<uint8_t>* behavior = nullptr;
			for (size_t k = i + 2; k < lumps.size() && lumps[k].name != "ENDMAP"; ++k)
				if (lumps[k].name == "BEHAVIOR") behavior = &lumps[k].data;
			const auto& d = lumps[i + 1].data;
			std::printf("%s\t%s\n", lumps[i].name.c_str(), CheckJson(lumps[i].name, std::string(d.begin(), d.end()), env, behavior).c_str());
		}
	}
	return 0;
}

int Serve(std::vector<std::string> args)
{
	const int port = std::stoi(Option(args, "--port", "8765"));
	const fs::path root = fs::absolute(Option(args, "--root", "."));
	// the resources for the textures, in load order (IWAD first); only these files are served besides the root
	std::vector<fs::path> resources;
	for (std::string r; !(r = Option(args, "--resource", "")).empty();)
	{
		if (!fs::is_regular_file(r)) throw std::runtime_error("resource not found: " + r);
		resources.push_back(fs::absolute(r));
	}
#ifdef _WIN32
	WSADATA wsa;
	if (WSAStartup(MAKEWORD(2, 2), &wsa)) throw std::runtime_error("cannot start Winsock");
#endif
	const Socket server = socket(AF_INET, SOCK_STREAM, 0);
	if (server == INVALID_SOCKET) throw std::runtime_error("cannot create a socket");
#ifdef _WIN32
	BOOL exclusive = TRUE;
	setsockopt(server, SOL_SOCKET, SO_EXCLUSIVEADDRUSE, reinterpret_cast<const char*>(&exclusive), sizeof(exclusive));
#endif
	sockaddr_in addr{};
	addr.sin_family = AF_INET;
	addr.sin_port = htons(uint16_t(port));
	addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK); // this computer only
	if (bind(server, reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) != 0 || listen(server, 16) != 0)
		throw std::runtime_error("port " + std::to_string(port) + " is in use (is the validator already running?)");
	std::printf("UZBloom prefab validator for Prefab Forge: http://127.0.0.1:%d/ (this computer only)\nServing %s\n", port, root.string().c_str());
	for (const auto& r : resources) std::printf("Texture resource: %s\n", r.string().c_str());
	std::printf("Close this window to stop it.\n");
	std::fflush(stdout);
	for (;;)
	{
		const Socket c = accept(server, nullptr, nullptr);
		if (c == INVALID_SOCKET) continue;
#ifdef _WIN32
		DWORD timeout = 10000;
		setsockopt(c, SOL_SOCKET, SO_RCVTIMEO, reinterpret_cast<const char*>(&timeout), sizeof(timeout));
#else
		timeval timeout{10, 0};
		setsockopt(c, SOL_SOCKET, SO_RCVTIMEO, &timeout, sizeof(timeout));
#endif
		try
		{
			Handle(c, root, resources, port);
		}
		catch (const std::exception& e)
		{
			Reply(c, 500, "Internal Server Error", "text/plain", e.what());
		}
		closesocket(c);
	}
}

int Mass(std::vector<std::string> args)
{
	const std::string procinfo = Option(args, "--procinfo", nullptr);
	const int episode = std::stoi(Option(args, "--episode", "1"));
	const int seeds = std::stoi(Option(args, "--seeds", "1024"));
	const int maps = std::stoi(Option(args, "--maps", "7"));
	const uint64_t first = std::stoull(Option(args, "--first", "1"));
	const std::string reportPath = Option(args, "--report", "");
	const std::string dump = Option(args, "--dump", "");
	const std::string show = Option(args, "--show", "");
	AssembleOptions base = EpisodeOptions(procinfo, episode);
	base.attempts = std::stoi(Option(args, "--attempts", "16"));
	const auto t0 = std::chrono::steady_clock::now();
	const Catalog c = Load(Inputs(args), false, EnvOf(base));
	const double loadMs = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();

	int total = 0, ok = 0, firstTry = 0, same = 0, differ = 0, attempts = 0, maxAttempt = 0;
	double msSum = 0, msMax = 0;
	std::map<std::string, int> causes;
	std::map<std::string, double> sums;
	std::map<std::string, PieceTries> tries; // how each piece fared, over every attempt (2026-12-06)
	std::map<std::string, int> inMaps;		 // its copies in the verified maps
	std::vector<std::string> failed;
	for (int s = 0; s < seeds; ++s)
		for (int m = 1; m <= maps; ++m)
		{
			AssembleOptions o = base;
			o.seed = first + uint64_t(s);
			o.level = m;
			const auto r = Assemble(c, o);
			++total;
			ok += r.ok;
			firstTry += r.ok && r.attempt == 0;
			attempts += r.attempt + 1;
			maxAttempt = std::max(maxAttempt, r.attempt + 1);
			msSum += r.ms;
			msMax = std::max(msMax, r.ms);
			for (const auto& f : r.failures)
			{
				std::string cause = f.substr(f.find(": ") + 2);
				cause = cause.substr(0, cause.find_first_of("0123456789(") == std::string::npos ? cause.size() : cause.find_first_of("0123456789("));
				++causes[cause];
			}
			for (const auto& [name, t] : r.tries)
			{
				PieceTries& all = tries[name];
				all.picked += t.picked;
				all.placed += t.placed;
				all.groupsBack += t.groupsBack;
				all.noRoomBehind += t.noRoomBehind;
			}
			if (r.ok)
				for (const auto& name : r.stats.pieces) ++inMaps[name];
			if (!r.ok) failed.push_back("seed " + std::to_string(o.seed) + " map " + std::to_string(m) + ": " + (r.failures.empty() ? "?" : r.failures.back()));
			const auto& st = r.stats;
			sums["rooms"] += st.rooms;
			sums["links"] += st.links;
			sums["joints"] += st.joints;
			sums["doors"] += st.doors;
			sums["locks"] += st.locks;
			sums["keys"] += st.keys;
			sums["monsters"] += st.monsters;
			sums["items"] += st.items;
			sums["decor groups"] += st.decorActors;
			sums["decor islands"] += st.decorIslands;
			sums["overlays"] += st.overlays;
			sums["lines"] += st.lines;
			sums["sectors"] += st.sectors;
			sums["exit closets"] += st.exitCloset;
			sums["exit backtracks"] += st.backtracks;
			sums["locks dropped"] += st.unlocked;
			sums["generated hallways"] += st.corridors;
			sums["zone frontiers"] += st.zones.size() > 1;
			sums["portals"] += st.portals;
			sums["portals in the same piece"] += st.ownPortals;
			sums["portals between heights"] += st.heightPortals;
			sums["connector groups closed"] += st.closedGroups;
			sums["sky walls"] += st.horizons;
			// determinism: the same map again
			const auto again = Assemble(c, o);
			const std::string a = WriteUdmf(r.doc), b = WriteUdmf(again.doc);
			if (a == b) ++same;
			else ++differ;
			if (!dump.empty() && s < 4)
			{
				const auto wad = AssembledWad(r.doc, "MAP01");
				const auto path = fs::path(dump) / ("seed" + std::to_string(o.seed) + "-map" + std::to_string(m) + ".wad");
				fs::create_directories(dump);
				std::ofstream(path, std::ios::binary).write(reinterpret_cast<const char*>(wad.data()), std::streamsize(wad.size()));
			}
		}
	std::ostringstream md;
	md << "# Prueba masiva del ensamblador de prefabs\n\n";
	md << "- PROCINFO: `" << procinfo << "`, episodio " << episode << "; catálogo de " << c.prefabs.size() << " prefabs (" << c.usable
	   << " utilizables), digest `" << Hex(c.digest) << "`, cargado en " << loadMs << " ms\n";
	md << "- Mapas: " << total << " (" << seeds << " semillas desde " << first << " x " << maps << " mapas)\n";
	md << "- Verificados (geometría y progresión demostrada sobre el mapa final): " << ok << " (" << 100.0 * ok / std::max(1, total) << " %)\n";
	md << "- Al primer intento: " << firstTry << " (" << 100.0 * firstTry / std::max(1, total) << " %); intentos medios " << double(attempts) / std::max(1, total)
	   << ", máximo " << maxAttempt << "\n";
	md << "- Intentos rechazados: " << attempts - total << " de " << attempts << " (" << 100.0 * (attempts - total) / std::max(1, attempts) << " %)\n";
	md << "- Causas de rechazo:\n";
	for (const auto& [k, n] : causes) md << "  - " << k << ": " << n << "\n";
	md << "- Tiempo de ensamblado: media " << msSum / std::max(1, total) << " ms, máximo " << msMax << " ms (incluye reintentos y verificación)\n";
	md << "- Determinismo: " << same << " iguales, " << differ << " distintos (cada mapa generado dos veces)\n";
	md << "- Medias por mapa:";
	for (const auto& [k, v] : sums) md << " " << k << " " << v / std::max(1, total) << ";";
	md << "\n";
	// each room and hallway of the catalog: how often the assembler picked it, fitted it in a gap (placed it), kept it
	// or took it back because its groups of connectors could not be joined (and of those, with no room behind a
	// portal), and its copies in the verified maps. Most picks fail for the shape of the gap, as for any piece; the
	// groups are the trouble of a piece taken back in more than half of the places it fitted (8 at least), and a
	// piece picked but never in a verified map is listed too
	{
		std::vector<std::string> names;
		for (const auto& p : c.prefabs)
			if (p.usable && (p.IsRoom() || p.IsLink()) && p.source != "uzbloom") names.push_back(p.map);
		std::sort(names.begin(), names.end());
		names.erase(std::unique(names.begin(), names.end()), names.end());
		std::vector<std::string> seldom;
		md << "\n## Uso de cada pieza\n\n";
		md << "Elegida: veces que el ensamblador la escogió para un hueco; en cada una prueba varias posiciones y giros, y casi siempre la forma del "
			  "hueco no deja ponerla, como a cualquier pieza. Cabía: posiciones en que se pudo poner. De ellas, colocada: se quedó puesta; retirada por "
			  "grupos: se quitó porque sus grupos de conectores no se podían unir con portales, y sin sitio detrás: de esas, cuando algún portal no "
			  "tenía sitio para su pequeño sector de detrás. Todos los intentos cuentan, también los de mapas rechazados.\n\n";
		md << "| Pieza | Elegida | Cabía | Colocada | Retirada por grupos | Sin sitio detrás | En mapas verificados |\n|---|---:|---:|---:|---:|---:|---:|\n";
		for (const auto& name : names)
		{
			const PieceTries t = tries.count(name) ? tries[name] : PieceTries{};
			const int used = inMaps.count(name) ? inMaps[name] : 0, fit = t.placed + t.groupsBack;
			md << "| " << name << " | " << t.picked << " | " << fit << " | " << t.placed << " | " << t.groupsBack << " | " << t.noRoomBehind << " | " << used
			   << " |\n";
			if ((fit >= 8 && t.groupsBack * 2 > fit) || (t.picked > 0 && used == 0))
				seldom.push_back(name + " (" + std::to_string(fit ? 100 * t.groupsBack / fit : 0) + " % retirada)");
		}
		md << "\n- Piezas con problemas por sus grupos (retiradas más de la mitad de las veces que cabían) o que nunca llegan a un mapa verificado: ";
		if (seldom.empty()) md << "ninguna";
		for (size_t i = 0; i < seldom.size(); ++i) md << (i ? ", " : "") << seldom[i];
		md << "\n";
	}
	if (!failed.empty())
	{
		md << "- Mapas no verificados (primeros 20):\n";
		for (size_t i = 0; i < failed.size() && i < 20; ++i) md << "  - " << failed[i] << "\n";
	}
	std::cout << md.str();
	if (!show.empty())
		for (const auto& f : failed)
			if (f.find(show) != std::string::npos) std::cout << "show: " << f << "\n";
	if (!reportPath.empty()) std::ofstream(reportPath, std::ios::binary) << md.str();
	return ok == total && differ == 0 ? 0 : 1;
}
}

int main(int argc, char** argv)
{
	if (argc < 2)
	{
		std::puts("uzb_prefab check|assemble|mass ... (see the source header)");
		return 2;
	}
	std::vector<std::string> args(argv + 2, argv + argc);
	try
	{
		if (!std::strcmp(argv[1], "check")) return Check(args);
		if (!std::strcmp(argv[1], "assemble")) return AssembleOne(args);
		if (!std::strcmp(argv[1], "mass")) return Mass(args);
		if (!std::strcmp(argv[1], "explain")) return Explain(args);
		if (!std::strcmp(argv[1], "fix")) return Fix(args);
		if (!std::strcmp(argv[1], "serve")) return Serve(args);
		if (!std::strcmp(argv[1], "json")) return JsonVerdicts(args);
	}
	catch (const std::exception& e)
	{
		std::printf("error: %s\n", e.what());
		return 2;
	}
	std::puts("unknown command");
	return 2;
}
