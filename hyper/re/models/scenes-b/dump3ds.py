"""Dump the chunk tree of a 3D Studio .3DS file from Hyper.dat (objects, materials, cameras, lights, keyframer).

usage (in hyper/re, inside the toolbox):
  python3 models/scenes-b/dump3ds.py TVFIN.3DS            summary
  python3 models/scenes-b/dump3ds.py TVFIN.3DS --keys     with every key of every track
"""
import os
import struct
import sys

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..'))
import files  # noqa: E402

NAMES = {
    0x4D4D: 'MAIN', 0x3D3D: 'EDITOR', 0x3D3E: 'MESH_VERSION', 0x0002: 'VERSION', 0x0100: 'MASTER_SCALE',
    0x4000: 'OBJECT', 0x4100: 'TRIMESH', 0x4110: 'VERTICES', 0x4120: 'FACES', 0x4130: 'FACE_MAT',
    0x4150: 'SMOOTH', 0x4140: 'MAPCOORDS', 0x4160: 'LOCAL_AXIS', 0x4165: 'MESH_COLOR', 0x4170: 'MAP_INFO',
    0x4600: 'LIGHT', 0x4610: 'SPOT', 0x4620: 'LIGHT_OFF', 0x465B: 'LIGHT_MULT', 0x4700: 'CAMERA', 0x4720: 'CAM_RANGES',
    0xAFFF: 'MATERIAL', 0xA000: 'MAT_NAME', 0xA010: 'AMBIENT', 0xA020: 'DIFFUSE', 0xA030: 'SPECULAR',
    0xA040: 'SHININESS', 0xA041: 'SHIN_STRENGTH', 0xA050: 'TRANSPARENCY', 0xA052: 'XPFALL', 0xA053: 'REFBLUR',
    0xA080: 'SELF_ILLUM', 0xA081: 'TWO_SIDED', 0xA082: 'DECAL', 0xA083: 'ADDITIVE', 0xA084: 'SELF_ILPCT',
    0xA085: 'WIRE', 0xA087: 'WIRE_SIZE', 0xA08A: 'XPFALLIN', 0xA08C: 'PHONGSOFT', 0xA100: 'SHADING',
    0xA200: 'TEXMAP', 0xA204: 'SPECMAP', 0xA210: 'OPACMAP', 0xA220: 'REFLMAP', 0xA230: 'BUMPMAP', 0xA33C: 'SHINMAP',
    0xA33A: 'TEXMAP2', 0xA300: 'MAP_FILE', 0xA351: 'MAP_TILING', 0xA353: 'MAP_BLUR', 0xA354: 'MAP_USCALE',
    0xA356: 'MAP_VSCALE', 0xA358: 'MAP_UOFFSET', 0xA35A: 'MAP_VOFFSET', 0xA35C: 'MAP_ANG',
    0x0010: 'COLOR_F', 0x0011: 'COLOR_24', 0x0012: 'LIN_COLOR_24', 0x0013: 'LIN_COLOR_F', 0x0030: 'INT_PCT',
    0x0031: 'FLOAT_PCT', 0x1100: 'BITMAP', 0x1101: 'USE_BITMAP', 0x1200: 'SOLID_BGND', 0x1201: 'USE_SOLID_BGND',
    0x2100: 'AMBIENT_LIGHT', 0x2200: 'FOG', 0x2201: 'USE_FOG', 0x2210: 'FOG_BGND', 0x2300: 'DISTANCE_CUE',
    0x2301: 'USE_DISTANCE_CUE', 0x2302: 'LAYER_FOG', 0x2303: 'USE_LAYER_FOG', 0x2310: 'DCUE_BGND',
    0xB000: 'KEYFRAMER', 0xB00A: 'KF_HDR', 0xB008: 'KF_SEG', 0xB009: 'KF_CURTIME', 0xB001: 'AMBIENT_NODE',
    0xB002: 'OBJECT_NODE', 0xB003: 'CAMERA_NODE', 0xB004: 'TARGET_NODE', 0xB005: 'LIGHT_NODE',
    0xB006: 'L_TARGET_NODE', 0xB007: 'SPOTLIGHT_NODE', 0xB030: 'NODE_ID', 0xB010: 'NODE_HDR', 0xB011: 'INSTANCE',
    0xB013: 'PIVOT', 0xB014: 'BOUNDBOX', 0xB015: 'MORPH_SMOOTH', 0xB020: 'POS_TRACK', 0xB021: 'ROT_TRACK',
    0xB022: 'SCL_TRACK', 0xB023: 'FOV_TRACK', 0xB024: 'ROLL_TRACK', 0xB025: 'COL_TRACK', 0xB026: 'MORPH_TRACK',
    0xB027: 'HOT_TRACK', 0xB028: 'FALL_TRACK', 0xB029: 'HIDE_TRACK',
}
CONTAINERS = {0x4D4D, 0x3D3D, 0x4100, 0xAFFF, 0xA200, 0xA204, 0xA210, 0xA220, 0xA230, 0xA33C, 0xA33A, 0xB000,
              0xB001, 0xB002, 0xB003, 0xB004, 0xB005, 0xB006, 0xB007, 0xA010, 0xA020, 0xA030, 0xA040, 0xA041,
              0xA050, 0xA052, 0xA053, 0xA084, 0x2100, 0x1200, 0x2200, 0x2300, 0x2210}


def cstr(d, o):
    e = d.index(b'\0', o)
    return d[o:e].decode('latin1'), e + 1


def track(d, o, kind, keys):
    flags, u1, u2, nkeys = struct.unpack_from('<HIII', d, o)
    o += 14
    out = []
    for _ in range(nkeys):
        frame, spl = struct.unpack_from('<IH', d, o)
        o += 6
        sp = {}
        for bit, nm in ((1, 'ten'), (2, 'con'), (4, 'bia'), (8, 'eto'), (16, 'efr')):
            if spl & bit:
                sp[nm] = struct.unpack_from('<f', d, o)[0]
                o += 4
        if kind == 'pos' or kind == 'scl':
            v = struct.unpack_from('<3f', d, o); o += 12
        elif kind == 'rot':
            v = struct.unpack_from('<4f', d, o); o += 16
        elif kind in ('fov', 'roll', 'hot', 'fall'):
            v = struct.unpack_from('<f', d, o); o += 4
        elif kind == 'col':
            v = struct.unpack_from('<3f', d, o); o += 12
        elif kind == 'morph':
            v, o = cstr(d, o)
        elif kind == 'hide':
            v = ()
        out.append((frame, sp, v))
    s = f'flags {flags:#x} keys {nkeys}'
    if keys:
        s += ''.join(f'\n      f{fr} {sp} {tuple(round(x, 4) for x in v) if isinstance(v, tuple) else v}' for fr, sp, v in out)
    else:
        s += f' frames {[k[0] for k in out][:12]}'
    return s


def walk(d, o, end, depth, keys, ctx):
    while o + 6 <= end:
        cid, ln = struct.unpack_from('<HI', d, o)
        if ln < 6 or o + ln > end:
            print('  ' * depth + f'bad chunk {cid:#06x} len {ln}')
            return
        name = NAMES.get(cid, f'{cid:#06x}')
        body = o + 6
        info = ''
        sub = body
        if cid == 0x4000:
            nm, sub = cstr(d, body)
            info = repr(nm)
            print('  ' * depth + f'{name} {info}')
            walk(d, sub, o + ln, depth + 1, keys, ctx)
            o += ln
            continue
        if cid == 0x4110:
            n = struct.unpack_from('<H', d, body)[0]
            vs = [struct.unpack_from('<3f', d, body + 2 + 12 * i) for i in range(n)]
            mn = [min(v[i] for v in vs) for i in range(3)] if vs else []
            mx = [max(v[i] for v in vs) for i in range(3)] if vs else []
            info = f'{n} vertices, box {[round(x, 1) for x in mn]} .. {[round(x, 1) for x in mx]}'
        elif cid == 0x4120:
            n = struct.unpack_from('<H', d, body)[0]
            fl = [struct.unpack_from('<4H', d, body + 2 + 8 * i)[3] for i in range(n)]
            info = f'{n} faces, flag values {sorted(set(fl))}'
            print('  ' * depth + f'{name} {info}')
            walk(d, body + 2 + 8 * n, o + ln, depth + 1, keys, ctx)
            o += ln
            continue
        elif cid == 0x4130:
            nm, p = cstr(d, body)
            n = struct.unpack_from('<H', d, p)[0]
            info = f'{nm!r}: {n} faces'
        elif cid == 0x4140:
            n = struct.unpack_from('<H', d, body)[0]
            uv = [struct.unpack_from('<2f', d, body + 2 + 8 * i) for i in range(n)]
            if uv:
                info = f'{n} uv, u {min(a for a, b in uv):.3f}..{max(a for a, b in uv):.3f} v {min(b for a, b in uv):.3f}..{max(b for a, b in uv):.3f}'
        elif cid == 0x4160:
            m = struct.unpack_from('<12f', d, body)
            info = str([round(x, 3) for x in m])
        elif cid == 0x4600:
            info = str([round(x, 2) for x in struct.unpack_from('<3f', d, body)])
            print('  ' * depth + f'{name} {info}')
            walk(d, body + 12, o + ln, depth + 1, keys, ctx)
            o += ln
            continue
        elif cid == 0x4610:
            info = str([round(x, 2) for x in struct.unpack_from('<5f', d, body)])
        elif cid == 0x4700:
            info = 'pos/target/roll/lens ' + str([round(x, 2) for x in struct.unpack_from('<8f', d, body)])
            print('  ' * depth + f'{name} {info}')
            walk(d, body + 32, o + ln, depth + 1, keys, ctx)
            o += ln
            continue
        elif cid in (0xA000, 0xA300):
            info = repr(cstr(d, body)[0])
        elif cid in (0x0010, 0x0013):
            info = str([round(x, 3) for x in struct.unpack_from('<3f', d, body)])
        elif cid in (0x0011, 0x0012):
            info = str(list(d[body:body + 3]))
        elif cid == 0x0030:
            info = str(struct.unpack_from('<h', d, body)[0])
        elif cid in (0x0031, 0x0100, 0xA087):
            info = str(struct.unpack_from('<f', d, body)[0])
        elif cid in (0xA100, 0xA351):
            info = str(struct.unpack_from('<H', d, body)[0])
        elif cid in (0xA354, 0xA356, 0xA358, 0xA35A, 0xA35C, 0xA353):
            info = str(struct.unpack_from('<f', d, body)[0])
        elif cid == 0xB00A:
            rev = struct.unpack_from('<H', d, body)[0]
            nm, p = cstr(d, body + 2)
            info = f'rev {rev} {nm!r} length {struct.unpack_from("<I", d, p)[0]}'
        elif cid == 0xB008:
            info = str(struct.unpack_from('<2I', d, body))
        elif cid == 0xB009:
            info = str(struct.unpack_from('<I', d, body))
        elif cid == 0xB030:
            info = str(struct.unpack_from('<H', d, body)[0])
        elif cid == 0xB010:
            nm, p = cstr(d, body)
            f1, f2, par = struct.unpack_from('<HHh', d, p)
            info = f'{nm!r} flags {f1:#x} {f2:#x} parent {par}'
        elif cid == 0xB011:
            info = repr(cstr(d, body)[0])
        elif cid == 0xB013:
            info = str([round(x, 3) for x in struct.unpack_from('<3f', d, body)])
        elif cid == 0xB014:
            info = str([round(x, 2) for x in struct.unpack_from('<6f', d, body)])
        elif cid in (0xB020, 0xB021, 0xB022, 0xB023, 0xB024, 0xB025, 0xB026, 0xB027, 0xB028, 0xB029):
            kind = {0xB020: 'pos', 0xB021: 'rot', 0xB022: 'scl', 0xB023: 'fov', 0xB024: 'roll', 0xB025: 'col',
                    0xB026: 'morph', 0xB027: 'hot', 0xB028: 'fall', 0xB029: 'hide'}[cid]
            info = track(d, body, kind, keys)
        elif cid == 0x2200:
            info = str([round(x, 3) for x in struct.unpack_from('<4f', d, body)])
            print('  ' * depth + f'{name} {info}')
            walk(d, body + 16, o + ln, depth + 1, keys, ctx)
            o += ln
            continue
        elif cid == 0x2300:
            info = str([round(x, 3) for x in struct.unpack_from('<4f', d, body)])
            print('  ' * depth + f'{name} {info}')
            o += ln
            continue
        elif cid == 0x1100:
            info = repr(cstr(d, body)[0])
        print('  ' * depth + f'{name} {info}  [{ln}]')
        if cid in CONTAINERS:
            walk(d, sub, o + ln, depth + 1, keys, ctx)
        o += ln


def main():
    d = files.read(sys.argv[1])
    keys = '--keys' in sys.argv
    walk(d, 0, len(d), 0, keys, {})


if __name__ == '__main__':
    main()
