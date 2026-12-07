// SPDX-License-Identifier: GPL-3.0-or-later
// The procedural game of UZBloom: the PROCINFO configuration, the New Game
// choice, the generation of each map when it is first needed, the session
// state kept in savegames, and the UZBloomProc ZScript interface.
#include "proc_startup.h"
#include "proc_info.h"
#include "proc_textures.h"

#include "actor.h"
#include "doomstat.h"
#include "filesystem.h"
#include "g_input.h"
#include "gamedata/g_mapinfo.h"
#include "gamedata/info.h"
#include "i_system.h"
#include "m_argv.h"
#include "m_random.h"
#include "printf.h"
#include "serializer.h"
#include "i_time.h"
#include "texturemanager.h"
#include "v_draw.h"
#include "v_font.h"
#include "v_video.h"
#include "obsidian/v20_generate.h"
#include "prefab/prefab_assembler.h"
#include "proc_acs_pieces.h"
#include "v_text.h"
#include "version.h"
#include "widgets/themedata.h"
#include "vm.h"

#include <cstdlib>
#include <algorithm>
#include <atomic>
#include <chrono>
#include <cinttypes>
#include <cmath>
#include <filesystem>
#include <future>
#include <map>
#include <memory>
#include <random>
#include <stdexcept>

FARG(procgame, "Play", "Start the procedural game of PROCINFO", "[episode]",
	"Skips the menus and starts the procedural game defined by the PROCINFO lump at its hub or at the first map of the episode "
	"(1 by default). -seed sets the seed and -skill the difficulty.");
FARG(procprofile, "Play", "Generation profile of the procedural game", "classic|advanced",
	"Overrides the profile of every episode of PROCINFO: classic (Obsidian v20 as is) or advanced (UZBloom Advanced "
	"Level Design Director). Savegames record it.");
EXTERN_FARG(seed);
EXTERN_FARG(obsidianres);
EXTERN_FARG(procexport);
EXTERN_FARG(nostartup);

namespace BloomProc
{
namespace
{
// Bumped when a change of the generator changes the maps of a seed, so that
// savegames of other versions are refused instead of loading another map.
constexpr int CampaignVersion = 1;

struct GeneratedMap
{
	WadHandle bytes;
	MapDescriptor descriptor;
	// the copies of prefabs with ACS scripts (FASE 1.6, part 2), loaded as modules of their own
	std::vector<std::shared_ptr<const Prefab::AcsCopy>> acs = {};
};

struct Campaign
{
	// PROCINFO
	bool loaded = false;	// a valid PROCINFO was read
	bool supported = false; // and its generator works with this IWAD and engine
	ProcInfo info;
	std::string source;
	std::string resourceDir; // -obsidianres; empty: uzbloom.pk3
	// the New Game menu chose the procedural game
	bool requested = false;
	uint64_t requestedSeed = 0; // -seed with -procgame
	// the running procedural game
	bool active = false;
	uint64_t seed = 0;
	uint32_t completed = 0; // episodes finished (bit e-1)
	bool logos = false;		// the logos of this game are applied
	bool restoring = false; // the next map is rebuilt for a savegame
	std::map<std::string, GeneratedMap> maps;
	// generator "prefabs" (FASE 1.5): the catalog of the prefabs of the loaded
	// resources (read once, when first needed) and what each thing type is
	bool prefabs = false;
	std::shared_ptr<const Prefab::Catalog> catalog;
	std::map<int, int> thingClasses;
} C;

std::string Upper(std::string s)
{
	for (auto& ch : s) ch = char(std::toupper(static_cast<unsigned char>(ch)));
	return s;
}

uint64_t Mix(uint64_t z)
{
	z += 0x9E3779B97F4A7C15ull;
	z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ull;
	z = (z ^ (z >> 27)) * 0x94D049BB133111EBull;
	return z ^ (z >> 31);
}

// Obsidian seeds are Lua numbers: keep them exact as doubles
uint64_t EpisodeSeed(uint64_t seed, int episode) { return Mix(seed * 31 + uint64_t(episode)) % 9007199254740991ull + 1; }

uint64_t RandomSeed()
{
	std::random_device device;
	const uint64_t entropy = (uint64_t(device()) << 32) ^ uint64_t(device()) ^
		uint64_t(std::chrono::high_resolution_clock::now().time_since_epoch().count());
	// up to ten digits, easy to note down and type with -seed
	return Mix(entropy) % 4294967295ull + 1;
}

std::string SimulationRngState()
{
	FSerializer archive;
	archive.OpenWriter(false);
	FRandom::StaticWriteRNGState(archive);
	return archive.GetOutput();
}

}

bool LoadObsidianResource(const std::string& path, std::vector<uint8_t>& out)
{
	const int lump = fileSystem.CheckNumForFullName(("obsidian/" + path).c_str());
	if (lump < 0) return false;
	const auto data = fileSystem.ReadFile(lump);
	out.assign(data.bytes(), data.bytes() + data.size());
	return true;
}

namespace
{
bool ReadDiskFile(const std::filesystem::path& path, std::vector<uint8_t>& out)
{
	std::error_code error;
	const auto size = std::filesystem::file_size(path, error);
	if (error) return false;
	FILE* f = fopen(path.string().c_str(), "rb");
	if (!f) return false;
	out.resize(size_t(size));
	const bool ok = out.empty() || fread(out.data(), 1, out.size(), f) == out.size();
	fclose(f);
	return ok;
}

}

// games/doom/resources.lua DOOM.all_done: the data WADs that v20 merges into
// its output (patches and flats that its maps use)
void ApplyObsidianDataTextures(const std::string& resourceDir)
{
	std::vector<OverlayLump> lumps;
	for (const char* name : {"doom_falls.wad", "lift_flat.wad", "metal_step.wad", "vine_dude.wad", "logos.wad", "invisible_wall.wad"})
	{
		std::vector<uint8_t> wad;
		const std::string rel = std::string("games/doom/data/") + name;
		const bool ok = resourceDir.empty() ? LoadObsidianResource(rel, wad) : ReadDiskFile(std::filesystem::path(resourceDir) / rel, wad);
		if (!ok)
		{
			Printf(TEXTCOLOR_RED "UZBloom: missing Obsidian resource %s\n", rel.c_str());
			continue;
		}
		for (auto& lump : WadSectionLumps(wad)) lumps.push_back(std::move(lump));
	}
	const auto counts = ApplyTextureOverlay(lumps);
	DPrintf(DMSG_NOTIFY, "UZBloom: Obsidian data textures: %d replaced, %d added.\n", counts.replaced, counts.added);
}

namespace
{

const ProcEpisode& Episode(int e) { return C.info.episodes.at(size_t(e - 1)); }

std::string SkyName(int episode, int map)
{
	char name[9];
	snprintf(name, sizeof(name), "UZBS%d%03d", episode, map);
	return name;
}

bool IsHub(const char* mapname) { return !C.info.hub.empty() && !stricmp(mapname, C.info.hub.c_str()); }

bool IsCampaignMap(const char* mapname)
{
	if (!C.loaded || !C.supported || !C.info.enabled) return false;
	int e, m;
	return IsHub(mapname) || C.info.Locate(mapname, e, m);
}

void EndSession()
{
	if (!C.active) return;
	C.active = false;
	C.maps.clear();
	C.logos = false;
	RestoreTextureOverlay();
	Printf("UZBloom: the procedural game ended; textures restored.\n");
}

void StartSession(uint64_t seed, uint32_t completed)
{
	EndSession();
	if (netgame || multiplayer) I_Error("UZBloom: the procedural game is single player for now.");
	C.active = true;
	C.seed = seed;
	C.completed = completed;
	if (!C.prefabs) ApplyObsidianDataTextures(C.resourceDir);
	Printf("UZBloom: procedural game, seed %" PRIu64 " (PROCINFO of %s).\n", seed, C.source.c_str());
}

// The class of the boss of an episode as a DoomEdNum, or -1.
int BossEditorNumber(const std::string& boss)
{
	if (!PClass::FindActor(boss.c_str()))
	{
		Printf(TEXTCOLOR_RED "UZBloom: the boss class %s does not exist.\n", boss.c_str());
		return -1;
	}
	const FName wanted(boss.c_str());
	TMap<int, FDoomEdEntry>::Iterator it(DoomEdMap);
	TMap<int, FDoomEdEntry>::Pair* pair;
	int best = -1;
	while (it.NextPair(pair))
		if (pair->Value.Type && pair->Value.Type->TypeName == wanted && pair->Value.Special <= 0 && (best < 0 || pair->Key < best)) best = pair->Key;
	if (best < 0) Printf(TEXTCOLOR_RED "UZBloom: the boss class %s has no editor number (DoomEdNums in MAPINFO).\n", boss.c_str());
	return best;
}

// The boss replaces the toughest monster of the map (the farthest from the
// player start on equal health) and appears on every skill.
void PlaceBoss(std::vector<V20Thing>& things, int bossNumber, const std::string& boss)
{
	double sx = 0, sy = 0;
	for (const auto& t : things)
		if (t.type == 1)
		{
			sx = t.x;
			sy = t.y;
			break;
		}
	int best = -1, bestHealth = -1;
	double bestDistance = -1;
	for (size_t i = 0; i < things.size(); ++i)
	{
		auto* entry = DoomEdMap.CheckKey(things[i].type);
		if (!entry || !entry->Type) continue;
		auto* def = GetDefaultByType(entry->Type);
		if (!def || !(def->flags3 & MF3_ISMONSTER)) continue;
		const int health = def->health;
		const double distance = std::hypot(things[i].x - sx, things[i].y - sy);
		if (health > bestHealth || (health == bestHealth && distance > bestDistance))
		{
			best = int(i);
			bestHealth = health;
			bestDistance = distance;
		}
	}
	if (best < 0)
	{
		Printf(TEXTCOLOR_RED "UZBloom: no monster to turn into the boss %s.\n", boss.c_str());
		return;
	}
	things[size_t(best)].type = bossNumber;
	things[size_t(best)].options |= 7; // easy, medium and hard
	things[size_t(best)].options &= ~16; // not "not in single player"
}

// The loading screen of a procedural map, drawn like the start screen of the
// engine (black, BOOTLOGO, progress bar) with the current step above the bar.
// It uses the game's 2D drawer, as the start screen's own texture is only
// uploaded while the engine starts.
class LoadingScreen
{
public:
	void Open()
	{
		open = screen != nullptr && !Args->CheckParm(FArg_nostartup);
		fraction = 0;
		last = 0;
	}
	bool IsOpen() const { return open; }
	void Show(const std::string& status, double value)
	{
		if (!open) return;
		fraction = std::max(fraction, std::clamp(value, 0.0, 1.0));
		const bool changed = status != text;
		text = status;
		const uint64_t now = I_msTime();
		if (!changed && fraction < 1.0 && now - last < 30) return;
		last = now;
		Draw();
	}
	void Close() { open = false; }

private:
	void Draw()
	{
		screen->BeginFrame();
		twod->ClearClipRect();
		I_GetEvent();
		const int w = screen->GetWidth(), h = screen->GetHeight();
		twod->Begin(w, h);
		ClearRect(twod, 0, 0, w, h, -1, 0xff000000);
		// a 1280 x 960 frame as the generic start screen, centred
		const double scale = std::min(w / 1280.0, h / 960.0);
		const double ox = (w - 1280 * scale) / 2, oy = (h - 960 * scale) / 2;
		const FTextureID logoId = TexMan.CheckForTexture("BOOTLOGO", ETextureType::Any);
		if (auto logo = logoId.isValid() ? TexMan.GetGameTexture(logoId) : nullptr)
		{
			const double lw = logo->GetDisplayWidth() * scale, lh = logo->GetDisplayHeight() * scale;
			DrawTexture(twod, logo, ox + 640 * scale - lw / 2, oy + 440 * scale - lh / 2, DTA_DestWidthF, lw, DTA_DestHeightF, lh, TAG_DONE);
		}
		const int bx = int(ox + 440 * scale), by = int(oy + 930 * scale);
		const int bw = int(400 * scale), bh = std::max(2, int(8 * scale));
		ClearRect(twod, bx, by, bx + bw, by + bh, -1, 0xff202020);
		if (fraction > 0) ClearRect(twod, bx, by, bx + int(bw * fraction), by + bh, -1, Accent());
		if (FFont* font = NewSmallFont ? NewSmallFont : SmallFont)
		{
			const double ts = std::max(1.0, std::floor(scale * 2));
			const double tw = font->StringWidth(text.c_str()) * ts;
			DrawText(twod, font, CR_GRAY, w / 2.0 - tw / 2, by - (font->GetHeight() + 6) * ts, text.c_str(),
				DTA_ScaleX, ts, DTA_ScaleY, ts, TAG_DONE);
		}
		twod->End();
		screen->Update();
		twod->OnFrameDone();
	}

	// the accent color of the start screen's progress bar (ui/theme.txt)
	static uint32_t Accent()
	{
		const uint32_t argb = Theme::getAccent().toBgra8() | 0xff000000;
		return (argb & 0xffffff) ? argb : 0xfffa0101;
	}
	bool open = false;
	double fraction = 0;
	uint64_t last = 0;
	std::string text;
} Loading;

const char* StageText(int stage)
{
	using namespace Obsidian::V20;
	switch (stage)
	{
	case StageLayout: return "growing the layout";
	case StageQuests: return "placing keys and switches";
	case StageRooms: return "building rooms";
	case StageMonsters: return "placing monsters";
	case StageItems: return "placing items";
	case StageGeometry: return "building the geometry";
	case StageDone: return "writing the map";
	default: return "planning the episode";
	}
}

// The share of the bar of each stage; within a stage the bar approaches the
// next boundary as time passes.
double StageFraction(int stage, double seconds)
{
	static const double bounds[] = {0.0, 0.0, 0.05, 0.30, 0.35, 0.62, 0.68, 0.72, 0.97, 0.99};
	const int s = std::clamp(stage, 1, 8);
	const double from = bounds[s], to = bounds[s + 1];
	return from + (to - from) * (1.0 - std::exp(-seconds / 2.0));
}

//==========================================================================
//
// Generator "prefabs" (FASE 1.5, PREFAB_SPEC.md)
//
//==========================================================================

// The WADs under prefabs/ in the loaded PK3s, the last loaded one for each
// path, in load order.
std::vector<int> PrefabLumps()
{
	std::map<std::string, int> byName;
	for (int i = 0; i < fileSystem.GetNumEntries(); ++i)
	{
		const char* full = fileSystem.GetFileFullName(i, false);
		if (!full) continue;
		std::string name = full;
		for (auto& ch : name) ch = char(std::tolower(static_cast<unsigned char>(ch)));
		if (name.rfind("prefabs/", 0) != 0 || name.size() < 12 || name.compare(name.size() - 4, 4, ".wad") != 0) continue;
		byName[name] = i;
	}
	std::vector<int> lumps;
	for (const auto& [name, lump] : byName) lumps.push_back(lump);
	std::sort(lumps.begin(), lumps.end());
	return lumps;
}

// What a thing type is, from the actor definitions of the loaded game:
// random spawners are what their first drop is.
int ThingClassOf(int type, int depth = 0)
{
	auto* entry = DoomEdMap.CheckKey(type);
	if (!entry) return Prefab::Decoration;
	if (entry->Special >= SMT_Player1Start && entry->Special <= SMT_DeathmatchStart) return Prefab::PlayerStart;
	PClassActor* cls = entry->Type;
	if (!cls) return Prefab::Decoration;
	for (int n = 0; n < 8 && cls->ActorInfo()->Replacement; ++n) cls = cls->ActorInfo()->Replacement;
	std::function<int(PClassActor*, int)> classify = [&](PClassActor* c, int d) -> int {
		if (!c || d > 4) return Prefab::Decoration;
		if (c->IsDescendantOf(NAME_Key)) return Prefab::Key | Prefab::Pickup;
		if (c->IsDescendantOf(NAME_Inventory)) return Prefab::Pickup;
		auto* def = GetDefaultByType(c);
		if (def && (def->flags3 & MF3_ISMONSTER)) return Prefab::Monster;
		if (c->IsDescendantOf(FName("RandomSpawner")) && def)
			for (FDropItem* di = def->GetDropItems(); di; di = di->Next)
				if (di->Name != NAME_None)
					if (auto* drop = PClass::FindActor(di->Name)) return classify(drop, d + 1);
		return Prefab::Decoration;
	};
	return classify(cls, depth);
}

// The catalog, read and checked once; its errors go to the console.
void EnsureCatalog()
{
	if (C.catalog) return;
	const uint64_t t0 = I_msTime();
	std::vector<Prefab::Prefab> all;
	Prefab::PrefabEnv env;
	// the classes of the things, from the main thread's actor definitions
	auto classOf = [](int type) {
		auto it = C.thingClasses.find(type);
		if (it != C.thingClasses.end()) return it->second;
		const int c = ThingClassOf(type);
		C.thingClasses[type] = c;
		return c;
	};
	env.classify = classOf;
	// crouching (PROCINFO crouch, default 1): the catalog is shared, so one episode that forbids it forbids it for all
	for (int e = 1; e <= int(C.info.episodes.size()); ++e)
		for (const auto& [k, v] : C.info.Config(e))
			if (k == "crouch" && std::atof(v.c_str()) == 0) env.crouch = false;
	// jumping (PROCINFO jump, default 32): likewise, the lowest of the episodes
	for (int e = 1; e <= int(C.info.episodes.size()); ++e)
	{
		std::vector<std::string> unknown; // the level options (sky...), checked elsewhere
		const auto o = Prefab::ParseAssembleOptions(C.info.Config(e), &unknown);
		env.jump = e == 1 ? o.jump : std::min(env.jump, o.jump);
	}
	for (int lump : PrefabLumps())
	{
		const auto data = fileSystem.ReadFile(lump);
		const std::vector<uint8_t> bytes(data.bytes(), data.bytes() + data.size());
		const char* full = fileSystem.GetFileFullName(lump, false);
		try
		{
			for (auto& p : Prefab::LoadPrefabWad(bytes, full ? full : "?", env)) all.push_back(std::move(p));
		}
		catch (const std::exception& error)
		{
			Printf(TEXTCOLOR_RED "UZBloom: %s: %s\n", full ? full : "?", error.what());
		}
	}
	int errors = 0;
	for (const auto& p : all)
		for (const auto& d : p.diags)
		{
			if (!d.error) continue;
			if (++errors <= 8) Printf(TEXTCOLOR_ORANGE "UZBloom: prefab %s [%s] %s\n", d.prefab.c_str(), d.code.c_str(), d.message.c_str());
			else DPrintf(DMSG_NOTIFY, "UZBloom: prefab %s [%s] %s\n", d.prefab.c_str(), d.code.c_str(), d.message.c_str());
		}
	for (const auto& p : all)
		for (const auto& t : p.doc.things) classOf(t.Int("type"));
	auto catalog = std::make_shared<Prefab::Catalog>(Prefab::MakeCatalog(std::move(all)));
	Printf("UZBloom: %zu prefabs, %d usable (%d errors), read in %u ms.\n", catalog->prefabs.size(), catalog->usable, errors, unsigned(I_msTime() - t0));
	C.catalog = catalog;
}

// The options of a prefab episode that are not the assembler's: they set the
// level (sky texture and its scrolling, lightning, title)
bool PrefabLevelOption(const std::string& k) { return k == "sky" || k == "skyspeed" || k == "lightning" || k == "title"; }

// "skyspeed" (as the speed of sky1 in MAPINFO, e.g. 0.05) and "lightning"
// (0/1) of a prefab episode, applied to the level info of one of its maps
void ApplyPrefabSky(int e, level_info_t* info)
{
	for (const auto& [k, v] : C.info.Config(e))
	{
		if (k == "skyspeed")
		{
			char* end = nullptr;
			const double speed = strtod(v.c_str(), &end);
			if (end == v.c_str() || *end) throw std::runtime_error("skyspeed '" + v + "' is not a number");
			info->skyspeed1 = info->skyspeed2 = float(speed * (TICRATE / 1000.));
		}
		else if (k == "lightning")
		{
			if (v != "0" && v != "1") throw std::runtime_error("lightning '" + v + "' is not 0 or 1");
			if (v == "1") info->flags |= LEVEL_STARTLIGHTNING;
			else info->flags &= ~LEVEL_STARTLIGHTNING;
		}
	}
}

Prefab::AssembleOptions PrefabOptions(int e, std::string* sky = nullptr, std::string* title = nullptr)
{
	std::vector<std::string> unknown;
	auto options = Prefab::ParseAssembleOptions(C.info.Config(e), &unknown);
	for (const auto& [k, v] : C.info.Config(e))
	{
		if (k == "sky" && sky) *sky = v;
		if (k == "title" && title) *title = v;
	}
	for (const auto& k : unknown)
		if (!PrefabLevelOption(k)) throw std::runtime_error("unknown generator option '" + k + "'");
	// the types the populations use are classified on this thread too
	for (const auto& w : options.monsters) C.thingClasses.emplace(w.type, ThingClassOf(w.type));
	for (const auto& w : options.items) C.thingClasses.emplace(w.type, ThingClassOf(w.type));
	const auto classes = C.thingClasses;
	options.classify = [classes](int type) {
		auto it = classes.find(type);
		return it == classes.end() ? int(Prefab::Decoration) : it->second;
	};
	return options;
}

// The title of a prefab map: the "title" option of the episode (or the
// episode name) and the map number. It does not need the map, so the
// intermission can show it before the map is assembled.
std::string PrefabTitle(int e, int m)
{
	std::string title;
	for (const auto& [k, v] : C.info.Config(e))
		if (k == "title") title = v;
	std::string out = title.empty() ? "UZBloom - " + Episode(e).name + " " + std::to_string(m) : title + " " + std::to_string(m);
	out.erase(std::remove_if(out.begin(), out.end(), [](char ch) { return ch == '"' || ch == '\\' || ch == '\r' || ch == '\n'; }), out.end());
	if (out.size() > 80) out.resize(80);
	return out;
}

// The boss of an episode replaces the toughest monster farthest from the
// start, as in the v20 maps.
void PlacePrefabBoss(Prefab::UdmfDoc& doc, int bossNumber, const std::string& boss)
{
	std::vector<V20Thing> things;
	for (const auto& t : doc.things) things.push_back({t.Int("x"), t.Int("y"), t.Int("angle"), t.Int("type"), 0});
	std::vector<int> before;
	for (const auto& t : things) before.push_back(t.type);
	PlaceBoss(things, bossNumber, boss);
	for (size_t i = 0; i < things.size(); ++i)
		if (things[i].type != before[i])
		{
			auto& t = doc.things[i];
			t.SetInt("type", things[i].type);
			for (int s = 1; s <= 5; ++s) t.SetFlag("skill" + std::to_string(s), true);
			t.SetFlag("single", true);
		}
}

// -procexport: the folder is created here because a fresh runtime does not have it.
void ExportCampaignMap(const std::string& name, const WadBytes& bytes)
{
	const std::filesystem::path folder = "build-procedural-generated";
	std::filesystem::create_directories(folder);
	const auto path = folder / (name + "-" + std::to_string(C.seed) + ".wad");
	ExportArtifact(path, bytes);
	Printf("UZBloom: exported %s\n", path.generic_string().c_str());
}

void GeneratePrefabs(int e, int m)
{
	const auto& ep = Episode(e);
	const std::string name = ep.MapName(m);
	level_info_t* info = FindLevelInfo(name.c_str(), false);
	if (!info) throw std::runtime_error("no MAPINFO entry for " + name);
	const bool restoring = C.restoring;
	C.restoring = false;
	char what[96];
	snprintf(what, sizeof(what), restoring ? "Loading saved game: rebuilding map %d of %d" : "Generating procedural map %d of %d", m, ep.maps);
	Loading.Open();
	Loading.Show(std::string(what) + " - reading the prefabs", 0.1);
	EnsureCatalog();
	if (!C.catalog || C.catalog->usable == 0) throw std::runtime_error("no usable prefab in the loaded resources (prefabs/*.wad)");
	std::string sky, title;
	auto options = PrefabOptions(e, &sky, &title);
	options.seed = EpisodeSeed(C.seed, e);
	options.level = m;
	const auto before = SimulationRngState();
	const auto start = std::chrono::steady_clock::now();
	Printf("UZBloom: generating %s...\n", name.c_str());
	Loading.Show(std::string(what) + " - assembling the rooms", 0.5);
	auto result = Prefab::Assemble(*C.catalog, options);
	if (result.doc.lines.empty()) throw std::runtime_error("the prefab assembler failed: " + (result.failures.empty() ? std::string("?") : result.failures.back()));
	if (m == ep.maps && !ep.boss.empty())
	{
		const int number = BossEditorNumber(ep.boss);
		if (number >= 0) PlacePrefabBoss(result.doc, number, ep.boss);
	}
	MapDescriptor descriptor{name, info->NextMap.GetChars(), ""};
	if (!sky.empty())
	{
		if (TexMan.CheckForTexture(sky.c_str(), ETextureType::Any).isValid()) descriptor.sky = sky;
		else Printf(TEXTCOLOR_RED "UZBloom: the sky texture %s does not exist; using the MAPINFO sky.\n", sky.c_str());
	}
	descriptor.seed = options.seed;
	descriptor.profileId = "uzbloom-prefabs-" + std::to_string(Prefab::AssemblerRecipe);
	descriptor.title = PrefabTitle(e, m);
	descriptor.noIntermission = !ep.intermission;
	auto bytes = std::make_shared<const WadBytes>(Prefab::AssembledWad(result.doc, name));
	const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count();
	Loading.Show("Loading procedural map: " + descriptor.title, 1.0);
	Loading.Close();
	if (before != SimulationRngState()) throw std::logic_error("Generation changed the simulation RNG state.");
	const size_t eol = result.report.find('\n');
	Printf("%s\n", result.report.substr(0, eol).c_str());
	if (eol != std::string::npos) DPrintf(DMSG_NOTIFY, "%s\n", result.report.c_str() + eol + 1);
	if (!result.ok) Printf(TEXTCOLOR_RED "UZBloom: %s could not be verified after %d attempts; see the report above.\n", name.c_str(), result.attempt + 1);
	info->LevelName = descriptor.title.c_str();
	info->flags &= ~LEVEL_LOOKUPLEVELNAME;
	ApplyPrefabSky(e, info);
	if (Args->CheckParm(FArg_procexport)) ExportCampaignMap(name, *bytes);
	Printf("UZBloom: %s \"%s\" (episode %d, map %d of %d): %zu sectors, %zu linedefs, %.0f ms.\n", name.c_str(), descriptor.title.c_str(), e, m, ep.maps,
		result.doc.sectors.size(), result.doc.lines.size(), ms);
	C.maps[Upper(name)] = {bytes, std::move(descriptor), std::move(result.acs)};
}

void Generate(int e, int m)
{
	if (C.prefabs)
	{
		GeneratePrefabs(e, m);
		return;
	}
	const auto& ep = Episode(e);
	const std::string name = ep.MapName(m);
	V20LevelRequest request;
	request.seed = EpisodeSeed(C.seed, e);
	request.settings.config = C.info.Config(e);
	request.settings.param = C.info.Param(e);
	request.settings.resources = C.resourceDir;
	if (C.resourceDir.empty()) request.loadResource = LoadObsidianResource;
	request.episodeMaps = ep.maps;
	request.buildLevel = m;
	request.profile = C.info.Profile(e);
	request.director = C.info.Director(e);
	request.mapName = name;
	request.skyName = SkyName(e, m);
	if (m == ep.maps && !ep.boss.empty())
	{
		const int number = BossEditorNumber(ep.boss);
		if (number >= 0)
		{
			const std::string boss = ep.boss;
			request.adjustThings = [number, boss](std::vector<V20Thing>& things) { PlaceBoss(things, number, boss); };
		}
	}
	level_info_t* info = FindLevelInfo(name.c_str(), false);
	if (!info) throw std::runtime_error("no MAPINFO entry for " + name);
	request.nextMap = info->NextMap.GetChars();

	const auto before = SimulationRngState();
	const auto start = std::chrono::steady_clock::now();
	Printf("UZBloom: generating %s...\n", name.c_str());
	// a worker thread builds the map (the generator shares no state with the
	// game) while this thread shows the loading screen and keeps the window
	// responsive; no tic runs meanwhile
	const bool restoring = C.restoring;
	C.restoring = false;
	char what[96];
	snprintf(what, sizeof(what), restoring ? "Loading saved game: rebuilding map %d of %d" : "Generating procedural map %d of %d", m, ep.maps);
	std::atomic<int> stage{0};
	request.progress = &stage;
	Loading.Open();
	V20LevelResult result;
	{
		auto task = std::async(std::launch::async, [&request] { return BuildV20Level(request); });
		int shown = -1;
		auto stageStart = std::chrono::steady_clock::now();
		while (task.wait_for(std::chrono::milliseconds(15)) != std::future_status::ready)
		{
			const int now = stage.load(std::memory_order_relaxed);
			if (now != shown)
			{
				shown = now;
				stageStart = std::chrono::steady_clock::now();
			}
			const double seconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - stageStart).count();
			if (Loading.IsOpen())
				Loading.Show(std::string(what) + " - " + StageText(now), StageFraction(now, seconds));
			else
				I_GetEvent();
		}
		try
		{
			result = task.get();
		}
		catch (...)
		{
			Loading.Close();
			throw;
		}
	}
	const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count();
	// the last frame stays on screen while the engine builds the level
	Loading.Show("Loading procedural map: " + result.descriptor.title, 1.0);
	Loading.Close();
	if (before != SimulationRngState()) throw std::logic_error("Generation changed the simulation RNG state.");
	if (!result.directorReport.empty())
	{
		// the summary always, the connection by connection detail as a
		// developer notification
		const size_t eol = result.directorReport.find('\n');
		Printf("%s\n", result.directorReport.substr(0, eol).c_str());
		if (eol != std::string::npos) DPrintf(DMSG_NOTIFY, "%s", result.directorReport.c_str() + eol + 1);
	}

	if (!result.sky.empty())
	{
		if (!RegisterGeneratedSky(result.descriptor.sky, result.sky))
		{
			Printf("UZBloom: the generated sky %s could not be registered; using the MAPINFO sky.\n", result.descriptor.sky.c_str());
			result.descriptor.sky.clear();
		}
	}
	else
		result.descriptor.sky.clear();
	if (!C.logos)
	{
		// one set of logos per game, as one v20 run writes one set
		std::vector<OverlayLump> lumps;
		for (const auto& g : result.graphics) lumps.push_back({g.section, g.name, g.data});
		ApplyTextureOverlay(lumps);
		C.logos = true;
	}
	result.descriptor.noIntermission = !ep.intermission;
	info->LevelName = result.descriptor.title.c_str();
	info->flags &= ~LEVEL_LOOKUPLEVELNAME;
	if (Args->CheckParm(FArg_procexport)) ExportCampaignMap(name, *result.bytes);
	Printf("UZBloom: %s \"%s\" (episode %d, map %d of %d): %d sectors, %d linedefs, %.0f ms.\n", name.c_str(),
		result.descriptor.title.c_str(), e, m, ep.maps, result.sectors, result.lines, ms);
	C.maps[Upper(name)] = {result.bytes, std::move(result.descriptor)};
}
}

void LoadProcInfo(const char* iwadAutoname)
{
	EndSession();
	C = Campaign{};
	const int lump = fileSystem.CheckNumForName("PROCINFO");
	if (lump < 0) return;
	const int container = fileSystem.GetFileContainer(lump);
	const char* file = fileSystem.GetResourceFileName(container);
	C.source = file ? file : "?";
	const auto data = fileSystem.ReadFile(lump);
	try
	{
		C.info = ParseProcInfo(std::string(data.string(), data.size()), C.source + "/PROCINFO");
	}
	catch (const std::exception& error)
	{
		Printf(TEXTCOLOR_RED "UZBloom: %s\n", error.what());
		return;
	}
	C.loaded = true;
	if (const char* profile = Args->CheckValue(FArg_procprofile))
	{
		const FString p = FString(profile).MakeLower();
		if (p.Compare("classic") == 0 || p.Compare("advanced") == 0)
		{
			C.info.profile = p.GetChars();
			for (auto& e : C.info.episodes) e.profile.clear();
			Printf("UZBloom: procedural profile %s (-procprofile).\n", p.GetChars());
		}
		else Printf(TEXTCOLOR_RED "UZBloom: unknown -procprofile '%s' (classic or advanced).\n", profile);
	}
	if (!C.info.enabled) return;
	if (C.info.generator == "prefabs")
	{
		// the prefab assembler (FASE 1.5): any IWAD, prefabs from the loaded PK3s
		C.prefabs = true;
		try
		{
			for (int e = 1; e <= int(C.info.episodes.size()); ++e)
			{
				std::vector<std::string> unknown;
				Prefab::ParseAssembleOptions(C.info.Config(e), &unknown);
				for (const auto& k : unknown)
					if (!PrefabLevelOption(k)) throw std::runtime_error("unknown generator option '" + k + "' in episode " + std::to_string(e));
				// a wrong skyspeed or lightning disables the game here, not in the middle of it
				level_info_t probe;
				ApplyPrefabSky(e, &probe);
			}
		}
		catch (const std::exception& error)
		{
			Printf(TEXTCOLOR_RED "UZBloom: %s: %s; the procedural game is disabled.\n", C.source.c_str(), error.what());
			return;
		}
		const auto lumps = PrefabLumps();
		if (lumps.empty())
		{
			Printf(TEXTCOLOR_RED "UZBloom: the prefabs generator needs prefabs/*.wad in the loaded resources; the procedural game is disabled.\n");
			return;
		}
		C.supported = true;
		Printf("UZBloom: PROCINFO of %s: %zu procedural episodes, prefab assembler with %zu prefab WADs%s.\n", C.source.c_str(), C.info.episodes.size(),
			lumps.size(), C.info.hub.empty() ? "" : (", hub " + C.info.hub).c_str());
		return;
	}
	if (C.info.generator != "obsidian-v20")
	{
		Printf(TEXTCOLOR_RED "UZBloom: unknown procedural generator '%s' in %s.\n", C.info.generator.c_str(), C.source.c_str());
		return;
	}
	if (std::string_view(iwadAutoname).find("doom.id.doom2") != 0)
	{
		Printf(TEXTCOLOR_RED "UZBloom: the obsidian-v20 generator needs a Doom II IWAD; the procedural game is disabled.\n");
		return;
	}
	if (const char* dir = Args->CheckValue(FArg_obsidianres))
	{
		C.resourceDir = dir;
		if (!std::filesystem::is_directory(std::filesystem::path(dir) / "games" / "doom" / "fabs"))
		{
			Printf(TEXTCOLOR_RED "UZBloom: -obsidianres %s has no games/doom/fabs; the procedural game is disabled.\n", dir);
			return;
		}
	}
	else if (fileSystem.CheckNumForFullName("obsidian/games/doom/data/logos.wad") < 0)
	{
		Printf(TEXTCOLOR_RED "UZBloom: the Obsidian resources are missing from " BASEWAD "; the procedural game is disabled.\n");
		return;
	}
	C.supported = true;
	Printf("UZBloom: PROCINFO of %s: %zu procedural episodes%s.\n", C.source.c_str(), C.info.episodes.size(),
		C.info.hub.empty() ? "" : (", hub " + C.info.hub).c_str());
}

std::string CampaignMapInfo()
{
	if (!C.loaded || !C.supported || !C.info.enabled) return {};
	for (const auto& ep : C.info.episodes)
		for (int m = 1; m <= ep.maps; ++m)
			if (FindLevelInfo(ep.MapName(m).c_str(), false))
			{
				Printf(TEXTCOLOR_RED "UZBloom: map %s of PROCINFO is already defined by the loaded content; the procedural game is disabled.\n",
					ep.MapName(m).c_str());
				C.supported = false;
				return {};
			}
	std::vector<std::string> music;
	for (int i = 1; i <= 32; ++i)
	{
		char name[9];
		snprintf(name, sizeof(name), "MAP%02d", i);
		if (auto* info = FindLevelInfo(name, false); info && info->Music.IsNotEmpty()) music.push_back(info->Music.GetChars());
	}
	return C.info.MapInfo(music);
}

bool ProceduralMenuAvailable() { return C.loaded && C.supported && C.info.enabled; }
std::string ProceduralMenuText(bool procedural) { return procedural ? C.info.menuProcedural : C.info.menuNormal; }

std::vector<NewGameEpisode> ProceduralEpisodes()
{
	std::vector<NewGameEpisode> out;
	if (!ProceduralMenuAvailable()) return out;
	if (!C.info.hub.empty())
		out.push_back({C.info.menuProcedural, "", C.info.hub});
	else
		for (const auto& ep : C.info.episodes) out.push_back({ep.name, ep.key, ep.MapName(1)});
	return out;
}

void SelectNewGameMode(bool procedural) { C.requested = procedural && ProceduralMenuAvailable(); }

bool CampaignAutostart(FString& startmap)
{
	if (!Args->CheckParm(FArg_procgame)) return false;
	if (!ProceduralMenuAvailable()) I_FatalError("UZBloom: -procgame needs an enabled PROCINFO for this IWAD.");
	int episode = 1;
	if (const char* value = Args->CheckValue(FArg_procgame); value && *value != '-' && *value != '+')
	{
		episode = atoi(value);
		if (episode < 1 || episode > int(C.info.episodes.size())) I_FatalError("UZBloom: -procgame: no episode %s.", value);
	}
	if (Args->CheckParm(FArg_seed))
	{
		const char* value = Args->CheckValue(FArg_seed);
		if (!value) I_FatalError("UZBloom: -seed requires a value.");
		C.requestedSeed = strtoull(value, nullptr, 10);
		if (C.requestedSeed == 0) I_FatalError("UZBloom: invalid -seed %s.", value);
	}
	C.requested = true;
	startmap = C.info.hub.empty() ? Episode(episode).MapName(1).c_str() : C.info.hub.c_str();
	return true;
}

void BeginNewGame(const char* mapname)
{
	if (IsCampaignMap(mapname))
	{
		if (C.requested || !C.active)
		{
			const uint64_t seed = C.requestedSeed ? C.requestedSeed : C.info.randomSeed ? RandomSeed() : C.info.seed;
			StartSession(seed, 0);
		}
	}
	else
		EndSession();
	C.requested = false;
	C.requestedSeed = 0;
}

void EnsureCampaignMap(const char* mapname)
{
	if (!C.active) return;
	int e, m;
	if (!C.info.Locate(mapname, e, m)) return;
	if (C.maps.count(Upper(mapname)))
	{
		// already built in this game: the same seed builds the same map
		C.restoring = false;
		return;
	}
	try
	{
		Generate(e, m);
	}
	catch (const std::exception& error)
	{
		I_Error("UZBloom: cannot generate %s: %s", mapname, error.what());
	}
}

bool CampaignTransition(const char* from, const char* to)
{
	if (!C.active) return true;
	int e, m;
	if (C.info.Locate(from, e, m) && m == Episode(e).maps && e <= 32) C.completed |= 1u << (e - 1);
	if (!IsCampaignMap(to))
	{
		// leaving the procedural game (an end sequence or a manual map)
		return true;
	}
	// The next map is built when it loads (EnsureCampaignMap in
	// G_DoLoadLevel), that is after the intermission with the statistics of
	// this one. A prefab title does not need the map, so the intermission
	// shows it as the next map; a v20 title is chosen by the generator, so
	// until then the intermission shows the MAPINFO name.
	if (!C.info.Locate(to, e, m) || C.maps.count(Upper(to))) return true;
	if (C.prefabs)
		if (auto* info = FindLevelInfo(to, false))
		{
			info->LevelName = PrefabTitle(e, m).c_str();
			info->flags &= ~LEVEL_LOOKUPLEVELNAME;
		}
	return true;
}

bool CampaignActive() { return C.active; }

std::vector<std::shared_ptr<const Prefab::AcsCopy>> CampaignAcsCopies(const char* mapname)
{
	if (!C.active || !mapname) return {};
	auto it = C.maps.find(Upper(mapname));
	return it == C.maps.end() ? std::vector<std::shared_ptr<const Prefab::AcsCopy>>{} : it->second.acs;
}

WadHandle FindCampaignMap(const char* name)
{
	if (!C.active) return nullptr;
	auto it = C.maps.find(Upper(name));
	return it == C.maps.end() ? nullptr : it->second.bytes;
}

bool CampaignMapPending(const char* name)
{
	int e, m;
	return ProceduralMenuAvailable() && C.info.Locate(name, e, m);
}

const MapDescriptor* CampaignDescriptor(const char* name)
{
	if (!C.active) return nullptr;
	auto it = C.maps.find(Upper(name));
	if (it == C.maps.end()) return nullptr;
	// the MAPINFO entry decides what follows (end sequences included)
	if (auto* info = FindLevelInfo(name, false)) it->second.descriptor.destination = info->NextMap.GetChars();
	return &it->second.descriptor;
}

// The digest a savegame records: the PROCINFO configuration and, when an
// episode uses the advanced profile, the director's recipe (another recipe
// builds other maps from the same seed)
uint64_t CampaignDigest()
{
	uint64_t h = C.info.Digest();
	if (C.prefabs)
	{
		// another set of prefabs or another assembler builds other maps
		EnsureCatalog();
		h = (h ^ (0x9F2B0000ull + uint64_t(Prefab::AssemblerRecipe))) * 0x100000001b3ull;
		h = (h ^ (C.catalog ? C.catalog->digest : 0)) * 0x100000001b3ull;
		return h;
	}
	bool advanced = false;
	for (int e = 1; e <= int(C.info.episodes.size()); ++e) advanced |= C.info.Profile(e) == "advanced";
	if (advanced) h = (h ^ (0x5A17B100ull + uint64_t(Obsidian::V20::DirectorRecipe))) * 0x100000001b3ull;
	return h;
}

void WriteCampaign(FSerializer& arc)
{
	if (!C.active) return;
	if (arc.BeginObject("uzbloomproc"))
	{
		FString seed, digest;
		seed.Format("%" PRIu64, C.seed);
		digest.Format("%016" PRIx64, CampaignDigest());
		int version = CampaignVersion;
		int completed = int(C.completed);
		arc("seed", seed)("digest", digest)("version", version)("completed", completed);
		arc.EndObject();
	}
}

void ReadCampaign(FSerializer& arc)
{
	if (!arc.BeginObject("uzbloomproc"))
	{
		EndSession();
		return;
	}
	FString seed, digest;
	int version = 0, completed = 0;
	arc("seed", seed)("digest", digest)("version", version)("completed", completed);
	arc.EndObject();
	if (!ProceduralMenuAvailable()) I_Error("UZBloom: this savegame needs the procedural game of its PROCINFO.");
	FString current;
	current.Format("%016" PRIx64, CampaignDigest());
	if (version != CampaignVersion || current.CompareNoCase(digest) != 0)
		I_Error("UZBloom: this savegame was made with another procedural configuration or UZBloom version.");
	const uint64_t saved = strtoull(seed.GetChars(), nullptr, 10);
	if (C.active && C.seed == saved)
	{
		// the same game (same seed, configuration and version): the maps it
		// already built are the same maps, so they are kept (the autosave
		// loaded after a death no longer rebuilds the map)
		C.completed = uint32_t(completed);
	}
	else
		StartSession(saved, uint32_t(completed));
	C.restoring = true;
}

int CampaignEpisodeCount() { return ProceduralMenuAvailable() ? int(C.info.episodes.size()) : 0; }
bool CampaignEpisodeDone(int episode) { return C.active && episode >= 1 && episode <= 32 && (C.completed & (1u << (episode - 1))); }
int CampaignEpisodesDone()
{
	int n = 0;
	for (uint32_t bits = C.active ? C.completed : 0; bits; bits &= bits - 1) ++n;
	return n;
}
std::string CampaignEpisodeMap(int episode, int map)
{
	if (episode < 1 || episode > CampaignEpisodeCount()) return {};
	const auto& ep = Episode(episode);
	return map >= 1 && map <= ep.maps ? ep.MapName(map) : std::string();
}
uint64_t CampaignSeed() { return C.active ? C.seed : 0; }
}

//==========================================================================
//
// ZScript: struct UZBloomProc (zscript/uzbloom/procedural.zs)
//
//==========================================================================

DEFINE_ACTION_FUNCTION(_UZBloomProc, Active)
{
	PARAM_PROLOGUE;
	ACTION_RETURN_BOOL(BloomProc::CampaignActive());
}

DEFINE_ACTION_FUNCTION(_UZBloomProc, EpisodeCount)
{
	PARAM_PROLOGUE;
	ACTION_RETURN_INT(BloomProc::CampaignEpisodeCount());
}

DEFINE_ACTION_FUNCTION(_UZBloomProc, EpisodeDone)
{
	PARAM_PROLOGUE;
	PARAM_INT(episode);
	ACTION_RETURN_BOOL(BloomProc::CampaignEpisodeDone(episode));
}

DEFINE_ACTION_FUNCTION(_UZBloomProc, EpisodesDone)
{
	PARAM_PROLOGUE;
	ACTION_RETURN_INT(BloomProc::CampaignEpisodesDone());
}

DEFINE_ACTION_FUNCTION(_UZBloomProc, EpisodeMap)
{
	PARAM_PROLOGUE;
	PARAM_INT(episode);
	PARAM_INT(map);
	ACTION_RETURN_STRING(FString(BloomProc::CampaignEpisodeMap(episode, map).c_str()));
}

DEFINE_ACTION_FUNCTION(_UZBloomProc, Seed)
{
	PARAM_PROLOGUE;
	FString text;
	text.Format("%" PRIu64, BloomProc::CampaignSeed());
	ACTION_RETURN_STRING(text);
}
