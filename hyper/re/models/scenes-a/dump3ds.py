"""Summary of a 3D Studio .3ds file from Hyper.dat: objects, materials and their maps, cameras, lights, fog,
background, keyframer (frame range, nodes, tracks with key counts and the first keys).

usage: python3 dump3ds.py SPACE2.3DS [--keys]"""
import os, struct, sys
HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, '..', '..'))
import files

NAMES = {0x4d4d: 'MAIN', 0x3d3d: 'EDIT', 0xb000: 'KEYF', 0xafff: 'MAT', 0x4000: 'OBJ', 0x4100: 'TRI', 0x4600: 'LIGHT',
         0x4700: 'CAMERA', 0xa200: 'TEXMAP', 0xa204: 'SPECMAP', 0xa210: 'OPACMAP', 0xa220: 'REFLMAP', 0xa230: 'BUMPMAP',
         0xa33a: 'TEX2MAP', 0xa33c: 'SHINMAP', 0xa33d: 'SELFIMAP', 0xb002: 'OBJNODE', 0xb003: 'CAMNODE',
         0xb004: 'TGTNODE', 0xb005: 'LIGHTNODE', 0xb006: 'LTGTNODE', 0xb007: 'SPOTNODE', 0xb001: 'AMBNODE'}
TRACKS = {0xb020: 'pos', 0xb021: 'rot', 0xb022: 'scale', 0xb023: 'fov', 0xb024: 'roll', 0xb025: 'col',
          0xb026: 'morph', 0xb027: 'hot', 0xb028: 'fall', 0xb029: 'hide'}
showkeys = '--keys' in sys.argv


def cstr(d, o):
    e = d.index(b'\0', o)
    return d[o:e].decode('latin1'), e + 1


def colour(d, o, end):
    out = []
    while o < end:
        cid, ln = struct.unpack_from('<HI', d, o)
        if cid == 0x10: out.append('f(%.3f %.3f %.3f)' % struct.unpack_from('<3f', d, o + 6))
        elif cid in (0x11, 0x12): out.append('b(%d %d %d)' % tuple(d[o + 6:o + 9]))
        elif cid == 0x30: out.append('pct %d' % struct.unpack_from('<h', d, o + 6))
        elif cid == 0x31: out.append('pct %.3f' % struct.unpack_from('<f', d, o + 6))
        o += ln
    return ' '.join(out)


def track(d, o, end, kind):
    flags, u1, u2, nkeys, u3 = struct.unpack_from('<H4I', d, o)
    # flags, 8 unknown bytes, nkeys (int), unknown
    flags = struct.unpack_from('<H', d, o)[0]
    nkeys = struct.unpack_from('<I', d, o + 10)[0]
    p = o + 14
    keys = []
    for k in range(nkeys):
        fr, sf = struct.unpack_from('<IH', d, p); p += 6
        sp = {}
        for bit, nm in ((1, 'T'), (2, 'C'), (4, 'B'), (8, 'ei'), (16, 'eo')):
            if sf & bit:
                sp[nm] = struct.unpack_from('<f', d, p)[0]; p += 4
        if kind in ('pos', 'scale'):
            v = struct.unpack_from('<3f', d, p); p += 12
        elif kind == 'rot':
            v = struct.unpack_from('<4f', d, p); p += 16
        elif kind in ('fov', 'roll', 'hot', 'fall'):
            v = struct.unpack_from('<f', d, p); p += 4
        elif kind == 'col':
            v = struct.unpack_from('<3f', d, p); p += 12
        elif kind == 'morph':
            v, p = cstr(d, p)
        else:
            v = ()
        keys.append((fr, sp, v))
    return flags, keys


def walk(d, o, end, depth, ctx):
    while o + 6 <= end:
        cid, ln = struct.unpack_from('<HI', d, o)
        if ln < 6 or o + ln > end: break
        body, cend = o + 6, o + ln
        ind = '  ' * depth
        nm = NAMES.get(cid, '')
        if cid in (0x4d4d, 0x3d3d, 0xb000, 0x4100):
            print(f'{ind}{cid:04x} {nm} ({ln})'); walk(d, body, cend, depth + 1, ctx)
        elif cid == 0x0002: print(f'{ind}version {struct.unpack_from("<I", d, body)[0]}')
        elif cid == 0x0100: print(f'{ind}master scale {struct.unpack_from("<f", d, body)[0]}')
        elif cid == 0x2100: print(f'{ind}ambient {colour(d, body, cend)}')
        elif cid == 0x1200: print(f'{ind}solid background {colour(d, body, cend)}')
        elif cid == 0x1201: print(f'{ind}use solid background')
        elif cid == 0x1100: print(f'{ind}bitmap background {cstr(d, body)[0]}')
        elif cid == 0x1101: print(f'{ind}use bitmap background')
        elif cid == 0x2200:
            v = struct.unpack_from('<4f', d, body)
            print(f'{ind}fog near {v[0]} dim {v[1]} far {v[2]} dim {v[3]} {colour(d, body + 16, cend)}')
        elif cid == 0x2201: print(f'{ind}use fog')
        elif cid == 0x2300: print(f'{ind}distance cue {struct.unpack_from("<4f", d, body)}')
        elif cid == 0x2301: print(f'{ind}use distance cue')
        elif cid == 0x2302:
            v = struct.unpack_from('<3fI', d, body)
            print(f'{ind}layered fog {v} {colour(d, body + 16, cend)}')
        elif cid == 0x2303: print(f'{ind}use layered fog')
        elif cid == 0xafff:
            print(f'{ind}MATERIAL'); walk(d, body, cend, depth + 1, ctx)
        elif cid == 0xa000: print(f'{ind}name "{cstr(d, body)[0]}"')
        elif cid in (0xa010, 0xa020, 0xa030): print(f'{ind}{ {0xa010: "ambient", 0xa020: "diffuse", 0xa030: "specular"}[cid]} {colour(d, body, cend)}')
        elif cid in (0xa040, 0xa041, 0xa050, 0xa052, 0xa053, 0xa084): print(f'{ind}{ {0xa040: "shininess", 0xa041: "shin2", 0xa050: "transparency", 0xa052: "xpfall", 0xa053: "refblur", 0xa084: "selfillum"}[cid]} {colour(d, body, cend)}')
        elif cid == 0xa081: print(f'{ind}two sided')
        elif cid == 0xa083: print(f'{ind}additive (ADD_TRANS)')
        elif cid == 0xa085: print(f'{ind}wire')
        elif cid == 0xa08a: print(f'{ind}xpfall in')
        elif cid == 0xa08c: print(f'{ind}phong soft')
        elif cid == 0xa087: print(f'{ind}wire size {struct.unpack_from("<f", d, body)[0]}')
        elif cid == 0xa100: print(f'{ind}shading {struct.unpack_from("<H", d, body)[0]}')
        elif cid in (0xa200, 0xa204, 0xa210, 0xa220, 0xa230, 0xa33a, 0xa33c, 0xa33d):
            print(f'{ind}{nm}'); walk(d, body, cend, depth + 1, ctx)
        elif cid == 0xa300: print(f'{ind}file "{cstr(d, body)[0]}"')
        elif cid == 0xa351: print(f'{ind}tiling {struct.unpack_from("<H", d, body)[0]:#x}')
        elif cid == 0xa353: print(f'{ind}blur {struct.unpack_from("<f", d, body)[0]}')
        elif cid in (0xa354, 0xa356, 0xa358, 0xa35a, 0xa35c): print(f'{ind}map {cid:04x} {struct.unpack_from("<f", d, body)[0]}')
        elif cid == 0x0030: print(f'{ind}amount {struct.unpack_from("<h", d, body)[0]}')
        elif cid == 0x4000:
            name, p = cstr(d, body)
            print(f'{ind}OBJECT "{name}"'); walk(d, p, cend, depth + 1, ctx)
        elif cid == 0x4110:
            n = struct.unpack_from('<H', d, body)[0]
            vs = [struct.unpack_from('<3f', d, body + 2 + 12 * i) for i in range(n)]
            mn = [min(v[i] for v in vs) for i in range(3)] if vs else []
            mx = [max(v[i] for v in vs) for i in range(3)] if vs else []
            print(f'{ind}vertices {n} bbox {["%.1f" % x for x in mn]} {["%.1f" % x for x in mx]}')
        elif cid == 0x4120:
            n = struct.unpack_from('<H', d, body)[0]
            print(f'{ind}faces {n}'); walk(d, body + 2 + 8 * n, cend, depth + 1, ctx)
        elif cid == 0x4130:
            name, p = cstr(d, body)
            print(f'{ind}material "{name}" on {struct.unpack_from("<H", d, p)[0]} faces')
        elif cid == 0x4150: print(f'{ind}smoothing groups')
        elif cid == 0x4140:
            n = struct.unpack_from('<H', d, body)[0]
            print(f'{ind}mapping coords {n}')
        elif cid == 0x4160: print(f'{ind}local axis {["%.2f" % x for x in struct.unpack_from("<12f", d, body)]}')
        elif cid == 0x4165: print(f'{ind}colour {d[body]}')
        elif cid == 0x4170: print(f'{ind}mesh texture info')
        elif cid == 0x4700:
            v = struct.unpack_from('<8f', d, body)
            print(f'{ind}CAMERA pos {v[0:3]} target {v[3:6]} roll {v[6]} lens {v[7]}')
            walk(d, body + 32, cend, depth + 1, ctx)
        elif cid == 0x4720: print(f'{ind}camera ranges {struct.unpack_from("<2f", d, body)}')
        elif cid == 0x4600:
            v = struct.unpack_from('<3f', d, body)
            print(f'{ind}LIGHT pos {v}'); walk(d, body + 12, cend, depth + 1, ctx)
        elif cid in (0x0010, 0x0011, 0x0012, 0x0013):
            print(f'{ind}colour {colour(d, o, cend)}')
        elif cid == 0x4610:
            v = struct.unpack_from('<5f', d, body)
            print(f'{ind}spotlight target {v[0:3]} hotspot {v[3]} falloff {v[4]}')
        elif cid == 0x4620: print(f'{ind}light off')
        elif cid == 0x465b: print(f'{ind}multiplier {struct.unpack_from("<f", d, body)[0]}')
        elif cid == 0x4659: print(f'{ind}range start {struct.unpack_from("<f", d, body)[0]}')
        elif cid == 0x465a: print(f'{ind}range end {struct.unpack_from("<f", d, body)[0]}')
        elif cid == 0x4625: print(f'{ind}attenuation on')
        elif cid == 0xb00a:
            rev, p = struct.unpack_from('<H', d, body)[0], body + 2
            name, p = cstr(d, p)
            print(f'{ind}kf header rev {rev} "{name}" len {struct.unpack_from("<I", d, p)[0]}')
        elif cid == 0xb008: print(f'{ind}frames {struct.unpack_from("<2I", d, body)}')
        elif cid == 0xb009: print(f'{ind}current frame {struct.unpack_from("<I", d, body)[0]}')
        elif cid in (0xb001, 0xb002, 0xb003, 0xb004, 0xb005, 0xb006, 0xb007):
            print(f'{ind}{nm}'); walk(d, body, cend, depth + 1, ctx)
        elif cid == 0xb030: print(f'{ind}node id {struct.unpack_from("<h", d, body)[0]}')
        elif cid == 0xb010:
            name, p = cstr(d, body)
            f1, f2, par = struct.unpack_from('<HHh', d, p)
            print(f'{ind}node "{name}" flags {f1:#x} {f2:#x} parent {par}')
        elif cid == 0xb011: print(f'{ind}instance "{cstr(d, body)[0]}"')
        elif cid == 0xb013: print(f'{ind}pivot {struct.unpack_from("<3f", d, body)}')
        elif cid == 0xb014: print(f'{ind}bbox')
        elif cid == 0xb015: print(f'{ind}morph smooth {struct.unpack_from("<f", d, body)[0]}')
        elif cid in TRACKS:
            kind = TRACKS[cid]
            flags, keys = track(d, body, cend, kind)
            fr = [k[0] for k in keys]
            print(f'{ind}track {kind} flags {flags:#x} keys {len(keys)} frames {fr[:12]}{"..." if len(fr) > 12 else ""}')
            if showkeys:
                for k in keys: print(f'{ind}  {k}')
        else:
            print(f'{ind}{cid:04x} ({ln})')
        o = cend


d = files.read(sys.argv[1])
walk(d, 0, len(d), 0, {})
