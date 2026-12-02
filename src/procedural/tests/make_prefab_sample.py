"""make_prefab_sample.py <outdir> [--iwad DOOM2.WAD]

Builds the generic prefab sample of UZBloom (FASE 1.5, PREFAB_SPEC.md): an
original set of rooms, hallways, junctions, exits and decoration in two
generic material zones ("tech" and "stone") that use only Doom II textures and
things, with a PROCINFO for the prefab assembler. It needs no mod: it shows
that the assembler works with an IWAD alone, and it is an example for modders.

Writes <outdir>/prefab-sample.pk3 and the same files unpacked in
<outdir>/prefab-sample/. With --iwad, every texture and flat name is checked
against the IWAD.
"""
import os
import struct
import sys
import zipfile

C = 32  # cell size of the room sketches


class Fab:
    """A prefab sketched on a grid of 32-unit cells; each cell belongs to a
    sector or to the void. Lines are made between cells of different sectors
    and merged along straight runs."""

    def __init__(self, name, kind, zone='neutral', **info):
        self.name, self.kind, self.zone, self.info = name, kind, zone, info
        self.cells = {}
        self.sectors = []
        self.things = []
        self.marks = []  # (x1, y1, x2, y2, props) on boundary lines
        self.anchor = None

    def sector(self, floor=0, ceil=128, ftex='FLOOR4_8', ctex='CEIL5_1', light=176, wall='STARTAN2', **extra):
        self.sectors.append(dict(floor=floor, ceil=ceil, ftex=ftex, ctex=ctex, light=light, wall=wall, extra=extra))
        return len(self.sectors) - 1

    def rect(self, x0, y0, x1, y1, sector):
        for cx in range(x0 // C, x1 // C):
            for cy in range(y0 // C, y1 // C):
                if sector is None:
                    self.cells.pop((cx, cy), None)
                else:
                    self.cells[(cx, cy)] = sector

    def mark(self, x1, y1, x2, y2, **props):
        self.marks.append((x1, y1, x2, y2, props))

    def conn(self, x1, y1, x2, y2, kind='open'):
        self.mark(x1, y1, x2, y2, user_conn=kind)

    def thing(self, x, y, type, **props):
        self.things.append(dict(x=x, y=y, type=type, **props))

    def slot(self, x, y, place='floor', size=48, angle=0):
        self.thing(x, y, 32741, user_place=place, user_size=size, angle=angle)

    def spot(self, x, y, kind, angle=0, count=1):
        props = dict(user_spot=kind, angle=angle)
        if count > 1:
            props['user_count'] = count
        self.thing(x, y, 32742, **props)

    def textmap(self):
        # unit edges: (start, end, front, back) with front on the right
        edges = []
        for (cx, cy), a in sorted(self.cells.items()):
            x0, y0, x1, y1 = cx * C, cy * C, (cx + 1) * C, (cy + 1) * C
            for (nx, ny), seg in (((cx, cy + 1), ((x0, y1), (x1, y1))), ((cx, cy - 1), ((x1, y0), (x0, y0))),
                                  ((cx + 1, cy), ((x1, y1), (x1, y0))), ((cx - 1, cy), ((x0, y0), (x0, y1)))):
                b = self.cells.get((nx, ny))
                if b == a or (b is not None and b < a):
                    continue
                edges.append((seg[0], seg[1], a, b))
        breaks = set()
        for x1, y1, x2, y2, _ in self.marks:
            breaks.add((x1, y1))
            breaks.add((x2, y2))
        # merge straight runs with the same sides
        by_start = {}
        for e in edges:
            by_start.setdefault((e[0], e[2], e[3]), []).append(e)
        used = set()
        lines = []
        starts_of = {}
        for e in edges:
            starts_of[(e[1], e[2], e[3])] = True
        for e in edges:
            if id(e) in used:
                continue
            # walk back to the first edge of the run
            cur = e
            while True:
                prev = [p for p in edges if p[1] == cur[0] and p[2] == cur[2] and p[3] == cur[3] and id(p) not in used
                        and (p[1][0] - p[0][0], p[1][1] - p[0][1]) == (cur[1][0] - cur[0][0], cur[1][1] - cur[0][1])
                        and cur[0] not in breaks]
                if not prev:
                    break
                cur = prev[0]
            a, b = cur[0], cur[1]
            used.add(id(cur))
            d = (b[0] - a[0], b[1] - a[1])
            while b not in breaks:
                nxt = [n for n in by_start.get((b, cur[2], cur[3]), []) if id(n) not in used and (n[1][0] - n[0][0], n[1][1] - n[0][1]) == d]
                if not nxt:
                    break
                used.add(id(nxt[0]))
                b = nxt[0][1]
            lines.append((a, b, cur[2], cur[3]))
        # vertices
        verts = {}
        for a, b, _, _ in lines:
            for p in (a, b):
                verts.setdefault(p, len(verts))
        out = ['namespace = "zdoom";']
        info = dict(type=32740, user_kind=self.kind, user_zone=self.zone)
        info.update(self.info)
        ax, ay = self.anchor if self.anchor else self.center()
        out.append(block('thing', dict(x=ax, y=ay, **info)))
        for t in self.things:
            t = dict(t)
            if t['type'] not in (32741, 32742):
                for s in ('skill1', 'skill2', 'skill3', 'skill4', 'skill5', 'single', 'coop', 'dm'):
                    t.setdefault(s, True)
            out.append(block('thing', t))
        for (x, y), i in sorted(verts.items(), key=lambda kv: kv[1]):
            out.append(block('vertex', dict(x=float(x), y=float(y))))
        sides = []
        for a, b, f, k in lines:
            props = dict(v1=verts[a], v2=verts[b], sidefront=len(sides))
            F, B = self.sectors[f], (self.sectors[k] if k is not None else None)
            if B is None:
                sides.append(dict(sector=f, texturemiddle=F['wall']))
                props['blocking'] = True
            else:
                props['sideback'] = len(sides) + 1
                props['twosided'] = True
                sides.append(dict(sector=f, texturetop=F['wall'], texturebottom=F['wall']))
                sides.append(dict(sector=k, texturetop=B['wall'], texturebottom=B['wall']))
            for x1, y1, x2, y2, mp in self.marks:
                if {a, b} == {(x1, y1), (x2, y2)}:
                    mp = dict(mp)
                    tex = mp.pop('texture', None)
                    if tex:
                        sides[props['sidefront']]['texturemiddle'] = tex
                    props.update(mp)
            out.append(block('linedef', props))
        for s in sides:
            out.append(block('sidedef', s))
        for s in self.sectors:
            p = dict(heightfloor=s['floor'], heightceiling=s['ceil'], texturefloor=s['ftex'], textureceiling=s['ctex'], lightlevel=s['light'])
            p.update(s['extra'])
            out.append(block('sector', p))
        return '\n'.join(out) + '\n'

    def center(self):
        xs = [c[0] for c in self.cells]
        ys = [c[1] for c in self.cells]
        return ((min(xs) + max(xs) + 1) * C // 2, (min(ys) + max(ys) + 1) * C // 2)

    def textures(self):
        names = set()
        for s in self.sectors:
            names.update([s['wall']])
        for _, _, _, _, p in self.marks:
            if 'texture' in p:
                names.add(p['texture'])
        return names, set(s['ftex'] for s in self.sectors) | set(s['ctex'] for s in self.sectors)


def value(v):
    if isinstance(v, bool):
        return 'true' if v else 'false'
    if isinstance(v, str):
        return '"' + v.replace('\\', '\\\\').replace('"', '\\"') + '"'
    if isinstance(v, float):
        return '%.1f' % v
    return str(v)


def block(kind, props):
    return kind + '\n{\n' + ''.join('%s = %s;\n' % (k, value(v)) for k, v in props.items()) + '}\n'


TECH = dict(ftex='FLOOR4_8', ctex='CEIL5_1', wall='STARTAN2', light=176)
TECH2 = dict(ftex='FLOOR5_1', ctex='CEIL3_5', wall='STARG3', light=160)
STONE = dict(ftex='FLAT5_4', ctex='FLAT1', wall='STONE2', light=144)
STONE2 = dict(ftex='FLOOR0_1', ctex='CEIL1_1', wall='GSTONE1', light=128)


def room_box(f, w, h, style, conns='NESW', cw=128, floor=0, ceil=160):
    s = f.sector(floor=floor, ceil=ceil, **style)
    f.rect(0, 0, w, h, s)
    for side in conns:
        if side == 'N':
            f.conn((w - cw) // 2, h, (w + cw) // 2, h)
        if side == 'S':
            f.conn((w + cw) // 2, 0, (w - cw) // 2, 0)
        if side == 'E':
            f.conn(w, (h + cw) // 2, w, (h - cw) // 2)
        if side == 'W':
            f.conn(0, (h - cw) // 2, 0, (h + cw) // 2)
    return s


def build():
    fabs = []

    # --- tech rooms ---
    f = Fab('T_START', 'room', 'tech', user_role='start')
    room_box(f, 384, 384, TECH, 'NE')
    f.spot(192, 128, 'start', angle=90)
    f.slot(320, 320, size=40)
    fabs.append(f)

    f = Fab('T_HUB', 'room', 'tech')
    s = room_box(f, 576, 576, TECH, 'NESW', ceil=192)
    for x, y in ((128, 128), (384, 128), (128, 384), (384, 384)):
        f.rect(x, y, x + 64, y + 64, None)
    f.spot(288, 288, 'key')
    f.spot(96, 480, 'monster', count=2)
    f.spot(480, 96, 'item')
    f.slot(288, 160, size=48)
    fabs.append(f)

    f = Fab('T_LIFT', 'room', 'tech')
    low = f.sector(floor=0, ceil=192, **TECH2)
    high = f.sector(floor=96, ceil=192, **TECH2)
    lift = f.sector(floor=96, ceil=192, ftex='STEP2', ctex='CEIL3_5', wall='SUPPORT2', light=176, id=1)
    f.rect(0, 0, 320, 448, low)
    f.rect(320, 0, 512, 448, high)
    f.rect(256, 160, 320, 288, lift)
    f.mark(256, 288, 256, 160, special=62, arg0=1, arg1=32, arg2=105, playeruse=True, repeatspecial=True)
    f.conn(0, 160, 0, 288)
    f.conn(512, 288, 512, 160)
    f.spot(416, 352, 'item')
    f.spot(128, 352, 'monster')
    fabs.append(f)

    f = Fab('T_STAIRS', 'room', 'tech')
    base = f.sector(floor=0, ceil=224, **TECH)
    f.rect(0, 0, 384, 192, base)
    for i in range(4):
        st = f.sector(floor=16 * (i + 1), ceil=224, ftex='STEP1', ctex='CEIL5_1', wall='STEP6', light=176)
        f.rect(128, 192 + 32 * i, 256, 224 + 32 * i, st)
        f.rect(0, 192 + 32 * i, 128, 224 + 32 * i, st)
        f.rect(256, 192 + 32 * i, 384, 224 + 32 * i, st)
    top = f.sector(floor=64, ceil=224, **TECH)
    f.rect(0, 320, 384, 512, top)
    f.conn(256, 0, 128, 0)
    f.conn(128, 512, 256, 512)
    f.spot(192, 448, 'key')
    fabs.append(f)

    f = Fab('T_COMPUTER', 'room', 'tech')
    room_box(f, 448, 320, dict(TECH2, wall='COMPTALL'), 'EW')
    f.rect(192, 128, 256, 192, None)
    f.spot(96, 256, 'monster', count=3)
    f.slot(352, 64, size=40)
    fabs.append(f)

    # --- stone rooms ---
    f = Fab('S_HALL', 'room', 'stone')
    room_box(f, 640, 384, STONE, 'NEW', ceil=224)
    for x in (160, 288, 416):
        f.rect(x, 96, x + 32, 128, None)
        f.rect(x, 256, x + 32, 288, None)
    f.spot(320, 192, 'monster', count=3)
    f.spot(64, 320, 'item')
    f.slot(560, 192, size=56)
    fabs.append(f)

    f = Fab('S_CRYPT', 'room', 'stone')
    s = room_box(f, 384, 384, STONE2, 'SW', ceil=192)
    bal = f.sector(floor=0, ceil=192, id=2, **STONE2)
    f.rect(0, 256, 384, 384, bal)
    # control sector of a solid 3D floor (a balcony slab at 120-136), outside the room
    ctl = f.sector(floor=120, ceil=136, ftex='FLAT5_4', ctex='FLAT5_4', wall='STONE3', light=144)
    f.rect(-512, 0, -448, 64, ctl)
    f.mark(-448, 64, -448, 0, special=160, arg0=2, arg1=1, arg2=0, arg3=255, texture='STONE3')
    f.spot(192, 128, 'key')
    f.slot(96, 96, size=40)
    f.anchor = (192, 192)
    fabs.append(f)

    f = Fab('S_RAMP', 'room', 'stone')
    ramp = f.sector(floor=0, ceil=256, **STONE)
    low = f.sector(floor=0, ceil=256, **STONE)
    up = f.sector(floor=48, ceil=256, **STONE)
    f.rect(0, 0, 384, 192, low)
    f.rect(128, 192, 256, 384, ramp)
    f.rect(0, 192, 128, 384, None)
    f.rect(256, 192, 384, 384, None)
    f.rect(0, 384, 384, 576, up)
    f.mark(128, 384, 256, 384, special=181, arg0=1)
    f.conn(256, 0, 128, 0)
    f.conn(384, 512, 384, 448)
    f.conn(0, 448, 0, 576)
    f.spot(192, 480, 'item')
    fabs.append(f)

    f = Fab('S_COURT', 'room', 'stone')
    s = room_box(f, 640, 640, dict(STONE, ctex='F_SKY1', light=192), 'NESW', ceil=288)
    pool = f.sector(floor=-16, ceil=288, ftex='FWATER1', ctex='F_SKY1', wall='STONE2', light=192)
    f.rect(256, 256, 384, 384, pool)
    f.slot(128, 128, size=56)
    f.slot(512, 512, size=56)
    f.spot(512, 128, 'monster', count=2)
    f.spot(128, 512, 'key')
    fabs.append(f)

    f = Fab('S_CHAPEL', 'room', 'stone')
    room_box(f, 320, 512, STONE2, 'S', ceil=256)
    alt = f.sector(floor=16, ceil=256, ftex='FLOOR0_1', ctex='CEIL1_1', wall='GSTONE2', light=112)
    f.rect(64, 384, 256, 448, alt)
    f.thing(160, 480, 35)
    f.spot(160, 256, 'item')
    f.slot(64, 64, place='wall', size=24, angle=90)
    fabs.append(f)

    # --- links ---
    f = Fab('T_HALLWAY', 'hallway', 'tech')
    room_box(f, 128, 512, dict(TECH, wall='STARGR1'), 'NS', ceil=128)
    fabs.append(f)

    f = Fab('S_CORRIDOR', 'hallway', 'stone')
    s = f.sector(floor=0, ceil=144, **STONE)
    f.rect(0, 0, 128, 384, s)
    f.rect(128, 256, 384, 384, s)
    f.conn(128, 0, 0, 0)
    f.conn(384, 384, 384, 256)
    fabs.append(f)

    f = Fab('N_JUNCTION', 'junction', 'neutral')
    room_box(f, 256, 256, dict(TECH2, wall='SUPPORT3'), 'NESW', ceil=144)
    fabs.append(f)

    f = Fab('S_TEE', 'junction', 'stone')
    s = f.sector(floor=0, ceil=160, **STONE2)
    f.rect(0, 128, 384, 256, s)
    f.rect(128, 0, 256, 128, s)
    f.conn(0, 128, 0, 256)
    f.conn(384, 256, 384, 128)
    f.conn(256, 0, 128, 0)
    fabs.append(f)

    # --- exits ---
    f = Fab('T_EXIT', 'room', 'tech', user_role='exit')
    room_box(f, 256, 256, TECH, 'S', ceil=128)
    f.mark(96, 256, 160, 256, special=243, playeruse=True, texture='SW1EXIT')
    fabs.append(f)

    f = Fab('S_EXIT', 'room', 'stone', user_role='exit')
    room_box(f, 320, 320, STONE2, 'W', ceil=160)
    f.mark(320, 192, 320, 128, special=243, playeruse=True, texture='SW1GSTON')
    fabs.append(f)

    # --- decoration: stone pieces in tech zones, tech pieces in stone zones, neutral ---
    def group(name, zone, target, things, **kw):
        g = Fab(name, 'decor', zone, user_target=target, **kw)
        g.anchor = (0, 0)
        for x, y, t in things:
            g.thing(x, y, t)
        return g

    fabs.append(group('D_CANDLES', 'stone', 'tech', [(0, 0, 35), (24, 16, 34), (-20, 20, 34), (8, -24, 34)]))
    fabs.append(group('D_SKULLS', 'stone', 'tech', [(0, 0, 29), (-24, -8, 34), (24, 8, 34)]))
    fabs.append(group('D_BARRELS', 'tech', 'stone', [(0, 0, 2035), (28, 8, 2035), (8, 28, 2035)]))
    fabs.append(group('D_LAMPS', 'tech', 'stone', [(0, 0, 85), (32, 0, 86)]))
    fabs.append(group('D_TREE', 'neutral', 'any', [(0, 0, 43)]))
    fabs.append(group('D_TORCH', 'stone', 'tech', [(0, 0, 46)], user_size=16))

    f = Fab('D_TOMB', 'decor', 'stone', user_target='tech')
    s = f.sector(floor=24, ceil=128, ftex='FLOOR7_2', ctex='CEIL1_1', wall='GSTONE1', light=144)
    f.rect(0, 0, 64, 32, s)
    f.thing(32, 16, 34, height=0)
    f.anchor = (32, 16)
    fabs.append(f)

    f = Fab('D_CONSOLE', 'decor', 'tech', user_target='stone')
    s = f.sector(floor=40, ceil=128, ftex='CONS1_1', ctex='CEIL5_1', wall='COMPTALL', light=176)
    f.rect(0, 0, 64, 64, s)
    f.anchor = (32, 32)
    fabs.append(f)
    return fabs


PROCINFO = '''// UZBloom prefab sample (FASE 1.5): the prefab assembler with Doom II only.
procedural
{
	enabled = true
	generator = "prefabs"
	seed = random
	menu = "Procedural (prefab sample)"
	normalmenu = "Classic Doom II"
}

defaults
{
	config "zones" = "tech:1,stone:1"
	config "zonecluster" = 0.7
	config "keys" = "5:2:DOORBLU,6:3:DOORYEL,13:1:DOORRED"
	config "door" = "BIGDOOR2"
	config "doortrack" = "DOORTRAK"
	config "monsters" = "3004:8,9:6,3001:8,3002:4:2,58:3:3,3005:2:4,3006:3:3,65:3:4,66:2:5,69:1:6,64:1:7"
	config "items" = "2011:6,2012:2,2007:5,2008:5,2048:1,2049:1,2015:3,2018:1:3,2001:1,2002:1:2"
	config "overlay.tech" = "MIDBRN1,MIDBARS1"
	config "overlay.stone" = "MIDGRATE,MIDSPACE"
	config "overlaydensity" = 0.35
	config "decordensity" = 0.7
	config "exitwall" = "STARTAN2"
	config "exitswitch" = "SW1EXIT"
	config "exitfloor" = "FLOOR4_8"
	config "exitceiling" = "CEIL5_1"
	config "sky" = "RSKY1"
}

episode
{
	name = "Prefab Sample"
	key = "p"
	maps = 7
	intermission = false
}
'''


def wad(lumps):
    data = b''.join(d for _, d in lumps)
    out = bytearray(b'PWAD' + struct.pack('<ii', len(lumps), 12 + len(data)))
    out += data
    off = 12
    for name, d in lumps:
        out += struct.pack('<ii8s', off, len(d), name.encode('ascii'))
        off += len(d)
    return bytes(out)


def iwad_names(path):
    data = open(path, 'rb').read()
    n, off = struct.unpack('<4xii', data[:12])
    lumps = []
    for i in range(n):
        o, s, name = struct.unpack('<ii8s', data[off + 16 * i: off + 16 * i + 16])
        lumps.append((name.rstrip(b'\0').decode('latin1').upper(), data[o:o + s]))
    tex = set()
    for name, d in lumps:
        if name in ('TEXTURE1', 'TEXTURE2'):
            k = struct.unpack('<i', d[:4])[0]
            for o in struct.unpack('<%di' % k, d[4:4 + 4 * k]):
                tex.add(d[o:o + 8].rstrip(b'\0').decode('latin1').upper())
    flats, inside = set(), False
    for name, _ in lumps:
        if name in ('F_START', 'FF_START'):
            inside = True
        elif name in ('F_END', 'FF_END'):
            inside = False
        elif inside:
            flats.add(name)
    return tex, flats


def main():
    out = sys.argv[1]
    iwad = sys.argv[sys.argv.index('--iwad') + 1] if '--iwad' in sys.argv else None
    fabs = build()
    if iwad:
        tex, flats = iwad_names(iwad)
        missing = set()
        for f in fabs:
            walls, fl = f.textures()
            missing |= {t for t in walls if t not in tex}
            missing |= {t for t in fl if t not in flats}
        extra = {'MIDBRN1', 'MIDBARS1', 'MIDGRATE', 'MIDSPACE', 'BIGDOOR2', 'DOORTRAK', 'DOORBLU', 'DOORYEL', 'DOORRED', 'SW1EXIT', 'SW1GSTON', 'STARTAN2'}
        missing |= {t for t in extra if t not in tex}
        if missing:
            sys.exit('names missing from the IWAD: ' + ', '.join(sorted(missing)))
    groups = {'rooms': [f for f in fabs if f.kind != 'decor'], 'decoration': [f for f in fabs if f.kind == 'decor']}
    root = os.path.join(out, 'prefab-sample')
    os.makedirs(os.path.join(root, 'prefabs', 'sample'), exist_ok=True)
    files = {}
    for group, list_ in groups.items():
        lumps = []
        for f in list_:
            lumps += [(f.name[:8], b''), ('TEXTMAP', f.textmap().encode('latin1')), ('ENDMAP', b'')]
        files['prefabs/sample/%s.wad' % group] = wad(lumps)
    files['procinfo.txt'] = PROCINFO.encode('ascii')
    for name, data in files.items():
        path = os.path.join(root, *name.split('/'))
        os.makedirs(os.path.dirname(path), exist_ok=True)
        open(path, 'wb').write(data)
    with zipfile.ZipFile(os.path.join(out, 'prefab-sample.pk3'), 'w', zipfile.ZIP_DEFLATED) as z:
        for name, data in sorted(files.items()):
            z.writestr(name, data)
    print('%d prefabs -> %s' % (len(fabs), os.path.join(out, 'prefab-sample.pk3')))


if __name__ == '__main__':
    main()
