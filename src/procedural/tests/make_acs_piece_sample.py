"""make_acs_piece_sample.py <outdir> --acc <acc.exe> [--include <dir with zcommon.acs>]

FASE 1.6, part 2: the generic prefab sample (make_prefab_sample.py) with two
pieces that carry ACS scripts of their own, to check the engine:

  T_START  the start room, with the scripts (one copy in every map)
  T_ACS    a room with the same scripts (placed like any other room)

Both have a pillar sector with tag 1, a barrel with thing id 3 and a line with
ACS_Execute(1) on the pillar; T_ACS also has polyobject 1 (a 32 x 32 box in the
void to the south-west, its anchor there and its start spot in the room). The scripts (ACS_SOURCE) log what they see with
the numbers of the piece; the engine must translate them into those of each
copy, and every copy keeps its own map variables. Script 2 is OPEN: the copies
must not start it.

ACC is not part of UZBloom (each user brings their own); the scripts are
compiled with the one given in --acc.

Writes <outdir>/acs-piece-sample.pk3.
"""
import os
import subprocess
import sys
import tempfile
import zipfile

sys.dont_write_bytecode = True  # no __pycache__ in the source tree
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import make_prefab_sample as sample  # noqa: E402

ACS_SOURCE = '''#include "zcommon.acs"

int runs; // a map variable: one per copy

script 1 (void)
{
	runs++;
	Log(s:"UZBACS run ", d:runs, s:" things ", d:ThingCount(T_NONE, 3), s:" floor ", d:GetSectorFloorZ(1, 0, 0) >> 16);
	Floor_RaiseByValue(1, 64, 32);
	TagWait(1);
	ACS_NamedExecute("Show", 0, runs);
	NamedScriptWait("Show");
	Log(s:"UZBACS done ", d:runs, s:" floor ", d:GetSectorFloorZ(1, 0, 0) >> 16);
}

script "Show" (int n)
{
	Delay(5);
	Log(s:"UZBACS show ", d:n, s:" things ", d:ThingCount(T_NONE, 3));
}

script "Poly" (void)
{
	int x = GetPolyobjX(1) >> 16;
	Polyobj_Move(1, 32, 0, 32);
	PolyWait(1);
	Log(s:"UZBACS poly ", d:x, s:" ", d:GetPolyobjX(1) >> 16);
}

script 2 OPEN
{
	Log(s:"UZBACS open");
}
'''


def scripted(f):
    """A tagged pillar, a barrel with a thing id and the line that runs script 1."""
    pillar = f.sector(floor=0, ceil=160, ftex='FLAT20', ctex='CEIL5_1', wall='SUPPORT2', light=176, id=1)
    f.rect(64, 256, 128, 320, pillar)
    f.mark(64, 256, 128, 256, special=80, arg0=1, playeruse=True, repeatspecial=True)
    f.thing(96, 96, 2035, id=3)


# polyobject 1 of T_ACS: four one-sided lines facing out (vertex and sidedef numbers follow those of the room,
# filled in by textmap())
POLY = [(-64, -64), (-32, -64), (-32, -32), (-64, -32)]


def textmap(f):
    text = f.textmap()
    if not getattr(f, 'extra', None):
        return text
    verts, sides = text.count('vertex\n{'), text.count('sidedef\n{')
    out = [text]
    for x, y in f.extra:
        out.append(sample.block('vertex', dict(x=float(x), y=float(y))))
    for i in range(4):
        props = dict(v1=verts + i, v2=verts + (i + 1) % 4, sidefront=sides + i, blocking=True)
        if i == 0:
            props.update(special=1, arg0=1)
        out.append(sample.block('linedef', props))
    for i in range(4):
        out.append(sample.block('sidedef', dict(sector=0, texturemiddle='SUPPORT2')))
    return '\n'.join(out)


def build():
    fabs = sample.build()
    start = next(f for f in fabs if f.name == 'T_START')
    scripted(start)
    f = sample.Fab('T_ACS', 'room', 'tech')
    sample.room_box(f, 384, 384, sample.TECH, 'NESW')
    f.spot(192, 192, 'monster')
    scripted(f)
    f.thing(-48, -48, 9300, angle=1)
    f.thing(288, 96, 9301, angle=1)
    f.extra = POLY
    fabs.append(f)
    return fabs


def compile_acs(acc, include):
    with tempfile.TemporaryDirectory() as tmp:
        src = os.path.join(tmp, 'piece.acs')
        obj = os.path.join(tmp, 'piece.o')
        open(src, 'w', newline='\n').write(ACS_SOURCE)
        r = subprocess.run([os.path.abspath(acc), '-i', os.path.abspath(include), src, obj], capture_output=True, text=True)
        if r.returncode != 0 or not os.path.exists(obj):
            sys.exit('ACC failed:\n' + r.stdout + r.stderr)
        return open(obj, 'rb').read()


def main():
    out = sys.argv[1]
    acc = sys.argv[sys.argv.index('--acc') + 1]
    include = sys.argv[sys.argv.index('--include') + 1] if '--include' in sys.argv else os.path.dirname(acc)
    behavior = compile_acs(acc, include)
    fabs = build()
    files = {}
    for group, list_ in (('rooms', [f for f in fabs if f.kind != 'decor']), ('decoration', [f for f in fabs if f.kind == 'decor'])):
        lumps = []
        for f in list_:
            lumps += [(f.name[:8], b''), ('TEXTMAP', textmap(f).encode('latin1'))]
            if f.name in ('T_START', 'T_ACS'):
                lumps += [('BEHAVIOR', behavior), ('SCRIPTS', ACS_SOURCE.encode('ascii'))]
            lumps += [('ENDMAP', b'')]
        files['prefabs/sample/%s.wad' % group] = sample.wad(lumps)
    files['procinfo.txt'] = sample.PROCINFO.replace('prefab sample', 'ACS piece sample').encode('ascii')
    os.makedirs(out, exist_ok=True)
    path = os.path.join(out, 'acs-piece-sample.pk3')
    with zipfile.ZipFile(path, 'w', zipfile.ZIP_DEFLATED) as z:
        for name, data in sorted(files.items()):
            z.writestr(name, data)
    print('%d prefabs, BEHAVIOR %d bytes -> %s' % (len(fabs), len(behavior), path))


if __name__ == '__main__':
    main()
