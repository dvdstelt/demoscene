# Hyper: the rasterizer (raster scope)

Everything that writes pixels of 3D polygons and of the shared 2D primitives: the polygon dispatcher 0x425d48 (engine vtable +0x60) and the hand-written, self-modifying fillers at 0x436000 .. 0x444e00, the scaled sprite blit 0x425738 (vtable +0x64) and its loops 0x436410 .. 0x437123, the point z test and flash entries the flares use, the clear, the z-buffer clear and the horizontal blur. The engine scope (notes-engine.md) produces the polygons, vertices and lights that go in; the core scope (notes-core.md) owns the raster object's set-up and the end of frame (conversion, flash, jitter); the writer scope (notes-writer.md) describes its own use of the sprite blit for the pictures. Models and tools are in `models/raster/` (README there).

Every filler and blit the demo uses was checked against the emulator with a Python model that reproduces the captured pixels and z-buffer bit for bit (section 11).

## 0. Summary for the remake

- One 320 x 200 picture of 32-bit 0x00RRGGBB pixels (pitch 1280 bytes) and a 16-bit z-buffer (320 x 200). The FPU runs at 24-bit precision with truncation; every float to int conversion truncates toward zero.
- Polygons are triangles in screen space (vertex x, y as floats, pixel centres at integer coordinates, clip rectangle -0.5 .. 319.5 x -0.5 .. 199.5). Rows `ceil(ymin) .. ceil(ymax) - 1`, pixels `ceil(xl) .. ceil(xr) - 1` in 16.16: the usual top-left fill rule, which GPU rasterisation matches.
- Texture coordinates are perspective-correct (u/z, v/z, 1/z, divided every 16 pixels, linear in between) for polygons larger than 30 pixels in x or y, and affine for smaller ones. Texel = nearest (truncation) of u * (width - 0.2), v * (height - 0.2), wrapped by the texture's power-of-two mask.
- z-buffer: the vertex's z * 4128768 / F (63 * 65536 over 0 .. F, F = the camera's far plane) interpolated linearly in screen space, stored as `(z >> 6) & 0xffff`, drawn if smaller than the stored value. Cleared to 0xffff every 3D frame.
- Colour: texel (8-bit with palette or 32-bit), then gouraud `texel * shade / 64` (shade = the engine's light value / 4, 0 .. 62.5, so at most 250/256 of the texel), then fog `c + (fog - c) * t` with t stepped in 64 levels of depth. Other fillers: an environment map, the average of a texture and an environment map, the same with the environment map displaced by a bump map, and the previous frame mapped onto the polygon (tvfin's screen).
- Additive texturing, flat polygons, bilinear filtering, the two-texture filler and the rotated sprite path exist but no part uses them (the rotated sprite path draws nothing at all).
- Sprites: axis-aligned scaled nearest-neighbour blits with additive (saturating), subtractive, colour-keyed or opaque pixels; flares and particles add a colour times the texel index, lens elements add a constant colour where the texel is not 0.
- The only frame-wide operations of this scope are the clear (fill with a colour), the z-buffer clear and the horizontal box blur that the end of frame runs while its blur counter is high.
- Quirks found and verified (section 3.8, 4.4): perspective gouraud fillers lag the blue shade (drop), the feedback filler reads the previous frame 64 pixels to the right and applies its v carry one pixel late (keep the shift, drop the lag), texture-source sprites lose the u phase (drop), the 32-bit additive blit tests one texel and adds the next (scenes-a keeps it), sprite intensity 1.0 or more turns a palette sprite off (writer), the point z test ignores geometry beyond F / 2 (engine).

## 1. Where it draws, number formats

- **Colour buffer.** [0x56ab9c] (and the copy [0x56ae00] the sprite blit uses) = the engine's current draw buffer, set at the end of every frame by 0x425540 (core: `raster_targets(current, other)`); [0x56aba0] = 0x500 (the pitch in bytes). The buffers are the engine's +0x3c / +0x40 (320 x 240 x 4 bytes each, the picture in the first 320 x 200 x 4 = 0x3e800 bytes); they alternate every frame (+0x50), so the buffer a frame draws into holds the picture of two frames before until it is overwritten. Pixels are dwords 0x00RRGGBB; most fillers leave something in the top byte (section 3.6), which nothing reads as colour (the 32-bit conversion copies it, the others drop it).
- **z-buffer.** [0x4988e8] = the engine's +0x4c block + 0x6400: 320 x 200 u16, pitch 640 bytes. Cleared to 0xffff by vtable +0x34 (0x40cb44: 0x1f400 bytes of 0xff) at the start of every 3D frame. Opaque fillers test `z16 < zbuf` (unsigned, `cmp cx, [zb]; jae skip`) and write z16; nothing else reads it except the point test (section 5.2).
- **FPU.** Control word 0x1c7f in all parts (main and the 3D parts set it; checked in the snapshots with `fpcw.py`): precision control 24 bits, rounding control chop. So every fadd, fsub, fmul, fdiv result is truncated to a 24-bit mantissa, `fist` / `fistp` truncate toward zero (a value outside the 32-bit range gives 0x80000000). The models use `x87.py`; with round-to-nearest (24 or 53 bits) or a 53-bit chop the models differ from the emulator at 12 .. 35 pixels of a frame, with the 24-bit chop at none, so the emulator honours the precision bits.
- **Fixed point.** Screen x, y are converted once per vertex to 16.16 integers `X = fist(x * 65536)` (the product truncated to 24 bits first). `ceil16(a) = (a + 0xffff) & 0xffff0000`. Texture coordinates are 16.16 texels; z and gouraud shades are 16.16 integers (z: fog level in the integer part).
- **Screen.** The 320 x 200 picture has square pixels and pixel centres at integer coordinates (engine: centre 159.5, 99.5, clip -0.5 .. 319.5, -0.5 .. 199.5).

## 2. Tables (built by the raster object, notes-core.md)

| table | contents | used by |
|---|---|---|
| T1 0x498a18 | [k][c], k = 0 .. 63: min(255, k * c >> 6) | gouraud shading, sprite modes 2 (palette and grey), the writer's pictures |
| T2 0x49ca18 | [k][c], k = 0 .. 63: min(255, k * c >> 5) | sprite mode 3 (flares, particles); as rows 64 .. 127 of T1 when a sprite's level reaches 64 |
| T8 0x4a0a18 | [k][c], k = 0 .. 7: k * c >> 3 | the bilinear fillers (unused) |
| 0x4a1218 | 8-step blend of two 6-bit values (core) | no reference found |
| 0x4a9218 | [a][b] = a * b >> 8 | the writer's blend, not this scope |
| 0x4b9218 | float 1 / n (chopped to 24 bits), n = 0 .. 319 (n = 0: infinity) | the blur's partial windows |
| FOG 0x4b9718 (R), 0x4bd718 (G), 0x4c1718 (B) | [level][c], level = 0 .. 63 | fog fillers |

The fog tables (vtable +0x48 = 0x40d714(pointer to the fog colour dword, a, b); a = [R+0x24] near density, b = [R+0x28] far density, 0 .. 1), computed with the 24-bit chop arithmetic:

```
for level in 0 .. 63:
    t = chop(chop(level * (b - a)) * float(1/63)) + a             // 1/63 = 0.015873 as a float constant
    for c in 0 .. 255, per channel with f = that channel of the fog colour:
        FOG[level][c] = fist((f - c) * t + c)                      // truncation; the result is 0 .. 255
```

So `fogged = c + (f - c) * t(level)` with `t = a + (b - a) * level / 63`, the level being the pixel's depth in 64 steps (section 3.6). Only room3 uses fog (colour (97, 43, 68), a = 0.1, b = 1.0, scenes-a).

## 3. Polygons (vtable +0x60 = 0x40cb60 -> 0x425d48)

### 3.1 What goes in

The engine queues clipped, lit, projected triangles (notes-engine.md 8, 9) and the flush 0x40de88 draws them with vtable +0x60; every 3D part uses insert 1 and flush mode 7 (opaque list front to back, then the transparent list), so the z-buffer decides visibility. The fields the raster reads:

| record | field | meaning |
|---|---|---|
| polygon (0x38) | +0 bit 0 | winding: vertex slots 0 and 2 are exchanged while drawing (the dispatcher swaps +4 and +0xc in memory and back afterwards); the engine's back flag (1 for the back face of a two-sided material, notes-engine.md 8.2), xor the list's flip mask [0x49894c]: the swap turns the triangle's winding so that the fillers' edge order fits |
| | +1 | mapping flags = material +0x20 (plus [0x498950]): `& 7` selects the filler (3.2), `& 8` transparent list and the additive texture variant with `& 0x80` |
| | +3 | fill mode: `& 3` (0 unlit, 3 gouraud) is or-ed with [0x4988d4] (4 = fog, 8 = bilinear) into the shading variant |
| | +4, +8, +0xc | vertex pointers |
| | +0x10 + 8i, +0x14 + 8i | texture u, v of corner i (0 .. 1 over the texture, may exceed 1 for repeats) |
| | +0x30 | material |
| | +0x34 | flat colour 0x00RRGGBB (flat filler only) |
| vertex (0x4c) | +0x1c, +0x20 | screen x, y (floats, pixels) |
| | +0x24 | 1 / z |
| | +0x28, +0x2c | environment map u, v (engine: from the camera-space normal) |
| | +0x30, +0x34, +0x38 | gouraud light R, G, B as floats, 0 .. 250 x 16384 (so 0 .. 62.5 in 16.16) |
| | +0x3c | z-buffer z: camera z * [0x498968] (= 4128768 / F) |
| material | +0x1c bit 0x80 | "feedback" material (name FEEDBACK...): the previous frame as texture |
| | +0x24, +0x28, +0x2c | texture, bump map, environment (reflection / specular / shininess) map |
| texture (0x3c) | +8 | page data (8-bit texels, or 32-bit texels when +0x28 = 1) |
| | +0xc | palette: 256 dwords, byte 0 = B, 1 = G, 2 = R |
| | +0x18 | masks: byte 0 = u mask (width - 1), byte 1 = v mask (height - 1) |
| | +0x1c | offset of the texture in its page (texels) |
| | +0x20, +0x24 | width - 0.2, height - 0.2 (float coordinate scale) |
| | +0x28 | 1 = 32-bit texels (true-colour picture), 0 = 8-bit with palette, 2 = bump map |

Texture pages are 256 texels wide: texel (u, v) of a texture is the byte at `data + offset + index` (8-bit) or the dword at `data + offset + 4 * index` (32-bit), `index = (v & vmask) << 8 | (u & umask)`, with the offset as stored at +0x1c. Textures are therefore at most 256 x 256 and wrap at their own power-of-two size.

### 3.2 The dispatcher 0x425d48(poly)

```
if (poly+0 & 1) swap(poly+4, poly+0xc), uvidx = {2, 1, 0}  else uvidx = {0, 1, 2}   // [0x56add8..0x56ade0]
V0, V1, V2 = poly+4, +8, +0xc
X[i] = fist(Vi.x * 65536); Y[i] = fist(Vi.y * 65536)                                  // [0x56ac28..], [0x56ac34..]
ade8 = V0.x - V2.x; adec = V1.y - V2.y; adf0 = V1.x - V2.x; adf4 = V0.y - V2.y
det = ade8 * adec - adf0 * adf4                    // twice the signed area, 24-bit chop arithmetic
if (det == 0) goto done
abec = adec; abf0 = adf4; abf4 = 1 / det
big = (maxX - minX > 0x1e0000) || (maxY - minY > 0x1e0000)          // larger than 30 pixels: perspective
abac = (poly+1 & 8) ? ((poly+1 & 0x80) ? 4 : 6) : 0                 // or-ed into the filler's texture flags
if (material+0x1c & 0x80) feedback(poly)           // 0x4260b8, section 3.7
else filler_table_0x45a928[poly+1 & 7](poly)
done: if (poly+0 & 1) swap(poly+4, poly+0xc) back
```

The filler table 0x45a928, indexed by the mapping flags (engine: texture map 1, reflection 0x44, specular 0x74, shininess 0x54, bump 0x42, so texture + environment = 5, texture + environment + bump = 7):

| index | routine | textures | used |
|---|---|---|---|
| 0 | 0x42618c -> 0x437124 | none: flat colour poly+0x34, z-tested | no |
| 1 | 0x4261a4 | material+0x24, polygon uv | every part with textured meshes |
| 2 | 0x426380 -> 0x44224c | the three-texture loop with the bump map +0x28 as texture A, +0x24 as B and C left from before | no |
| 3 | 0x426588 | returns: texture + bump without environment draws nothing | no |
| 4 | 0x42658c | material+0x2c (environment) with the vertex uv +0x28 / +0x2c | piikit2, hallu (25:00), ball2, tvfin |
| 5 | 0x426710 -> 0x44177c | +0x24 (polygon uv) averaged with +0x2c (vertex uv) | dmoykk2, meta1, fil |
| 6 | 0x42690c | returns | no |
| 7 | 0x426910 -> 0x44224c | +0x24 (polygon uv) averaged with +0x2c (vertex uv displaced by the bump map +0x28) | blob, metamap |

The shading variant (fillers 1 and 4) is `aba4 = (poly+3 & 3) | [0x4988d4]` and selects the inner loop from the tables 0x45cbcc (big) and 0x45cc0c (small); the texture flags `aba8 = texture+0x28 | abac`:

| aba4 | big (perspective) | small (affine) | colour (3.6) |
|---|---|---|---|
| 0, 1, 2 | 0x43e89c | 0x43edf7 | texel (plain) |
| 3 | 0x43d0f8 | 0x43d73f | gouraud |
| 4, 5, 6 | 0x43f24f | 0x43f75b | fog |
| 7 | 0x43dc8e | 0x43e315 | gouraud then fog |
| 8, 9, 10 | 0x43fb5c | 0x4402ba | bilinear (unused) |
| 11 | 0x43d0f8 | 0x43d73f | gouraud (bilinear ignored) |
| 12, 13, 14 | 0x44091a | 0x4410c6 | bilinear + fog (unused) |
| 15 | 0x43dc8e | 0x43e315 | gouraud then fog (bilinear ignored) |

The plain loops choose their pixel routine from aba8 (0x45cf84 big, 0x45cfa4 small): bit 0 (32-bit texels) wins and draws opaque; otherwise bit 2 (additive) draws additively; otherwise 8-bit opaque. The other loops only test `aba8 == 0` (8-bit texels through the palette) against anything else (32-bit texels, section 3.8).

Set-up of filler 1 (filler 4 the same with material+0x2c and the vertex uv):

```
tex = material+0x24
data = tex+8 + tex+0x1c (page + offset), palette = tex+0xc, masks = tex+0x18, w = tex+0x20, h = tex+0x24
for corner i (slot order after the swap):
    U[i] = (u[uvidx[i]] + [0x498a0c]) * w * 65536          // [0x498a0c], [0x498a10]: uv offsets, 0 in every part
    V[i] = (v[uvidx[i]] + [0x498a10]) * h * 65536
    if big: U[i] *= Vi.1/z; V[i] *= Vi.1/z
big ? jump table 0x45cbcc[aba4 & 15] : 0x45cc0c[aba4 & 15]
```

### 3.3 Rows, edges and spans (0x43603c, 0x44424c, 0x444b78 / 0x444d20 / 0x444698)

```
// 0x43603c: the vertex with the smallest Y starts both edges (ties: the first of slots 0, 1, then 2)
rows = ceil16(maxY) >> 16 - ceil16(minY) >> 16;  if rows <= 0: nothing
y = ceil16(minY) >> 16

// edge R (0x44424c): walks the slots downward (top, top - 1, ..., wrapping 0 -> 2); x only
n = ceil16(Y[e]) - ceil16(Y[s])  (skip edges with n <= 0)
k = 65536 / (V[e].y - V[s].y);  slope = k * (V[e].x - V[s].x)
dXR = fist(slope);  p = (ceil16(Y[s]) - Y[s]) / 65536;  XR = X[s] + fist(slope * p)

// edge L (0x444b78 perspective, 0x444d20 two textures, 0x444698 affine): walks the slots upward; carries attributes
r = 1 / (V[e].y - V[s].y);  dxdy16 = (V[e].x - V[s].x) * r * 65536
dXL = fist(dxdy16);  XL = X[s] + fist(dxdy16 * p)
for each attribute A (U, V per texture, 1/z, z, R, G, B):
    dA = (A[e] - A[s]) * r;  A_L = A[s] + dA * p
    perspective U, V, 1/z stay floats; affine U, V and z, R, G, B become ints: A_L = fist(..), dA = fist(..)

// gradients across the triangle (0x4360a2 floats, 0x436182 affine ints, 0x436205 z, 0x436241 RGB, 0x43630a second texture)
dA/dx = ((A0 - A2) * abec - (A1 - A2) * abf0) * abf4          // per pixel; the int ones fist()

per row:
    xs = ceil16(XL); xe = ceil16(XR); if xe > xs: draw pixels xs >> 16 .. (xe >> 16) - 1 of row y
    XL += dXL; XR += dXR; the edge attributes += their per-row step; y += 1
    when an edge's row count runs out, the next edge of that side is set up (same formulas)
```

The span's attributes: texture U, V (and 1/z) start at the edge value plus the gradient times the sub-pixel step `pp = (xs - XL) / 65536`; z and the gouraud shades start at the edge value **without** that step. Spans whose end is not right of their start draw nothing, so a triangle wound the other way draws nothing (the engine orders the vertices).

### 3.4 Texture coordinates in the inner loops

- **Small (affine, at most 30 x 30 pixels).** `u, v` 16.16 ints, stepped by `fist(dU/dx)`, `fist(dV/dx)` per pixel.
- **Big (perspective).** At the span start `U, V, W = 1/z` (floats); every 16 pixels: `r = 1 / W`, `u = fist(U * r)`, `v = fist(V * r)` at the block's first pixel and at the next block's first pixel (U, V, W advanced by 16 * gradient); the 16 pixels of the block step by `(u_next - u) >> 4`, `(v_next - v) >> 4` (arithmetic shift). The last, partial block uses the step of a full 16-pixel block.
- **Texel.** `index = ((v >> 16) & vmask) << 8 | ((u >> 16) & umask)`: truncation (nearest texel, texel i covers [i, i + 1)), wrap at the texture size. u = 1.0 reaches `w - 0.2`, the last texel.

### 3.5 The inner loops (one pixel)

```
z16 = (zacc >> 6) & 0xffff
if (z16 >= zbuf[y][x]) skip                         // all fillers, also the additive one
texel colour (8-bit: palette[data[index]]; 32-bit: data[4 * index])
colour as in 3.6; write zbuf = z16 (not the additive variant); write the pixel
zacc += dz; shades += dR, dG, dB; u, v += steps
```

### 3.6 How the colour is made

`t` = the texel's channel (R, G, B bytes), `s_c` = the gouraud accumulator of channel c (16.16), `level = (zacc >> 16) & 63 = z16 >> 10`:

| variant | routines | pixel | top byte |
|---|---|---|---|
| plain, 32-bit texels | 0x43e89c / 0x43edf7 via 0x43ed6b / 0x43f19f | texel dword (its own top byte) | texel's |
| plain, 8-bit | via 0x43ed93 / 0x43f1d3 | palette dword | palette's (0) |
| plain, additive 8-bit (aba8 & 4) | via 0x43edc5 / 0x43f211 | index 0: nothing; else per channel min(255, dest + palette), no z write | 0xff (0 if red overflowed) |
| gouraud | 0x43d0f8 / 0x43d73f | T1[(s_c >> 16) & 0xff][t] = t * trunc(light / 4) >> 6 | (zacc >> 22) & 0xff |
| fog | 0x43f24f / 0x43f75b | FOG_c[level][t] | (zacc >> 16) & 0xff |
| gouraud + fog | 0x43dc8e / 0x43e315 | FOG_c[level][T1[(s_c >> 16) & 0xff][t]] | 0 |
| filler 5 | 0x44177c | ((pal1[t1] & 0xfefefe) + (pal2[t2] & 0xfefefe)) >> 1 (average, each channel's low bit dropped first) | 0 |
| filler 7 | 0x44224c | the same average of texture A and the bump-displaced environment B | 0 |
| feedback | 0x443e00 | the previous frame's pixel dword | its own |

Gouraud: the engine's per-vertex light (0 .. 250, notes-engine.md 8.3) is stored x 16384, so `(s >> 16)` is `trunc(light / 4)` (0 .. 62) and the pixel is `t * trunc(light / 4) / 64`: about `t * light / 256`, at most 62/64 of the texel. The shade is interpolated linearly in screen space (not perspective-correct) for big and small polygons. No shading variant uses the material colour.

Filler 5 ignores aba4 (no shading or fog) and draws only 8-bit textures: `aba8 != 0` (a 32-bit texture, or a transparent polygon) draws nothing. Filler 7 does not test aba8.

**Filler 7 (0x426910 / 0x44224c), the bump-mapped environment.** Texture A = material+0x24 with the polygon uv, B = material+0x2c with the vertex uv +0x28 / +0x2c (both perspective-correct, always the big path), and the bump map C = material+0x28. The bump map (loaded by 0x42d208 from an 8-bit picture of heights h, format 2 required, else "invalid format for bumpmap.") stores per texel two signed bytes:

```
du(x, y) = clamp(h(x - 1, y) - h(x + 1, y), -128, 127)        // neighbours wrapped at the picture's size
dv(x, y) = clamp(h(x, y - 1) - h(x, y + 1), -128, 127)
stored as the byte pair (du, dv) at C.data + 2 * (C.offset + (y << 8 | x))
```

Per pixel (index A = texture A's texel index without its page offset):

```
ta = A.data[A.offset + iA]
(du, dv) = the word at C.data + C.offset + 2 * iA              // the bump map is sampled at A's texel
ub = ((uB >> 16) + du) & 0xff;  vb = ((vB >> 16) + dv) & 0xff   // 8-bit wrap
tb = B.data[B.offset + ((vb << 8 | ub) & B.masks)]
pixel = ((A.pal[ta] & 0xfefefe) + (B.pal[tb] & 0xfefefe)) >> 1; z written
```

So the environment map is shifted by the height gradient, in texels of B (up to +-127). The bump map is indexed with A's index, so it must have A's size: in blob and metamap all three maps are 256 x 256 at page offset 0 (flush captures fc8822, fc10748). The heights are the picture's palette indices (the palette is not used).

### 3.7 The feedback filler (0x4260b8, 0x443e00)

tvfin's FEEDBACK material (scenes-b): the polygon shows the previous frame. Set-up: texture = vtable +0x14 (the other draw buffer: the picture drawn one frame before), aba4 = aba8 = 0, always perspective:

```
U[i] = u[uvidx[i]] * 20807680.0 * Vi.1/z        // 0x4525b1 = 317.5 * 65536
V[i] = v[uvidx[i]] * 12943360.0 * Vi.1/z        // 0x4525b5 = 197.5 * 65536
```

(the engine's 0x415e00 makes the uv of feedback polygons |u|, |v|, folded into 0 .. 1.01). The inner loop (0x4441bd, patched by 0x444225) addresses the source as a linear pixel index:

```
per 16-pixel block: (u0, v0) at the block start, (u1, v1) at the next block start (as 3.4)
du = u1 - u0; dv = v1 - v0
stride = (dv >> 20) * 320 + (du >> 20)          // integer parts of the per-pixel steps
ufrac = u0 << 16; vfrac = v0 << 16              // 32-bit fractions
usf = du << 12; vsf = dv << 12                   // per-pixel fraction steps (du / 16 in the top 16 bits)
idx = ((v0 >> 16) * 320 + (u0 >> 16)) & 0xffff
c = carry(vfrac + vsf)
per pixel:
    if z16 < zbuf: zbuf = z16; pixel = prev[(idx & 0xffff) + 64]      // base = buffer + 0x100 bytes
    ufrac += usf (carry cu); idx = (idx + stride + (c ? 320 : 0) + cu) & 0xffff
    vfrac += vsf; c = carry                                             // used at the next pixel's step
```

Two quirks change the picture (the model differs at 17202 pixels of a tvfin frame without the first, at 3897 without the second): the source is read **64 pixels to the right** of (u, v) (the base is offset by 0x100 bytes; past the row's end the read continues on the next row), and the v carry (the step to the next source row) is applied **one pixel late** (the first step uses the right carry, every later step the carry of the step before). The 16-bit wrap of idx does not matter (the reads stay below 65536 + 64 pixels).

### 3.8 Quirks of the polygon fillers

- **Blue shade lag (0x43d0f8, 0x43dc8e: perspective gouraud).** The loops have no register for the blue accumulator: it lives in [0x56ac90], saved only when a pixel is drawn (before its increment) and reloaded at every 16-pixel block. So each block starts the blue shade one step behind (more after pixels that failed the z test). A frame of room3 differs at 4255 pixels and of hallu at 2288 without this; the difference is a level or two of blue. A 320 x 200 register artefact: drop.
- **32-bit texels in the shading variants.** The gouraud, fog and fog + gouraud loops read 32-bit texels whenever aba8 is not 0, so an 8-bit texture on a transparent polygon (abac 4 or 6) would be read as dwords. No polygon of the demo has the transparent bit (mapping flags 1, 0x44, 0x45, 0x47, 0xc4 only), so it never happens.
- **The additive flag alone does nothing.** tvfin's environment polygons have mapping flags 0xc4 (additive 0x80 without the opacity bit 8): they are drawn opaque.
- **The bump map is addressed with A's index** but its own page offset (byte offset C.offset instead of 2 * C.offset): right only for a bump map at page offset 0, which holds in both parts that use one.
- **x-only right walker variant 0x4442ed** (not reached by the fillers the demo uses) loads the sub-pixel prestep with `fld` instead of `fild` (an integer read as a float).

### 3.9 Not used by the demo

The flat filler (0x437124: colour poly+0x34 as is, z-tested and written), the two-texture filler 2, the plain fog variants (0x43f24f / 0x43f75b; room3 always has gouraud too), the bilinear variants (aba4 & 8, [0x4988d4] bit 8 = raster flag 4, off in every part: four texels weighted with 3-bit fractions through T8), the additive texture variant, and five more multi-texture loops that nothing references (no call, jump, table entry or address immediate found): 0x441ce4 (affine, two textures), 0x4427ca, 0x442d9f, 0x44333c and 0x4438bb (perspective, two or three textures, variants of 0x44224c). None appears in the counts of any part (section 9).

## 4. Sprites (vtable +0x64 = 0x40cb68)

### 4.1 Entry

The sprite record (pointer in EDX; the engine, the flares, the particles and the writer fill it):

| offset | field |
|---|---|
| +0x00 | image (beBITMAP), or 0: use the texture of the material at +0x04 (its +0x24) |
| +0x04 | material |
| +0x08, +0x0c | centre x, y (screen pixels, floats) |
| +0x14, +0x15, +0x16 | colour B, G, R (bytes) |
| +0x18 | scale |
| +0x1c | angle (radians; only the rotated path) |
| +0x20, +0x24 | width, height (pixels before scale) |
| +0x28 | intensity (the level is trunc(intensity * 64)) |
| +0x2c | mode: 0 rotated path; texture source 2, 3, 4; image source 0, 1, 2 |
| +0x30 | blend bits for 8-bit images: 4 = use the index as a grey level, 8 = subtract (notes-writer.md calls +0x2c "flags" and +0x30 "mode") |
| +0x34, +0x38, +0x3c, +0x40 | u0, v0, u1, v1 (fractions of the texture or image) |

Mode 0 goes to the rotated path: it builds the rotated quad, clips it (Sutherland-Hodgman against the clip rectangle) and calls 0x425560 for its triangles, but 0x425560 only computes the triangle's set-up (edges, uv gradients, texture of the material) and returns without calling a filler: **a rotated sprite draws nothing**. No caller uses mode 0 (the writer's notes agree). Every other mode goes to 0x425738.

### 4.2 The scaled blit 0x425738

```
hw = width * scale * 0.5; hh = height * scale * 0.5
x0 = cx - hw; x1 = cx + hw; y0 = cy - hh; y1 = cy + hh
if image: W = (image.w - 0.5) * 65536; H = (image.h - 0.5) * 65536; data = image+0x14, palette = image+0x18
else:     W = tex.w * 65536 (= (w - 0.2) * 65536); H = tex.h * 65536; data, palette, masks, offset of the texture
u0 *= W; u1 *= W; v0 *= H; v1 *= H
if x0 >= 319.5 || x1 <= -0.5 || y0 >= 199.5 || y1 <= -0.5: nothing
if x0 < -0.5:  u0 += (-0.5 - x0) / (x1 - x0) * (u1 - u0); x0 = -0.5
if x1 > 319.5: u1 = u0 + (319.5 - x0) / (x1 - x0) * (u1 - u0); x1 = 319.5
(y0, y1, v0, v1 the same)
if x1 - x0 < 1e-6 || y1 - y0 < 1e-6: nothing
us = (u1 - u0) / (x1 - x0); vs = (v1 - v0) / (y1 - y0); ustep = fist(us); vstep = fist(vs)
X0 = fist(x0 * 65536) .. Y1;  px = ceil16(X0) - X0; py = ceil16(Y0) - Y0            // 32-bit wrap
ustart = fist(u0) + fist(px / 65536 * us); vstart = fist(v0) + fist(py / 65536 * vs)
cols = ceil16(X1) >> 16 - ceil16(X0) >> 16; rows likewise; first pixel (ceil16(X0) >> 16, ceil16(Y0) >> 16)
dest = [0x56ae00] + row * 0x500 + col * 4
```

Pixel (r, c) reads the texel at `((vstart + r * vstep) >> 16, (ustart + c * ustep) >> 16)` (nearest), for image sources exactly so (16-bit fraction carries); texture sources wrap with the masks and lose the u phase (4.4). There is no z test: the callers test a point first (flares, particles) or draw over everything (writer).

### 4.3 The loops

`L = fist(intensity * 64)`; `M[L][v]` = the byte at 0x498a18 + 256 L + v (T1, rows 64 .. 127 are T2's rows 0 .. 63). Saturating adds on the dword: the loops set the top byte to 0xff first, so a carry out of red clears it again.

| source, mode | loop | pixel (texel t at the sampled position) | used by |
|---|---|---|---|
| texture, 2 | 0x436410 | t != 0: dest_c = min(255, dest_c + M[L'][pal_c[t]]) with L' = 64 if L > 63 | none |
| texture, 3 | 0x436563 | t != 0: dest_c = min(255, dest_c + T2[colour_c >> 2][t]) = + min(255, (colour_c >> 2) * t >> 5) | glows (Glow.PNG), particles (Particle.png): the index is the brightness |
| texture, 4 | 0x4366a0 | t != 0: dest_c = min(255, dest_c + colour_c) | lens elements (lens.png as a mask) |
| texture, other | | nothing | |
| 32-bit image, 2 | 0x436c15 | texel k != 0: dest_c = min(255, dest_c + M[L][texel(k + 1)_c]) (4.4) | piikit2's feedback copy |
| 32-bit image, 1 | 0x436a39 | texel != 0 (all 32 bits): dest = texel | writer (skenenp2) |
| 32-bit image, 0 / other | 0x436865 | dest = texel | |
| 8-bit image, 2, bits 4 | 0x436ecc | t != 0: dest_c = min(255, dest_c + M[L][t]) | writer: grey pictures added |
| 8-bit image, 2, bits 4 + 8 | 0x436ff8 | t != 0: dest_c = max(0, dest_c - M[L][t]) | writer: grey pictures subtracted |
| 8-bit image, 2, bits 0 | 0x436d6c | t != 0: dest_c = min(255, dest_c + M[L][pal_c[t]]) | writer |
| 8-bit image, 1 | 0x436b1d | t != 0: dest = palette[t] | |
| 8-bit image, 0 / other | 0x436945 | dest = palette[t] | |

Two helpers next to them: 0x4367aa adds a constant colour to a rectangle and 0x4367ee adds where the z-buffer equals a value; 0x426d90 / 0x426df8 point and rectangle helpers. None of them ran in the captures.

### 4.4 Quirks of the blits

- **u phase of texture sources (0x436410, 0x436563, 0x4366a0).** The u accumulator starts with `ustart` itself (integer part in the high half) instead of its fraction shifted up: `ub = ustart >> 16`, then per pixel `acc += (ustep & 0xffff) << 16`, `ub += (ustep >> 16) + carry`. The carries come at a phase set by the integer part of ustart, so the columns are off by up to one texel. Drop (sample exactly).
- **Next texel (0x436c15).** The zero test uses texel k, the colour the next texel k + 1 of the row. scenes-a (7.3) reproduces piikit2's feedback copy with it and keeps it.
- **Level 64 and above.** Texture mode 2 clamps L above 63 to 64, which is T2's row 0 (all zeros): a sprite with intensity >= 1.0 is invisible. The image modes do not clamp at all: L = 64 .. 70 reads T2's rows 0 .. 6 (writer: the lyric cards flicker off). Both are table-layout accidents; the writer's notes decide for its cards.
- **Colour bytes.** The callers store trunc(value) & 0xff: a flare colour times an intensity above 1 wraps around (engine section 11).

## 5. Entries the flares and particles use

### 5.1 Flares

0x414180 (engine section 11) draws, after the flush, a glow sprite (mode 3, material [0x4988ec] = Glow.PNG, size 2 r 160 / z square) for lights of type bit 0, and 10 lens elements (mode 4, material [0x4988f0] = lens.png, the table 0x455b08's fixed sizes and positions) for every flare light whose weighted size exceeds 10 while raster flag 8 is on. Both go through 0x425738 with uv 0 .. 1; mode 3 adds `colour * index / 128` (saturating), mode 4 adds the colour where the mask is set. The flash total goes to vtable +0x78 (0x40d80c: R+0x14 = the value), which the end of frame adds to the whole picture (core); every 3D part turns raster flag 0x10 off (scenes notes), so the flares never flash in the demo.

### 5.2 Point z test (vtable +0x68 = 0x40e6a8)

`zq = fist(z * [0x498968]) >> 6`; `x = fist(sx)`, `y = fist(sy)` (truncation, not rounding to the nearest pixel centre); off screen (outside 0 .. 319, 0 .. 199) is not visible; visible if `(int16) zbuf[y][x]` sign-extended and compared unsigned is greater than zq. Stored values of 0x8000 or more (and the cleared 0xffff) therefore never hide the point (engine section 9 describes the consequence).

## 6. Frame-wide operations

- **Clear (vtable +0x30 = 0x40cb24).** Fills the 320 x 200 picture of the current buffer with the clear colour [R+0x38] (0x00RRGGBB, set by vtable +0x44 = 0x40d6ec), 0x3e800 bytes with qword stores (0x418db5). hallu, piikit2 and metamap call it every frame; the other 3D parts copy a picture into the buffer first (dmoykk2, meta1) or have scenes that cover the whole screen (space2's sky box, room3's room; notes-scenes-a.md 2); for the later 3D parts see notes-scenes-b.md and notes-fx2d.md.
- **z clear (vtable +0x34 = 0x40cb44).** 0xffff in every z entry; every 3D part, every frame.
- **Horizontal box blur (0x426d00(buffer, r, width, rows, extra stride) -> 0x42cbcd per row).** Called only by the end of frame (0x40c972) while the engine's blur counter [R+0x1c] is above 4, with `r = rand() % ([R+0x1c] / 4)` (one `rand()` per frame then; core: the counter is set by the music syncs 0x10 .. 0x1f and drops by the refreshes since the last frame). In place, per row of 320, per channel:

```
out[x] = trunc(sum(in[i] for i in max(0, x - r) .. min(319, x + r)) * k)
k = chop(1 / chop(2r + 1)) for a full window ([0x45abd8]), 1/n from 0x4b9218 where the window is cut at the row ends
r = 0: nothing; the output's top byte is 0
```

  It is a horizontal blur only (no vertical pass), radius random per frame. The end of frame's other operations (flash, brightness, zoom pulse, line jitter, conversion, page flip) are in notes-core.md.
- The raster has no fade of its own: fades are the end of frame's level (core) and the writer's blends.
- Whole frame and endings: the fillers touch only the pixels inside their triangles and the blits only their rectangles; whether a frame is overwritten completely, and how a part ends, is decided by the parts (scenes, fx2d and writer notes). Nothing in this scope carries over from one part to the next except the two draw buffers' contents (which tvfin's feedback and piikit2's copy read) and the fog tables (rebuilt by the next part that sets fog).

## 7. Time bases and random numbers

The raster has no state of its own between calls: every pixel follows from the inputs of the call (vertices, textures, the sprite record, the tables) and from what is already in the colour and z buffers. The tables change only when a part calls vtable +0x48 (fog, at its set-up). The blur radius takes one `rand()` per drawn frame while the blur counter is above 4; the number of frames drawn decides the sequence (core, scenes-a 6.4). Per drawn frame without dt: the feedback filler (previous frame) and the alternation of the two draw buffers: tvfin's screen shows the frame drawn one iteration before, whatever its time.

## 8. Rendering shortcuts and what to keep (for the GPU remake)

- **Rasterisation.** The fill rule (top-left, pixel centres at integers, clip at -0.5 / 319.5 and -0.5 / 199.5) is the GPU's; scale the coordinates to the output resolution and draw the triangles as they are. Drop the 16.16 truncations of the edges (`fist` of x, the per-row integer steps).
- **Texture coordinates.** Perspective-correct everywhere (the original's 16-pixel blocks and affine small polygons are approximations of it): `u_gl = u * (w - 0.2) / w`, `v_gl = v * (h - 0.2) / h` reproduces the original's mapping exactly for nearest sampling (texel i covers [i, i + 1)), with repeat wrapping; use filtered reads of the upscaled textures. The bump-displaced environment (filler 7) offsets B's coordinates by (du, dv) texels of B: compute du, dv from the bump map's heights per texel of the original (a height map read through indices: keep it computed from the original, filtered for the remake) and sample B filtered at the displaced coordinate (wrap 256).
- **Depth.** The original tests the camera z interpolated linearly in screen space with 16-bit precision over 0 .. F (F / 65536 units per step). A standard GPU depth test (1/z interpolation) agrees everywhere except where surfaces intersect or nearly touch; to reproduce the original's intersection lines exactly write `gl_FragDepth` from a `noperspective` varying of z / F. Keep the z test of the additive and feedback variants as the original does (test, and write except for additive).
- **Gouraud.** `colour = texel * light / 256` per channel with the light interpolated in screen space (`noperspective`), light 0 .. 250 from the engine; the original truncates the light to steps of 4 and the product to an integer: evaluate continuously. The blue lag: drop.
- **Fog.** `c + (fog - c) * (a + (b - a) * clamp(z / F, 0, 1))`, continuous in depth (the original steps it in 64 levels of `trunc(63 z / F)`); applied after the gouraud shade.
- **Averages (fillers 5, 7).** `(A + B) / 2` per channel; the original drops each low bit first (a difference of at most 1 / 255): evaluate exactly.
- **Feedback.** Draw tvfin's screen from the previous drawn frame's picture (keep a copy of the last frame's 320 x 200 picture at output resolution), sampled at `(u * 317.5 + 64, v * 197.5)` in original pixels, continuing on the next row past x = 320 (the 64-pixel shift is part of what is on the screen); the v-carry lag is a 1-pixel artefact: drop. The source is the frame drawn before, so this is frame-rate dependent (capture: tvfin's frame rate).
- **Sprites.** Additive blits with filtered, sub-pixel placement at the scaled size; `dest + colour * index / 128` (mode 3: the original first reduces the colour to 6 bits, `colour >> 2`, and truncates the product), `dest + colour` where the mask is set (mode 4: use the mask's coverage as a weight in the remake), clamped at 1.0. Keep the saturation (it is visible on bright flares).
- **Blur.** The horizontal box blur of radius r is part of the look on the sync hits; at a higher resolution use a box (or a Gaussian of the same variance, `((2r + 1)^2 - 1) / 12` original pixels squared) horizontally only, with the same per-frame random radius.
- **Grain that stays.** None in this scope: the fillers add no noise or dither. Texture patterns are the textures' own.

## 9. Use per part

From `plug_count.py` runs of 7 .. 13 frames from each snapshot (calls per drawn frame). "big / small" are the perspective and affine loops.

| part (frame routine, snapshot) | polygons per frame: filler, variant, loops | sprites per frame | other |
|---|---|---|---|
| space2 (0x403f68, f432) | 23: filler 1, plain 32-bit texels; big 0x43e89c 21, small 0x43edf7 2 | none (0x414180 runs, no flare light) | blur 0.8 (end of frame) |
| forcemap (0x406528, f2236) | none | | |
| room3 (0x402040, f3083) | 535: filler 1, 8-bit, gouraud + fog; big 0x43dc8e 288, small 0x43e315 246 | glows mode 3: 4, lens elements mode 4: 11; point tests 15 | |
| dmoykk2 (0x407bac, f3917) | 512: filler 5, big 0x44177c | | blur 1 |
| hallu (0x4017d8, f4776) | 228: filler 1 (8-bit and 32-bit texels), gouraud; big 0x43d0f8 72, small 0x43d73f 156 | particles (scenes-a; none drawn in these frames); point tests 22 | blur 0.9 |
| piikit2 (0x40245c, f5412, f6047) | 645 / 486: filler 1 gouraud (and filler 4 environment, 29 at f5412); mostly small 0x43d73f | the feedback copy 0x436c15: 1 | point tests 171 (f6047) |
| hallu again (f5623) | 426: filler 1 gouraud 349, filler 4 77; big 173, small 253 | mode 3: 3, mode 4: 9.5 (the particle lights' lens flares); point tests 85 | |
| meta1 (0x407578, f6469) | 0.8: filler 5 (big 0x44177c; 9 polygons in 11 frames) | | |
| holemap (0x403bc4, f7317) | none | writer: 8-bit subtract 0x436ff8: 1 | blur 1 |
| fil (0x4084a8, f8143) | 125: filler 5 (the 2D field as polygons) | writer 0x436ecc: 1 | |
| mulju (0x404f28, f8398) | none | writer 0x436ecc: 1 | |
| mefis (0x408d80, f8636) | none | writer 0x436ecc: 1 | blur 0.4 |
| blob (0x408ac8, f8822) | 127: filler 7, big 0x44224c | writer 0x436ecc: 1 | |
| ball2 (0x407f08, f9053) | 280: filler 4 environment, gouraud; small 0x43d73f 273, big 0x43d0f8 6 | writer 0x436ff8: 1 | |
| tvfin (0x4045b8, f9901) | 82: filler 1 gouraud 40, filler 4 (flags 0xc4) 37, feedback 5; big 0x43d0f8 65, small 0x43d73f 13 | point tests 6 | blur 1.1 |
| metamap (0x4069bc, f10748) | 297: filler 7, big 0x44224c | writer 0x436ecc: 1; point tests 54 (not from 0x414180) | clear 1, blur 0.8 |

None of the 3D parts' polygons has the transparent bit, so the transparent list is empty in the whole demo; additive, flat, bilinear and fog-only polygons do not occur.

## 10. Pictures and textures

The raster reads every texture as colour through its palette (or as 32-bit texels), except: the bump map (Bump.png / MORBUMP.PNG, an 8-bit height map converted at load time into gradient pairs: read through indices, stays computed from the original), Glow.PNG and Particle.png (the index is the brightness of an additive sprite: an upscale must keep index = brightness), lens.png (only "index != 0" matters: a mask), and the writer's grey palette pictures (index as a grey level). Which picture is what (drawn, rendered, photograph) is in the scenes, fx2d and writer notes.

## 11. Verification

All from `hyper/re/models/raster` (README there), with the emulator's captures of the snapshots' runs. "0 differences" means every 32-bit pixel of the colour buffer, including the top byte, and every z-buffer entry the call wrote are equal.

| check | capture | what is drawn | result |
|---|---|---|---|
| `raster_model.py runs/fc432` | space2, one flush | 21 big + 2 small plain 32-bit texture polygons, 58084 pixels | 0 differences |
| `raster_model.py runs/fc3083` | room3 | 287 big + 249 small gouraud + fog, 63995 pixels | 0 |
| `raster_model.py runs/fc3917` | dmoykk2 | 512 filler-5 polygons, 48875 pixels | 0 |
| `raster_model.py runs/fc4776` | hallu | 72 big + 150 small gouraud (8-bit and 32-bit texels), 28927 pixels | 0 |
| `raster_model.py runs/fc5412` | piikit2 | 10 big + 549 small gouraud, filler 4, 5345 pixels | 0 |
| `raster_model.py runs/fc8822` | blob | 114 filler-7 polygons, 22403 pixels | 0 |
| `raster_model.py runs/fc9053` | ball2 | 6 big + 279 small filler-4 gouraud, 20760 pixels | 0 |
| `raster_model.py runs/fc9901` | tvfin | 65 big + 10 small gouraud, 5 feedback, 62851 pixels | 0 |
| `raster_model.py runs/fc10748` | metamap | 273 filler-7 polygons, 36326 pixels | 0 |
| the same with other arithmetic (`--mode`) | fc432, fc3083 | | fc432: near24 35 pixels (and 87 z entries), near64 25, chop53 25; fc3083: chop53 12 pixels and 7 z entries: the 24-bit chop is required |
| the blue lag removed | fc3083, fc4776 | | 4255 / 2288 pixels differ |
| the feedback without the 64-pixel offset / with an exact v carry | fc9901 | | 17202 / 3897 pixels differ |
| `sprite_model.py runs/bb1 .. bb12, b3083a, b3083b` | room3's flares | mode 3 (7 x 8 .. 19 x 18), mode 4 (12 x 12 .. 32 x 32), culled ones | 0 (32-bit) |
| `sprite_model.py runs/b5412` | piikit2's feedback copy, 160 x 100, 32-bit image mode 2 | 1470 pixels | 0 in 24 bits (the top byte is leftover register bits) |
| `sprite_model.py runs/b8636` | mefis, the writer's 8-bit picture 317 x 130, grey add | 12023 pixels | 0 (32-bit) |
| `sprite_model.py runs/b7317` | holemap, the writer's 8-bit picture 320 x 90, grey subtract | 10832 pixels | 0 (32-bit) |
| `blur_model.py runs/blur432` | space2's end of frame, r = 19 | 12517 pixels | 0 (32-bit) |
| `tables_check.py runs/fc3083` | room3's memory | T1, T2, T8, 0x4a9218, 0x4b9218 (1/n with the chopped division), the three fog tables (49152 entries) | equal to the formulas of section 2 |

Read from the code only (no part uses them, so no capture shows them): the additive, plain 8-bit, fog-only and bilinear polygon variants, the flat and two-texture fillers, texture-source sprite mode 2 and the image modes 0 and 1.

## 12. Not determined

- Parts after metamap (47:00): the capture had not reached them; a later part's use of anything in section 3.9 would show up as a new line of `plug_count.py`.
- The 128 x 256 table at 0x4a1218 has no reference in the code (core describes its contents).
- The rotated sprite path: whether the authors meant 0x425560 to call a filler (it sets up a texture of the sprite's material) cannot be told; it draws nothing.
- The bilinear loops (0x43fb5c, 0x4402ba, 0x44091a, 0x4410c6) were read only far enough to see the four texel reads and the 3-bit weights; they are not modelled (unused).
