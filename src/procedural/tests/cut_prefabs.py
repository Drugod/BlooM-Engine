"""cut_prefabs.py <map.wad|mod.pk3>... --out <dir> [--iwad IWAD] [--zones A,B] [--max N] [--decor SPEC]

A minimal room cutter for testing the prefab assembler of UZBloom (FASE 1.5)
with real UDMF content. It is not Prefab Forge: it splits each UDMF map into
regions of nearby sectors, closes the cut boundaries, marks the passable cuts
as connectors (PREFAB_SPEC.md), brings along the control sectors of 3D floors
and other tagged effects, strips specials that point outside the region and
the ACS ones, and leaves out regions with polyobjects. The zone of a room is
A when most of its wall textures are in the IWAD, else B (--zones, default
"iwad,mod"). --decor "type:zone:target,..." adds one actor group prefab per
listed thing type. The output is for local tests only: rooms cut from maps
keep the rights of those maps.
"""
import math
import os
import re
import struct
import sys
import zipfile

POLY = set(range(1, 9)) | {59} | set(range(86, 94)) | {283}
ACS = {80, 81, 82, 83, 84, 85, 158, 226}
PORTAL = {51, 57, 301}
# specials whose arg0 is a sector tag acting on other sectors (3D floors, transfers...)
CONTROL = {160, 209, 210, 211, 118, 50, 190, 212, 213}
TAG0 = set(range(10, 15)) | {105, 106, 202, 249, 274} | set(range(20, 48)) | set(range(60, 70)) | {94, 95, 96, 97, 99, 104, 138, 168, 169, 172} | \
    set(range(192, 208)) | {217, 228, 230, 231} | set(range(238, 243)) | set(range(245, 248)) | set(range(250, 281)) | {284} | \
    set(range(110, 118)) | {232, 233, 234, 140, 54, 98, 214, 216, 218, 219, 220, 223, 224, 185, 186, 187, 188, 189, 277, 278} | CONTROL
TELEPORT = {70: 0, 71: 0, 154: 0, 39: 0}


def lumps(data):
    n, off = struct.unpack('<4xii', data[:12])
    for i in range(n):
        o, s, name = struct.unpack('<ii8s', data[off + 16 * i: off + 16 * i + 16])
        yield name.rstrip(b'\0').decode('latin1').upper(), data[o:o + s]


def parse(text):
    doc = {'vertex': [], 'linedef': [], 'sidedef': [], 'sector': [], 'thing': []}
    text = re.sub(r'//[^\n]*', '', text)
    text = re.sub(r'/\*.*?\*/', '', text, flags=re.S)
    for m in re.finditer(r'(\w+)\s*\{([^}]*)\}', text):
        kind = m.group(1).lower()
        if kind not in doc:
            continue
        d = {}
        for k, v in re.findall(r'(\w+)\s*=\s*("(?:[^"\\]|\\.)*"|[^;]+);', m.group(2)):
            v = v.strip()
            if v.startswith('"'):
                d[k.lower()] = v[1:-1].replace('\\"', '"').replace('\\\\', '\\')
            elif v.lower() in ('true', 'false'):
                d[k.lower()] = v.lower() == 'true'
            else:
                try:
                    d[k.lower()] = int(v, 0)
                except ValueError:
                    d[k.lower()] = float(v)
        doc[kind].append(d)
    return doc


def value(v):
    if isinstance(v, bool):
        return 'true' if v else 'false'
    if isinstance(v, str):
        return '"' + v.replace('\\', '\\\\').replace('"', '\\"') + '"'
    if isinstance(v, float):
        return repr(v)
    return str(v)


def block(kind, d):
    return kind + '\n{\n' + ''.join('%s = %s;\n' % (k, value(v)) for k, v in d.items()) + '}\n'


def iwad_textures(path):
    names = set()
    for name, d in lumps(open(path, 'rb').read()):
        if name in ('TEXTURE1', 'TEXTURE2'):
            k = struct.unpack('<i', d[:4])[0]
            for o in struct.unpack('<%di' % k, d[4:4 + 4 * k]):
                names.add(d[o:o + 8].rstrip(b'\0').decode('latin1').upper())
    return names


def ids(b):
    out = [b['id']] if b.get('id') else []
    out += [int(x) for x in str(b.get('moreids', '')).split() if int(x)]
    return out


class Map:
    def __init__(self, doc):
        self.d = doc
        V = doc['vertex']
        self.v = [(float(p['x']), float(p['y'])) for p in V]
        self.side_sector = [s.get('sector', -1) for s in doc['sidedef']]
        self.lines = []
        for l in doc['linedef']:
            f = self.side_sector[l['sidefront']] if 'sidefront' in l else -1
            b = self.side_sector[l['sideback']] if 'sideback' in l else -1
            self.lines.append((l, f, b))
        ns = len(doc['sector'])
        self.bound = [[] for _ in range(ns)]
        self.adj = [set() for _ in range(ns)]
        for i, (l, f, b) in enumerate(self.lines):
            if f >= 0 and f != b:
                self.bound[f].append(i)
            if b >= 0 and b != f:
                self.bound[b].append(i)
            if f >= 0 and b >= 0 and f != b:
                self.adj[f].add(b)
                self.adj[b].add(f)
        self.box = []
        self.area = []
        for s in range(ns):
            pts = [self.v[self.lines[i][0][k]] for i in self.bound[s] for k in ('v1', 'v2')]
            if not pts:
                self.box.append(None)
                self.area.append(0)
                continue
            xs, ys = [p[0] for p in pts], [p[1] for p in pts]
            self.box.append((min(xs), min(ys), max(xs), max(ys)))
            a2 = 0
            for i in self.bound[s]:
                l, f, b = self.lines[i]
                p, q = self.v[l['v1']], self.v[l['v2']]
                if b == s:
                    p, q = q, p
                a2 += p[0] * q[1] - q[0] * p[1]
            self.area.append(abs(a2) / 2)
        self.tagged = {}
        for s, sec in enumerate(doc['sector']):
            for t in ids(sec):
                self.tagged.setdefault(t, []).append(s)

    def inside(self, s, x, y):
        bx = self.box[s]
        if not bx or x < bx[0] or x > bx[2] or y < bx[1] or y > bx[3]:
            return False
        c = False
        for i in self.bound[s]:
            l = self.lines[i][0]
            (ax, ay), (bx_, by) = self.v[l['v1']], self.v[l['v2']]
            if (ay > y) != (by > y) and ax + (y - ay) * (bx_ - ax) / (by - ay) > x:
                c = not c
        return c

    def sector_at(self, x, y):
        best, area = -1, 1e300
        for s in range(len(self.box)):
            if self.area[s] < area and self.inside(s, x, y):
                best, area = s, self.area[s]
        return best


def regions(m, limit, max_sectors):
    order = sorted(range(len(m.box)), key=lambda s: -m.area[s])
    owner = [-1] * len(m.box)
    out = []
    controls = set()
    for l, f, b in m.lines:
        if l.get('special', 0) in CONTROL and f >= 0:
            controls.add(f)
    for seed in order:
        if owner[seed] >= 0 or not m.box[seed] or seed in controls or m.area[seed] < 128 * 128:
            continue
        reg = [seed]
        owner[seed] = len(out)
        x0, y0, x1, y1 = m.box[seed]
        frontier = list(m.adj[seed])
        while frontier and len(reg) < max_sectors:
            s = frontier.pop(0)
            if owner[s] >= 0 or not m.box[s] or s in controls:
                continue
            bx = m.box[s]
            nx0, ny0, nx1, ny1 = min(x0, bx[0]), min(y0, bx[1]), max(x1, bx[2]), max(y1, bx[3])
            if nx1 - nx0 > limit or ny1 - ny0 > limit:
                continue
            x0, y0, x1, y1 = nx0, ny0, nx1, ny1
            reg.append(s)
            owner[s] = len(out)
            frontier += [n for n in m.adj[s] if owner[n] < 0]
        out.append(reg)
    return out


def cut(m, reg, name, iwad_tex, zones, source):
    doc = m.d
    regset = set(reg)
    # control sectors of effects that act on the region
    ctl = set()
    for l, f, b in m.lines:
        sp = l.get('special', 0)
        if sp in CONTROL and f >= 0 and f not in regset and any(s in regset for s in m.tagged.get(l.get('arg0', 0), [])):
            ctl.add(f)
    keep = regset | ctl
    for l, f, b in m.lines:
        if (f in regset or b in regset) and l.get('special', 0) in POLY:
            return None, 'polyobject'
    if not hasattr(m, 'thing_sector'):
        m.thing_sector = [m.sector_at(t['x'], t['y']) for t in doc['thing']]
    for t, ts in zip(doc['thing'], m.thing_sector):
        if 9300 <= t.get('type', 0) <= 9303 and ts in regset:
            return None, 'polyobject'
    tags = set()
    for s in keep:
        tags.update(ids(doc['sector'][s]))
    # wall texture of each sector for closing cuts
    wall = {}
    for l, f, b in m.lines:
        if b < 0 and f in keep:
            t = doc['sidedef'][l['sidefront']].get('texturemiddle', '-')
            if t != '-':
                wall.setdefault(f, {}).setdefault(t, 0)
                wall[f][t] += 1
    any_wall = [t for s in wall for t in wall[s]] or ['-']
    def wall_of(s):
        if s in wall:
            return max(wall[s].items(), key=lambda kv: kv[1])[0]
        return any_wall[0]
    out_lines, out_sides, vmap, smap = [], [], {}, {}
    for s in sorted(keep):
        smap[s] = len(smap)
    def vid(i):
        if i not in vmap:
            vmap[i] = len(vmap)
        return vmap[i]
    textures = {}
    conns = 0
    for l, f, b in m.lines:
        fin, bin_ = f in keep, b in keep
        if not fin and not bin_:
            continue
        l = dict(l)
        sf = dict(doc['sidedef'][l['sidefront']]) if 'sidefront' in l else None
        sb = dict(doc['sidedef'][l['sideback']]) if 'sideback' in l else None
        if fin and b >= 0 and not bin_:
            cutline = True
        elif bin_ and not fin:
            # keep the inside as the front
            l['v1'], l['v2'] = l['v2'], l['v1']
            sf, sb = sb, sf
            f, b = b, f
            cutline = True
        else:
            cutline = False
        sp = l.get('special', 0)
        if sp in ACS or sp in PORTAL or l.get('arg0str'):
            for k in ('special', 'arg0', 'arg1', 'arg2', 'arg3', 'arg4', 'arg0str'):
                l.pop(k, None)
            sp = 0
        if sp in TAG0 and l.get('arg0', 0) and l['arg0'] not in tags:
            for k in ('special', 'arg0', 'arg1', 'arg2', 'arg3', 'arg4'):
                l.pop(k, None)
            sp = 0
        if sp in TELEPORT:
            for k in ('special', 'arg0', 'arg1', 'arg2', 'arg3', 'arg4'):
                l.pop(k, None)
            sp = 0
        if l.get('locknumber') or (sp in (13,) and l.get('arg3')) or (sp == 202 and l.get('arg4')):
            for k in ('special', 'arg0', 'arg1', 'arg2', 'arg3', 'arg4', 'locknumber'):
                l.pop(k, None)
            sp = 0
        if sp and sp not in TAG0 and sp not in (9, 181, 243, 244, 100, 101, 102, 103, 221, 222, 225, 208, 15, 49):
            for k in ('special', 'arg0', 'arg1', 'arg2', 'arg3', 'arg4'):
                l.pop(k, None)
        if cutline:
            p, q = m.v[l['v1']], m.v[l['v2']]
            length = math.hypot(q[0] - p[0], q[1] - p[1])
            secF, secB = doc['sector'][f], doc['sector'][b]
            fl = max(secF.get('heightfloor', 0), secB.get('heightfloor', 0))
            cl = min(secF.get('heightceiling', 0), secB.get('heightceiling', 0))
            passable = abs(secF.get('heightfloor', 0) - secB.get('heightfloor', 0)) <= 16 and cl - fl >= 72 and \
                secF.get('heightceiling', 0) - secF.get('heightfloor', 0) >= 72
            tex = sf.get('texturetop', '-') if sf.get('texturetop', '-') != '-' else sf.get('texturebottom', '-')
            if tex == '-' or passable:
                tex = wall_of(f)
            sf = {k: v for k, v in sf.items() if k not in ('texturetop', 'texturebottom')}
            sf['texturemiddle'] = tex
            l.pop('sideback', None)
            for k in ('twosided', 'dontdraw'):
                l.pop(k, None)
            l['blocking'] = True
            axis = p[0] == q[0] or p[1] == q[1]
            if passable and axis and 64 <= length <= 512 and not sp:
                l['user_conn'] = 'open'
                conns += 1
            sb = None
        l['_f'] = sf
        l['_b'] = sb
        out_lines.append(l)
    if conns == 0:
        return None, 'no connector'
    # write
    res = ['namespace = "zdoom";']
    # zone by wall textures
    walls = [s.get('texturemiddle', '-') for s in doc['sidedef']]
    count_iwad = count_mod = 0
    for l in out_lines:
        for side in (l['_f'], l['_b']):
            if not side:
                continue
            for k in ('texturemiddle', 'texturetop', 'texturebottom'):
                t = str(side.get(k, '-')).upper()
                if t != '-':
                    if t in iwad_tex:
                        count_iwad += 1
                    else:
                        count_mod += 1
    zone = zones[0] if count_iwad >= count_mod else zones[1]
    bx = [m.box[s] for s in reg]
    cx = sum((b[0] + b[2]) / 2 * m.area[s] for b, s in zip(bx, reg)) / max(1, sum(m.area[s] for s in reg))
    cy = sum((b[1] + b[3]) / 2 * m.area[s] for b, s in zip(bx, reg)) / max(1, sum(m.area[s] for s in reg))
    has_exit = any(l.get('special') in (243, 244) for l in out_lines)
    info = dict(x=round(cx), y=round(cy), type=32740, user_kind='room', user_zone=zone)
    if has_exit:
        info['user_role'] = 'exit'
    res.append(block('thing', info))
    # things inside the region (not player starts)
    for t, s in zip(doc['thing'], m.thing_sector):
        if t.get('type') in (1, 2, 3, 4, 11, 32740, 32741, 32742) or t.get('special') in ACS:
            continue
        if s in regset:
            t = dict(t)
            if t.get('special') in TELEPORT or (t.get('special') and t.get('special') not in TAG0):
                for k in ('special', 'arg0', 'arg1', 'arg2', 'arg3', 'arg4'):
                    t.pop(k, None)
            t.pop('id', None)
            res.append(block('thing', t))
    # a key spot and a monster spot in the biggest sector
    big = max(reg, key=lambda s: m.area[s])
    b = m.box[big]
    for k, frac in (('key', 0.5), ('monster', 0.3)):
        x, y = b[0] + (b[2] - b[0]) * frac, b[1] + (b[3] - b[1]) * 0.5
        if m.sector_at(x, y) == big:
            res.append(block('thing', dict(x=round(x), y=round(y), type=32742, user_spot=k)))
    lines_txt, sides_txt = [], []
    for l in out_lines:
        f, bk = l.pop('_f'), l.pop('_b')
        l['v1'], l['v2'] = vid(l['v1']), vid(l['v2'])
        f = dict(f)
        f['sector'] = smap[f['sector']]
        l['sidefront'] = len(sides_txt)
        sides_txt.append(block('sidedef', f))
        if bk is not None:
            bk = dict(bk)
            bk['sector'] = smap[bk['sector']]
            l['sideback'] = len(sides_txt)
            sides_txt.append(block('sidedef', bk))
        lines_txt.append(block('linedef', l))
    for i, _ in sorted(vmap.items(), key=lambda kv: kv[1]):
        v = dict(doc['vertex'][i])
        res.append(block('vertex', v))
    res += lines_txt + sides_txt
    for s, _ in sorted(smap.items(), key=lambda kv: kv[1]):
        res.append(block('sector', doc['sector'][s]))
    return '\n'.join(res) + '\n', zone


def wad(entries):
    data = b''.join(d for _, d in entries)
    out = bytearray(b'PWAD' + struct.pack('<ii', len(entries), 12 + len(data)))
    out += data
    off = 12
    for name, d in entries:
        out += struct.pack('<ii8s', off, len(d), name.encode('ascii'))
        off += len(d)
    return bytes(out)


def maps_of(path):
    data = open(path, 'rb').read()
    if data[:2] == b'PK':
        z = zipfile.ZipFile(path)
        for n in sorted(z.namelist()):
            if re.match(r'(?i)maps/[^/]+\.wad$', n):
                for name, text in maps_of_wad(z.read(n)):
                    yield os.path.basename(n)[:-4].upper(), name, text
    else:
        for name, text in maps_of_wad(data):
            yield os.path.basename(path).split('.')[0].upper(), name, text


def maps_of_wad(data):
    L = list(lumps(data))
    for i in range(len(L) - 1):
        if L[i + 1][0] == 'TEXTMAP':
            yield L[i][0], L[i + 1][1].decode('latin1')


def main():
    args = sys.argv[1:]
    def opt(name, default=None):
        if name in args:
            i = args.index(name)
            v = args[i + 1]
            del args[i:i + 2]
            return v
        return default
    out = opt('--out', 'cut-prefabs')
    iwad = opt('--iwad')
    zones = opt('--zones', 'iwad,mod').split(',')
    most = int(opt('--max', '40'))
    limit = float(opt('--size', '1024'))
    decor = opt('--decor', '')
    iwad_tex = iwad_textures(iwad) if iwad else set()
    os.makedirs(out, exist_ok=True)
    stats = {}
    for path in args:
        for src, mapname, text in maps_of(path):
            if not re.match(r'(?i)[A-Z]+\d+$', mapname) or 'TEST' in mapname or mapname.startswith(('INT', 'TITLE')):
                continue
            m = Map(parse(text))
            entries, n = [], 0
            for reg in regions(m, limit, 60):
                if n >= most:
                    break
                txt, why = cut(m, reg, mapname, iwad_tex, zones, src)
                if txt is None:
                    stats[why] = stats.get(why, 0) + 1
                    continue
                stats[why] = stats.get(why, 0) + 1
                name = '%s%03d' % (mapname[:5], n)
                entries += [(name, b''), ('TEXTMAP', txt.encode('latin1')), ('ENDMAP', b'')]
                n += 1
            if entries:
                open(os.path.join(out, mapname.lower() + '.wad'), 'wb').write(wad(entries))
                print('%s: %d rooms' % (mapname, n))
    if decor:
        entries = []
        for i, item in enumerate(decor.split(',')):
            t, zone, target = item.split(':')
            txt = 'namespace = "zdoom";\n' + block('thing', dict(x=0, y=0, type=32740, user_kind='decor', user_zone=zone, user_target=target))
            for dx, dy in ((0, 0), (40, 12), (-24, 36))[: 1 + i % 3]:
                txt += block('thing', dict(x=dx, y=dy, type=int(t), skill1=True, skill2=True, skill3=True, skill4=True, skill5=True, single=True, coop=True))
            entries += [('DEC%04d' % i, b''), ('TEXTMAP', txt.encode('latin1')), ('ENDMAP', b'')]
        open(os.path.join(out, 'zz_decor.wad'), 'wb').write(wad(entries))
        print('decor: %d groups' % (len(entries) // 3))
    print('regions:', stats)


if __name__ == '__main__':
    main()
