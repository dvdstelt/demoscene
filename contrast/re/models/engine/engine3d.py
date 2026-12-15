"""Python model of Contrast's 3D engine (notes-engine.md), integer-exact.

Mirrors the original routine by routine, with 32-bit wrap-around where the original's 32-bit arithmetic can wrap:
  load3dm        0x133b0 (+ 0x15580 bounding sphere, 0x15760 face normals, 0x15a10 vertex normals, 0x10e40 colour)
  camera         0x147d0 (+ 0x14d24 / 0x14c7c, the 512/596 y scale)
  animate        0x14aa0 (quaternion + position keys -> local matrix)
  hierarchy      0x154d0 / 0x15520
  transform      0x14de0 (+ 0x15690 sphere cull, environment mapping, shading)
  face_list      0x13c40, sort 0x13210 / 0x132dc
  draw           0x14164 -> rasterizers 0x1716f (texture), 0x17855 (texture through the 64 x 256 table), 0x180d0 (flat)
  distort        0x100b5 (the screen distortion of parts 3 and 5)

render_frame(scene, frame, light, sort_mode, buf) draws one frame the way parts 3, 5, 8 and 9 do (they call the
engine in this order every frame). buf is a bytearray(64000) (the back buffer, row-major 320 x 200).
"""
import math
import os
import struct

HERE = os.path.dirname(os.path.abspath(__file__))
RE = os.path.dirname(os.path.dirname(HERE))
FILES = os.path.join(RE, 'unpacked', 'files')


def s32(v):
    v &= 0xffffffff
    return v - 0x100000000 if v & 0x80000000 else v


def s16(v):
    v &= 0xffff
    return v - 0x10000 if v & 0x8000 else v


def idiv(a, b):
    """x86 idiv: quotient truncated toward zero."""
    q = abs(a) // abs(b)
    return q if (a >= 0) == (b > 0) else -q


def isqrt_trunc(n):
    """fild int32, fsqrt, truncate (0x1f3d0 + fistp)."""
    n = s32(n)
    if n < 0:
        return -0x80000000          # NaN -> integer indefinite
    return math.isqrt(n)


# ---------------------------------------------------------------------------------------------------------------
# pictures

def load_gif(name):
    """(indices bytes, 8-bit palette list of 768) of a GIF from CONTRAST.BIN (PIL decodes the same indices)."""
    from PIL import Image
    im = Image.open(os.path.join(FILES, name.lower()))
    return im.tobytes(), im.getpalette()[:768], im.size


def nearest_colour(pal, rgb):
    """0x10e40: nearest palette entry 1..255 to 0xRRGGBB (squared distance, first minimum, stops at an exact match)."""
    r, g, b = (rgb >> 16) & 255, (rgb >> 8) & 255, rgb & 255
    best, bi = 0x2fffd, 0
    for i in range(1, 256):
        d = (r - pal[3 * i]) ** 2 + (g - pal[3 * i + 1]) ** 2 + (b - pal[3 * i + 2]) ** 2
        if d < best:
            best, bi = d, i
            if d == 0:
                break
    return bi


# ---------------------------------------------------------------------------------------------------------------
# the .3dm file (0x133b0)

class Obj:
    pass


def load3dm(data, pal, load_textures=True):
    """Returns a scene dict: cam (keys), objs (list in file order), mats, root."""
    if data[:4] != b'3DM!':
        raise ValueError('not a 3DM file')
    h16 = lambda o: struct.unpack_from('<h', data, o)[0]
    u32 = lambda o: struct.unpack_from('<I', data, o)[0]
    sc = {}
    # header +8: light position x, y, z (memory order) for 0x15bc0
    sc['light0'] = (h16(8), h16(10), h16(12))
    # camera: +4 offset of int16 n, n x {pos x, z, y; target x, z, y; roll}
    co = u32(4)
    n = h16(co)
    keys = []
    for i in range(n):
        w = struct.unpack_from('<7h', data, co + 2 + 14 * i)
        keys.append(((w[0], w[2], w[1]), (w[3], w[5], w[4]), w[6]))
    sc['cam'] = keys
    nobj = h16(14)
    offs = [u32(16 + 4 * i) for i in range(nobj)]
    nmat = h16(16 + 4 * nobj)
    mats = []
    for i in range(nmat):
        mo = u32(18 + 4 * nobj + 4 * i)
        m = Obj()
        m.name = data[mo:mo + 16].split(b'\0')[0].decode('latin1')
        m.texname = data[mo + 16:mo + 32].split(b'\0')[0].decode('latin1')
        m.type = data[mo + 32]
        m.rgb = (data[mo + 33] << 16) | (data[mo + 34] << 8) | data[mo + 35]
        m.colour = nearest_colour(pal, m.rgb)
        m.tex = None
        if data[mo + 16] and load_textures:
            m.tex = load_gif(m.texname)[0]
        mats.append(m)
    sc['mats'] = mats
    objs = []
    for k, o in enumerate(offs):
        ob = Obj()
        ob.index = k
        vo, fo, po, ro, uo = (o + u32(o + 4 * j) for j in range(5))
        ob.id, ob.parent_id = h16(o + 20), h16(o + 22)
        nv = h16(vo)
        ob.v = []                    # [x, y, z] object space (file order x, z, y)
        for i in range(nv):
            a, b, c = struct.unpack_from('<3h', data, vo + 2 + 6 * i)
            ob.v.append((a, c, b))
        nf = h16(fo)
        ob.f = []                    # (a, b, c, material word)
        for i in range(nf):
            ob.f.append(struct.unpack_from('<4h', data, fo + 2 + 8 * i))
        nuv = h16(uo)
        ob.uv = [(0, 0)] * nv
        for i in range(nuv):
            ob.uv[i] = struct.unpack_from('<2h', data, uo + 2 + 4 * i)
        ob.uv = list(ob.uv)
        npk = h16(po)
        ob.pos = []
        for i in range(npk):
            a, b, c = struct.unpack_from('<3h', data, po + 2 + 6 * i)
            ob.pos.append((a, c, b))
        nrk = h16(ro)
        ob.rot = []
        for i in range(nrk):
            ob.rot.append(tuple(x << 6 for x in struct.unpack_from('<4h', data, ro + 2 + 8 * i)))
        bounding_sphere(ob)
        normals(ob)
        objs.append(ob)
    # hierarchy: parent id -1 -> the first is the root, the others its siblings
    root = None
    for ob in objs:
        ob.parent = None
        ob.child = None
        ob.sibling = None
    for ob in objs:
        if ob.parent_id == -1:
            if root is None:
                root = ob
        else:
            for p in objs:
                if p.id == ob.parent_id:
                    ob.parent = p
                    break
            else:
                raise ValueError('parent not found')
    for ob in objs:
        if ob.parent_id != -1:
            link_child(ob, ob.parent)
        elif ob is not root:
            link_sibling(ob, root)
    sc['objs'] = objs
    sc['root'] = root
    return sc


def link_sibling(ob, root):
    """0x15470: append to the end of root's sibling chain."""
    p = root
    while p.sibling is not None:
        p = p.sibling
    p.sibling = ob


def link_child(ob, parent):
    """0x15490."""
    if parent.child is None:
        parent.child = ob
        return
    p = parent.child
    while p.sibling is not None:
        p = p.sibling
    p.sibling = ob


def bounding_sphere(ob):
    """0x15580: centre = mean of the vertices (truncated), radius = trunc(sqrt(max d^2) + 1)."""
    n = len(ob.v)
    sx = sum(v[0] for v in ob.v)
    sy = sum(v[1] for v in ob.v)
    sz = sum(v[2] for v in ob.v)
    cx, cy, cz = idiv(sx, n), idiv(sy, n), idiv(sz, n)
    m = 0
    for x, y, z in ob.v:
        d = s32((x - cx) ** 2 + (y - cy) ** 2 + (z - cz) ** 2)
        if d > m:
            m = d
    ob.radius = s16(int(math.sqrt(m) + 1.0))
    ob.centre = (cx, cy, cz)


def normals(ob):
    """0x15760 face normals (length 256) and 0x15a10 vertex normals (sum of the face normals, length 256)."""
    vn = [[0, 0, 0] for _ in ob.v]
    ob.fn = []
    for (a, b, c, m) in ob.f:
        A, B, C = ob.v[a], ob.v[b], ob.v[c]
        # 16-bit differences
        e1 = [s16(B[i] - A[i]) for i in range(3)]
        f = [s16(B[i] - C[i]) for i in range(3)]
        nx = e1[1] * f[2] - f[1] * e1[2]
        ny = e1[2] * f[0] - e1[0] * f[2]
        nz = e1[0] * f[1] - f[0] * e1[1]
        nx, ny, nz = s32(nx), s32(ny), s32(nz)
        while abs(nx) > 0x4000 or abs(ny) > 0x4000 or abs(nz) > 0x4000:
            nx, ny, nz = idiv(nx, 2), idiv(ny, 2), idiv(nz, 2)
        ln = isqrt_trunc(nx * nx + ny * ny + nz * nz)
        nx, ny, nz = s32(nx << 8), s32(ny << 8), s32(nz << 8)
        if ln:
            nx, ny, nz = idiv(nx, ln), idiv(ny, ln), idiv(nz, ln)
        ob.fn.append((nx, ny, nz))
        for i in (a, b, c):
            vn[i][0] += nx
            vn[i][1] += ny
            vn[i][2] += nz
    import numpy as np
    ob.vn = []
    for nx, ny, nz in vn:
        # float32 sum of squares, sqrt in double, stored as float32; n<<8 * (1/len) truncated
        acc = np.float32(nx * nx)
        acc = np.float32(float(ny * ny) + float(acc))
        ln = np.float32(math.sqrt(float(nz * nz) + float(acc)))
        nx, ny, nz = s32(nx << 8), s32(ny << 8), s32(nz << 8)
        if float(ln) != 0.0:
            r = 1.0 / float(ln)
            nx, ny, nz = int(nx * r), int(ny * r), int(nz * r)
        ob.vn.append((nx, ny, nz))


# ---------------------------------------------------------------------------------------------------------------
# matrices: 4 x 4 int lists, row-major, rotation 1.15, translation in units

def mat_mul(A, B):
    """0x14c7c: C = A * B for rows 0..2 (the bottom row is left undefined; C[15] = 1)."""
    C = [0] * 16
    for r in range(3):
        for c in range(4):
            C[4 * r + c] = s32(A[4 * r] * B[c] + A[4 * r + 1] * B[4 + c] + A[4 * r + 2] * B[8 + c]) >> 15
        C[4 * r + 3] = s32(C[4 * r + 3] + A[4 * r + 3])
    C[15] = 1
    return C


COS = [int(math.cos(i * 2 * math.pi / 4096) * 32768) for i in range(4096)]   # check against the image's table
SIN = [int(math.sin(i * 2 * math.pi / 4096) * 32768) for i in range(4096)]


def set_trig(cos_table, sin_table):
    """Use the tables of the running program (0x3ae0c = cos, 0x40e0c = sin)."""
    COS[:] = cos_table
    SIN[:] = sin_table


def camera(sc, frame):
    """0x147d0: the camera matrix for an animation frame; returns (matrix, pos, tgt)."""
    keys = sc['cam']
    if frame >= len(keys):
        frame = len(keys) - 1
    pos, tgt, roll = keys[frame]
    roll &= 0xfff
    cs, sn = COS[roll], SIN[roll]
    dx, dy, dz = tgt[0] - pos[0], tgt[1] - pos[1], tgt[2] - pos[2]
    ln = isqrt_trunc(dz * dz + dx * dx + dy * dy)
    fx = idiv(s32(dx << 15), ln)
    fy = idiv(s32(dy << 15), ln)
    fz = idiv(s32(dz << 15), ln)
    h = isqrt_trunc(fz * fz + fx * fx)
    ax = idiv(s32(-fx << 15), h)
    az = idiv(s32(fz << 15), h)
    t1 = s32(fy * ax) >> 15
    t2 = s32(az * fy) >> 15
    m = [0] * 16
    m[0] = s32(az * cs - t1 * sn) >> 15
    m[1] = s32(-h * sn) >> 15
    m[2] = s32(ax * cs + sn * t2) >> 15
    m[4] = s32(t1 * cs + sn * az) >> 15
    m[5] = s32(h * cs) >> 15
    m[6] = s32(sn * ax - cs * t2) >> 15
    m[8] = s32(-ax * h) >> 15
    m[9] = fy
    m[10] = s32(az * h) >> 15
    m[15] = 0x8000
    T = [0x8000, 0, 0, -pos[0], 0, 0x8000, 0, -pos[1], 0, 0, 0x8000, -pos[2], 0, 0, 0, 0x8000]
    m = mat_mul(m, T)
    for i in range(4, 8):
        m[i] = idiv(s32(m[i] << 9), 0x254)
    return m, pos, tgt


def animate(ob, frame):
    """0x14aa0: local matrix from the rotation key (quaternion w, x, z, y in 1.15) and the position key."""
    pf = min(frame, len(ob.pos) - 1)
    rf = min(frame, len(ob.rot) - 1)
    a, b, c, d = ob.rot[rf]
    bc = s32(b * c) >> 15
    db = s32(d * b) >> 15
    ba = s32(b * a) >> 15
    cc = s32(c * c) >> 15
    dd = s32(d * d) >> 15
    da = s32(d * a) >> 15
    dc = s32(d * c) >> 15
    ca = s32(c * a) >> 15
    bb = s32(b * b) >> 15
    M = [0] * 16
    M[0] = 0x8000 - 2 * (cc + dd)
    M[1] = 2 * (db - ca)
    M[2] = 2 * (bc + da)
    M[4] = 2 * (db + ca)
    M[5] = 0x8000 - 2 * (bb + cc)
    M[6] = 2 * (dc - ba)
    M[8] = 2 * (bc - da)
    M[9] = 2 * (dc + ba)
    M[10] = 0x8000 - 2 * (dd + bb)
    M[3], M[7], M[11] = ob.pos[pf]
    M[15] = 0x8000
    ob.local = M


def hierarchy(sc, cam):
    """0x154d0 / 0x15520: world = parent world * local, cam = camera * world."""
    I = [0x8000, 0, 0, 0, 0, 0x8000, 0, 0, 0, 0, 0x8000, 0, 0, 0, 0, 0x8000]

    def walk(ob, P):
        while ob is not None:
            W = mat_mul(P, ob.local)
            ob.world = W
            ob.cam = mat_mul(cam, W)
            if ob.child is not None:
                walk(ob.child, W)
            ob = ob.sibling
    walk(sc['root'], I)


def apply3(M, p, shift=15):
    return [s32(s32(M[4 * r] * p[0] + M[4 * r + 1] * p[1] + M[4 * r + 2] * p[2]) >> shift) + M[4 * r + 3]
            for r in range(3)]


def sphere_culled(ob, zoff=0):
    """0x15690: 1 if the bounding sphere is off screen or smaller than 5 pixels beyond z 2048."""
    cx, cy, cz = ob.cc
    cz += zoff
    if cz < 16:
        cz = 16
    rs = idiv(s32(ob.radius << 8), cz)
    if rs < 5 and cz > 0x800:
        return 1
    sx = idiv(s32(cx << 8), cz)
    if sx - rs > 160 or sx + rs < -160:
        return 1
    sy = idiv(s32(cy << 8), cz)
    if sy - rs > 100 or sy + rs < -100:
        return 1
    return 0


def transform(sc, ob, light, zoff=0):
    """0x14de0: project the vertices, environment mapping and shading of one object."""
    M, C = ob.world, ob.cam
    wc = apply3(M, ob.centre)
    D = [wc[0] - light[0], wc[1] - light[1], wc[2] - light[2]]
    ln = isqrt_trunc(D[0] * D[0] + D[1] * D[1] + D[2] * D[2])
    D = [s32(x << 8) for x in D]
    if ln:
        D = [idiv(x, ln) for x in D]
    else:
        D = [0xffff, 0, 0]
    ob.cc = apply3(C, ob.centre)
    if sphere_culled(ob, zoff):
        ob.visible = 0
        return
    ob.visible = 1
    L = [(-s32(M[i] * D[0] + M[4 + i] * D[1] + M[8 + i] * D[2])) >> 15 for i in range(3)]
    sx, sy, sz = [], [], []
    for (x, y, z) in ob.v:
        X = s32(s32(C[0] * x + C[1] * y + C[2] * z) >> 7) + s32(C[3] << 8)
        Y = s32(s32(C[4] * x + C[5] * y + C[6] * z) >> 7) + s32(C[7] << 8)
        Z = (s32(C[8] * x + C[9] * y + C[10] * z) >> 15) + C[11] + zoff
        zc = Z if Z >= 0x40 else 0x40
        sx.append(idiv(X, zc) + 160)
        sy.append(idiv(Y, -zc) + 100)
        sz.append(Z)
    ob.sx, ob.sy, ob.sz = sx, sy, sz
    f0 = ob.f[0][3]
    if f0 & 0x4000:
        return
    mat = sc['mats'][f0]
    if mat.type & 0x80:
        for i, (nx, ny, nz) in enumerate(ob.vn):
            u = (s32(C[0] * nx + C[1] * ny + C[2] * nz) >> 16) + 0x7f
            v = (s32(C[4] * nx + C[5] * ny + C[6] * nz) >> 16) + 0x7f
            ob.uv[i] = (s16(u), s16(v))
    if mat.type & 3 == 2:
        ob.shade = []
        for (nx, ny, nz) in ob.vn:
            s = s32(nx * L[0] + ny * L[1] + nz * L[2]) >> 11
            ob.shade.append(max(-31, min(31, s)))


def face_list(ob, mode, out):
    """0x13c40: visible faces with their sort key (16 bits)."""
    if not ob.visible:
        return
    sx, sy, sz = ob.sx, ob.sy, ob.sz
    for fi, (a, b, c, m) in enumerate(ob.f):
        xa, xb, xc = sx[a], sx[b], sx[c]
        ya, yb, yc = sy[a], sy[b], sy[c]
        if min(xa, xb, xc) >= 0x13f or max(xa, xb, xc) <= 0 or min(ya, yb, yc) >= 0xc7 or max(ya, yb, yc) <= 0:
            continue
        if s32((xb - xa) * (yc - ya) - (xc - xa) * (yb - ya)) >= 0:
            continue
        za, zb, zc = sz[a], sz[b], sz[c]
        if za <= 0 and zb <= 0 and zc <= 0:
            continue
        if mode == 1:
            k = -min(za, zb, zc)
        elif mode == 2:
            k = -max(za, zb, zc)
        else:
            k = -(za + zb + zc)
        out.append((k & 0xffff, ob, fi))


def sort_faces(lst):
    """0x13210 + 0x132dc: ascending 16-bit key, stable (two-pass radix sort)."""
    return sorted(lst, key=lambda e: e[0])


def draw(sc, lst, buf, cpl):
    """0x14164."""
    for key, ob, fi in lst:
        a, b, c, m = ob.f[fi]
        mat = sc['mats'][m]
        X = (ob.sx[a], ob.sx[b], ob.sx[c])
        Y = (ob.sy[a], ob.sy[b], ob.sy[c])
        if mat.tex is not None:
            U = (ob.uv[a][0], ob.uv[b][0], ob.uv[c][0])
            V = (ob.uv[a][1], ob.uv[b][1], ob.uv[c][1])
            if mat.type & 3 == 2:
                S = (ob.shade[a] + 0x20, ob.shade[b] + 0x20, ob.shade[c] + 0x20)
                tri_tex(buf, mat.tex, X, Y, U, V, S, cpl)
            else:
                tri_tex(buf, mat.tex, X, Y, U, V)
        else:
            tri_flat(buf, X, Y, mat.colour)


# ---------------------------------------------------------------------------------------------------------------
# rasterizers

def _rotate_top(Y, *arrs):
    k = 0
    m = Y[0]
    if Y[0] > Y[1]:
        k = 1
        m = Y[1]
    if m > Y[2]:
        k = 2
    out = []
    for a in (Y,) + arrs:
        a = list(a)
        for _ in range(k):
            a = a[1:] + a[:1]
        out.append(a)
    return out


def tri_flat(buf, X, Y, colour):
    """0x180d0."""
    Y, X = _rotate_top(Y, X)
    x0, x1, x2 = X
    y0, y1, y2 = Y
    dx01, dx12, dx02 = s32((x1 - x0) << 16), s32((x2 - x1) << 16), s32((x2 - x0) << 16)
    h01 = y1 - y0
    if h01:
        dx01 = idiv(dx01, h01)
    n1 = h01
    h12 = y2 - y1
    if h12:
        dx12 = idiv(dx12, h12)
    n2 = h12
    h02 = y2 - y0
    if h02:
        dx02 = idiv(dx02, h02)
    rdx2 = dx02
    if n2 < 0:
        n2 = -n2
        n1 -= n2
        rdx2 = dx12
        dx12 = dx01
    total = n1 + n2
    ex = total + y0 - 200
    if ex > 0:
        n2 -= ex
        total -= ex
        if n2 < 0:
            n1 = total
            n2 = 0
    L = s32((x0 << 16) + 0x8000)
    R = s32(L + 0x10000)
    if n1 == 0:
        if y0 == y1:
            L = s32(L + dx01)
        else:
            R = s32(R + dx02)
    A = s32(dx02 * n1 + R)
    B = s32(dx01 * n1 + L)
    yy = y0
    if yy < 0:
        c = -yy
        yy = 0
        total -= c
        if c <= n1:
            R = s32(R + dx02 * c)
            L = s32(L + dx01 * c)
            n1 -= c
        else:
            R, L = A, B
            c -= n1
            n1 = 0
            n2 = total
            R = s32(R + rdx2 * c)
            L = s32(L + dx12 * c)
    recs = []
    for _ in range(max(n1, 0)):
        recs.append((R, L))
        R = s32(R + dx02)
        L = s32(L + dx01)
    for _ in range(max(n2, 0)):
        recs.append((R, L))
        R = s32(R + rdx2)
        L = s32(L + dx12)
    row = yy * 320
    for i in range(total if total > 0 else 0):
        R, L = recs[i]
        ri, li = R >> 16, L >> 16
        if ri > 0 and li < 320:
            if ri > 319:
                ri = 319
            if li < 0:
                li = 0
            n = ri - li
            if n > 0:
                buf[row + li:row + li + n] = bytes([colour]) * n
        row += 320


def tri_tex(buf, tex, X, Y, U, V, S=None, cpl=None):
    """0x1716f (S None) and 0x17855 (S: shade 0..63 per vertex, through cpl[shade][texel])."""
    sh = S is not None
    if not sh:
        S = (0, 0, 0)
    Y, X, U, V, S = _rotate_top(Y, X, U, V, S)
    x0, x1, x2 = X
    y0, y1, y2 = Y

    def d(a, sft):
        return [s32((a[1] - a[0]) << sft), s32((a[2] - a[1]) << sft), s32((a[2] - a[0]) << sft)]
    dx, du, dv, ds = d(X, 16), d(U, 16), d(V, 16), d(S, 8)
    gs = (dx, du, dv, ds) if sh else (dx, du, dv)
    h01 = y1 - y0
    if h01:
        for g in gs:
            g[0] = idiv(g[0], h01)
    n1 = h01
    h12 = y2 - y1
    if h12:
        for g in gs:
            g[1] = idiv(g[1], h12)
    n2 = h12
    h02 = y2 - y0
    if h02:
        for g in gs:
            g[2] = idiv(g[2], h02)
    r2 = [dx[2], du[2], dv[2], ds[2]]           # right edge slope of the second part
    if n2 < 0:
        n2 = -n2
        n1 -= n2
        for k, g in enumerate((dx, du, dv, ds)):
            r2[k] = g[1]
            g[1] = g[0]
    total = n1 + n2
    ex = total + y0 - 200
    if ex > 0:
        n2 -= ex
        total -= ex
        if n2 < 0:
            n1 = total
            n2 = 0
    L = s32((x0 << 16) + 0x8000)
    R = s32(L + 0x10000)
    Ul = Ur = s32((U[0] << 16) + 0x8000)
    Vl = Vr = s32((V[0] << 16) + 0x8000)
    Sl = Sr = s32((S[0] << 8) + 0x80)
    if n1 == 0:
        if y0 == y1:
            L, Ul, Vl, Sl = s32(L + dx[0]), s32(Ul + du[0]), s32(Vl + dv[0]), s32(Sl + ds[0])
        else:
            R, Ur, Vr, Sr = s32(R + dx[2]), s32(Ur + du[2]), s32(Vr + dv[2]), s32(Sr + ds[2])
    h = n1
    A = s32(dx[2] * h + R)
    B = s32(dx[0] * h + L)
    w = s32(B - A) >> 16
    Ulm, Urm = s32(du[0] * h + Ul), s32(du[2] * h + Ur)
    dudx = idiv(s32(Ulm - Urm), w)
    Vlm, Vrm = s32(dv[0] * h + Vl), s32(dv[2] * h + Vr)
    dvdx = idiv(s32(Vlm - Vrm), w)
    if sh:
        Slm, Srm = s32(ds[0] * h + Sl), s32(ds[2] * h + Sr)
        dsdx = idiv(s32(Slm - Srm), w)
    yy = y0
    if yy < 0:
        c = -yy
        yy = 0
        total -= c
        if c <= n1:
            R = s32(R + dx[2] * c)
            L = s32(L + dx[0] * c)
            Ul = s32(Ul + du[0] * c)
            Vl = s32(Vl + dv[0] * c)
            if sh:
                Sl = s32(Sl + ds[0] * c)
            n1 -= c
        else:
            R, L, Ul, Vl = A, B, Ulm, Vlm
            if sh:
                Sl = Slm
            c -= n1
            n1 = 0
            n2 = total
            R = s32(R + r2[0] * c)
            L = s32(L + dx[1] * c)
            Ul = s32(Ul + du[1] * c)
            Vl = s32(Vl + dv[1] * c)
            if sh:
                Sl = s32(Sl + ds[1] * c)
    recs = []
    for _ in range(max(n1, 0)):
        recs.append((R, L, Ul, Vl, Sl))
        R, L, Ul, Vl, Sl = s32(R + dx[2]), s32(L + dx[0]), s32(Ul + du[0]), s32(Vl + dv[0]), s32(Sl + ds[0])
    for _ in range(max(n2, 0)):
        recs.append((R, L, Ul, Vl, Sl))
        R, L, Ul, Vl, Sl = s32(R + r2[0]), s32(L + dx[1]), s32(Ul + du[1]), s32(Vl + dv[1]), s32(Sl + ds[1])
    imm_u = ((dudx << 16) | 0xffff) & 0xffffffff
    ui = (dudx >> 16) & 0xff
    if sh:
        imm_v = ((dvdx << 16) & 0xffff0000) | (dsdx & 0xffff)
    else:
        imm_v = (dvdx << 16) & 0xffff0000
    vi = (dvdx >> 16) & 0xff
    row = yy * 320
    for i in range(total if total > 0 else 0):
        R, L, u, v, s = recs[i]
        ri, li = R >> 16, L >> 16
        if ri > 0 and li < 320:
            if ri > 319:
                ri = 319
            if li < 0:
                u = s32(u + (-li) * dudx)
                v = s32(v + (-li) * dvdx)
                if sh:
                    s = s32(s + (-li) * dsdx)
                li = 0
            n = ri - li
            if n > 0:
                u &= 0xffffffff
                v &= 0xffffffff
                ecx = ((u << 16) | (u >> 16)) & 0xffffffff        # rol 16
                edx = ((v << 16) | (v >> 16)) & 0xffffffff
                al = ecx & 0xff
                ah = edx & 0xff
                ecx = (ecx & 0xffff0000) | ((n - 1) & 0xffff)
                edx = (edx & 0xffff0000) | ((s & 0xffff) if sh else 0)
                p = row + li
                while True:
                    t = tex[(ah << 8) | al]
                    if sh:
                        t = cpl[((edx >> 8) & 0xff) * 256 + t]
                    ecx += imm_u
                    cf = ecx >> 32
                    ecx &= 0xffffffff
                    al = (al + ui + cf) & 0xff
                    buf[p] = t
                    edx += imm_v
                    cf = edx >> 32
                    edx &= 0xffffffff
                    ah = (ah + vi + cf) & 0xff
                    p += 1
                    if ecx & 0x8000:
                        break
        row += 320


# ---------------------------------------------------------------------------------------------------------------

def render_frame(sc, frame, buf, cpl, sort_mode, light=None):
    """One frame as parts 3, 5, 8 and 9 call the engine: camera, light = camera position + target, objects, render."""
    cam, pos, tgt = camera(sc, frame)
    if light is None:
        light = (pos[0] + tgt[0], pos[1] + tgt[1], pos[2] + tgt[2])
    for ob in sc['objs']:
        animate(ob, frame)
    hierarchy(sc, cam)
    lst = []
    for ob in sc['objs']:
        transform(sc, ob, light)
        face_list(ob, sort_mode, lst)
    lst = sort_faces(lst)
    draw(sc, lst, buf, cpl)
    return lst


def distort(src, dst, p0, p1, amp, A, B, S):
    """0x100b5: 2 x 2 blocks of src moved by a sine displacement into dst. A = 200 bytes, B = 320 bytes, S = 1024
    int16 (the tables the parts build); p0, p1 phases (bytes), amp the amplitude."""
    for r in range(100):
        a = (A[2 * r] * amp) & 0xffff
        a = a - 0x10000 if a & 0x8000 else a
        sv = S[(p1 + 2 * r) & 0xff] * amp & 0xffff
        sv = sv - 0x10000 if sv & 0x8000 else sv
        for c in range(160):
            dy = (S[p0 + c] * a) >> 16
            dxx = (B[2 * c] * sv) >> 16
            off = s16(dy * 320 + dxx)
            o = 640 * r + 2 * c
            dst[o:o + 2] = src[o + off:o + off + 2]
            dst[o + 320:o + 322] = src[o + off + 320:o + off + 322]
