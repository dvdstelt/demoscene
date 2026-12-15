# Contrast: the 3D engine

The textured 3D scenes of parts 3, 5, 8 and 9 and the wireframe of part 7 all run through one engine: code 0x13210..0x15bd0 (loader, keyframes, matrices, transform, face list, sort, draw dispatch) and the three triangle rasterizers 0x1716f..0x184a0, plus the nearest-colour search 0x10e40 the loader uses and the screen distortion 0x100b5 that parts 3 and 5 run on the finished picture. `notes-scenes.md` describes how each part calls the engine, its timing and its palettes; this file describes the engine by its entry points, the `.3dm` format, every formula with its constants, and how each pixel gets its palette index.

Models (`models/engine/`, README there): `engine3d.py` is an integer-exact Python port of the whole engine; it reproduces the original's pictures pixel for pixel (section 12 lists the checks: dumps of the original's buffer, the original engine code run in unicorn for any frame, and the reference capture `full.frames` for parts 3, 5, 8 and 9, including part 5's distortion).

## 0. Summary for the remake

- **Data**: everything is in the `.3dm` files (`scenebis.3dm` part 3, `cirk4.3dm` part 5, `line3.3dm` part 7, `poto4.3dm` part 8, `meduse2.3dm` part 9; section 2), the textures (256 x 256 GIFs named by the materials), the part's palette GIF and its `.cpl`. Read them from `CONTRAST.BIN` by name.
- **Animation**: one key per animation frame for the camera (position, target, roll) and per object (position, quaternion), clamped to the last key; the parts pass the frame number F, which advances with the refresh counter (70.086 Hz, `notes-scenes.md` section 4). Interpolate between key F and F + 1 by the fraction of a refresh.
- **Camera**: a look-at matrix with roll (section 4); camera space x right, y up, z forward. Projection: screen x = 160 + 256 x / z, screen y = 100 - 219.92 y / z (219.92 = 256 * 512 / 596), with z clamped to at least 64 and no near-plane clipping. On a 4:3 display this is a horizontal field of view of 64.0 degrees and a vertical one of 48.9 degrees; the picture is 3.1 % taller than a correct aspect would give (512/596 instead of 5/6). Keep the numbers.
- **Visibility**: faces are culled by screen winding, sorted by a 16-bit depth key (farthest vertex in parts 3 and 8, sum of the three depths in parts 5, 7 and 9) and drawn back to front without a depth buffer. To match the original exactly, sort the same way (stable, by object then face index for equal keys) and draw without depth test.
- **Pixels**: three rasterizers, all affine (linear in screen space): texture (index = texel), texture with Gouraud shade (index = `cpl[shade][texel]`), flat (one palette index per material). The `.cpl` table is a shade ramp: `cpl[s][t]` is the palette entry nearest to `pal[t] * clamp(s - 14, 2, 33) / 34` (section 9). The remake: colour = palette colour of the filtered texel times `clamp(32 cos(a) + 18, 2, 33) / 34`, a the angle between the vertex normal and the object's light direction, interpolated per pixel.
- **Light**: one direction per object, from the object's bounding-sphere centre towards the light point (the parts set the light point to camera position + camera target every frame). Only materials of type 2 are shaded.
- **Environment mapping** (material type 0x83): u = 127 + 128 n.x, v = 127 + 110 n.y (texels), n the vertex normal in camera space with the 512/596 scale on y.
- **Shortcuts to evaluate exactly**: integer vertex positions (no subpixel), affine mapping, 4096-step trig tables, 32 shade levels per side, the 1.15 fixed-point matrices, the half-pixel and one-pixel span offsets, the texture gradient divided by the span width plus one, column 319 never drawn, the unclamped shade row (stray pixels in part 8), the z clamp at 64 (faces crossing the camera plane are drawn stretched, a few frames of parts 5, 7 and 8, one or two of parts 3 and 9; section 7).

## 1. Conventions

- Addresses are linear (`NOTES.md`). Calls use Watcom's register convention: EAX, EDX, EBX, ECX.
- **Fixed point**: rotations 1.15 (32768 = 1.0) in int32; positions and translations in the file's units (int16 in the file, int32 in memory); normals length 256; screen coordinates whole pixels (int32, no fraction); edge walkers 16.16; texture coordinates 8.16 texels (the integer part wraps at 256); Gouraud shade 8.8 (integer part = row of the `.cpl`).
- **Arithmetic**: `>> n` is an arithmetic shift (rounds toward minus infinity); every division is `idiv` (truncates toward zero). Square roots are `fild`, `fsqrt`, 0x1f3d0 (rounding control = chop for `frndint`), `fistp`: truncated. Products are 32-bit and can wrap; the model wraps them the same way.
- **Trig**: 0x3ae0c = cos and 0x40e0c = sin (int32, trunc(32768 cos / sin(2 pi i / 4096)), 4096 entries; `notes-core.md` section 6).
- **Axes**: the file stores every vector as (x, z, y); the loader swaps them so that in memory y is up. Camera space is left-handed: x right, y up, z forward (away from the viewer).

## 2. The .3dm file

All little-endian. Offsets of blocks are from the start of the file; offsets inside an object record are from the start of that record.

| offset | type | meaning |
|---|---|---|
| 0 | char[4] | "3DM!" |
| 4 | uint32 | offset of the camera block |
| 8, 0xa, 0xc | int16 | light point x, y, z (memory order; the loader passes them to 0x15bc0, the parts overwrite the light every frame) |
| 0xe | int16 | nobj |
| 0x10 | uint32[nobj] | offsets of the object records |
| 0x10 + 4 nobj | int16 | nmat |
| 0x12 + 4 nobj | uint32[nmat] | offsets of the material records |

**Camera block**: int16 n, then n keys of 7 int16: position (x, z, y), target (x, z, y), roll (4096 per turn; the engine masks it with 0xfff). Key k is the camera of animation frame k.

**Object record**: uint32 offsets (relative to the record) +0 vertices, +4 faces, +8 position keys, +0xc rotation keys, +0x10 texture coordinates; +0x14 int16 id, +0x16 int16 parent id (-1 = none). Blocks:

- vertices: int16 n, n x (x, z, y) int16;
- faces: int16 n, n x (a, b, c, m) int16: vertex indices and the material index (part 7's `line3.3dm` has 0x4000 + edge flags 4/2/1 in m instead; `notes-scenes.md` section 7);
- texture coordinates: int16 n (0 = none), n x (u, v) int16 in texels of the 256 x 256 texture, one per vertex;
- position keys: int16 n, n x (x, z, y) int16: the object's translation relative to its parent per animation frame;
- rotation keys: int16 n, n x (w, x, z, y) int16, a unit quaternion times 512 (the loader shifts each left by 6 to 1.15).

**Material record** (36 bytes): char[16] name, char[16] texture GIF name (empty = no texture), byte type, bytes R, G, B (8 bit). Type bits the engine tests: `type & 3 == 2` = Gouraud through the `.cpl`; `type & 0x80` = environment mapping. Types 1 and 3 behave the same (no shade).

The files (from `models/engine/scene_stats.py`):

| part | file | keys | objects | vertices | faces | materials (texture, type) |
|---|---|---|---|---|---|---|
| 3 | scenebis.3dm | 5776 | 11 | 2631 | 3810 | SOLMARR (SCENE2.GIF, 2), TORBLEU (SCENE3.GIF, 2), METAL (SC14B.GIF, 0x83) |
| 5 | cirk4.3dm | 6201 | 36 | 4030 | 4568 | FLATNOIR (none, 3), REF01, REF02, REF3 (REF01/02/03.GIF, 3), DALLES (none, 1), REF05 (REF05.GIF, 3) |
| 7 | line3.3dm | 1625 | 4 | 887 | 1766 | 1TOTO (none, 1, white); drawn as lines |
| 8 | poto4.3dm | 3361 | 8 | 1165 | 1934 | DECOR, CENTRE (DECOR/CENTRE.GIF, 2), FOND, TORTI (3), ENVCENTRE (CENTREF.GIF, 0x83) |
| 9 | meduse2.3dm | 2481 | 24 | 1134 | 1240 | MEDUSE (MEDUSE.GIF, 3), RELECT (REFLEC.GIF, 0x83) |

Every material colour is 000000 except 1TOTO's ffffff. Only `meduse2.3dm` has a hierarchy (four tentacle chains of four objects under object id 9); in the others every parent id is -1. Every object uses one kind of material (the shade and environment flags of its first face's material hold for all its faces; section 5), and every textured object has texture coordinates or an environment map. All textures are 256 x 256 and their GIF palettes are identical to the palette GIF of their part, so a texel is an index into the part's palette.

## 3. Entry points

The parts call, once at set-up: `objs = load_3dm(name, &cam)`. Every frame (parts 3, 5, 8, 9; part 7 the same with 0x1421c instead of 0x14164):

```c
cam_frame(&cam, F);                          // 0x147d0: camera matrix of frame F -> 0x5a838
set_light(&light, x, y, z);                  // 0x15bc0; the parts pass camera position + target
for (i = 0; i < nobj; i++) obj_frame(objs[i], F);        // 0x14aa0: local matrix of frame F
hierarchy(root /* [0x30198] */, cammat /* 0x5a838 */);    // 0x154d0: world and object-to-camera matrices
for (i = 0; i < nobj; i++) { transform(objs[i]); add_faces(objs[i], mode); }   // 0x14de0, 0x13c40
sort_faces();                                // 0x13210
draw_faces(objs);                            // 0x14164
```

| address | call | effect |
|---|---|---|
| 0x133b0 | load_3dm(EAX file name, EDX camera struct) -> object pointer array | reads the file (0x104c4 / 0x1a52e) into an arena block, checks "3DM!", fills the camera struct, the light (0x15bc0 at 0x13447), the materials (table 0x593b4; the material count restarts at 0 per load, [0x30154]), the objects (0x128 bytes each), their bounding spheres (0x15580) and normals (0x15760, 0x15a10), the hierarchy (0x15470 / 0x15490); [0x62924] = object count, [0x30198] = root |
| 0x147d0 | cam_frame(EAX camera struct, EDX frame) | camera matrix into 0x5a838 (section 4) |
| 0x15bc0 | set_light(EAX light struct, EDX x, ECX y, EBX z) | [+0] = 0 (int16), [+2] x, [+6] y, [+0xa] z (int32); the parts use the struct at 0x628bc |
| 0x14aa0 | obj_frame(EAX object, EDX frame) | the object's local matrix (+0x20) from its keys (section 4) |
| 0x154d0 | hierarchy(EAX root, EDX camera matrix) | copies the camera matrix to 0x6287c and walks the tree with 0x15520 (section 4) |
| 0x14de0 | transform(EAX object) | sphere cull, projection, environment mapping, shade (section 5) |
| 0x13c40 | add_faces(EAX object, EDX sort mode) | appends the object's visible faces to the face list (section 6) |
| 0x13210 | sort_faces() | sorts the face list by key (section 6) |
| 0x132dc | next_face() -> face pointer or 0 | the next face in ascending key order |
| 0x14164 | draw_faces(EAX object pointer array) | draws the sorted faces with the rasterizers (section 8) |
| 0x14c18 / 0x14c7c / 0x14d24 / 0x14d44 | matrix copy (EAX src, EDX dst) / multiply (C = A B) / multiply in place | 4 x 4 int32, section 4 |
| 0x10e40 | nearest(EAX palette, EDX 0xRRGGBB) -> index | section 9 |
| 0x100b5 | distort() | the screen distortion (section 10) |

0x1421c (part 7's edge drawing), 0x145f4 (its line routine) and the frame loops are in `notes-scenes.md`. 0x13334 (a buffer swap) and 0x14d64 (a sine/cosine helper) are never called.

### Structures

Object (0x128 bytes):

| offset | type | meaning |
|---|---|---|
| 0x00, 0x02 | int16 | vertex count, face count |
| 0x04, 0x06 | int16 | position key count - 1, rotation key count - 1 |
| 0x08 | ptr | vertices (0x2e bytes each) |
| 0x0c | ptr | faces (0x18 bytes each) |
| 0x10 | ptr | position keys; 0x14: the current one |
| 0x18 | ptr | texture coordinates (int16 u, v per vertex; environment mapping overwrites them) |
| 0x1c | ptr | rotation keys |
| 0x20 | int32[16] | local matrix (rotation 1.15, translation in units) |
| 0x60 | int32[16] | object to camera |
| 0xa0 | int32[16] | object to world |
| 0xe0, 0xe2 | int16 | id, parent id |
| 0xe4, 0xe8, 0xec | ptr | parent, first child, next sibling |
| 0xf0, 0xf2 | int16, int32 | bounding radius, radius squared |
| 0xf6.. | int32[3] | bounding centre (object space); 0x106..: the centre in world, then camera space |
| 0x126 | int16 | visible this frame (set by 0x14de0) |

Vertex (0x2e bytes): +0, +4, +8 x, y, z (int32, object space); +0xc x*y (precomputed for the 3-multiply dot products); +0x10, +0x14 screen x, y (int32 pixels); +0x18 camera z; +0x1c, +0x20, +0x24 normal (length 256); +0x28 nx*ny; +0x2c shade (int16, -31..31). The camera's position and target keys are stored in records of the same size.

Face (0x18 bytes): +0, +2, +4 vertex indices a, b, c (int16); +6 material word; +0xa object index; +0xc, +0x10, +0x14 face normal (length 256; only used to build the vertex normals).

Camera struct (0x6292c in the parts): +0 int16 key count, +4 positions, +8 targets (records of 0x2e bytes, x y z int32), +0xc roll keys (int16), +0x10 current position, +0x3e current target, +0x6c int16 z offset added to every camera z (never set: 0).

## 4. Loader, keys and matrices

**Bounding sphere** (0x15580): centre = (sum of the vertices) / n per axis (truncated); radius = trunc(sqrt(max over the vertices of |v - centre|^2) + 1.0).

**Face normal** (0x15760): with 16-bit differences e = B - A and f = B - C, n = e x f = (e.y f.z - f.y e.z, e.z f.x - e.x f.z, e.x f.y - f.x e.y); while any |component| > 0x4000 all three are halved (truncated); len = trunc(sqrt(n.n)); n = (n << 8) / len (truncated; unchanged if len = 0).

**Vertex normal** (0x15a10): s = sum of the normals of the faces that use the vertex (integers, each of length 256, so not weighted by area); len = sqrt in float (the sum of squares accumulated in float32); n = trunc((s << 8) * (1 / len)). The remake: normalize(sum of the unit face normals).

**Hierarchy** (0x15470, 0x15490): the first object with parent -1 is the root; the other parentless objects are appended to the root's sibling chain; an object with a parent is appended to the end of its parent's child chain.

**Matrices** are 4 x 4 int32, row-major, rotation 1.15 in columns 0..2, translation in units in column 3. Multiply (0x14c7c), rows 0..2 only:

```c
C[r][c] = (A[r][0] * B[0][c] + A[r][1] * B[1][c] + A[r][2] * B[2][c]) >> 15;   // c = 0..3, 32-bit products
C[r][3] += A[r][3];
```

**Camera** (0x147d0), F clamped to n - 1, positions in memory order:

```c
pos = cam.pos[F]; tgt = cam.tgt[F]; r = cam.roll[F] & 0xfff; c = cos[r]; s = sin[r];
d = tgt - pos;  len = trunc(sqrt(d.z*d.z + d.x*d.x + d.y*d.y));
fx = (d.x << 15) / len;  fy = (d.y << 15) / len;  fz = (d.z << 15) / len;     // forward, 1.15
h  = trunc(sqrt(fz*fz + fx*fx));                                               // horizontal length of f
ax = (-fx << 15) / h;  az = (fz << 15) / h;
t1 = (fy * ax) >> 15;  t2 = (az * fy) >> 15;
R[0] = { (az*c - t1*s) >> 15, (-h*s) >> 15, (ax*c + s*t2) >> 15 };            // right
R[1] = { (t1*c + s*az) >> 15, (h*c) >> 15,  (s*ax - c*t2) >> 15 };            // up
R[2] = { (-ax*h) >> 15,       fy,           (az*h) >> 15 };                    // forward
M = R * T(-pos);                       // 0x14c7c: column 3 = (R * -pos) >> 15
for (j = 0; j < 4; j++) M[1][j] = (M[1][j] << 9) / 596;     // row 1 (y) times 512/596, truncated
```

In float: f = normalize(tgt - pos); right0 = normalize(up x f) with up = (0, 1, 0), i.e. (f.z, 0, -f.x) / h; up0 = f x right0; with the roll angle a = 2 pi r / 4096: right = cos(a) right0 - sin(a) up0, up = sin(a) right0 + cos(a) up0. Camera coordinates: x = right . (p - pos), y = (512/596) up . (p - pos), z = f . (p - pos).

**Object keys** (0x14aa0): position key min(F, npos - 1), rotation key min(F, nrot - 1). With the quaternion (w, x, y, z) in memory axes = file words (q0, q1, q3, q2) << 6, every product `>> 15`:

```c
L = { {1 - 2(yy + zz), 2(xy - wz),     2(xz + wy),     px},
      {2(xy + wz),     1 - 2(xx + zz), 2(yz - wx),     py},
      {2(xz - wy),     2(yz + wx),     1 - 2(xx + yy), pz} };      // 1 = 0x8000
```

This is the standard rotation of a unit quaternion (local to parent). The remake interpolates the quaternions (slerp or normalized lerp between consecutive keys; consecutive keys are close) and the positions linearly.

**Hierarchy walk** (0x154d0 / 0x15520): for the root, its siblings and recursively their children: world = parent world * local (the root's parent is the identity), objcam = camera * world. All with 0x14c7c, so every step rounds to 1.15.

## 5. Transform (0x14de0)

Per object, with W = object to world, C = object to camera (row 1 already scaled by 512/596), light = the light point:

```c
wc = W * centre;                                       // bounding centre in world space (>> 15, + column 3)
D = wc - light; len = trunc(sqrt(D.D));
D = len ? (D << 8) / len : (0xffff, 0, 0);             // direction light -> object, length 256
cc = C * centre;  cc.z += cam.zoffset (0);
if (sphere_culled(cc, radius)) { obj.visible = 0; return; }   // 0x15690
obj.visible = 1;
Lo = -(W^T * D) >> 15;                                 // towards the light, in object space, length 256
for each vertex v:
    X = ((C[0].v) >> 7) + (C[0][3] << 8);              // 256 x camera x
    Y = ((C[1].v) >> 7) + (C[1][3] << 8);
    Z = ((C[2].v) >> 15) + C[2][3] + cam.zoffset;
    zc = Z >= 64 ? Z : 64;
    sx = X / zc + 160;  sy = Y / -zc + 100;  sz = Z;   // truncated divisions
m = faces[0].material;                                 // the first face decides for the whole object
if (m & 0x4000) return;                                // part 7's edge flags
if (mat[m].type & 0x80)                                // environment map, per vertex normal n
    u = ((C[0].n) >> 16) + 127;  v = ((C[1].n) >> 16) + 127;      // C rows without translation; stored int16
if ((mat[m].type & 3) == 2)                            // Gouraud
    shade = clamp((n.Lo) >> 11, -31, 31);
```

C[i].v is the dot product of row i's three rotation entries with the vector, 32-bit. With unit vectors: u = 127 + 128 n.x, v = 127 + 128 * (512/596) n.y = 127 + 110 n.y, n in camera space (x right, y up; the texture's v grows downwards, so the top of a reflecting object shows the bottom rows of the texture); shade = floor(32 cos(a)) clamped to +-31, a the angle between the vertex normal and the direction to the light.

The light is directional per object: the direction from the object's bounding centre to the light point, the same for all its vertices.

**Sphere cull** (0x15690): z = max(cc.z, 16); rs = (radius << 8) / z; culled if rs < 5 and z > 2048, or if sx - rs > 160 or sx + rs < -160 with sx = (cc.x << 8) / z, or the same for y against +-100. Over the whole animations (every 10th frame) no object on screen is culled for size; the test only removes objects that are off screen.

## 6. Face list and sort (0x13c40, 0x13210, 0x132dc)

```c
for each face (a, b, c) of a visible object:
    if (min(sx) >= 319 || max(sx) <= 0 || min(sy) >= 199 || max(sy) <= 0) continue;
    if ((sxb - sxa) * (syc - sya) - (sxc - sxa) * (syb - sya) >= 0) continue;    // back face (or zero area)
    if (sza <= 0 && szb <= 0 && szc <= 0) continue;                              // entirely behind
    key = mode == 1 ? -min(sz) : mode == 2 ? -max(sz) : -(sza + szb + szc);      // stored as uint16
    list[n++] = { face, key };          // 10-byte entries at 0x4cc5c: face ptr, int16 key, link; count [0x593b0]
```

Front faces run counter-clockwise on the screen (y down). The sort is a two-pass radix sort on the 16-bit key (low byte into 256 lists at 0x58fac, then high byte into 0x4c85c); `next_face` returns the faces in ascending unsigned key order, equal keys in list order (by object in call order, then by face index). Ascending key means descending depth: back to front. Sort modes: part 3: 2 (farthest vertex), parts 5, 7, 9: 0 (sum), part 8: 2 (`notes-scenes.md`).

Faces with a vertex behind the camera are kept if one vertex has z > 0; their key can wrap: with the sum key a face whose depth sum is <= 0 gets a small key and is drawn first (as if it were the farthest). This happens in parts 5 and 7 only for faces that cross the camera plane (27 and 22 listed faces in every 25th frame).

## 7. No near clipping

Vertices with z < 64 are projected with z = 64, so a face that crosses the camera plane is drawn with a wrong, stretched shape. It shows in a few frames: part 3 frames 350 and 1275 (1 or 2 faces), part 5 in 55 of 249 sampled frames (up to 7 faces; frame 3675: a triangle of about 1000 pixels at the bottom, frame 5200: a dark blue triangle in the bottom left corner), part 7 in 16 of 65 (the lines, `notes-scenes.md`), part 8 in 10 of 135, part 9 in frame 1675 (`scene_stats.py`, `runs/near_cmp*.png`). The remake should clip at a near plane; the stretched triangles are an artefact of the missing clipper (list it under known differences if they are dropped).

## 8. Drawing (0x14164) and the rasterizers

```c
while ((f = next_face())) {
    obj = objs[f->object]; mat = &materials[f->material];
    if (mat->texture) {
        if ((mat->type & 3) == 2) tri_gouraud_tex(...);   // 0x143d8 -> 0x17855: x, y, u, v, shade + 32 per vertex
        else                      tri_tex(...);           // 0x14500 -> 0x1716f: x, y, u, v
    } else                        tri_flat(...);          // 0x14340 -> 0x180d0: x, y, mat->colour
}
```

The material is the face's, so a face is drawn with its own material's texture; but the shade values and environment coordinates exist only if the object's first face asked for them (every object in the files uses one kind, section 2).

All three rasterizers (0x1716f, 0x17855, 0x180d0) share the edge setup; the texture ones carry u, v (and shade) along the left edges:

```c
rotate the vertices cyclically so that vertex 0 is the top one (smallest y; the first of equals);
slopes (16.16, truncated division): edge 0->1, 1->2, 0->2, for x, u, v (and shade in 8.8);
the left side is the chain 0->1->2, the right side the edge 0->2 (if y2 < y1: left 0->1, right 0->2->1);
L = (x0 << 16) + 0x8000;  R = L + 0x10000;               // right edge one pixel further right
u = (u0 << 16) + 0x8000;  v = (v0 << 16) + 0x8000;  s = (s0 << 8) + 0x80;
rows from the top vertex's y to the bottom vertex's y - 1 (bottom row excluded), clipped to 0..199 (the top clip advances all walkers);
horizontal gradients du/dx, dv/dx (ds/dx), constant for the triangle, from the row of the middle vertex:
    du/dx = (u_left - u_right) / ((x_left - x_right) >> 16)    // x_right includes the +1: width + 1
per row: xl = L >> 16, xr = min(R >> 16, 319); if (xr > 0 && xl < 320) draw pixels max(xl, 0) .. xr - 1
    (a left clip advances u, v, s by -xl gradients);
pixel: t = texture[(v >> 16 & 255) * 256 + (u >> 16 & 255)];   index = t           (0x1716f)
                                                              index = cpl[(s >> 8) * 256 + t]   (0x17855)
       flat: index = colour                                                        (0x180d0)
u += du/dx; v += dv/dx; s += ds/dx;
```

Details for an exact port (all verified by the model): the inner loops keep u in ECX and v in EDX rotated by 16 with the pixel count in the low word (u fraction gains 1/65536 per pixel from the count's carry) and in 0x17855 the shade in the low word of EDX (its carry adds 1/65536 to v's fraction). Column 319 is never written (the span ends at min(R, 319) - 1), so it keeps the clear colour. The shade row s >> 8 is not clamped: in rare pixels (rounding of the gradients on thin or clipped triangles) it leaves 1..63 and reads outside the table, rows 64.. from the memory after it (in part 8 the fade table the part allocates next) and slightly negative shades as rows 252..255; in part 8 this happens to 1..5 pixels in about 1.5 % of the frames, single stray colours. The remake clamps the shade.

For the remake: vertices are integer pixels in the original; mapping and shading are affine in screen space (no perspective correction); the gradient divisor is the span width + 1 and truncated, so a texture is slightly compressed across narrow triangles and does not meet the right edge exactly; spans include the pixel at the rounded right edge. All of these are 320 x 200 shortcuts: use float vertices, perspective-correct (or at least exact affine) interpolation, filtered texture reads with texel centres at u, v + 0.5 at the vertices (the walkers start at u + 0.5), and a continuous shade.

## 9. Colours: nearest colour and the .cpl tables

**Flat colour** (0x10e40, from the loader): the material's 8-bit RGB is matched against the part's palette [0x4c7e8] (8-bit, the palette GIF's), entries 1..255 only: the first entry with the smallest (r - R)^2 + (g - G)^2 + (b - B)^2 (stops at 0). Black materials therefore get the darkest non-zero entry: part 3 index 95 (8, 0, 0), part 5 209 (0, 0, 8), part 8 213 (0, 8, 0), part 9 120 (0, 0, 8) (8-bit values, DAC = value >> 2). Only part 5 draws flat faces (FLATNOIR and DALLES): they are colour (0, 0, 2) / 63, not black.

**The .cpl** (`scene2.cpl`, `ref01.cpl`, `centre.cpl`, `meduse.cpl`; 16,384 bytes, read by the parts into [0x4c7f4]): 64 rows of 256 palette indices, `cpl[s * 256 + t]`, s = shade row (the rasterizer's s >> 8 = vertex shade + 32, 1..63), t = texel index. Rows 0..16 are equal, rows 47..63 are equal. `cpl_fit.py`: with pal the part's 8-bit palette, `cpl[s][t] = nearest(floor(pal[t] * k * 0.02941))`, k = clamp(s, 16, 47) - 14, nearest over entries 1..255 by squared distance, matches 16,330 / 16,374 / 16,369 / 16,273 of the 16,384 entries of the four tables (k / 34 exactly: 16,305 / 16,283 / 16,303 / 16,245, the misses mostly in row 31); the rest are near ties. So the table means: brightness k / 34, from 2/34 = 0.059 (shade <= -16, facing away) to 33/34 = 0.971 (shade >= 15), linear in between, never full brightness. Only parts 3 (`scene2.cpl`) and 8 (`centre.cpl`) have Gouraud materials; `ref01.cpl` and `meduse.cpl` are loaded but the engine does not use them (parts 5 and 9 have no type 2 material).

For the remake: colour = DAC colour of pal[texel] times b, b = clamp(32 cos(a) + 18, 2, 33) / 34 with cos(a) interpolated across the face (the original: per vertex floor(32 cos(a)), interpolated, floored to a row). The original rounds the result to the nearest palette entry; the remake does not.

## 10. Screen distortion (0x100b5)

Used by parts 3 and 5 on the finished frame (when and with which amplitude: `notes-scenes.md` section 6). Source [0x62a64], destination the back buffer [0x44e38]; tables made by the parts: A = 200 bytes at [0x62a5c] (A[i] = 100 - |i - 100|), B = 320 bytes at [0x62908] (B[i] = 160 - |i - 160|), S = 1024 int16 at [0x6291c] (trunc(256 sin(pi k / 128))); phases p0 = [0x62900], p1 = [0x62904] (bytes), amplitude amp = [0x628f4].

```c
for (r = 0; r < 100; r++) {                                  // 2 x 2 blocks
    a = (int16)(A[2r] * amp);  b = (int16)(S[(p1 + 2r) & 255] * amp);
    for (c = 0; c < 160; c++) {
        dy = (S[p0 + c] * a) >> 16;  dx = (B[2c] * b) >> 16;
        off = (int16)(dy * 320 + dx);  o = 640 r + 2 c;
        dst[o], dst[o + 1], dst[o + 320], dst[o + 321] = src[o + off], src[o + off + 1], src[o + off + 320], src[o + off + 321];
    }
}
```

So every 2 x 2 block is moved by dy = S[p0 + c] * A[2r] * amp / 65536 rows and dx = B[2c] * S[(p1 + 2r) & 255] * amp / 65536 columns (both shifts floor), an offset that falls to 0 at the screen edges (A and B are 0 there), so no read leaves the buffer. For the remake: evaluate the displacement per pixel in continuous coordinates (dy(y, x) = sin(2 pi (p0 + x/2) / 256) * (100 - |y - 100|) * amp / 256, dx likewise) and sample the source filtered.

## 11. Time bases

The engine has no clock of its own: everything is a function of the frame number F the part passes (camera key F, object keys F, clamped to the last key). The parts advance F with the refresh counter (`notes-scenes.md` section 4: F = c - 1 at the top of an iteration). The environment coordinates and shades are recomputed every frame from F; nothing in the engine is stepped per drawn frame, so the 3D picture at a given F does not depend on the frame rate. The screen distortion's phases and amplitude are stepped per refresh by the parts.

## 12. Checks (models/engine)

- `check_frames.py runs/p3a.dump`: 12 consecutive frames of part 3 (F 0..11) dumped from the original's back buffer before and after the engine calls (`run_engine.py --dump-at 15f61,16036`): the model's frames are identical (0 pixels differ).
- `check_oracle.py 3 runs/f6945.snap scenebis.3dm scene2.gif mem 2 --frames 0:5700:300`: the original engine code, run in unicorn from a snapshot inside part 3's loop (`oracle.py`), against the model for 20 frames across the whole camera path (198 to 1443 faces, all three material kinds including the environment-mapped METAL): 0 pixels differ. The `.cpl` in memory equals `scene2.cpl`.
- `check_capture.py` against the reference capture `full.frames` (the screen as shown): part 3 refreshes 6938..6951 (every refresh) and 7000..12600 every 400th, part 5 refreshes 16272..16281 and 16300..16740 every 40th, part 8 records 28976..28983 (every refresh) and 29000..30400 every 40th to 50th (with `mem:snaps/f28933.snap` as the table, so that the stray shade reads past the table come from the same memory; F 420 has one), part 9 (the hierarchy) records 32371..32380 (every refresh) and 32400..33270 every 30th (F 27..925; the capture had not gone further), and with `--distort` part 5's records 22280..22440 every 10th (the distortion growing from amplitude 0 to 63, then at 63; p0 = 2F & 255, p1 = F & 255, amp = F - 6020 clamped to 0..63): every record equals a model frame in all 64,000 pixels. It also gives the frame shown: in part 3 record R shows F = R - 6938 minus a lag of 0 to 4 that varies with the iterations that take two refreshes (`notes-scenes.md` section 4); parts 5 and 8 draw a frame every two refreshes at first (part 5: records 16272 + 2k and the next show F = 2k; part 8 the same from record 28976) and later one per refresh most of the time.
- `check_distort.py runs/f6945.snap`: the distortion model against 0x100b5 run in unicorn on random pictures with 12 random (p0, p1, amp): 0 pixels differ.
- Part 7 uses the same transform and face list; its line drawing is described in `notes-scenes.md`.

## 13. Not determined

- The exact formula and rounding that made the `.cpl` tables (a fit, section 9; 99.3..99.9 % of entries).
- What the material type values 1 and 3 meant to the exporter (the engine treats them alike).
- The capacity of the face list (the space up to the next table gives 5000 entries; the most seen is 1443 faces).
