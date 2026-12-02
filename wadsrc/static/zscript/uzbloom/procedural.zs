//-----------------------------------------------------------------------------
//
// UZBloom: the procedural game defined by the PROCINFO lump.
//
// A hub map (PROCINFO "hub") reaches the episodes through their map names
// (EpisodeMap) or levelnums (Teleport_NewMap) and can close the portal of a
// finished episode with EpisodeDone. From ACS: ScriptCall("UZBloomProc",
// "EpisodeDone", 1).
//
//-----------------------------------------------------------------------------

struct UZBloomProc native
{
	// a procedural game is running
	native static bool Active();
	// episodes of PROCINFO (0 without an enabled PROCINFO for this IWAD)
	native static int EpisodeCount();
	// the last map of the episode (1-based) was finished in this game
	native static bool EpisodeDone(int episode);
	native static int EpisodesDone();
	// the name of map 'map' (1-based) of the episode, "" if there is none
	native static String EpisodeMap(int episode, int map = 1);
	// the seed of the running procedural game ("0" without one)
	native static String Seed();
}

//-----------------------------------------------------------------------------
//
// Marks of the prefabs of the prefab assembler (PREFAB_SPEC.md): editor
// numbers 32740-32742. The assembler takes them out of the maps it builds;
// in any other map they vanish when spawned. Their user_* fields are set in
// Ultimate Doom Builder (Custom tab).
//
//-----------------------------------------------------------------------------

class UZBPrefabInfo : Actor
{
	//$Category UZBloom prefabs
	//$Title Prefab info (user_kind, user_zone...)
	//$Sprite internal:Info
	Default
	{
		+NOBLOCKMAP
		+NOSECTOR
		+NOINTERACTION
	}
	States
	{
	Spawn:
		TNT1 A 0;
		Stop;
	}
}

class UZBPrefabSlot : UZBPrefabInfo
{
	//$Category UZBloom prefabs
	//$Title Decoration slot (user_place, user_size)
	//$Sprite internal:Sound
}

class UZBPrefabSpot : UZBPrefabInfo
{
	//$Category UZBloom prefabs
	//$Title Gameplay spot (user_spot: start, key, monster, item)
	//$Sprite internal:Arrow
}
