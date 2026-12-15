# Hyper: the 3D engine (engine scope)

The 3D engine of Hyperventilation (Byterapers' own "be" classes, Watcom C++) above the pixels: the 3D Studio loader, the scene, camera, mesh, light and keyframe classes, the camera projection, the per-frame traversal (animation, hierarchy, culling, back faces, lighting, clipping), the polygon lists and their sort, the particle systems and the light flares. The rasterizers that fill the polygons and draw the sprites are the raster scope (`notes-raster.md`); the parts that use the engine are the scenes-a and scenes-b scopes. Everything here is described by what goes in and what comes out, with the constants, so the remake can render the same scenes with OpenGL.

Models and tools are in `models/engine/` (README there). `dump3ds.py` prints every .3DS file the way the loader reads it; `snapmem.py` reads engine globals and objects from a snapshot; `tracks.py` is the model of the keyframe tracks (loader, tangents, evaluation); `emu.py` calls the original routines on a snapshot's memory, and the `check_*.py` scripts compare the models with them (section 15).

## 1. Where the code is

| range | what |
|---|---|
| 0x409e90..0x40a3a0 | file object (0x1020 bytes) and readers: 0x40a1f4 byte, 0x40a240 n bytes, 0x40a260 u32, 0x40a27c float, 0x40a298 u16, 0x40a380 end test, 0x40a3a0 string |
| 0x40c18c..0x40d9e0 | beVESA (the raster object, vtable 0x4531f4): raster scope; the members the engine calls are listed in section 3 |
| 0x40db00..0x40e740 | the polygon lists and particle pools (object [0x45db64]), their setters, flush 0x40de88, the flare / particle sprite materials |
| 0x40ef23..0x412e58 | the 3DS loader (section 4) |
| 0x412f40..0x413800 | maths: scalar Hermite 0x412f40, vector Hermite 0x412fa4, matrix product 0x413040, 3x3 · vector 0x413170, identity 0x4131d4, look-at 0x413244, row normalise 0x413328, axis-angle to quaternion 0x413438, quaternion product 0x413474, quaternion to matrix 0x4135e4, slerp 0x41371c |
| 0x4138c0..0x413f40 | bePARTICLE_SYSTEM (vtable 0x453424) |
| 0x413f70..0x4149c0 | beSCENE (vtable 0x453464): update 0x414148, particles 0x414168, flares 0x414180, materials 0x414828 / 0x4147d4, environment 0x4148cc |
| 0x4149d0..0x4155e9 | beCAMERA (vtable 0x4534c4): activate 0x41502c, update 0x415128, roll 0x4152dc, set FOV 0x4153a4, view matrix 0x415430 |
| 0x415630..0x415f10 | mesh geometry: allocation 0x415630, copy 0x415824, vertex flag reset 0x415710, plane 0x415a7c, planes of all polygons 0x415b30, polygon texture coordinates 0x415c40 / 0x415e00 / 0x415e80, particle projection 0x415f10 |
| 0x419470 | material constructor (0x30 bytes) |
| 0x41b0c8..0x41cdff | keyframes: finaliser 0x41b0c8, tangents 0x41b3c8 / 0x41b8dc / 0x41bb58 / 0x41bdd4, evaluators 0x41bfc0 (position), 0x41c430 (roll), 0x41c658 (FOV), 0x41c880 (rotation), 0x41cc10 (morph) |
| 0x427000..0x427400 | beCLIPPER (frustum tests and polygon clipping) |
| 0x428b50..0x428f00 | beLIGHT (vtable 0x4536e4): constructor 0x428b50, traverse 0x428d28, animate and flash 0x428e50 |
| 0x428f20..0x429c70 | beMESH (vtable 0x453724): light set-up 0x4292c8, polygon lighting 0x4293e8, animate 0x4299bc, morph blend 0x429a38 |
| 0x429c74..0x42be0c | beSPLINEMESH (vtable 0x453774) |
| 0x42cee4..0x42d5ff | textures: loader and cache 0x42cee4, bump map loader 0x42d208, texture page allocator 0x42d540 |
| 0x42d8e4..0x42e2ff | mesh traversal (beMESH vtable +0xc) and the vertex transforms 0x42e0a0 / 0x42e178, clip codes 0x42df18 / 0x42dfac |
| 0x40e5a4 | R's flag setter (raster flags R+0x2c and the engine globals they switch, section 8.1) |

The class records (constructor, size, name) are in the data object next to each vtable: bePARTICLE_SYSTEM 0x110 bytes, beSCENE 0xf4, beCAMERA 0xc8, beLIGHT 0xf4, beMESH 0x170, beSPLINEMESH 0x1c0, beQUAT 0x10, bePOSKEY 0x3c, bePOLY 0x38, beVERTEX 0x4c, bePARTICLE 0x44, beDOT 0x18, beRECTANGLE 0x2c, beITEM 8, beCLIPPER 0xc. Note that the engine continues well past 0x427000 (NOTES.md's guess that this is MIDAS is wrong for 0x427000..0x42e5ff).

## 2. Units and conventions

- **Floating point.** main sets rounding control = chop and precision control = 24 bits (0x40c010, then `and 0xfcff`), and the 3D parts do the same again: every x87 add, subtract, multiply, divide and square root rounds to a float mantissa, and every `fistp` truncates toward zero. All engine data is float32. The remake evaluates in float or double; the differences are far below a pixel at 320 x 200.
- **Axes.** 3D Studio files are right-handed with z up. The loader swaps y and z of every position it reads (vertices, local axes, pivot, light positions, position keys, rotation axes): engine (x, y, z) = file (x, z, y). The engine space is left-handed with y up; the camera looks along +z with x to the right and y up. Scale keys are not swapped (they are never used, section 6.6).
- **Matrices** are 3x3 floats, row-major (`m[r][c]` at byte 4·(3r + c)), with a translation after them (+0x24): `p' = M · p + t`. The product 0x413040(out, A, B) is `out = A ∘ B` (apply B first): rotation `A.R · B.R`, translation `A.R · B.t + A.t`. Every object (scene, mesh, camera, light, particle system) has two of them: +8 (local, then world after the hierarchy) and +0x38 (object to camera).
- **Keyframe time.** The engine has no clock: the parts pass an integer keyframe number (usually [0x45db9c], the refreshes since the part started; the scenes notes say which). 3DS frame f is evaluated at exactly that integer; there is no interpolation between refreshes.
- **Screen.** The engine draws a 320 x 200 picture with square pixels: the projection's focal length is 160 pixels per unit of `x/z` and of `y/z` at `cot(fov/2) = 1` (section 7). The picture sits in the middle of a 320 x 240 buffer (NOTES.md, "Screen").

## 3. Entry points

What the parts call, by what goes in and comes out. `Q` = the polygon-list object [0x45db64] (created by 0x40db00 at start-up), `R` = the raster object [0x4988b8] (beVESA).

| routine | in | out / effect |
|---|---|---|
| 0x40ef23 `load3ds(Q, name, float scale)` | archive file name; scale (1.0 at every call) | a new beSCENE with meshes, lights, cameras, materials and tracks (section 4); 0 never (errors end the program) |
| 0x4131d4 `identity(m)` | matrix | 3x3 identity, translation 0 |
| 0x4148cc `scene_environment(scene)` | scene | R's fog / distance-cue state from the scene (section 8.1) |
| 0x41502c `camera_activate(cam)` | camera | the projection globals of this camera (near / far, z-buffer and sort scales), [0x4988c0] = cam, clipper reset |
| 0x4153a4 `camera_set_fov(cam, float deg)` | FOV in degrees (10..170, else "illegal FOV." and the default [0x4534a0]) | cam+0xc4 = deg, +0xbc = cot(deg/2), +0xc0 = +0xbc · 1.6; overwritten by the next camera update if the camera has a FOV track (every camera in the files has one) |
| cam->vtable[+8] = 0x415128 `camera_update(cam, int frame)` | keyframe; [0x455a88] zoom factor (1.0, the core scope's zoom pulse changes it) | position, target, roll, FOV from the tracks; cam+8 (camera to world), +0x38 (world to camera), the scaled view matrix 0x498914..0x498940 (section 7) |
| 0x414148 `scene_update(scene, cam, int frame)` | keyframe | scene+0xe4 = frame; traverses the object tree (scene+0x98): animates, transforms, culls, lights, clips and puts every visible polygon into the polygon lists (section 8) |
| 0x40de88 `flush(Q)` | | draws the polygon lists through R->vtable[+0x60] in the list mode's order and empties them (section 9) |
| 0x414168 `scene_particles(scene, cam, int frame)` | | scene+0xd8 list of particle systems: each one's update callback, physics step and sprites (section 10) |
| 0x414180 `scene_flares(scene)` | R flags 8 (lens elements) and 0x10 (flash) | glow and lens-flare sprites (and the flash) of the lights with a flare type: named glow, flare, flash, or given one by a part (section 11) |
| 0x40dd60..0x40e348 | setters of Q (section 9) | |
| R->vtable[+0x34] | | begin frame: z buffer [0x4988e8] (320 x 200 u16) filled with 0xffff |
| R->vtable[+0x2c] | | end frame (raster scope) |

The scene's own vtable entries (0x453464) are the destructor 0x414060 and stubs; a scene is not an object in the tree, its tree hangs from scene+0x98 (meshes and lights that have no parent, linked by +0x80) and its lights also from scene+0x9c (all lights, linked by +0x98).

## 4. The 3DS loader (0x40ef23)

```
beSCENE *load3ds(Q, const char *name, float scale)
    [0x455ad8] = scale                       // multiplies vertices only
    counters 0x4c5738..0x4c5758 = 0; [0x4c5734] = temp buffer (0x409c84); [0x4c5730] = file (0x409e90, archive by name)
    [0x569aa8] = scene = new beSCENE          // 0x413f70
    parse main chunk (0x40f027): must be 0x4d4d ("not a 3DS file" otherwise)
        0x3d3d editor  -> 0x40f0d3
        0xb000 keyframer -> 0x410f34
        anything else is skipped (0x40f0b3: read and drop len - 6 bytes)
    scene+0xa0 = first camera ([0x4c5824]); close the file
    scene+0xe8, +0xec = KFSEG start, end (0xb008)
    return scene
```

Chunks are the standard `u16 id, u32 length (with the 6-byte header)`. Only the chunks below are read; every other chunk is skipped whole (`dump3ds.py` lists the skipped ones per file: 0x4150 smoothing groups, 0xa030 specular colour, 0xa050 transparency, 0xb015 / 0xb029 and others).

### 4.1 Editor (0x3d3d, 0x40f0d3)

| chunk | what the loader keeps |
|---|---|
| 0x2100 ambient (0x40f1f2) | sub-chunk 0x10 float rgb: scene+0xa4/a8/ac = r, g, b × 255; scene+0xb0 = 0.212671 r + 0.71516 g + 0.072169 b (of the ×255 values) |
| 0x2200 fog (0x40f2e4) | near plane, near density, far plane, far density (floats): scene+0xb8 = near density / 100, +0xbc = far density / 100; the planes are read and dropped. Sub-chunk 0x10: scene+0xb6 = trunc(r × 255.9), +0xb5 = g, +0xb4 = b (a 0x00RRGGBB dword at +0xb4); +0xb7 = luminance byte |
| 0x2201 fog on | scene+0xc0 = 1 |
| 0x2300 distance cue (0x40f459) | near plane, near dim, far plane, far dim: scene+0xc4 = near dim / 100, +0xc8 = far dim / 100; planes dropped |
| 0x2301 distance cue on | scene+0xc1 = 1 |
| 0x4000 named object (0x40fa20) | name (up to 32 bytes) into 0x4c5760, then 0x4100 trimesh, 0x4600 light, 0x4700 camera |
| 0xafff material (0x40f502) | section 4.3 |

Fog and distance cue use only the densities; the engine's fog runs over its own depth range (section 8.1). The background colour (0x1200) and the layered fog are skipped.

### 4.2 Objects

**Trimesh (0x4100, 0x40fbd3).** Name copied to 0x4c68a8 + 32·[0x4c5748].

| chunk | read into |
|---|---|
| 0x4110 vertices (0x40fccd) | u16 n, then n × (x, y, z) floats × scale: x → 0x4ce8e0[i], file y → 0x4ee8e0[i] (engine z), file z → 0x4de8e0[i] (engine y) |
| 0x4120 faces (0x40fd40) | u16 n (at most 8096), n × (a, b, c, flags) u16: 0x51e8e0, 0x526760, 0x52e5e0, flags sign-extended 0x536460. Sub-chunk 0x4130 material group: name, u16 count, face indices: material = 0x4147d4(scene, name) into 0x53e2e0[face]. Faces of no group keep whatever an earlier mesh left there |
| 0x4140 mapping (0x40fe51) | u16 n, n × (u, v): u → 0x4fe8e0, **−v** → 0x50e8e0 |
| 0x4160 local axes (0x40fe9e) | 4 × 3 floats: three axes and the origin, each with y and z swapped; the rows of the 3x3 at 0x4ce8a8 are the axes X, file Z, file Y in that order, each normalised (0x413328); origin (x, z, y) at 0x4ce8cc |

A mesh with no faces is an error ("has no polygons" / "has no vertices"). A mesh whose name starts with "spline" becomes a beSPLINEMESH (0x412799, section 12); every other one a beMESH (0x410261):

```
mesh = new beMESH(nverts, nfaces)              // 0x428f9c; table 0x4c58a4[i]
mesh+0x74 = name; mesh+0x8c = scene
if name starts with "lock": mesh+0x78 = 4     // follows the camera's position (sky boxes)
mesh+8..+0x34 = the local axes matrix (rows = axes), translation = origin
for each vertex: local = M · (v - origin)      // 0x413170
bounding box of (v - origin) -> its 8 corners, each × M, at mesh+0x98..; mesh+0x160 = max |local|^2, +0x158 = its sqrt
then M is transposed in place (mesh+8 columns = axes), so +8 maps local back to the file's world position
geometry = mesh+0x164 (0x415630):
    +0 nverts, +4 npolys, +0xc vertices (0x4c bytes each), +0x10 polygons (0x38 each), +0x14 planes (16 bytes each)
per face: plane n = normalize(-(e1 × e2)), e1 = B - A, e2 = C - B, d = n · A (0x415a7c)
faces are grouped by plane: |n - n'|^2 + (d - d')^2 <= 0.0001 joins a group (at most 256 per group); the polygons
    are reordered so the faces of a group are consecutive, and poly+2 = the number of polygons that follow in the group
per polygon: material = 0x53e2e0[face]; corner (u, v) = its vertices' (u, -v) (+0x10..+0x24)
    material "feedback" (flags 0x80): 0x415e00(poly)                       // section 4.4
    else 0x415c40(poly, ...)                                                 // the seam fix, section 4.4 (it ignores
                                                                             // its two other arguments)
    material face-mapped (0x40 in +0x1c): 0x415e80(poly, face flags & 7, face index)   // the face-map corners
vertex normal = sum of the normals of the faces that use the vertex, divided by their count (not renormalised;
    smoothing groups are not read, so every mesh is smooth all over)
```

Vertex (0x4c bytes): +0 clip flags, +1 state flags, +4..+0xc position (local), +0x10 face count, +0x18..+0x24 camera-space and screen values (sx +0x1c, sy +0x20, 1/z +0x24), +0x28 u, +0x2c v, +0x3c z-buffer z, +0x40..+0x48 normal. Polygon (0x38 bytes): +0 back flag, +1 mapping flags, +2 group count, +3 fill mode, +4/+8/+0xc vertex pointers, +0x10..+0x24 (u, v) × 3, +0x28 plane, +0x2c list link, +0x30 material.

**Camera (0x4700, 0x40facf).** A beCAMERA (constructor 0x4149d0: near +0xa4 = 1.5, far +0xa8 = 5000, +0xac..+0xb8 = ±5000, FOV +0xc4 = [0x4534a0], +0xbc = +0xc0 = 1) named +0x74, appended to the list at [0x4c5824] (linked by +0x80). The eight floats (position, target, roll, lens) are read and **dropped**: the camera is driven by its keyframe tracks only. Sub-chunk 0x4720 ranges: +0xa8 = max(near range, far range), the far plane of everything (section 7). Cameras without a 0x4720 keep 5000.

**Light (0x4600, 0x40ff85).** A beLIGHT (0xf4 bytes, table 0x4c60a4) named by the object:

```
light+0xa0 = x, +0xa8 = file y, +0xa4 = file z     // position (engine axes)
light+0xb8..+0xc0 = colour r, g, b × 255 (sub-chunk 0x10), +0xc4 = luminance
light+0xe4 = 1                                     // bit 1 on; bit 2 = flash
light+0xe8 = flare type: name starts "glow" -> 1, "flare" -> 2, "flash" -> 1 and +0xe4 |= 2,
              +0xec = the decimal number in name characters 5 and 6 (if the name has 7 or more), else 0 (no flare)
0x4659 inner range -> +0xc8 and +0xd8; 0x465a outer range -> +0xcc and +0xdc; 0x465b multiplier -> +0xe0
0x428c78(light, scene): +0x8c scene, +0xd0 = inner^2, +0xd4 = outer^2, linked into scene+0x9c by +0x98;
    +8 identity with translation = position, +0x38 identity with translation = position
```

Spotlights (0x4610) are not read: they are plain point lights. A part can give any light a flare type afterwards (hallu sets +0xe8 = 4 and multiplies +0xe0 by 5 on its lights `particle00..02`: notes-scenes-a.md; section 11 says what that does).

### 4.3 Materials (0xafff, 0x40f502)

A material is 0x30 bytes (constructor 0x419470), created by 0x414828(scene, name) in the array scene+0xdc (count +0xe0, room for 0x200) and found by exact name with 0x4147d4.

| chunk | field |
|---|---|
| 0xa000 name | spaces become '_'; a name starting "feedback" sets +0x1c \|= 0x88 |
| 0xa010 ambient | sub-chunk 0x11 (24-bit colour): +4, +8, +0xc = r/255, g/255, b/255 (default 1, 1, 1), +0x10 = 0. **The diffuse colour (0xa020), specular (0xa030) and transparency (0xa050) are not read.** |
| 0xa040 shininess | +0x14 = the percentage as a byte |
| 0xa041 shininess strength | +0x18 = percentage / 100 |
| 0xa081 two-sided | +0x1c \|= 0x20 |
| 0xa083 additive | +0x20 \|= 0x80 |
| 0xa088 face map | +0x1c \|= 0x40 |
| 0xa100 shading | +0x21 \|= {0, 1, 3, 3, 0}[value % 5] (table 0x455ac4): wire/flat 0 or 1, Gouraud / Phong / metal 3 |
| 0xa200 texture map | +0x24 = texture 0x42cee4(map name), +0x20 \|= 1 |
| 0xa204 specular map | +0x2c = texture, +0x20 \|= 0x74 |
| 0xa210 opacity map | +0x20 \|= 8 (no map is loaded) |
| 0xa220 reflection map | +0x2c = texture, +0x20 \|= 0x44 (environment mapping) |
| 0xa230 bump map | +0x28 = 0x42d208(map name), +0x20 \|= 0x42 |
| 0xa33c shininess map | +0x2c = texture, +0x20 \|= 0x54 |

Inside a map chunk only 0xa300 (file name, into 0x4c57e0) is used; the map's scales and offsets (0xa354, 0xa356) are read and dropped.

**Textures (0x42cee4).** Cached by name in the list [0x56c6c0] (a hit adds 1 to +0x34). A miss loads the bitmap (0x416114, the archive's PNG reader: core scope) into a texture object (0x3c bytes): format 2 (8-bit with a 256-colour palette copied to +0xc) or 7 (RGB, 4 bytes a texel, +0x28 = 1), placed in a texture page by 0x42d540; +0x20 = width − 0.2, +0x24 = height − 0.2 (the coordinate scale), +0x10..+0x1c its place in the page. The material names in the files are .BMP / .GIF names; the archive holds .PNG files of the same base names. The file open 0x409ecc tries the name as it is (on disk, then in the archive, without regard to case), and if that fails and the name has 5 or more characters it replaces the last three with `png` and tries again: `SEINA.BMP` opens `SEINA.png`. The bitmap reader 0x416114 then decides the format by the contents, not the name (PNG signature, `BM` for BMP, 0x0a for PCX), so `lens.png` (a BMP) loads too.

Ambient (+4..+0xc) is (0, 0, 0) in every material of the files except DMOYKK2's `MATE` (187, 224, 164) and META1's `META` (248, 163, 0); it only matters for polygons without a map (section 8.3), and the scenes that were checked have none that are lit.

### 4.4 Polygon texture coordinates (0x415c40, 0x415e00, 0x415e80)

```
seam fix 0x415c40(poly): for u and for v separately, over the three corners:
    if max - min > 1.2: every corner coordinate with |c| <= 0.001 gets += ceil(max - min)
    // a face that crosses the wrap seam of a cylindrical / spherical mapping has a corner at 0 and others near 1:
    // that corner is moved to 1 (or 2, ...) so the face does not stretch across the whole texture
feedback 0x415e00(poly): per corner u = |u|, v = |v|; each one > 1.01 gets -= floor(itself)
face map 0x415e80(poly, flags, index):
    odd index:  flags == 3 -> corners (1, 0), (0, 1), (1, 1); else (1, 1), (1, 0), (0, 1)
    even index: (1, 0), (0, 0), (0, 1)
```

The texture coordinates are scaled to the texture by the raster scope (texture +0x20 / +0x24 = size − 0.2).

### 4.5 Keyframer (0xb000, 0x410f34)

Node chunks are dispatched by the table at 0x410f14: 0xb001 ambient (0x411a25), 0xb002 object (0x4113e1), 0xb003 camera (0x410fff), 0xb004 camera target (0x4111fe), 0xb005 / 0xb007 light / spotlight (0x4117b2); 0xb006 (light target) is skipped; 0xb008 KFSEG start and end into [0x4c5754], [0x4c5758]. Nodes are numbered in file order ([0x569aac], table 0x569ab0 of 512); the 0xb030 node ids are ignored, so a parent number is a file-order index (which is what 3DS writes when ids are dense).

Each node gets a track set (0x78 bytes, [0x569aa0]):

```
+0x00 end frame (last key of any track)   +0x0c start frame
+0x04 position key count (copy, used by the scalar tangents, section 6.2)
+0x14 position n   +0x18 rotation n   +0x1c roll n   +0x20 FOV n   +0x24 scale n
+0x2c roll cursor  +0x30 rotation cursor  +0x34 position cursor   (index of the current segment's first key)
+0x44 position loop  +0x48 roll loop  +0x4c rotation loop  +0x50 FOV loop  +0x54 scale loop   (track flags & 3; 3 = loop)
+0x5c position keys  +0x60 scale keys  +0x64 rotation keys  +0x68 roll keys  +0x6c FOV keys  +0x70 morph keys
+0x74 owner object
```

**Object node (0x4113e1).** 0xb010 header: the mesh is found by exact name; flags1 & 0x800 sets mesh+0x78 |= 8 (hidden: not animated and not drawn, but its children are still traversed, section 8.2; the morph targets of MORPH / MORPH2 are the only hidden objects); parent −1 (0xffff) inserts the mesh at the head of the scene's root list scene+0x98 (link +0x80), else at the head of node[parent]'s child list (+0x84, siblings linked by +0x80, +0x88 = parent). mesh+0x90 = track set. 0xb013 pivot (0x4116d8): the pivot (x, z, y) is subtracted from every vertex of the geometry +0x164 (and +0x168, the morph target buffer), then vtable[+0x18] recomputes the bounds. Tracks 0xb020 position (0x411b64), 0xb021 rotation (0x412011), 0xb022 scale (0x411dbd), 0xb024 roll (0x41220a), 0xb026 morph (0x412580); 0xb029 hide and the rest are skipped. 0xb011 instance names and 0xb014 bounding boxes are skipped. The node is finished by 0x41b0c8 (section 6.1).

**Camera node (0x410fff)**: camera by name, camera+0x90 = track set; tracks 0xb020, 0xb021, 0xb023 FOV (0x4123c5), 0xb024 roll. **Target node (0x4111fe)**: camera+0x94 = a second track set (position). **Light node (0x4117b2)**: light by name, node table and hierarchy as for objects; only 0xb020 position. Light colour tracks (0xb025) are skipped. **Ambient node (0x411a25)**: the 0xb010 header is read and dropped; a colour chunk 0x10 directly in the node would set the scene's ambient as 0x2100 does, but 3D Studio does not write one there, and the ambient colour track (0xb025) is skipped: no effect in these files.

**Key header** (every track): u16 flags, 8 unused bytes, u32 key count; per key: u32 frame, u16 spline flags, then the floats that the flags announce in this order: tension (bit 0), continuity (bit 1), bias (bit 2), ease to (bit 3), ease from (bit 4) (absent ones are 0), then the value.

| key | size | layout |
|---|---|---|
| position / scale (bePOSKEY) | 0x3c | +0 value (x, z, y for position; **x, y, z unswapped for scale**), +0xc incoming tangent TS, +0x18 outgoing tangent TD, +0x24 bias, +0x28 continuity, +0x2c tension, +0x30 ease to, +0x34 ease from, +0x38 frame |
| rotation | 0x48 | +0 quaternion (w, x, y, z) = (cos(a/2), axis · sin(a/2)) from the file's (angle, axis) by 0x413438, +0x10 incoming control quaternion, +0x20 outgoing control quaternion, +0x30 bias, +0x34 continuity, +0x38 tension, +0x3c ease to, +0x40 ease from, +0x44 frame |
| roll / FOV | 0x24 | +0 TS, +4 TD, +8 value (degrees × 0.0174532925: radians), +0xc frame, +0x10 ease to, +0x14 ease from, +0x18 bias, +0x1c continuity, +0x20 tension |
| morph | (section 6.5) | +0 target mesh |

What the files animate (`dump3ds.py` output, `models/engine/dump/dump3ds.txt` when generated): camera and target positions (up to 21 keys), camera roll (up to 10 keys), one constant FOV key per camera; object positions (0ROOM3's doors and lifts, BALL2's two balls, DMOYKK2, META1, PIIKIT2's bikes, SPACE2's horns), object rotations (DMOYKK2, HALLU's doors and antenna, MORPH, MORPH2, PIIKIT2's bikes), morphs (MORPH, MORPH2) and light positions (0ROOM3, HALLU's particle lights, PIIKIT2, SPACE2's flash lights); TVFIN animates only its camera. Every object has one scale key (1, 1, 1) and at least one rotation key. **No node in any file has a parent**: the hierarchy code runs on flat lists only.

## 5. The objects in memory

Every scene object starts with the same block (`obj`):

```
+0x04 vtable          +0x08 matrix (local, then world)        +0x38 matrix (object to camera)
+0x74 name            +0x78 flags: 4 = locked to the camera position, 8 = hidden
+0x80 next sibling    +0x84 first child     +0x88 parent      +0x8c scene     +0x90 track set   +0x94 target track set (cameras)
```

vtable: +0 destructor, +8 animate(obj, frame), +0xc traverse(obj, cam) (transform, cull, light, queue, then children and siblings), +0x14 find by name, +0x18 recompute bounds (meshes), +0x20 per-object set-up with the inverse world matrix (meshes), +0x24 light a polygon (meshes).

beSCENE (0xf4): +8 / +0x38 matrices (identity, unused by the traversal), +0x98 root object list, +0x9c light list, +0xa0 first camera, +0xa4..+0xac ambient × 255, +0xb0 ambient luminance, +0xb4 fog colour 0x00RRGGBB, +0xb8 / +0xbc fog near / far density (0..1), +0xc0 fog on, +0xc1 distance cue on, +0xc4 / +0xc8 distance cue near / far dim, +0xd8 particle system list, +0xdc / +0xe0 materials and count, +0xe4 current frame, +0xe8 / +0xec KFSEG.

beCAMERA (0xc8): +0x2c position (translation of +8), +0x98 position copy, +0xa4 near 1.5, +0xa8 far, +0xbc cot(fov/2), +0xc0 cot(fov/2) · 1.6, +0xc4 FOV in degrees as set by 0x4153a4.

beLIGHT (0xf4): +0x2c world position (translation of +8), +0x5c position from the track (translation of +0x38), +0x98 next light of the scene, +0x9c next light of a mesh's light list (rebuilt per mesh, section 8.3), +0xa0 position used by the lighting, +0xac..+0xb4 that position in the current mesh's object space, +0xb8..+0xc0 colour × 255, +0xc4 luminance, +0xc8 / +0xcc inner / outer range (× the flash), +0xd0 / +0xd4 their squares, +0xd8 / +0xdc inner / outer range as loaded, +0xe0 multiplier (1.0), +0xe4 flags (1; 2 = flash), +0xe8 flare type, +0xec flash phase, +0xf0 flash brightness (1.0 when not a flash light; section 11).

beMESH (0x170): +0x98 bounding box corners (8 × 3 floats), +0x158 radius, +0x160 radius², +0x164 geometry (the one drawn), +0x168 the original geometry of a mesh with a morph track (section 6.5), +0x16c the lights that reach it this frame (section 8.3).

## 6. Keyframes

### 6.1 Finishing a node (0x41b0c8)

After a node's chunks are read: tangents of the position and scale tracks (0x41b3c8, if n > 1), of roll (0x41b8dc) and FOV (0x41bb58); then the rotation track: the quaternions' y and z are swapped (+8 ↔ +0xc, to engine axes), made absolute (`q[i] = q[i] * q[i-1]` for i = 1..n−1, Hamilton product 0x413474 with the relative key on the left) and their control quaternions computed (0x41bdd4, section 6.4). The FOV tangents are computed only if the FOV track has more than one key, and their loop then runs over the roll key count (+0x1c), not the FOV count (a bug; every FOV track has one key, so nothing happens). The scale tangents are computed but scale is never evaluated.

### 6.2 Tangents of position, scale, roll and FOV (0x41b3c8, scalar 0x41b8dc / 0x41bb58)

Kochanek-Bartels tangents **without the 3D Studio adjustment for uneven key spacing**:

```
for key i of n, with tension t, continuity c, bias b of key i:
    if n == 2: TS = TD = (P1 - P0) * (1 - t)        // both keys
    else if i is inside, or the track loops (flags & 3 == 3; prev of key 0 = key n-2, next of key n-1 = key 1):
        din  = (P[i] - P[prev]) * (1 + b)
        dout = (P[next] - P[i]) * (1 - b)
        TS = (1 - t) * (din + (dout - din) * (0.5 + 0.5 c))     // incoming, key +0xc
        TD = (1 - t) * (din + (dout - din) * (0.5 - 0.5 c))     // outgoing, key +0x18
    else if i == 0:     TS = TD = (1.5 (P1 - P0) - 0.5 TS(1)) * (1 - t0)
    else (i == n-1):    TS = TD = (1.5 (P[n-1] - P[n-2]) - 0.5 TD(n-2)) * (1 - t[n-1])
```

The scalar version (roll 0x41b8dc, FOV 0x41bb58) decides which key is the last one with the **position** track's key count (the copy at track +4) and the position loop flag (+0x44) instead of its own:

```
scalar tangent of key i of n (own count), last = position count - 1, lastloop = position loop:
    i == 0:      n == 2 -> (P1 - P0)(1 - t);  own loop -> general(i, prev n-2, next 1);  else (1.5 (P1 - P0) - 0.5 TS(1))(1 - t)
    i == last:   n == 2 -> (P[i] - P[i-1])(1 - t);  lastloop -> general(i, i-1, 1);  else (1.5 (P[i] - P[i-1]) - 0.5 TD(i-1))(1 - t)
    otherwise:   general(i, prev i-1, next i+1)
```

So when the roll track has fewer keys than the position track, its last key (n−1 < last) takes the general formula with `next = n`: it reads the float at key n +8, past the end of the key array, in the heap. When it has more keys (TVFIN: 3 position keys, 6 roll keys, both looping), key 2 is treated as a looping last key (next = key 1), keys 3 and 4 as inner keys, and key 5 again reads past the array. The cameras with different counts: 0ROOM3 Camera01 (21 position / 8 roll keys) and Camera02 (18 / 10), HALLU Camera02 (5 / 2), PIIKIT2 Camera01 (14 / 7) and Camera03 (8 / 4), SPACE2 Camera01 (8 / 5), TVFIN Camera01 (3 / 6). In every one of them the stored tangents match the model with **0** for the value past the array (`check_keys.py`, section 15): the heap after the arrays was still zero when the files were loaded (some snapshots show other values there now, written later). The remake computes these tangents with the same rule and 0.

### 6.3 Evaluating position, roll and FOV (0x41bfc0, 0x41c430, 0x41c658)

```
value track(ts, int frame):
    if frame == 0 or n == 1: cursor = 0; return key[0].value
    if frame > key[n-1].frame:
        if not loop: return key[n-1].value
        frame = frame % (key[n-1].frame + 1); cursor = 0
    while cursor < n and frame > key[cursor+1].frame: cursor++      // the cursor only moves forward
    k0 = key[cursor], k1 = key[cursor+1]
    u = (frame - k0.frame) / (k1.frame - k0.frame)
    a = k0.ease_from, b = k1.ease_to, s = a + b                     // 3D Studio's ease
    if s != 0:
        if s > 1: a /= s; b /= s
        k = 1 / (2 - a - b)
        if u < a:          u = k / a * u * u
        else if u < 1 - b: u = k * (2u - a)
        else:              u = 1 - k / b * (1 - u) * (1 - u)
    return hermite(k0.value, k1.value, k0.TD, k1.TS, u)
        // h00 = 2u^3 - 3u^2 + 1, h10 = u^3 - 2u^2 + u, h01 = 3u^2 - 2u^3, h11 = u^3 - u^2 (0x412fa4, 0x412f40)
```

**Ease quirk.** When the first key of a segment has an ease from (a > 0) and the second key no ease to (b = 0), the frame of the second key (u = 1) takes the last branch and computes `k / 0 · 0` = NaN: the value is NaN for that one refresh. A NaN rotation or position makes every vertex NaN and the mesh's polygons are dropped (the emulated traversal puts none of them into the lists), a NaN morph does the same through the vertices; the next refresh is normal again. It happens at BALL2 ball02 position frame 100 and ball01 frame 200, DMOYKK2 `Default` position frame 300 and rotation frame 600, META1 `meta` position frame 2560 and MORPH `ball` rotation frame 200 and morph frame 320 (confirmed by running 0x4299bc in the emulator). Whether a drawn frame of the original lands on that refresh depends on the frame timing; the remake takes u = 1 there (the object stays), which is what 3D Studio shows.

The segment cursor is cached in the track set and only moves forward; it is reset at frame 0 and when a looping track wraps. A part that runs its frame backwards (or restarts it at a non-zero frame) would evaluate an earlier frame against a later segment (extrapolating). The parts here only count up from 0, so the remake evaluates the segment by search and gets the same values.

The loop wraps at `last frame + 1`, so frame `last + 1` shows key 0 again: for a looping track whose last key equals its first (the files' loops all close), the loop has one frame of rest.

### 6.4 Rotation (0x41c880, control quaternions 0x41bdd4)

Evaluation: the same frame handling, cursor (+0x30), ease (k0 +0x40, k1 +0x3c), then a cubic Bezier on the sphere by de Casteljau with slerp, between `q0 = k0.q`, `c0 = k0.out` (+0x20), `c1 = k1.in` (+0x10), `q1 = k1.q`:

```
A = slerp(q0, c0, u); B = slerp(c0, c1, u); C = slerp(c1, q1, u)
D = slerp(A, B, u); E = slerp(B, C, u); q = slerp(D, E, u)
obj+8 (3x3) = matrix(q)          // 0x4135e4; the translation is the position track's
```

`slerp(a, b, t)` (0x41371c) is the plain great-arc formula with no shortest-path flip: `cos θ = a·b` (4D), and if `1 − |a·b| < 1e-7` the linear blend `(1−t) a + t b`, else `(sin((1−t)θ) a + sin(tθ) b) / sin θ`. Before the Bezier the routine computes `floor` or `ceil` of `(k1.w − k0.w) / 2π` and drops it (dead code).

`matrix(q)` for `q = (w, x, y, z)`:

```
| 1 - 2y² - 2z²   2xy - 2wz       2xz + 2wy     |
| 2xy + 2wz       1 - 2x² - 2z²   2yz - 2wx     |
| 2xz - 2wy       2yz + 2wx       1 - 2x² - 2y² |
```

Control quaternions (0x41bdd4(ts, out, i, which); which 0 = incoming +0x10 with s = +1, which 1 = outgoing +0x20 with s = −1):

```
end keys of a track that does not loop (or n <= 2):
    k = (1 + c·b) (1 - t) / 3                     // c, b, t of key i
    key 0:   in = out = slerp(q0, q1, k)
    key n-1: in = out = slerp(q[n-1], q[n-2], k)
otherwise (prev / next wrap as in 6.2 for a looping track):
    P = slerp(q[i], q[prev], -(1 + b) / 3)
    N = slerp(q[i], q[next], -(1 + b) / 3)        // (1 + b) on both sides
    M = slerp(P, N, 0.5 + 0.5 · s · c)
    control = slerp(q[i], M, s · (t - 1))
```

Read as vectors (for small angles), with `din = q[i] − q[prev]`, `dout = q[next] − q[i]`, c = b = 0: `out = q[i] + (1 − t)(din − dout)/6`, `in = q[i] − (1 − t)(din − dout)/6`. A correct Bezier tangent would use `din + dout`: as written, an evenly spinning object gets control points on its keys and slows to a stop at every key. This is what the original computes for every multi-key rotation track (DMOYKK2, HALLU's doors, MORPH's ball, MORPH2's object, PIIKIT2's bikes), so the remake evaluates it the same way. `check_rotation.py` runs the original finaliser and evaluator on the files' keys: the control quaternions match the model to 1e-5 and the matrices to 2e-4 (section 15).

### 6.5 Morph (0xb026, 0x412580, 0x41cc10)

**Reader (0x412580).** Key header as above; each key's value is a mesh name (string), found by exact name (0x41d817; a missing mesh is a fatal error) and stored as key +8. Morph key (0x24 bytes): +8 target mesh, +0xc frame, +0x10 ease to, +0x14 ease from (tension, continuity and bias are read and not used: the blend is linear). The first morph track of a mesh makes a copy of its geometry (0x415824): +0x168 keeps the original, +0x164 becomes the working copy that is drawn and overwritten. MORPH.3DS's `ball` morphs between `ball`, `ball000` and `ball000000` (10 keys), MORPH2.3DS's `morph` between `morph`, `morph01` and `morph01000` (6 keys); the targets other than the mesh itself are hidden objects (flags1 0x800) of the same vertex count and order.

```
morph(ts, frame) (0x41cc10): count +0x28, cursor +0x40, loop +0x58, keys +0x70
    if frame == 0 or n == 1: nothing (the geometry stays as it is)
    if frame > last key frame: if not loop: nothing; else wrap as in 6.3
    segment, u and ease as in 6.3
    owner->vtable[+0x10](owner, k0.target, k1.target, u)          // 0x429a38
0x429a38(mesh, A, B, u):
    a = A+0x168 if A has one else A+0x164                          // the target's own (original) geometry
    b = the same for B
    for every vertex i: mesh+0x164 vertex i position = a.pos + (b.pos - a.pos) · u
                        normal = normalize(a.n + (b.n - a.n) · u)  // 1 / sqrt from the table 0x494140
    every polygon's plane is recomputed (0x415b30)
```

The plane groups made at load time (section 4.2) are kept: the back-face test of a group uses its first polygon's (recomputed) plane for all of its polygons, although after the morph they need not be coplanar any more. The remake tests every polygon (or lets the GPU cull) and evaluates the blend at the fractional frame. Verified by `check_mesh.py` (the original 0x4299bc on MORPH and MORPH2: vertices within 8e-5, normals within 2.4e-4 of the model, the difference being the table square root).

### 6.6 What animates what

| object | animate (vtable +8) |
|---|---|
| beMESH (0x4299bc) | translation +0x2c = position track; if rotation keys: +8 = matrix(rotation track); if morph keys: 0x41cc10. **Scale tracks are never evaluated.** Without a track set nothing changes |
| beCAMERA (0x415128) | section 7 |
| beLIGHT (0x428e50) | translation +0x5c = position track (if keys); flash lights (+0xe4 & 2): section 11 |

Lights are traversed by 0x428d28(light, cam) (their vtable +0xc), always animated (whatever [0x455a98] says) at the scene's frame (scene+0xe4): +0xa0 = +0x5c; without a parent +0x2c = +0xa0, with one +0x2c = parent+8 · +0xa0. The lighting (section 8.3) uses +0xa0, the flares (section 11) +0x2c: for a light with a parent the lighting would use the local position (a bug), but no light in the files has a parent. Then its children and next sibling.

## 7. Camera and projection

**Update (0x415128(cam, frame)).** No track set: "no camera track" (fatal).

```
pos    = track(cam+0x90 position, frame)
target = track(cam+0x94 position, frame)      // if the camera has a target node
roll   = rolltrack(cam+0x90, frame) + [0x498974]   // [0x498974] = 0, nothing writes it
if pos == target: "illegal target at frame" printed, the previous matrix is kept
else: lookat(pos, target, -roll)               // 0x4152dc
fov = fovtrack(cam+0x90, frame)                // radians
if fov >= 1.50796447: fov = 1.50796447         // clamp at 86.4 degrees
cam+0xbc = 1 / tan(fov · [0x455a88] / 2)       // after the clamp; [0x455a88] = 1.0 except in the core scope's zoom pulse
cam+0xc0 = [0x455a8c] · [0x498994] · cam+0xbc  // 1.0 · 1.6
view(cam)                                       // 0x415430
```

The FOV clamp matters: 0ROOM3's Camera03 (99°), SPACE2's and TVFIN's cameras (94.29°) are drawn at 86.4°. The snapshot f2236 (SPACE2) has cam+0xbc = 1.0648918 = cot(43.2°). The zoom factor [0x455a88] (notes-core.md: `1 − 0.00004 z²` during a shake) multiplies the clamped FOV; the snapshots f4773 / f4776 caught it at 0.99216 / 0.991.

**Look-at (0x413244, then roll in 0x4152dc).** `f = normalize(target − pos)`, `h = 1/sqrt(fx² + fz²)`; rows `R0 = (fz·h, 0, −fx·h)` (right), `R1 = f × R0 = (−fx·h·fy, fx·h·fx + fz·h·fz, −fz·h·fy)` (up), `R2 = f`. Roll by `θ = −roll`: `R0' = cos θ · R0 + sin θ · R1`, `R1' = cos θ · R1 − sin θ · R0`. cam+8 = rows R0', R1', R2 (camera axes in world space), translation pos. A camera looking straight up or down divides by zero (no file does).

**View matrix (0x415430).** cam+0x38 = rows of cam+8, translation `−R · pos` (world to camera); cam+0x98 = pos. The scaled copy at 0x498914..0x498940: row 0 and tx × cam+0xbc, row 1 and ty × cam+0xc0, row 2 and tz as they are. In that space the view frustum is `|x| <= z`, `|y| <= z`.

**Projection constants** (beVESA's mode set-up 0x40c4b8 from the mode table 0x4558e0 + 32 · mode; the 320 x 240 modes use the entry with 320.0, 200.0, 159.5, 99.5, 1.0):

```
[0x498988] = 320 (projection width)   [0x49898c] = 200 (height)
[0x49899c] = 159.5 = cx               [0x4989a0] = 99.5 = cy
[0x498990] = 160 = focal (width / 2)
[0x498994] = 320 / 200 = 1.6          [0x498998] = 200 / 320 = 0.625      [0x455a8c] = 1.0 (pixel aspect)
[0x498978] = cx - 160 = -0.5   [0x498980] = cx + 160 = 319.5   [0x49897c] = cy - 100 = -0.5   [0x498984] = 199.5   (clip rectangle)
screen x = cx + 160 · x / z           (x, y, z in the scaled camera space: x × cot, y × 1.6 cot)
screen y = cy - 160 · 0.625 · y / z   = 99.5 - 160 · cot · y_camera / z_camera
```

So both axes have 160 pixels per unit of `cot · x/z`: square pixels, horizontal FOV = the camera's FOV across 320 pixels, vertical across 200. (NOTES.md's "1.3333, 0.75, 320 and 240" are the beVESA constructor's defaults, replaced by the mode set-up.) The remake renders the same: `x_ndc = cot(fov/2) · x/z`, `y_ndc = 1.6 · cot(fov/2) · y/z` on a 16:10 picture.

**Activation (0x41502c(cam)).** From the camera's far plane `F` = cam+0xa8 and near `N` = 1.5: [0x498968] = 4128768 / F (z-buffer scale: z-buffer value = trunc(z · 4128768 / F) >> 6, 0..65535 over 0..F), [0x49896c] = 4999 / F (sort bucket scale), [0x455a90] = 1 − [0x4989f0] and [0x4989ec] = ([0x455a94] − [0x4989f0]) / F (the distance cue: [0x4989f0] / [0x455a94] = near / far dim, set by R->vtable[+0x54] = 0x40d818 from the scene, section 8.1; the dim factor is `[0x455a90] − z · [0x4989ec]` = 1 − near dim at z = 0 down to 1 − far dim at z = F), cam+0xac = −F, +0xb0 = F, +0xb4 = F, +0xb8 = −F, [0x49895c] = N + (F − N) / 2, [0x498960] = sqrt(2 (F − N)² + [0x49895c]²), [0x498964] = [0x49895c] / √2 (a bounding sphere of the view volume for the culling tests, guess; not needed by the remake), [0x498954] = [0x498958] = 0, [0x4988c0] = cam, clipper 0x427004 (clipper +0 = cam, +4 = N, +8 = F). SPACE2's far 5748.75 gives 718.203 and 0.869581 (snapshot f2236).

## 8. Scene update (0x414148) and the mesh traversal (0x42d8e4)

### 8.1 Environment (0x4148cc) and the raster flags

```
if scene+0xc0 (fog): R->flags(2, on); R->vtable[+0x48](fog colour, near density, far density); R->vtable[+0x44](fog colour)
else if scene+0xc1 (distance cue): R->flags(0x20, on); R->vtable[+0x54](near dim, far dim)     // 0x40d818
else: both off
```

R->flags = 0x40e5a4(R, flag, on) sets or clears the bit in R+0x2c and switches engine globals with some of them: flag 1 → [0x455a78] = 3 / 0 (the fill-mode mask: off makes every polygon's fill mode 0, i.e. unlit, section 8.3); flag 2 (fog) → [0x4988d4] bit 4; flag 4 → [0x4988d4] bit 8; flag 0x20 (distance cue) → [0x4989e8] = 1 / 0; flag 0x40 → [0x4988d8] = −1. Flags 8 (lens flares) and 0x10 (flash) only live in R+0x2c; 0x414180 asks for them with R->vtable[+0x5c](R, flag). Which part sets which flag is in the scenes notes.

Scene update 0x414148(scene, cam, frame): scene+0xe4 = frame, then vtable[+0xc](obj, cam) of every object of the root list scene+0x98. The loader pushes each node at the head of that list, so the list is in **reverse file order**, and a light (whose traversal moves it, section 6.6) that comes before a mesh in the file is moved after that mesh is lit: the mesh is lit with the light's position (and flash ranges) of the previous update, one drawn frame late. The remake lights with the current positions (the lag depends on the frame rate).

### 8.2 Mesh traversal (beMESH vtable +0xc, 0x42d8e4(mesh, cam))

```
[0x56c730] = cam
if mesh+0x78 & 8 (hidden): if [0x498a04]: traverse the children, then the next sibling; return   // not animated, not drawn
if mesh+0x78 & 4 (lock): mesh+0x2c = cam+0x2c (the translation follows the camera; no animation, no parent product)
else:
    if [0x455a98]: mesh->animate(scene+0xe4)       // 0x4299bc, section 6.6
    if parent: mesh+8 = parent+8 ∘ mesh+8           // in place (no file has a parent)
mesh+0x38 = cam+0x38 ∘ mesh+8
0x56c6d0 = mesh+0x38 with row 0 and tx × cam+0xbc, row 1 and ty × cam+0xc0    // object to scaled camera space (7)
box test 0x4270a4 (the 8 corners through 0x56c6d0): 0 all outside one plane -> skip the mesh (go on with children and
    siblings), 1 all inside, 2 partly
0x56c700 = inverse of mesh+8 (transpose, −Rᵀ t); 0x4989f4 = camera position in object space
mesh->vtable[+0x20](mesh, 0x56c700)                  // 0x4292c8: which lights reach the mesh (8.3)
for each polygon, in plane groups (poly+2 = the number of polygons after the first of its group):
    at the first polygon of a group: back = (n · campos − d < 0), n, d = that polygon's plane (+0x28)
    poly+1 = material+0x20
    if back and the material is two-sided (+0x1c & 0x20): poly+0 = 1; back = false for the rest of the group
    else: poly+0 = 0; if back: skip the polygon
    poly+3 = (material+0x21 | [0x4988d4]) & [0x455a78]                     // fill mode
    box 1: the three vertices through 0x42e178 (material+0x20 & 0x40, environment map) or 0x42e0a0 (8.4);
           mesh->vtable[+0x24](mesh, poly) (lighting, 8.3); [Q+0](poly, 0) (insert, section 9)
    box 2: clip codes of the three vertices (0x42dfac environment / 0x42df18: transform and code, once per vertex)
           or = c0 | c1 | c2; and = c0 & c1 & c2
           if or & 0x80 == 0: light, project the vertices not yet projected, insert
           else if and & 0x3f: drop (all outside one plane)
           else: light, clip (0x427320, 8.5)
0x415710: every vertex's state byte +1 &= [0x498a00] (0 in the parts: transform and light again next time)
if [0x498a04]: traverse the children (+0x84), then the next sibling (+0x80)
```

So in a back-facing group the polygons before the first two-sided one are culled, the first two-sided one is drawn with poly+0 = 1, and every later polygon of the group (two-sided or not) is drawn as a front face with poly+0 = 0. A group is coplanar and almost always one material, so in practice: one-sided polygons are culled by their plane, two-sided ones are drawn from both sides. What poly+0 changes when drawing is the raster scope's.

### 8.3 Lighting (vtable +0x20 = 0x4292c8, +0x24 = 0x4293e8)

```
set-up 0x4292c8(mesh, inverse):
    mesh+0x16c = empty
    for each light L of the scene (scene+0x9c, linked by +0x98):
        L+0xac..+0xb4 = inverse · L+0xa0                  // the light in the mesh's object space
        (x, y, z) = L+0xac..; d = sqrt(2 x² + y²)        // sic: x squared twice, z left out; root from the table 0x490140
        if d − mesh radius (+0x158) < L outer (+0xcc): link L into mesh+0x16c (by L+0x9c)

light(L, p, n) = 0 if (ndl = (L.object − p) · n) <= 0 or r² = |L.object − p|² > outer² (+0xd4)
                 else f · L.multiplier (+0xe0) · ndl / sqrt(r²) · L.colour (+0xb8..+0xc0, 0..255)
                 f = 1 if r² <= inner² (+0xd0), else x = (outer² − r²) / (outer² − inner²), f = x² (3 − 2x)

polygon 0x4293e8(mesh, poly):
    poly+1 = material+0x20
    if poly+1 & 7 == 0:                                  // no texture, bump or reflection map: one colour per polygon
        if poly+3 & 3 == 0: colour = trunc(material +4, +8, +0xc)          // 0 (1 for a channel of exactly 1.0)
        else:
            c = centroid of the three vertices (object space), n = the plane normal
            col = scene ambient (+0xa4..+0xac, 0..255) + 2 + Σ over mesh+0x16c light(L, c, n)
            col = min(col · material (+4, +8, +0xc), 250)
            if [0x4989e8] (distance cue): col ·= clamp([0x455a90] − c.z · [0x4989ec], 0, 1)   // object-space z (a bug)
            poly+0x36 = trunc r, +0x35 = g, +0x34 = b
    else if poly+3 & 3:                                  // per vertex, once per vertex and update (state bit 4)
        for each vertex v not yet lit:
            col = ambient + 2 + Σ light(L, v.position, v.normal)           // normal +0x40 as stored (not unit length)
            col = min(col, 250) · 16384                                    // the material colour is not used
            if [0x4989e8]: col ·= clamp([0x455a90] − v.z_camera (+0x18) · [0x4989ec], 0, 1)
            v+0x30, +0x34, +0x38 = r, g, b
    // else (mapped, fill mode 0): nothing
```

The light is a point light with a smooth window between the inner and outer range of the 3DS light (its "attenuation" ranges), a Lambert term without normalising the normal, and the multiplier; no specular. A flash light's ranges pulse with its brightness (section 11). The per-vertex colours (0..250 × 16384) go to the raster scope's Gouraud fillers, which combine them with the texture. Every lit polygon of the checked scenes has a map, so the per-polygon path is not used there. Verified by `check_light.py`: the original's per-vertex colours at keyframes of PIIKIT2, 0ROOM3, HALLU (with distance cue) and DMOYKK2 match the formula within 0.05 of 250.

**The reach test's distance.** The set-up 0x4292c8 sums `x² + y² + x²` (0x429361..0x42936e: `fld y; fmul st0; fld x; fmul st0; fxch; fadd st(1); faddp`), so a light is linked to a mesh when `sqrt(2 x² + y²) − radius < outer` in the mesh's object space. It decides what is lit wherever a mesh's vertices lie far from its origin: in 0ROOM3 the pillars `pylväs02` .. `pylväs06` have their origin about 1100 units from their geometry (radius 1263 .. 1360), and lights that stand right next to them (`glow`, `glow15`) are not linked, so the pillar faces stay at ambient + 2 (dark, then fogged) in the capture. With the true distance `check_light.py` misses by up to 248 at 0ROOM3 keyframes 0 .. 300 (snapshot f3083); with `sqrt(2 x² + y²)` the worst difference is 0.048 at keyframes 0, 57, 100, 300, 600, 900, and 0.023 in SPACE2 (f432, keyframes 507, 667). The remake keeps the rule: it decides which surfaces are lit.

### 8.4 Vertex transform (0x42e0a0, 0x42e178)

```
0x42e0a0(mesh, v), skipped if v+1 & 2:
    (x, y, z) = 0x56c6d0 · v.position                       // scaled camera space
    v+0x10, +0x14, +0x18 = x, y, z; v+0x3c = z · [0x498968] (z buffer, before >> 6); v+0x24 = 1 / z
    v+0x1c = cx + 160 · x / z;  v+0x20 = cy − 160 · 0.625 · y / z
    v+0 = 0 (clip code); v+1 |= 3
0x42e178 (environment mapped): the same, then with the unscaled object-to-camera rows of mesh+0x38:
    nx = row 0 · v.normal, ny = row 1 · v.normal
    v+0x28 = u = 0.5 + 0.5 nx;  v+0x2c = v = 0.5 − 0.5 ny             // sphere map in camera space
```

The clip-code versions 0x42df18 / 0x42dfac transform the same way and store the clip code of 8.5 in v+0; the projection of a partly visible mesh's vertices follows once the polygon turns out to be inside (8.2) or in the clipper. The remake does the transform in a vertex shader with the same matrices and `x_ndc = x / z`, `y_ndc = y / z` in the scaled space; the sphere map uses the vertex normal as stored (an average of face normals, shorter than 1 where faces meet at an angle).

### 8.5 Clipping (beCLIPPER 0x427000..0x427700)

```
clip code 0x427020(clipper, (x, y, z) scaled camera space):
    code = 0; if z < near: code = 0x90; if z > far: code = 0xa0
    if x > z: code |= 0x84; if x < −z: code |= 0x88; if y > z: code |= 0x81; if y < −z: code |= 0x82
```

0x427320(poly) clips the triangle Sutherland-Hodgman against the planes 0x20 (far), 0x10 (near), 8, 4, 2, 1 in that order; new vertices (Q's vertex pool, 0x4276e0) interpolate position, u, v, the vertex colour (+0x30..+0x38) and the polygon's corner (u, v); they are projected as in 8.4; the polygon is cut into a fan of triangles from Q's polygon pool (Q+0x20 next free, 0x38 bytes each) that copy poly+0, +1, +3, the material and the flat colour (+0x34), each inserted with [Q+0]. The near plane is z = 1.5. On the GPU this is ordinary clipping; the far plane cuts at the camera's far range F.

## 9. The polygon lists (object Q = [0x45db64], 0x40db00)

Q holds three bucket lists of 5000 u32 heads ([0x4987fc] A: polygons, [0x498800] B: polygons with poly+1 & 8 (transparent / additive), [0x498804] C: sprites and particles), a pool of 0x2000 polygons (Q+8) and 0x2000 clipped vertices (Q+0xc), 0x2000 bePARTICLEs (Q+0x14, free list Q+0x2c), beDOTs (Q+0x18), beRECTANGLEs (Q+0x1c); Q+0 is the polygon insert routine and Q+4 the sprite insert routine.

**Insert (Q+0, chosen by 0x40ddd0 from the table 0x4559ec):** 0 key = farthest vertex z (0x40e0ac), 1 key = nearest vertex z (0x40dff8), 2 drop, 3 draw at once, 4 append in order, 5 push in front. Key = trunc(z · [0x49896c]) (0..4999 over 0..F); kept only if 0 < key < 5000. On insert poly+0 ^= [0x49894c], poly+1 |= [0x498950]. Sprites (Q+4, table 0x455a04): 0x40e1c8 into bucket list C, 0x40e1c0 draw at once.

**Flush (0x40de88, mode Q+0x3c from 0x40ddac, table 0x40de78):** modes 0..3 draw nothing; 4, 5: bucket 0 of A, then of B; 6: from bucket 4999 down to 0, A and C of each bucket, then B 4999 down to 0 (back to front); 7: A from 0 up to 4999, then B from 0 up to 4999 (front to back, the z buffer decides). Each polygon is drawn by R->vtable[+0x60], each sprite by R->vtable[+0x64]. Then all buckets are emptied (0x40de20). Within a bucket the order is the insertion order reversed (each insert pushes at the head).

Every 3D part uses insert 1 and mode 7 (scenes notes): the z buffer decides visibility, and the A-then-B order draws transparent polygons after opaque ones, front to back among themselves.

```
insert 1 (0x40dff8(poly)):
    key = min over the three vertices of trunc(z · [0x49896c])       // nearest vertex, 0..4999 over 0..F
    if key <= 0 or key >= 5000: dropped
    poly+0 ^= [0x49894c]; poly+1 |= [0x498950]
    push at the head of bucket key of list B if poly+1 & 8, else of list A (link +0x2c)
```

**Point z test (R->vtable[+0x68] = 0x40e6a8(R, sx, sy, z))**, used by the flares and particles:

```
zi = trunc(z · [0x498968]) >> 6                 // the z-buffer value the point would have, unsigned
x = trunc(sx), y = trunc(sy); outside 0 <= x <= 319, 0 <= y <= 199: not visible
visible = (int32) (int16) zbuf[y][x] > zi, compared unsigned
```

The z buffer is read sign-extended: a stored value of 0x8000 or more (geometry farther than F / 2, and the cleared 0xffff) becomes a huge unsigned number, so it never hides the point. Points are hidden only by geometry nearer than half the far range (and nearer than the point). The remake does the depth test per point the same way only if it wants this quirk; it is visible as flares that shine through distant geometry (in scenes whose far range is short, such as HALLU's 514.9, the limit is 257 units).

Setters: 0x40dd60 [0x4988b8] = R, 0x40dd68 [0x498a00] vertex flag mask, 0x40dd70 [0x4989e4], 0x40dd78 [0x455a98] animate, 0x40dd88 [0x498a0c], [0x498a10], 0x40dda0 [0x498a08], 0x40ddac list mode, 0x40ddd0 insert routine, 0x40ddf8 [0x498950] = on ? 0x88 : 0, 0x40de08 [0x498a04] traverse children, 0x40de10 [0x49894c] flip all; 0x40e244 / 0x40e290 / 0x40e2dc load glow.png, lens.png, particle.png into the materials [0x4988ec], [0x4988f0], [0x498910] (+0x1c = 0x18: additive sprites); 0x40e328 gravity [0x498904..0x49890c], 0x40e348 wind [0x4988f8..0x498900] and drag [0x4988f4] (constructor: 0 and 0.02).

## 10. Particle systems (bePARTICLE_SYSTEM, vtable 0x453424)

traverse (0x4139c4(ps, cam)): if ps+0x104 (radius) the sphere test 0x4271e4 culls the whole system; ps->vtable[+8] (update) calls the user callback ps+0x108; then the user draw callback ps+0x10c or the default 0x413a44; next system ps+0x80.

```
default (0x413a44), for each particle p in ps+0x98 (count ps+0x9c):
    p.life (+0x34) -= [0x498948]            // refreshes since the last drawn frame
    if p.life <= 0: free p; continue
    a = gravity + p.accel (+0x20)
    dt = [0x498944]                           // refreshes / 70 (seconds at the intended 70 Hz)
    p.vel (+0x14) += a · dt
    p.vel += (wind - p.vel) · drag · p.drag (+0x3c)
    p.pos (+8) += p.vel · dt + 0.5 · a · dt²
    0x415f10(p): project and insert as a sprite
```

The step depends on the drawn frame rate through `dt` and the drag (not exact per refresh). Particle systems are made by hallu (three), piikit2 and tvfin, with their own emitters and steps where the scenes notes say so.

```
0x415f10(p): draw one particle
    (x, y, z) = the scaled view matrix 0x498914 · p.pos (world)
    if z < cam near, z > cam far, or p.size (+0x40) · 160 < z: not drawn       // smaller than about a pixel
    sx = cx + 160 x / z; sy = cy − 160 · 0.625 · y / z
    if not R->vtable[+0x68](sx, sy, z): not drawn                                // point z test, section 9
    sprite: material [0x498910] (particle.png), blit mode 3, centre (sx, sy), width = height = 2 · p.size · 160 / z,
            colour bytes = p.colour (+0x2c b, +0x2d g, +0x2e r) · p.life (+0x34) / p.max_life (+0x30)
    R->vtable[+0x64](sprite)                                                      // drawn at once, after the flush
```

The sprite size uses 160 / z without the camera's cot(fov / 2): sprites keep their size when the FOV changes (also the flares, section 11). bePARTICLE (0x44 bytes): +8 position, +0x14 velocity, +0x20 acceleration, +0x2c colour, +0x30 life at birth, +0x34 life left, +0x3c drag factor, +0x40 size.

## 11. Light flares (0x414180(scene))

```
0x414180(scene):
    fog = [0x4988d4] & 4 (R flag 2); if fog: dn = R->vtable[+0x4c]() (near density), dd = R->vtable[+0x50]() − dn
    flash_on = R->vtable[+0x5c](0x10); lens_on = R->vtable[+0x5c](8); flash = 0
    for each light L of the scene (scene+0x9c) with a flare type (+0xe8 != 0):
        (x, y, z) = cam+0x38 · L+0x2c (world position); x ·= cot, y ·= 1.6 cot          // scaled camera space
        if clip code (0x427020) != 0: next light                                         // outside the frustum
        sx = cx + 160 x / z;  sy = cy − 160 · 0.625 · y / z
        if not R->vtable[+0x68](sx, sy, z): next light                                  // point z test (section 9)
        size = 2 · L.inner (+0xd8) · 160 / z                                             // pixels, both axes, no cot
        if size > 512: next light
        b = L+0xf0                                                                       // 1, or the flash brightness
        if fog: b ·= 1 − (dn + (z − N) · dd / (F − N))
        else if [0x4989e8] (distance cue): b ·= 0.5 + 0.5 · ([0x455a90] − z · [0x4989ec])
        glow colour bytes r, g, b = trunc(L.colour (+0xb8..+0xc0, 0..255) · b)
        if L.type & 1: glow sprite: material [0x4988ec] (glow.png), mode 3, centre (sx, sy), size × size
        e = size · L.multiplier (+0xe0) · b
        dx = cx − sx, dy = cy − sy; r2 = (dx² + dy²) / (2 · 160²)
        if flash_on and e > 30 ([0x455a80]): flash += 8 · (1 − r2) · (e / 30 − 1)³
        if lens_on and e > 10 ([0x455a7c]):                                              // any flare type
            g = (e < 20 ? (e − 10) / 10 : 1) · (1 − r2)
            for each of the 10 elements (r scale, g scale, b scale, size, position) at 0x455b08, 0x14 bytes each:
                sprite: material [0x4988f0] (lens.png), mode 4, colour bytes = trunc(L.colour / 255 · g · scale),
                        centre (cx − position · dx, cy − position · dy), size × size pixels (× 320 / [0x4989a8] = 1)
    if flash_on: R->vtable[+0x78](min(flash, 255))                                       // the full-screen flash
```

The table at 0x455b08 (read it from HYPER.EXE): r, g, b scales 35, 10, 53 / 18, 22, 53 / 52, 2, 10 / 12, 50, 10 / 3, 24, 27 / 33, 24, 47 / 20, 50, 10 / 50, 3, 26 / 5, 21, 40 / 35, 11, 20; sizes 20, 16, 24, 12, 14, 32, 16, 20, 28, 48 pixels; positions 3.1, 1.9, 1.3, 0.7, 0.34, −0.2, −0.35, −0.9, −1.5, −2.3 (1 = at the light, 0 = at the screen centre, negative = mirrored to the other side). The elements are additive (mode 4) and faint (colour bytes at most 53 · g).

So the flare **type** only decides the glow sprite (bit 0: `glow*` and `flash*` lights have one, `flare*` lights do not); the lens elements are drawn for **every** light with a non-zero type, when R flag 8 is on and `e` is above 10. `e` grows with the glow size (inner range / depth), the multiplier and the brightness; it only switches the elements on and fades them in between 10 and 20 (and drives the flash), the elements' sizes are the table's fixed pixel sizes. A part's change of +0xe0 therefore makes the lens elements appear at smaller sizes and reach full brightness sooner, not larger; and since +0xe0 is also the light's multiplier in the lighting (8.3), it lights the scene that much more (hallu's particle lights: +0xe8 = 4, no glow sprite, +0xe0 × 5). The flash grows with the cube of the excess `e / 30 − 1`, weighted by `1 − r2` (strongest when the light is at the screen centre), and is passed to the raster scope's flash (clamped at 255).

Flash brightness (0x428e50, per update of a flash light, +0xe4 & 2): `p = (light+0xec + scene frame) % 100`; `light+0xf0 = p <= 50 ? sin(p · 0.0628318531) : 0` (a half sine over 50 frames, then 50 dark); +0xc8 / +0xcc = +0xd8 / +0xdc × that, squared into +0xd0 / +0xd4 (the lighting ranges pulse with it). The two-digit number in the light's name (characters 5 and 6) is its phase.

The glow and lens sprites are drawn at once when 0x414180 runs (after the flush and the particles in every part), over everything; whether they are hidden is decided only by the point z test of the light's centre.

## 12. Spline meshes (beSPLINEMESH)

beSPLINEMESH (vtable 0x453774, 0x1c0 bytes, 0x429c74..0x42be0c) is made by the loader only for a mesh whose name starts with `spline` (0x412799). No mesh in the ten files has such a name, so it is never used, and it is not described further.

## 13. For the remake

- Read the .3DS files from the archive with the loader's rules: y/z swap, −v, the dropped chunks (no diffuse colour, no smoothing groups, no camera chunk values, no spotlights), materials by name, texture names with the `png` fallback, the seam fix and face maps of 4.4, the FOV clamp before the zoom factor, the far plane from the camera ranges.
- Evaluate the tracks at the fractional frame (exact instead of per refresh), with the original's tangents (no key-spacing adjustment, the scalar tracks' position-count rule of 6.2 with 0 past the array), ease, loop at `last + 1`, the rotation's control-quaternion formula of 6.4 as it is, the linear morph with normalised normals. Take u = 1 where the ease gives NaN (6.3).
- Keep: scale keys ignored, the morph and flash timing, hidden objects, the lock (sky box) meshes following the camera's position, one-sided polygons culled and two-sided ones drawn from both sides, the z-buffer + front-to-back order (or plain depth testing with transparent polygons after opaque ones), lights as in 8.3 (point lights with the smooth inner / outer window, ambient + 2, clamp at 250, no material colour on mapped polygons, distance cue by camera z), the environment sphere map from the camera-space normal, the flares of section 11 with their fixed pixel sizes scaled to the output resolution, the point z test of their centres.
- Evaluate exactly: integer frames, 24-bit float maths, the z-buffer quantisation (16 bits over 0..F), the 5000 sort buckets, the clip rectangle at −0.5 / 319.5, the table square roots, the 8-bit colour bytes. Gouraud colours per vertex are what the original shows; per-pixel evaluation of the same light formula would be "exact" but changes the look on large polygons near a light (a decision for the lead).
- Decide per quirk (all frame-rate or 320 x 200 artefacts unless noted): the one-frame lag of lights traversed after the meshes they light (8.1), the NaN refreshes (6.3), the plane-group back-face test after a morph (6.5), the point z test that ignores geometry beyond F / 2 (section 9, visible: flares through distant walls), the dim of flat polygons by object-space z (8.3, unused in the checked scenes).

## 14. Undetermined (so far)

- What poly+0 (flip) and the fill-mode bits change in the fillers, and the sprite record passed to R->vtable[+0x64]: raster scope.
- Which parts set R flags 1, 2, 4, 8, 0x10, 0x20, 0x40 and [0x4988d4], [0x498a00], [0x498a04], [0x455a98]: scenes scopes (the snapshots have flag mask 3, [0x4988d4] = 0, animate 1, recurse 1, vertex mask 0).
- Whether a drawn frame of the original lands on one of the NaN refreshes of 6.3 (check the capture at those keyframes).
- The use of [0x49895c..0x498964] (guess: a bounding sphere of the view volume) and the details of the box test 0x4270a4 and the sphere test 0x4271e4 (they only cull; the remake culls by itself).
- 24-bit precision: the emulator (unicorn) may not honour the x87 precision bits, so the emulated checks run at higher precision than the original; the remaining differences (below 2e-4) are far below a pixel.

## 15. Verification

All runs inside the toolbox from `hyper/re`; the snapshots are those of the reference capture (`snaps/f*.snap`). The `check_*.py` scripts run the original routines on a snapshot's memory with unicorn (`emu.py`) or read what the original stored, and compare with the models.

- `snapmem.py globals` on f432 .. f8822: the projection constants of section 7, every scene's camera +0xbc / +0xc0 (cot of the clamped FOV × the zoom factor, × 1.6), far planes and z-buffer / sort scales match the formulas.
- `check_keys.py` (keys and tangents the loader and finaliser stored, against `tracks.py`): all ten files' cameras and targets (f432 SPACE2 and 0ROOM3, f3917 DMOYKK2, f4776 HALLU, f5412 / f6047 PIIKIT2, f6469 META1, f8143 MORPH, f8822 BALL2, TVFIN, MORPH2): position and roll keys and tangents within 1e-6 relative, including the roll tangents of 6.2 with 0 past the array.
- `check_camera.py` (the original 0x415128 every 3 or 5 keyframes over each camera's whole track, against look-at, roll, clamp and cot of section 7): all ten files, matrices within 7e-6, positions within 5e-7 relative, cot within 3e-7.
- `check_rotation.py` (the original finaliser 0x41b0c8 and evaluator 0x41c880 on the file's rotation keys): MORPH `ball` and MORPH2 `morph`: control quaternions within 1e-5, matrices within 2e-4.
- `check_mesh.py` (the original 0x4299bc: rotation and morph): MORPH (f8143) and MORPH2 (f8822): matrices within 2e-4, vertices within 8e-5, normals within 2.4e-4; NaN at MORPH frames 200 and 320 in both. The NaN positions of BALL2 (ball02 at 100, ball01 at 200) confirmed by the same call.
- `check_light.py` (the original scene update at a keyframe, then the per-vertex colours of every polygon it queued, against 8.3): PIIKIT2 frame 300 (770 polygons, 10 lights), 0ROOM3 frame 500 (24 lights), HALLU frame 900 (distance cue, 15 lights), DMOYKK2 frame 100: within 0.05 of 250. It runs the update twice, because of the light lag of 8.1.
- Not checked against the capture pixels: the flares, the particles' projection, the clipper and the point z test are from the disassembly only; the scenes scopes compare whole frames.
