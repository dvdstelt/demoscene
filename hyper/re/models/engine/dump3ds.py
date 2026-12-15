"""Summarise the 3D Studio files in Hyper.dat the way HYPER.exe's loader (0x40ef23) reads them.

Prints, per file: the scene settings (ambient, fog, distance cue), every material with the fields the loader keeps,
every mesh (vertex / face counts, mapping, local matrix, material groups), camera, light, and every keyframer node
with its tracks (key count, loop flags, frames, TCB / ease values, and whether a track has more than one key).
Chunks the loader skips are listed per file with their count, so you can see what is lost.

usage (inside the toolbox, from hyper/re):
  python3 models/engine/dump3ds.py                  all .3DS files (and PALLO.PNG, which is a 3DS file)
  python3 models/engine/dump3ds.py space2.3ds -v    one file, with every key
"""
import os
import struct
import sys
from collections import Counter

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, '..', '..'))
import files  # noqa: E402

FILES = ['0ROOM3.3DS', 'BALL2.3DS', 'DMOYKK2.3DS', 'HALLU.3DS', 'META1.3DS', 'MORPH.3DS', 'MORPH2.3DS',
         'PIIKIT2.3DS', 'SPACE2.3DS', 'TVFIN.3DS', 'PALLO.PNG']

# chunks the loader reads (see notes-engine.md, "The 3DS loader"); everything else is skipped
HANDLED = {0x4d4d, 0x3d3d, 0xb000, 0x2100, 0x2200, 0x2201, 0x2300, 0x2301, 0x4000, 0x4100, 0x4110, 0x4120, 0x4130,
           0x4140, 0x4160, 0x4600, 0x4659, 0x465a, 0x465b, 0x4700, 0x4720, 0xafff, 0xa000, 0xa010, 0xa040, 0xa041,
           0xa081, 0xa083, 0xa088, 0xa100, 0xa200, 0xa204, 0xa210, 0xa220, 0xa230, 0xa33c, 0xa300, 0xa354, 0xa356,
           0x0010, 0x0011, 0x0030, 0xb001, 0xb002, 0xb003, 0xb004, 0xb005, 0xb007, 0xb008, 0xb010, 0xb013,
           0xb020, 0xb021, 0xb022, 0xb023, 0xb024, 0xb026}


class R:
    def __init__(self, d):
        self.d = d

    def u16(self, o): return struct.unpack_from('<H', self.d, o)[0]
    def s16(self, o): return struct.unpack_from('<h', self.d, o)[0]
    def u32(self, o): return struct.unpack_from('<I', self.d, o)[0]
    def f32(self, o): return struct.unpack_from('<f', self.d, o)[0]

    def cstr(self, o):
        e = self.d.index(b'\0', o)
        return self.d[o:e].decode('latin1'), e + 1


def chunks(r, o, end):
    while o + 6 <= end:
        cid, ln = r.u16(o), r.u32(o + 2)
        if ln < 6 or o + ln > end:
            return
        yield cid, o + 6, o + ln
        o += ln


def track(r, o, end, nfloat):
    flags = r.u16(o)
    n = r.u32(o + 10)
    p = o + 14
    keys = []
    for _ in range(n):
        frame, sf = r.u32(p), r.u16(p + 4)
        p += 6
        tcb = {}
        for bit, name in ((1, 't'), (2, 'c'), (4, 'b'), (8, 'eto'), (16, 'efrom')):
            if sf & bit:
                tcb[name] = r.f32(p)
                p += 4
        if nfloat:
            vals = [r.f32(p + 4 * k) for k in range(nfloat)]
            p += 4 * nfloat
        else:                       # morph track: object name
            vals, p = r.cstr(p)
        keys.append((frame, tcb, vals))
    return flags & 3, keys


def dump(name, verbose):
    d = files.read(name)
    r = R(d)
    skipped = Counter()
    print(f'=== {name} ({len(d)} bytes)')

    def walk(o, end, depth, ctx):
        for cid, a, b in chunks(r, o, end):
            if cid not in HANDLED:
                skipped[cid] += 1
                if cid not in (0x4150, 0x0002, 0x3d3e, 0x0100, 0x3000, 0x1100, 0x1200, 0x1201, 0x1300, 0x1400,
                               0x1420, 0x1450, 0x1500, 0xa020, 0xa030, 0xa050, 0xa052, 0xa053, 0xa084, 0xa087,
                               0xa08a, 0xa08c, 0xa351, 0xa353, 0xa358, 0xa35a, 0xa35c, 0xa360, 0x4111, 0x4165,
                               0x4610, 0x4620, 0x4625, 0x4627, 0x462a, 0x4630, 0x4710, 0xb009, 0xa086, 0xa085,
                               0xa08e, 0xa087, 0xb00a, 0x2210, 0x7001, 0x7011, 0x7012, 0x7020, 0x7021, 0xb029,
                               0xb030, 0x0013, 0x0012):
                    print('  ' * depth + f'(skipped {cid:#06x})')
                continue
            if cid in (0x4d4d, 0x3d3d, 0xb000):
                if cid == 0x3d3d:
                    pass
                walk(a, b, depth, ctx)
            elif cid == 0x2100:
                for c2, a2, b2 in chunks(r, a, b):
                    if c2 == 0x10:
                        print(f'  ambient {[round(r.f32(a2 + 4 * k), 4) for k in range(3)]}')
            elif cid == 0x2200:
                print(f'  fog near {r.f32(a):.1f} {r.f32(a + 4):.1f}% far {r.f32(a + 8):.1f} {r.f32(a + 12):.1f}%',
                      end='')
                for c2, a2, b2 in chunks(r, a + 16, b):
                    if c2 == 0x10:
                        print(f' colour {[round(r.f32(a2 + 4 * k), 4) for k in range(3)]}', end='')
                print()
            elif cid in (0x2201, 0x2301):
                print(f'  {"fog" if cid == 0x2201 else "distance cue"} ON')
            elif cid == 0x2300:
                print(f'  distance cue near {r.f32(a):.1f} {r.f32(a + 4):.1f}% far {r.f32(a + 8):.1f} '
                      f'{r.f32(a + 12):.1f}%')
            elif cid == 0xafff:
                mat = {'maps': []}
                for c2, a2, b2 in chunks(r, a, b):
                    if c2 == 0xa000:
                        mat['name'] = r.cstr(a2)[0]
                    elif c2 == 0xa010:
                        for c3, a3, b3 in chunks(r, a2, b2):
                            if c3 == 0x11:
                                mat['ambient'] = tuple(d[a3:a3 + 3])
                    elif c2 == 0xa020:
                        for c3, a3, b3 in chunks(r, a2, b2):
                            if c3 == 0x11:
                                mat['diffuse(skipped)'] = tuple(d[a3:a3 + 3])
                    elif c2 == 0xa040:
                        mat['shin'] = r.u16(a2 + 6)
                    elif c2 == 0xa041:
                        mat['shin2'] = r.u16(a2 + 6)
                    elif c2 == 0xa050:
                        mat['transp(skipped)'] = r.u16(a2 + 6)
                    elif c2 == 0xa081:
                        mat['twosided'] = 1
                    elif c2 == 0xa083:
                        mat['additive'] = 1
                    elif c2 == 0xa088:
                        mat['facemap'] = 1
                    elif c2 == 0xa100:
                        mat['shading'] = r.s16(a2)
                    elif c2 in (0xa200, 0xa204, 0xa210, 0xa220, 0xa230, 0xa33c, 0xa33a, 0xa33d):
                        fname = ''
                        for c3, a3, b3 in chunks(r, a2, b2):
                            if c3 == 0xa300:
                                fname = r.cstr(a3)[0]
                        mat['maps'].append(({0xa200: 'tex', 0xa204: 'spec', 0xa210: 'opac', 0xa220: 'refl',
                                             0xa230: 'bump', 0xa33c: 'shin', 0xa33a: 'tex2(skipped)',
                                             0xa33d: 'selfillum(skipped)'}[c2], fname))
                    else:
                        skipped[c2] += 1
                print('  material', mat)
            elif cid == 0x4000:
                oname, a2 = r.cstr(a)
                for c2, a3, b3 in chunks(r, a2, b):
                    if c2 == 0x4100:
                        nv = nf = nm = 0
                        groups = []
                        mat = None
                        for c4, a4, b4 in chunks(r, a3, b3):
                            if c4 == 0x4110:
                                nv = r.u16(a4)
                            elif c4 == 0x4140:
                                nm = r.u16(a4)
                            elif c4 == 0x4120:
                                nf = r.u16(a4)
                                fflags = Counter(r.u16(a4 + 2 + 8 * k + 6) for k in range(nf))
                                for c5, a5, b5 in chunks(r, a4 + 2 + 8 * nf, b4):
                                    if c5 == 0x4130:
                                        gn, a6 = r.cstr(a5)
                                        groups.append((gn, r.u16(a6)))
                                    else:
                                        skipped[c5] += 1
                            elif c4 == 0x4160:
                                mat = [round(r.f32(a4 + 4 * k), 4) for k in range(12)]
                        kind = 'spline mesh' if oname.lower().startswith('spline') else 'mesh'
                        print(f'  {kind} {oname!r}: {nv} vertices, {nf} faces, {nm} uv, groups {groups}'
                              + (f' lock' if oname.startswith('lock') else ''))
                        if verbose:
                            print(f'     local axes {mat} face flags {dict(fflags)}')
                    elif c2 == 0x4600:
                        pos = [round(r.f32(a3 + 4 * k), 2) for k in range(3)]
                        info = {}
                        for c4, a4, b4 in chunks(r, a3 + 12, b3):
                            if c4 == 0x10:
                                info['colour'] = [round(r.f32(a4 + 4 * k), 3) for k in range(3)]
                            elif c4 == 0x4659:
                                info['inner'] = r.f32(a4)
                            elif c4 == 0x465a:
                                info['outer'] = r.f32(a4)
                            elif c4 == 0x465b:
                                info['mult'] = r.f32(a4)
                            elif c4 == 0x4610:
                                info['spot(skipped)'] = 1
                            else:
                                skipped[c4] += 1
                        print(f'  light {oname!r} at {pos} {info}')
                    elif c2 == 0x4700:
                        v = [round(r.f32(a3 + 4 * k), 2) for k in range(8)]
                        rng = None
                        for c4, a4, b4 in chunks(r, a3 + 32, b3):
                            if c4 == 0x4720:
                                rng = (r.f32(a4), r.f32(a4 + 4))
                        print(f'  camera {oname!r} pos {v[:3]} target {v[3:6]} roll {v[6]} lens {v[7]} '
                              f'ranges {rng}')
                    else:
                        skipped[c2] += 1
            elif cid == 0xb008:
                print(f'  KFSEG {r.u32(a)}..{r.u32(a + 4)}')
            elif cid in (0xb001, 0xb002, 0xb003, 0xb004, 0xb005, 0xb007, 0xb006):
                kind = {0xb001: 'ambient', 0xb002: 'object', 0xb003: 'camera', 0xb004: 'target', 0xb005: 'light',
                        0xb006: 'ltarget(skipped)', 0xb007: 'spot'}[cid]
                line = f'  node {kind}'
                tr = []
                for c2, a2, b2 in chunks(r, a, b):
                    if c2 == 0xb010:
                        nn, a3 = r.cstr(a2)
                        f1, f2, par = r.u16(a3), r.u16(a3 + 2), r.s16(a3 + 4)
                        line += f' {nn!r} flags1 {f1:#x} parent {par}'
                    elif c2 == 0xb030:
                        line += f' id {r.s16(a2)}'
                    elif c2 == 0xb013:
                        line += f' pivot {[round(r.f32(a2 + 4 * k), 3) for k in range(3)]}'
                    elif c2 in (0xb020, 0xb021, 0xb022, 0xb023, 0xb024, 0xb026, 0xb029, 0xb025, 0xb027, 0xb028):
                        nfl = {0xb020: 3, 0xb021: 4, 0xb022: 3, 0xb023: 1, 0xb024: 1, 0xb026: 0, 0xb029: 0,
                               0xb025: 3, 0xb027: 1, 0xb028: 1}[c2]
                        tname = {0xb020: 'pos', 0xb021: 'rot', 0xb022: 'scl', 0xb023: 'fov', 0xb024: 'roll',
                                 0xb026: 'morph', 0xb029: 'hide(skipped)', 0xb025: 'col(skipped)',
                                 0xb027: 'hot(skipped)', 0xb028: 'fall(skipped)'}[c2]
                        if c2 == 0xb029:
                            fl, n = r.u16(a2), r.u32(a2 + 10)
                            tr.append(f'{tname}:{n}')
                            continue
                        loop, keys = track(r, a2, b2, nfl)
                        tcbs = [k[1] for k in keys if k[1]]
                        frames = [k[0] for k in keys]
                        tr.append(f'{tname}:{len(keys)}' + (f' loop{loop}' if loop else '') +
                                  (f' frames {frames[0]}..{frames[-1]}' if len(keys) > 1 else '') +
                                  (f' tcb {len(tcbs)}' if tcbs else ''))
                        if verbose:
                            for k in keys:
                                tr.append(f'\n      {tname} {k[0]} {k[1]} {k[2]}')
                    else:
                        skipped[c2] += 1
                print(line + '  ' + ' '.join(tr))
    walk(0, len(d), 0, None)
    if skipped:
        print('  skipped chunks: ' + ', '.join(f'{c:#06x} x{n}' for c, n in sorted(skipped.items())))


def main():
    args = [a for a in sys.argv[1:] if not a.startswith('-')]
    verbose = '-v' in sys.argv
    for n in args or FILES:
        dump(n, verbose)


if __name__ == '__main__':
    main()
