#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Builds uzbloom-hub-sample.pk3: a small mod that uses the procedural game of
UZBloom with a manual hub.

  procinfo.txt   a PROCINFO that replaces the engine's: hub UZBHUB, two
                 episodes of two maps that return to the hub, a Cyberdemon
                 as the boss of episode 1
  maps/UZBHUB.wad  the hub (UDMF): a room with two portals (walls to "use")
                 that run Teleport_NewMap to the first map of each episode
  zscript.txt    an event handler that closes the portal of a finished
                 episode with UZBloomProc.EpisodeDone and prints the state of
                 the procedural game on every map (for the automated test)
  mapinfo.txt    registers the event handler

Usage: python make_uzbloom_hub_sample.py <output.pk3>
"""
import struct
import sys
import zipfile

PROCINFO = '''// Sample mod: a manual hub with two procedural episodes
procedural
{
	enabled = true
	generator = "obsidian-v20"
	seed = random
	menu = "Hub sample"
	normalmenu = "Classic"
	hub = "UZBHUB"
}

defaults
{
	param "float_size" = "Progressive"
	param "float_level_lower_bound" = 14
	param "float_level_upper_bound" = 24
	param "bool_pistol_starts" = 0
}

episode
{
	name = "Tech portal"
	maps = 2
	next = hub
	intermission = false
	boss = "Cyberdemon"
	config "theme" = "tech"
}

episode
{
	name = "Hell portal"
	maps = 2
	next = hub
	intermission = false
	config "theme" = "hell"
}
'''

ZSCRIPT = '''version "4.10"

// Closes the portal of a finished episode and reports the procedural state.
class UZBHubSample : EventHandler
{
	override void WorldLoaded(WorldEvent e)
	{
		int bosses = 0;
		ThinkerIterator it = ThinkerIterator.Create("Cyberdemon");
		while (it.Next()) bosses++;

		if (level.MapName ~== "UZBHUB")
		{
			// the portals are the walls with Teleport_NewMap (special 74)
			for (int i = 0; i < level.Lines.Size(); i++)
			{
				Line ln = level.Lines[i];
				if (ln.special != 74) continue;
				for (int ep = 1; ep <= UZBloomProc.EpisodeCount(); ep++)
				{
					if (ln.args[0] == 9000 + ep * 100 + 1 && UZBloomProc.EpisodeDone(ep))
					{
						ln.special = 0;
						Console.Printf("UZBHubSample: portal of episode %d closed", ep);
					}
				}
			}
		}
		Console.Printf("UZBHubSample: map %s active %d episodes %d done %d/%d (%d) first %s seed %s cyberdemons %d",
			level.MapName, UZBloomProc.Active(), UZBloomProc.EpisodeCount(), UZBloomProc.EpisodeDone(1), UZBloomProc.EpisodeDone(2),
			UZBloomProc.EpisodesDone(), UZBloomProc.EpisodeMap(1, 1), UZBloomProc.Seed(), bosses);
	}
}
'''

MAPINFO = '''gameinfo
{
	AddEventHandlers = "UZBHubSample"
}

map UZBHUB "Procedural hub"
{
	levelnum = 9000
	sky1 = "SKY1"
	music = "D_DM2TTL"
	nointermission
}
'''

def hub_textmap():
    # a 768 x 768 room; north wall: portal to episode 1, east wall: episode 2
    v = [(-384, -384), (384, -384), (384, 384), (-384, 384)]
    out = ['namespace = "zdoom";']
    out.append('thing { x = 0.0; y = -256.0; type = 1; angle = 90; skill1 = true; skill2 = true; skill3 = true; skill4 = true; skill5 = true; single = true; coop = true; dm = true; }')
    for x, y in v:
        out.append('vertex { x = %.1f; y = %.1f; }' % (x, y))
    # v1 -> v2 with the room on the right side (clockwise)
    lines = [(1, 0, None), (2, 1, 9201), (3, 2, 9101), (0, 3, None)]
    for i, (a, b, portal) in enumerate(lines):
        extra = ''
        if portal:
            extra = ' special = 74; arg0 = %d; playeruse = true; repeatspecial = true;' % portal
        out.append('linedef { v1 = %d; v2 = %d; sidefront = %d; blocking = true;%s }' % (a, b, i, extra))
    textures = ['STARTAN3', 'SW1BRCOM', 'SW1HOT', 'STARTAN3']
    for t in textures:
        out.append('sidedef { sector = 0; texturemiddle = "%s"; }' % t)
    out.append('sector { heightfloor = 0; heightceiling = 160; texturefloor = "FLOOR0_1"; textureceiling = "CEIL1_1"; lightlevel = 192; }')
    return '\n'.join(out) + '\n'

def wad(lumps):
    data = b''
    directory = b''
    offset = 12
    for name, content in lumps:
        directory += struct.pack('<ii8s', offset + len(data), len(content), name.encode('ascii'))
        data += content
    header = struct.pack('<4sii', b'PWAD', len(lumps), 12 + len(data))
    return header + data + directory

def main():
    if len(sys.argv) != 2:
        sys.exit(__doc__)
    hub = wad([('UZBHUB', b''), ('TEXTMAP', hub_textmap().encode('ascii')), ('ENDMAP', b'')])
    with zipfile.ZipFile(sys.argv[1], 'w', zipfile.ZIP_DEFLATED) as z:
        z.writestr('procinfo.txt', PROCINFO)
        z.writestr('zscript.txt', ZSCRIPT)
        z.writestr('mapinfo.txt', MAPINFO)
        z.writestr('maps/UZBHUB.wad', hub)

if __name__ == '__main__':
    main()
