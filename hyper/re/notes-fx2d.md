# Scope "fx2d": holemap, mulju, forcemap, mefis, metamap

Routines: holemap 0x402e00 .. 0x403dd0 (initialiser 0x402e00, start-up 0x402e50, end 0x402f7c, frame 0x403bc4, raytrace 0x4032a4), mulju 0x404af4 .. 0x405030 (0x404af4, 0x404b44, 0x404bac, frame 0x404f28, grids 0x404c24), forcemap 0x406270 .. 0x40659c (0x406270, 0x40629c, 0x4062f4, frame 0x406528, grids 0x406350), metamap 0x40659c .. 0x40727c (0x40659c, 0x406620 with 0x406814, end 0x406a78, frame 0x4069bc, field 0x406ac0, particle emitter 0x406d48, particle mover 0x40706c), mefis 0x408b60 .. 0x409615 (0x408b60, 0x408c9c, 0x408d0c, 0x408d20, frame 0x408d80, block mixer 0x4094c4). The shared 2D routines these parts call are described here too, by what they compute (section 1): the 8x8 grid mapper 0x417db4, the shade tables 0x417bd4 and 0x4179e0, the combiners 0x417d0c / 0x417fb2 and 0x417d24 / 0x4181ef, the polynomial solvers 0x418548 / 0x4185c4 / 0x4187f8 (only holemap uses them). The engine's camera, beISO metaballs and particle system are the engine and scenes-a scopes'; section 6 lists what metamap gives them.

Names: **n** = [0x45db9c], the refreshes since the part's frame routine was set (0x40129c and 0x40128c both reset it to 0); **dt** = [0x498944] = [0x498948] x 0.0142857143 (refreshes since the last frame / 70, a float). Holemap, mulju and mefis read n from memory again for each grid point, so when the refresh interrupt comes during a frame's grid computation the rest of that grid uses n + 1 (a "counter tear", seen in the holemap and mefis dumps, sections 2 and 7); the remake uses one n per frame. **record k** = record k of `full.frames` / `full.ticks`. Pixel coordinates are in the 320 x 200 picture. Texel coordinates are in 256 x 256 textures, wrapping.

**The FPU.** The program runs with the x87 control word 0x1c7f (all four snapshots): **24-bit precision, rounding toward zero** (main sets the chop mode with 0x40c010 and clears the precision bits with `and 0xfcff`). So every `fistp` truncates toward zero, every add / multiply / divide / square root rounds its result to a float's 24-bit mantissa (toward zero), and the transcendental instructions (fsin, fcos, fpatan) give full precision. Holemap's raytrace alone runs at 64-bit precision (0x403cf1 sets `or 0x300`, 0x403d15 clears it again). The models in `models/fx2d/` imitate this with float64 arithmetic rounded toward zero to float32 after each step (`fx2dlib.f32z`).

**Where they draw.** Holemap, mulju, forcemap and mefis write the engine's current back buffer (engine vtable +0x10 returns `[engine + 0x3c + 4 * [engine + 0x50]]`, a 320 x 240 x 32-bit buffer) from its first byte: 320 x 200 pixels of 0x00RRGGBB, lines 0 .. 199 of the buffer, every pixel every frame. The screen shows them in lines 20 .. 219 (checked: the forcemap model equals capture rows 20 .. 219 exactly; rows 0 .. 19 and 220 .. 239 are black). Nothing of the previous frame or the previous part survives under them. Then the writer's per-frame draw 0x405a48 (sprites, flashes; notes-writer.md) and the engine's end of frame (vtable +0x2c). Metamap draws through the 3D engine (section 6).

**Verified** (models in `models/fx2d/`, README there):

- forcemap: the model equals `full.frames` pixel for pixel (64,000 of 64,000 pixels) in every checked record without writer overlays (records 2280 .. 2420, n = record's counter - 1); with the writer's sprite 16 on screen (from 10:00) the differing pixels are exactly the sprite's 30,428 pixels.
- holemap: camera recurrence bit-identical over 24 frames of an emulator dump; grids equal at the texel level; frames built from the program's grids equal its frame buffer.
- mulju and mefis: model frames equal the emulator's frame buffers before the writer to 0 .. 3 pixels of 64,000 (mefis: except frames with a counter tear); mefis's second run equals the capture to 0 or 1 pixel.
- metamap: the field function 0x406ac0 (balls, rand(), 17^3 field) and the particle emitter 0x406d48 bit-identical over the first 34 frames of the part (emulator dump), the start-up's ball positions reproduced from the measured seed 0x5c2dca63. Details and what was not run: section 7.

---------------------------------------------------------------------------------------------------------------

## 1. Shared 2D machinery

### 1.1 Textures and tables

All ten pictures of this scope are 256 x 256 PNGs with a palette (colour type 3, 8 bits). The loader 0x416114 keeps the indices (bitmap +0x14, one byte per texel, row-major, 256 per row) and the palette (bitmap +0x18, 256 entries of 4 bytes **B, G, R, 0**, so an entry read as a 32-bit word is the pixel 0x00RRGGBB). The bitmap object: +0 width, +4 height, +8 size, +0xc 2, +0x10 8 (bits), +0x14 pixels, +0x18 palette, +0x20 pixels again.

The effects read the **indices** through 8x8 grids and make colours from the palette through these tables (at [0x56a314 + 4 g], g = 0 .. 7, flag [0x56a334 + 4 g]; 0x417d4c(g) frees one):

- **0x417bd4(bitmap, g)**, "half" table, 64 levels x 256 colours of 32-bit pixels (0x10000 bytes): `T[s][c].ch = pal[c].ch * s >> 7` for each of B, G, R (s = 0 .. 63), byte 3 = 0. Level 63 is 63/128 of the colour: two such tables added give at most full brightness. Used by holemap and mulju.
- **0x4179e0(bitmap, g)**, "full" table, 128 levels (0x20000 bytes): levels 0 .. 63: `pal.ch * s >> 6`; levels 64 + s: `min(255, pal.ch + ((255 - pal.R) * s >> 6))` for each channel: a fade towards white, but the amount added to all three channels comes from the **red** channel's distance to 255 (a bug: blue and green are lifted by red's complement). Forcemap and mefis use it; forcemap only reaches levels 0 .. 63 (darkening), mefis does not use it at all (it builds table 0 from forcemao.png and never reads it).

For the remake: `T[s][c] = pal[c] * s / 128` (or `/ 64`) is linear in the colour, so the remake samples the (upscaled) RGB texture and multiplies by the level as a continuous float; the truncations to 8 bits and the 64 steps of s are quantisation to drop.

### 1.2 The 8x8 grid mapper 0x417db4

In: ebx = texture indices (256 x 256 bytes), esi = grid of 26 rows x 41 columns of (u, v) pairs (8 bytes, row-major, 0x148 bytes per row), edi = a 320 x 200 byte buffer. Out: the buffer of texture indices. Grid point (c, r) belongs to pixel (8c, 8r); u and v are **8.24 fixed point texel coordinates**: the texel is the top byte, so they wrap at 256 texels by 32-bit overflow. Self-modifying hand-written assembler; it draws block column by block column (40 x 25 blocks of 8 x 8).

```
for bx in 0..39, by in 0..24:                      // block (8bx, 8by)
    for e in u, v:                                  // 32-bit wrapping arithmetic
        dL.e = (G[by+1][bx].e - G[by][bx].e) >> 3            // arithmetic shift
        dR.e = (G[by+1][bx+1].e - G[by][bx+1].e) >> 3
    L = G[by][bx], R = G[by][bx+1]
    for j in 0..7:
        L += dL; R += dR                            // stepped BEFORE the line: line j uses (j+1)/8 of the way down
        u = L.u >>> 16; du = (R.u - L.u) >> 19      // 8.8 fixed point: start logical shift, step arithmetic
        v = L.v >>> 16; dv = (R.v - L.v) >> 19
        for i in 0..7:
            buf[(8by + j) * 320 + 8bx + i] = tex[((v >> 8) & 255) * 256 + ((u >> 8) & 255)]
            u += du; v += dv
```

So each pixel is a bilinear interpolation of the 4 grid points around it, with these approximations, all of which the remake evaluates exactly instead (the effect's function per pixel, filtered texture reads):
- the grid is 8 x 8 pixels, the coordinate functions are only evaluated at its points;
- **line j of a block uses the left and right edges at (j + 1) / 8**, not j / 8: the whole picture is sampled one pixel lower than the grid says (pixel row y shows the function at grid row (y + 1) / 8); pixels in a row use the left edge exactly (i / 8);
- 8 fractional bits along the span (u, v >>> 16 and the step >> 19 truncate), nearest-neighbour texels;
- the interpolation of a wrapping coordinate takes the 32-bit difference, i.e. the shorter way round modulo 256 texels.

### 1.3 The shade combiners

- **0x417d0c(fb = eax, buf = edx, shade grid = ebx, g = ecx)** → 0x417fb2: one layer. The shade grid is 26 x 41 32-bit levels in 8.24 fixed point (0xa4 bytes per row), interpolated over the 8 x 8 blocks exactly like a grid coordinate above (edges stepped first, `>>> 16`, step `>> 19`); the level is its integer byte: `fb[p] = T_g[level][buf[p]]`.
- **0x417d24(fb = eax, buf0 = edx, buf1 = ebx, shade grid = ecx; stack: g0, g1)** → 0x4181ef: two layers with one shade: `fb[p] = T_g0[level][buf0[p]] + T_g1[level][buf1[p]]`, a 32-bit add without saturation (each channel of a "half" table is at most 255 * 63 >> 7 = 125, so the sum cannot carry).

Both write `fb[y * 320 + x]` for y = 0 .. 199 (the back buffer's first 200 lines, see "Where they draw" above). The level is an 8-bit integer per pixel (bilinear over the 8x8 block, truncated): the remake interpolates (or evaluates) the shade continuously.

---------------------------------------------------------------------------------------------------------------

## 2. Holemap (33:00 .. 34:56)

**What it draws.** A raytraced flight down into a funnel: the surface of revolution `x^2 + z^2 = 64 + 1e-5 y^4` (radius 8 at y = 0, 32.6 at y = 100, 506 at y = 400), textured with holemap0.png (glossy metal blobs, wrapped twice around and scrolling outward along the radius), plus holemap1.png (a chrome sphere reflecting a landscape, on black) mapped onto a sky sphere around each grid point and **added** on top, both darkened with distance. The camera circles the axis while sinking and closing in, looking 200 units down the axis, with a growing roll. Entry 89 (33:00, record 7317, after meta1's end 0x407640) starts it, entry 102 (34:56) ends it. In the capture the writer covers most of it: a white flash (entry 91) and the full-screen sprite 17 at 33:00, a lyric card (sprites 19, 20, 21), sprite 17 fading out and 18 fading in over 150 refreshes at 34:00 (entries 90 .. 101; notes-writer.md).

**Load (0x402e00).** holemap0.png → [0x4708e0], holemap1.png → [0x4708e4].

**Start-up (0x402e50).** Per-refresh routine 0x402fe8 (empty), frame routine 0x403bc4; half table 0 from holemap0's palette, half table 1 from holemap1's; a camera object [0x475c68] (0xc8 bytes, beCAMERA constructor 0x4149d0; FOV 80 through 0x4153a4, not used by this part); buffers [0x4708e8], [0x4708ec] (64,000 bytes); the four camera-space corners at 0x475c38: (-1.6, 1, 1.2), (1.6, 1, 1.2), (-1.6, -1, 1.2), (1.6, -1, 1.2) (top left, top right, bottom left, bottom right); camera position (0, 400, 0) (overwritten by the first frame).

**The camera (frame routine 0x403bc4, per drawn frame).** State in initialised data: Y = [0x454d80] (600.0), R = [0x454d7c] (300.0); in the BSS: angle a = [0x4708d8] (int, 0), roll = [0x4708dc] (float, 0). Not reset by the start-up (the part runs once).

```
k     = 1 + n * 0.002                              // float
a     = (a + trunc(k * 2.1)) & 1023                // per frame, NOT scaled by dt
Y    -= dt * 30.1 * k                              // dt = [0x498944] = refreshes since the last frame / 70
R    -= dt * 20.1 * k;  if (R <= 1) R = 1
roll += dt * k * 0.2
ang   = a * pi / 512
pos   = (R cos ang, Y, R sin ang);  target = (0, Y - 200, 0)
camera_lookat(cam, pos, target, roll)              // 0x4152dc with 0x413244
```

The look-at (engine scope; what it gives): f = normalize(target - pos); right = (f.z, 0, -f.x) / |(f.x, f.z)|; up = (-a f.y, a f.x + b f.z, -b f.y) with a, b = f.x, f.z / |(f.x, f.z)|; then the roll: right' = cos(roll) right + sin(roll) up, up' = cos(roll) up - sin(roll) right (0x4152dc drops the terms with right.y = 0); the camera matrix rows (+8 .. +0x28) are right', up', f and its position (+0x2c) is pos. A camera-space point V goes to the world point `V.x right' + V.y up' + V.z f + pos`.

Time bases: Y, R and roll step with dt, linear in it but with k = 1 + 0.002 n taken at each frame's n. With one frame per refresh, Y(N) = 600 - (30.1 / 70) sum_{m=1..N} (1 + 0.002 m) = 600 - 0.43 (N + 0.001 N (N + 1)), R(N) = 300 - 0.2871 (N + 0.001 N (N + 1)), roll(N) = (0.2 / 70) (N + 0.001 N (N + 1)); the continuous forms (N + 0.001 N^2) differ by 0.00043 N units, nothing visible. The part lasts 826 refreshes (records 7317 .. 8143): Y goes from 600 to about -49 (passing the funnel's throat at y = 0, radius 8), R reaches its floor of 1 at n = 640 (the camera then sits on the axis), the roll reaches 4.31 rad. Model values at one frame per refresh: n = 100: Y 552.65, R 268.38; n = 300: Y 432.16, R 187.92; n = 500: Y 277.27, R 84.49; n = 600: Y 186.93, R 24.17.

The **angle a is frame-rate dependent**: it advances trunc(2.1 (1 + 0.002 n)) / 1024 of a turn per drawn frame: 2 for n < 215, 3 for n < 453, 4 for n < 691, then 5. At one frame per refresh that is 70 x 2 / 1024 = 0.137 turns per second at first, 0.342 at the end. The capture (full.ticks, draws column) draws 775 holemap frames in its 826 refreshes: the first at n = 2 (record 7319; the draw in record 7317 is meta1's last frame, drawn before the script entries of that main-loop iteration), then one per refresh except 52 intervals of two refreshes, after the frames with n = 3, 5, 7, 9, 12, 14, 16, 18, 21, 23, 25, 27, 30, 33, 35, 38, 40, 44, 47, 49, 53, 56, 59, 66 (while the writer's white flash and full-screen sprite fade in) and n = 446, 450, 455, 459, 464, 469, 474, 479, 483, 488, 492, 498, 503, 507, 513, 519, 524, 530, 536, 542, 548, 554, 560, 566, 572, 578, 583, 589 (the writer's cross-fade at 34:00); the last frame is drawn in record 8143, in the main-loop iteration whose script entries then end the part. These are measured from the capture; with them the remake reproduces a exactly (a = the sum of trunc(2.1 (1 + 0.002 n_f)) over the drawn frames n_f up to n). Y, R and roll do not depend on the frame steps beyond the k(n) sampling.

**The counter tears.** The raytrace reads n for each grid point (the v term `r - (n << 16)`), and the refresh interrupt can advance n while the grid is being computed: in the emulator's dumps the later grid points of 4 of 24 frames used n + 1 (the split at grid points 467 .. 569 of 1066). The texture then jumps by one texel along the radius between two parts of the screen for one frame. An artefact of the machine's speed: the remake uses one n per frame.

**The raytrace (0x4032a4, at 64-bit FPU precision).** The grid is 41 x 26 points, rows from the top:

```
W[i] = corner[i] transformed to the world (floats)
dl = (W2 - W0) * (1/26);  dr = (W3 - W1) * (1/26)        // float constants 0.0384615, 0.0243902
L = W0;  R = W1
for row in 0..25:
    step = (R - L) * (1/41);  P = L
    for col in 0..40:
        D = normalize(P - eye)                             // floats
        t = smallest root > 0 (and < 1e11) of the quartic below, else 1e11
        H.x = P.x + t D.x;  H.y = P.y + tf D.y;  H.z = P.z + tf D.z      // tf = t rounded to a float
        u = trunc(float(atan2(H.x, H.z) * 2^24 / (2 pi)))  // angle around the axis, 2^24 per turn
        r = trunc(float(sqrt(H.x^2 + H.z^2) * 65536))      // distance from the axis, 16.16
        HOLE[row][col] = (u << 9, (r - (n << 16)) << 8)    // texel u = 512 per turn (2 repeats), v = r - n
        s = 360400 - tf^2 - 0.8 (eye.y - H.y)^2            // float
        if (!(s > 0)) s = 1;  if (s >= 360000) s = 360000
        SHADE[row][col] = clamp(trunc(s * 4128768 / 360000) << 8, 0x1000000, 0x3f800000)   // level 1 .. 63
        S = P + 500 D                                      // the sky "sphere": 500 units from P along D
        SKY[row][col] = (trunc(atan2(S.x, S.z) * 2^24 / (2 pi)) << 9,
                         trunc(float(S.y * 2^24 * 0.002)) << 9)   // texel u: 512 per turn, v: 1.024 per unit of height
        P += step
    L += dl;  R += dr
```

The quartic: along the ray eye + t D, `1e-5 y^4 - x^2 - z^2 + 64 = 0` gives `a4 t^4 + a3 t^3 + a2 t^2 + a1 t + a0` with a4 = 1e-5 Dy^4, a3 = 4e-5 Dy^3 Oy, a2 = 6e-5 Dy^2 Oy^2 - Dx^2 - Dz^2, a1 = 4e-5 Dy Oy^3 - 2 Dx Ox - 2 Dz Oz, a0 = 1e-5 Oy^4 - Ox^2 - Oz^2 + 64 (O = eye; stored as doubles). If |a4| > 1e-8 the quartic is divided by a4 and solved by 0x4187f8 (closed form: the resolvent cubic 0x4185c4, then two quadratics, with tolerances of 1e-5 on the discriminants); else if |a3| > 1e-8 the cubic 0x4185c4; else if |a2| > 1e-8 the quadratic 0x418548 (`x^2 + b x + c`: discriminant |b^2 - 4c| <= 1e-5 counts as 0, negative gives no root); else no root. A ray that runs close to the axis direction never meets the wall (its distance from the axis grows linearly, the funnel's radius like y^2): no root, t = 1e11, shade level 1, so those pixels are (holemap0 + holemap1 colours) / 128, at most 3 per channel: black. That is the dark hole in the middle late in the part: with the model camera at one frame per refresh, 1 grid point has no hit at n = 600, 4 at n = 700, 88 at n = 800 (the camera then sits on the axis below the throat, looking down it); before n = 600 every ray hits. The texture coordinates at those points come from H = P + 1e11 D, which does not matter at level 1.

Notes on the raytrace, all of which the remake keeps as the geometry but evaluates per pixel:
- The ray starts at the eye but the hit point is computed from the grid point P = eye + (corner-plane point): H = P + t D, which is the ray's point at t + |P - eye| (|P - eye| is about 2 units): the texture lookups are shifted by that much along the ray. The shade uses t itself. A small quirk; reproduce it (it is a shift of up to 2 units on a 500-unit scene: invisible) or not.
- The sky term solves `t^2 + 2 (0 . D) t + |0|^2 - 250000 = 0` (a sphere of radius 500 around the world origin, but with the ray starting at the origin): t is always 500, so the sky point is simply S = P + 500 D. The sky texture therefore moves with the camera position and turns with its direction: it is not a fixed environment.
- The grid spans the screen in 41 and 26 steps but has only 41 x 26 points: the last column is 40/41 of the way from the left corners to the right ones, the last row 25/26 of the way down. In camera space pixel (X, Y) looks along (-1.6 + 3.2 X / 328, 1 - 2 Y / 208, 1.2) (with the mapper's line shift, Y + 1 instead of Y): the view axis meets the screen at pixel (164, 104), not at its centre; the left edge is at atan(1.6 / 1.2) = 53.1 degrees from the axis.
- The routines 0x403008 (the sphere) and 0x4030b0 (the funnel) are the same intersections as functions; nothing calls them (0x4032a4 has them inlined).

**Colour.** The frame routine then maps holemap0.png with the HOLE grid and holemap1.png with the SKY grid (0x417db4) and adds them with the shade (0x417d24, tables 0 and 1): `pixel = (holemap0[hole texel] + holemap1[sky texel]) * level / 128`, level = 63 s / 360000 clamped to 1 .. 63 (s as above): full brightness (63/128 of each texture, so the sum of two textures) near the camera, black at about 600 units. Then the writer and the end of frame.

**Shortcuts to evaluate exactly**: the 8x8 grid and its bilinear interpolation of u (including across the angle's wrap: the 32-bit difference takes the short way, so the seam is handled), v and the shade (the funnel's texture compresses strongly toward the hole's centre, where the interpolation is coarse), the line shift, the 64 shade steps, nearest texels. Both pictures are textures (4x upscale); holemap1 is used as a texture, not as a reflection map.

**Ends** at 34:56 (entry 102, 0x402f7c): clears the routines, frees the two buffers, deletes both bitmaps and the camera (virtual destructor), frees tables 0 and 1, sets the FPU's precision bits to 24-bit again. Fil's start-up (0x408060, entry 103) follows in the same iteration; the last holemap frame stays on screen until fil's first frame.

## 3. Mulju (35:58 .. 37:02)

**What it draws.** Two warped textures added together and shaded: mulju00a.png (green concentric pentagon-like bands) turned and scaled by a five-lobed, pulsing radial factor, and mulju00b.png (red and purple soft blobs) in polar-like coordinates that ripple outward; the shade is a soft pattern of horizontal and vertical waves, brighter where the first warp contracts. Entry 111 (35:58, after fil's end 0x4081d4) starts it, entry 114 (37:02) ends it, mefis follows in the same iteration. The writer shows sprite 23 over it (entries 108 .. 112).

**Load (0x404af4).** mulju00a.png → [0x475cfc], mulju00b.png → [0x475d00].

**Start-up (0x404b44).** Per-refresh routine 0x404bf0 (empty), frame routine 0x404f28; half table 0 from mulju00a's palette, half table 1 from mulju00b's; buffers [0x475d04], [0x475d08] (64,000 bytes each).

**Frame (0x404f28).** 0x404c24 (grids), 0x417db4(mulju00a, grid 0x476db4 → [0x475d04]), 0x417db4(mulju00b, grid 0x478f04 → [0x475d08]), 0x417d24(back buffer, [0x475d04], [0x475d08], shade grid 0x475d0c, tables 0 and 1), writer, end of frame.

**Grids (0x404c24)**, for grid rows j = -13 .. 12 and columns i = -20 .. 20 (grid point (i + 20, j + 13), i.e. pixel X = 8 (i + 20), Y = 8 (j + 13)), with x = i + 0.5, y = j + 0.5 (so x = X / 8 - 19.5, y = Y / 8 - 12.5; the effect's centre x = y = 0 is at pixel (156, 100), shown at (156, 99) because of the mapper's line shift):

```
a   = n * 0.02;  sa = sin(a);  ca = cos(a)              // floats
phi = atan2(x, y)                                     // 0x417d81: fpatan(st1 = x, st0 = y): angle from +y towards +x
rho = cos(2 phi + 0.04 n) * 1.5 + sin(0.1 n + 3 phi) + 2.5          // 0 .. 5
U   = rho * (x ca - y sa);   V = rho * (x sa + y ca)
G0  = (trunc(U * 327680) << 8, trunc(V * 327680) << 8)  // 327680 = 5 * 65536: 5 texels per unit of U, V
r   = sqrt(x*x + y*y)                                 // a table square root, see below
U2  = cos(0.03 n + 3 phi) * 2 * r
V2  = sin(0.3 r + 0.07 n) * 4 r + 0.01 n rho
G1  = (trunc(U2 * 196608) << 8, trunc(V2 * 196608) << 8)  // 196608 = 3 * 65536: 3 texels per unit
L   = 0.2 (cos(0.07 n + 0.2 y) + 1) + 0.2 (sin(0.03 n + 0.1 x) + 1)  // 0 .. 0.8
s   = L * 40 * 65536 + (5 - rho) * 20 * 65536 * L                  // = 65536 * L * (140 - 20 rho)
S   = trunc(clamp(s, 65536, 4128768)) << 8              // level 1 .. 63 (clamp done on the float's bits)
```

In texels: mulju00a at (5U, 5V), mulju00b at (3U2, 3V2), level = clamp(L (140 - 20 rho), 1, 63), pixel = (mulju00a colour + mulju00b colour) x level / 128.

- `3 phi` is computed once at 24-bit precision and reused for the sine in rho and for U2's cosine.
- The square root is the table square root at 0x404d80: the exponent is halved arithmetically and the mantissa comes from a 4,096-entry table (0x490140, built at start-up by the routine around 0x4097e0), indexed by the exponent's lowest bit and the top 11 bits of the mantissa: about 12 bits of precision. The remake uses an exact square root.
- U2 is in effect a second polar warp: angle-like term 2r cos(3 phi + ...) across, radius-based ripples 4r sin(0.3r + ...) along.

**Time base.** n only (refreshes since 35:58, exact). No random numbers.

**Shortcuts to evaluate exactly**: as forcemap (grid, line shift, levels, nearest texels), plus the table square root. The warp is strongly non-linear near the centre (phi is undefined at the centre and the 5-lobed rho changes fast), where the 8x8 grid's bilinear interpolation shows as visible blocks: the exact per-pixel evaluation will look smoother there. Both textures get 4x upscales.

**Ends** at 37:02 (entry 114, 0x404bac): clears the routines, frees the two buffers, deletes both bitmaps, frees tables 0 and 1. The last mulju frame stays on screen until mefis's first frame (mefis's start-up runs right after, entry 115).

## 4. Forcemap (9:00 .. 13:00)

**What it draws.** forcemap.png (orange glows joined by thin veins on brown) mapped 1:1 onto the screen (tiled every 256 pixels across), pulled into swirls around three invisible points that drift across the screen on Lissajous paths; the texture darkens around each point. Script entry 41 (9:00, record 2236, together with space2's end 0x404020) starts it, entry 45 (13:00, record 3083) ends it, room3 follows. In the capture the writer shows sprite 16 over it from 10:00 (entry 43), the red flash of entry 39 is fading over the first 44 records, and a few records are flashed by syncs (notes-writer.md).

**Load (0x406270).** forcemap.png → [0x47b364].

**Start-up (0x40629c).** Per-refresh routine 0x40632c (an empty `ret`), frame routine 0x406528; full table 0 from forcemap.png's palette (0x4179e0); two 64,000-byte buffers [0x47b36c] (used) and [0x47b370] (unused).

**Frame (0x406528).** Grids (0x406350), then 0x417db4(forcemap indices, grid 0x47c41c, buffer [0x47b36c]), 0x417d0c(back buffer, [0x47b36c], shade grid 0x47b374, table 0), the writer 0x405a48, end of frame. 0x406350 also fills a second grid at 0x47e56c with zeros, which nothing reads.

**The three points** (static table at 0x45544c, 3 entries of 0x1c bytes: x, y (written every frame), then the read-only floats fx, fy, phase x, phase y, strength k; the remake reads them from the image):

| e | fx | fy | phase x | phase y | k | k / 65536 |
|---|---|---|---|---|---|---|
| 0 | 0.0081 | 0.007 | 500 | 230 | 671088640 | 10240 |
| 1 | 0.0123 | 0.0084 | 320 | 600 | -335544320 | -5120 |
| 2 | 0.0092 | 0.0064 | 120 | 730 | 167772160 | 2560 |

```
for e in 0..2:                                     // 0x406350, every frame
    px[e] = cos((n + phx[e]) * fx[e] * pi) * 150 + 160
    py[e] = cos((n + phy[e]) * fy[e] * pi) * 90 + 100
for r in 0..25, c in 0..40:                        // grid point at pixel (X, Y) = (8c, 8r)
    su = sv = 0; shade = 4194303.0                  // 0x4a7ffffc = 63.99998 * 65536
    for e in 0..2:
        dx = X - px[e]; dy = Y - py[e]
        d2 = dx*dx + dy*dy + 500
        su += k[e] * dx * (1 / d2); sv += k[e] * dy * (1 / d2)
        q = (d2 + 5000) * 6.66666667e-05            // (d2 + 5000) / 15000
        if (q < 1) shade *= q
    G[r][c].u = trunc(c * 524288 + su) << 8         // 524288 = 8 * 65536: 8 texels per grid step
    G[r][c].v = trunc(r * 524288 + sv) << 8
    S[r][c]   = trunc(shade) << 8                   // grid 0x47b374, 8.24 level
```

In texels and continuous form, for the pixel (X, Y): `u = X + sum_e (k_e / 65536) * dx_e / (dx_e^2 + dy_e^2 + 500)`, `v = Y + sum_e (k_e / 65536) * dy_e / (...)` (a displacement of up to 229 texels at 22 pixels from point 0, so the texture wraps around in the swirls), and `level = 64 * prod_e min(1, (d_e^2 + 5500) / 15000)` (63.99998 in the original; at least 0.367^3 of it), pixel = forcemap colour x level / 64.

**Time base.** n only (refreshes since 9:00, exact). The frame drawn with counter n is in record (counter = n + 1). The capture draws one frame per refresh throughout (845 frames in 846 refreshes). No random numbers.

**Shortcuts to evaluate exactly**: the 8x8 grid with its one-line shift, 8-bit levels in 64 steps, nearest texels, the bilinear interpolation of the displacement (which is far from linear near the points: the original's swirls are visibly polygonal there). The forcemap texture is a texture: 4x upscale.

**Ends** at 13:00 (entry 45, 0x4062f4): clears the routines (0x4012bc), frees both buffers, deletes the bitmap and frees tables 0 and 1. Room3's start-up runs in the same main-loop iteration, after this iteration's forcemap frame was drawn, so the last forcemap frame (drawn in record 3083) stays on screen until room3's first frame.

## 5. Mefis (37:02 .. 37:58 and 40:00 .. 40:50)

**What it draws.** Two warped glow textures, mefis.png (byte for byte the same file as forcemap.png) and forcemao.png (orange-yellow glowing spots on black), combined per 8 x 8 cell by **halftone dot masks**: each cell shows a round dot of one texture in the other, the dot's size set by a light spot that moves across the screen and pulses in size. Full colour, no shading. It runs twice: from entry 115 (37:02, after mulju) until blob's start-up takes the frame routine at 37:58 (entry 118), and again from entry 123 (40:00, 0x408d0c sets its routines again, so n restarts at 0) to entry 125 (40:50, the end 0x408d20), in the middle of ball2's time (ball2 is not drawn then; its set-up 0x407d9c, entry 126, takes over at 40:50: notes-scenes-b.md). The writer shows sprites 24 and 26 over it.

**Load (0x408b60).** forcemao.png → [0x486de0], mefis.png → [0x486ddc]; the mask table (64 masks of 8 x 8 bytes, 0x1000 bytes at [0x486df0]):

```
for e = 32 down to 1:                       // mask k = 32 - e (0 .. 31) and its complement 32 + k
    rad = e * 0.03125 * 8 * 0.68            // (32 - k) * 0.17: 5.44 .. 0.17
    for y in 0..7, x in 0..7:               // pixel centres (x + 0.5, y + 0.5), the cell centre at (4, 4)
        in = sqrt((4 - (x + 0.5))^2 + (4 - (y + 0.5))^2) < rad
        mask[k][y][x] = in;   mask[32 + k][y][x] = !in
```

Mask 0 is all 1 (the corner pixel centres are 4.95 from the centre), mask 31 all 0, mask 32 all 0, mask 63 all 1.

**Start-up (0x408c9c, 37:02; 0x408d0c, 40:00 sets the two routines again only).** Per-refresh routine 0x408d5c (empty), frame routine 0x408d80; builds full table 0 from forcemao's palette (never read); buffers [0x486de4], [0x486de8] (64,000 bytes) and [0x486dec] (0xf0 bytes, only its first byte is used).

**Frame (0x408d80).** Two grids, two grid mappings (0x417db4: mefis.png with grid 0x487e9c into [0x486de4], forcemao.png with grid 0x489fec into [0x486de8]), then per 8 x 8 cell a level and the mixer 0x4094c4, the writer, end of frame. Grids for j = -13 .. 12, i = -20 .. 20 (grid point (i + 20, j + 13), pixel (8 (i + 20), 8 (j + 13)); the centre i = j = 0 is pixel (160, 104), shown at (160, 103)):

```
r  = sqrt(i*i + j*j)                                        // float
// grid 0 (mefis.png)
r2 = r * r
A  = i * (sin(r2 * 0.00034) * 2 + 10)
B  = j * (cos(r2 * 0.0013) + 5)
th = sin(0.7 r + 0.022 n) * 0.6 + sin(0.3 r + 0.116 n) * 0.5
U  = A cos th - B sin th - 256 cos(0.006 n)
V  = A cos th - B cos th - 256 sin(0.007 n)                 // sic: cos, not sin, and minus (not a rotation)
G0 = (trunc(U * 65536) << 8, trunc(V * 65536) << 8)         // 1 texel per unit
// grid 1 (forcemao.png)
A2 = i * (sin(r * i * 0.001) + 6)
B2 = j * (cos(r * j * 0.002) * 2 + 14)
ph = sin(0.003 n + 0.3 r) * 0.3 + sin(0.004 n + 0.3 r) * 0.64 + 0.07 n
U2 = A2 cos(-ph) - B2 sin(-ph) + 256 sin(0.003 n)
V2 = A2 sin(-ph) + B2 cos(-ph) + 256 sin(0.005 n)
G1 = (trunc(U2 * 65536) << 8, trunc(V2 * 65536) << 8)
```

Before the grids the frame routine writes two entries of a forcemap-like point table at 0x4556b4 (stride 0x1c: x = cos((n + 1300 + 40) * 0.0212 pi) * 40 + 160, y = cos((n + 1030 + 40) * 0.0301 pi) * 40 + 100, strength [0x4556cc] = cos((n + 200) * 0.02) * 150 * 2^24 - 150; the second entry at 0x4556d0 with + 20 instead of + 40 and strength [0x4556e8] = cos(0.03 n) * 180 * 2^24 - 140): nothing reads them (rep.py xref finds only these stores), a leftover of forcemap's code.

The second warp turns as a whole at 0.07 rad per refresh (plus a radius-dependent wobble). The first is not a rotation: V uses cos th for both terms, so the texture is sheared and folded as th changes.

**The cell levels and the mixer.**

```
D  = cos(0.034 n + 3.01592895) * 15000 + 17000              // 2000 .. 32000, the spot's size
cx = 160 - 100 cos(0.11 n);  cy = 100 - 90 sin(0.093 n)     // the spot's centre (pixels)
for each cell (X, Y) = (8 bx, 8 by):                        // the cell's top left pixel, not its centre
    dx = (X - 160) + 100 cos(0.11 n);  dy = (Y - 100) + 90 sin(0.093 n)
    lev = trunc(D / (dx*dx + dy*dy + D) * 63)               // 0 .. 63
    m = mask[lev]                                           // byte (lev << 2), times 16: mask lev
    for y, x in 0..7:
        p = (Y + y) * 320 + X + x
        fb[p] = m[y][x] ? forcemao.pal[buf1[p]] : mefis.pal[buf0[p]]   // the palette entry as 0x00RRGGBB
```

So the level is 63 at the spot's centre and 31.5 at the distance sqrt(D). Masks 0 .. 31 show a forcemao dot that shrinks from the whole cell to nothing as the level rises; masks 32 .. 63 a mefis dot that shrinks from the whole cell to nothing. Far from the spot (level near 0) the cells are forcemao, around the distance sqrt(D) (levels 31, 32) mefis, at the centre (63) forcemao again: a ring of mefis dots that widens and narrows with D.

**Time base.** n only (refreshes since 37:02, and again since 40:00). No random numbers.

**Shortcuts and grain.** The 8x8 grids (with the line shift) and nearest texels as in section 1. The halftone is the effect's look and stays: cells of 8 x 8 original pixels, one level per cell computed at the cell's top-left corner, a dot (disc) centred in the cell with radius (32 - k) * 0.17 original pixels for mask k; the remake draws the discs as anti-aliased circles at its resolution and may take the level without truncation (q = 63 D / (d^2 + D) at the cell's corner): for q < 32 a forcemao disc of radius (32 - q) * 0.17 in mefis, for q >= 32 a mefis disc of radius (64 - q) * 0.17 in forcemao. Both textures are textures: 4x upscale (one upscale serves forcemap and mefis).

**Ends.** At 37:58 blob's start-up (0x408580, scenes-b) sets other routines; nothing of mefis is freed. At 40:00 0x408d0c sets the routines again. At 40:50 0x408d20 clears the routines, frees [0x486de4] (not [0x486de8]), deletes both bitmaps, frees the mask table and [0x486dec]; ball2's set-up 0x407d9c (entry 126) follows in the same iteration. Table 0 (built from forcemao) is never freed.

## 6. Metamap (47:00 .. 50:60)

**What it draws.** Not a 2D effect: a 3D scene of the engine. Ten metaballs, large next to the view (radius 440 at 1,000 units from the camera, FOV 78), rise (and some sink) through a fixed view and wrap around, merging into pink, bumpy, shiny blobs on black, polygonised by beISO and drawn with metamap0.png (a photograph of crumpled red paper or cloth) as texture, metaenv0.png (a rendered shiny sphere) as environment map and bump.png (a grey swirl; the same file as MORBUMP.PNG) as bump map; behind or among them a continuous burst of orange particles from the origin, drawn by the engine's particle / flare system. Entry 156 (47:00, with tvfin's end 0x404628 and 0x401248) starts it, entry 166 (50:60) ends it, and entry 167 (0x4012bc) clears all routines: the demo's last part. The writer shows sprites 40, 41, 42 and flashes over it (entries 154 .. 165).

**Load (0x40659c).** The material [0x4806dc] (0x30 bytes, constructor 0x419470): +0x24 texture metamap0.png (0x4194e0 → 0x42cee4), +0x2c environment metaenv0.png (0x419500), +0x28 bump bump.png (0x4194f0 → 0x42d208), +0x1c = 8, +0x20 = 0x47, +0x21 = 0. The metaballs object [0x4806d8] = beISO(0x1d8 bytes, 0x419550(obj, N = 16, size 100.0, flag 0)): +0x178 N = 16, +0x170 = 100 (the grid step), +0x17c = N x size / 2 = 800 (half the grid's extent), a field of (N + 1)^3 = 17^3 floats at +0x180; in the snapshots also +0x174 = 0.12, +0x1bc = 0.9, +0x1c0 = 0.1, +0x1d0 = 0.005, +0x1d4 = 0.00125 = 1 / 800 (beISO's use of these belongs to the engine scope).

**Start-up (0x406620).** A scene [0x4806d0] (0xf4 bytes, 0x413f70) with a camera [0x4806d4] (0x4149d0) as scene +0xa0; the iso object gets position (0, 0, 0), scene +0x8c, material (vtable +0x1c) and the field function 0x406ac0 (0x419914), +0x184 = 1 (0x4066d8: the mapping mode, so the vertices get v = 4 + 4 y / half instead of 4 + 4 atan2(z, y) / pi; u stays 4 + 4 atan2(z, x) / pi; notes-scenes-a.md 8.5); [0x4806e4] = [0x45dba0]; a particle emitter object [0x48087c] (0x110 bytes, 0x4138c0) with +0xa0 = 2000 (maximum particles), position (0, 0, 0), callbacks 0x406d48 (0x41399c: emit) and 0x40706c (0x4139a4: move), hung on the scene (+0xd8); the particle system's globals: 0x40e348 sets the drag target [0x4988f8..0x498900] = (0, 0, 0) and strength [0x4988f4] = 0.001, 0x40e328 the gravity [0x498904..0x49890c] = (0, -1, 0). Then 0x406814: FOV 78 (0x4153a4), camera z = -1000, 0x4148cc(scene), 0x41502c(camera, 0); the flare system's switches 0x40dd68(0), 0x40ddf8(0), 0x40dd68(0), 0x40de08(1), 0x40de10(0), 0x40dd78(1), 0x40dd88(0, 0), 0x40dda0(1, 0), 0x40ddd0(...), 0x40ddac(7) (engine scope); no per-refresh routine; frame routine 0x4069bc; engine vtable +0x58(8, 0) and +0x58(0x10, 0) (clears the engine's flag bits 8 and 16); n = [0x45dba0] - [0x4806e4] (0); and the ten balls (array 0x48078c of 10 x (x, y, z)):

```
for i in 0..9:   ball[i] = (rand() % 500 - 250, 0, rand() % 500 - 250)       // 20 rand() calls, x first
```

In the capture the rand() seed [0x4557f4] before these 20 calls is **0x5c2dca63** (measured: the snapshot f10748, taken during the first frame, holds 0x962580af and the balls' x and z; stepping the generator back 20 calls from 0x962580af gives exactly those x and z).

**Frame (0x4069bc).** Camera at (0, 0, -1000) looking at (2, 2, 0), roll 0 (0x4152dc, then 0x415430); engine vtable +0x30 (0x40cb24: fills the back buffer's first 0x3e800 bytes, 320 x 200 pixels, with the engine's background colour [engine + 0x38] through 0x418db5: the whole picture is redrawn every frame); the metaballs drawn (iso vtable +0xc with the camera; it calls the field function); engine vtable +0x34 (begin frame: the z buffer filled with 0xffff, notes-engine.md); the flares / particles (0x40de88); the emitter object (vtable +0xc: runs its callbacks and queues the particles, 0x415f10 per particle); the writer; end of frame.

0x406984 (switch to the scene's next camera, +0x80, or back to the first, then 0x41502c) is not called from anywhere (no reference); the scene has only one camera.

**The field function (0x406ac0, called by beISO once per drawn frame).** h = iso +0x17c = 800 (read from the snapshots), step = 100: the grid runs from -800 to 800 on each axis, 17 points; the balls' radius R = 0.55 h = 440:

```
for i in 0..9:                                   // ball motion: per drawn frame, not dt
    ball[i].y += speed[i]                        // 0x4554a0: 40, -20, -40, 134, 40, -35, 50, 57, -90, 68
    if (ball[i].y >= 1000)        ball[i].y = -1000, new = 1
    else if (ball[i].y <= -1000)  ball[i].y = 1000,  new = 1
    if new: ball[i].x = rand() % 400; ball[i].z = rand() % 400     // 0 .. 399: the re-entering balls are off-centre
    R2 = (h * 0.55)^2;  thr[i] = R2 * 0.999
    A[i] = 4 / (9 R2^3);  B[i] = 17 / (9 R2^2);  C[i] = 22 / (9 R2)
for z, y, x on the grid (-h + k * step, k = 0..16; x fastest):
    f = 0
    for i in 0..9:
        d2 = (y - by)^2 + (x - bx)^2 + (z - bz)^2
        if (d2 < thr[i]):  d2 = max(d2, 1e-5);  f += 1 - A d2^3 + B d2^2 - C d2
    field[(kz * 17 + ky) * 17 + kx] = f
```

This is Wyvill's soft object `1 - 4/9 q^6 + 17/9 q^4 - 22/9 q^2` with q = d / R, R = 0.55 h, every ball the same size. The surface level is beISO's.

**The particles.** Emitter 0x406d48, once per drawn frame (the scene calls it): `count = trunc([0x498948] * 7)` (7 per refresh), stopping early when 2000 are alive (+0x9c < +0xa0) or the pool 0x40e22c is empty; the emitter takes the position of the object at +0x88 if there is one (none here); each new particle (from the particle system's pool 0x40e22c, at most 2000 alive) gets: position = the emitter's (0, 0, 0); colour bytes +0x2e, +0x2d, +0x2c (R, G, B) = trunc(100 + 128 e1), trunc(40 + 128 e2), trunc(25 + 128 e3) with e = rand() % 1000 * 0.0002 - 0.1 (R 87 .. 112, G 27 .. 52, B 12 .. 37); velocity +0x14.. = three times rand() % 1000 * 0.5 - 250 (-250 .. 249.5 units per second, as dt counts seconds of 70 refreshes); acceleration +0x20.. = 0; mass +0x38 = 4.1 (+0x3c = 1 / 4.1); life +0x34 = 250 refreshes and +0x30 = 250 (the initial life, kept); size +0x40 = rand() % 1000 * 0.005 + 30. **Seven rand() calls per particle, 49 per refresh**: the sequence depends on the frame rate. On the first call the routine also sets the base colour [0x4806bc..0x4806c8] = (100, 40, 25, 0).

Mover 0x40706c, per drawn frame, per particle: `life -= [0x498948]` (removed at <= 0); `w = gravity + acc`; `vel += w * dt`; `vel += 0.001 * (target - vel) / mass` (per frame, without dt); `pos += vel * dt + 0.5 dt^2 w`; `size *= 1.02^dt` (computed with fyl2x / f2xm1); then 0x415f10 projects and queues it. So the particles fly out from the origin in random directions (a cube of velocities, not a sphere) at up to 433 units per second for 250 refreshes (3.57 s, up to about 1,500 units), falling by gravity 1 unit/s^2 and growing 7 %. The drag (velocity x (1 - 0.001 / 4.1) per drawn frame) and the gravity are tiny: the paths are nearly straight lines.

Per drawn frame the rand() calls come in this order: the field function (2 per wrapping ball), the emitter (7 per particle), then the writer 0x405a48 (3 or 4 per frame in the first 34 frames, its own scope). In the run from the snapshot the frames come every 1 or 2 refreshes: 34 frames in the first 52 refreshes (dtn 2 at first, so 14 particles per frame).

**Time base.** Ball motion: per drawn frame (frame-rate dependent: speed[i] units per frame; a ball with speed 40 crosses the 2,000 units between the wrap points in 50 frames, the fastest (134) in 15); the remake steps the balls at the capture's frame steps in this part (full.ticks, draws column, from record 10748; 34 frames in the first 52 refreshes). Particles: emission count per refresh (exact), but the rand() order interleaves with the frames; motion in dt (linear in dt except the drag per frame). The camera does not move. Random numbers: 20 at the start-up, 2 per wrapping ball, 7 per particle.

**Pictures.** metamap0.png (photograph of crumpled material, texture), metaenv0.png (rendered sphere, environment map), bump.png (grey swirl, read as a bump map: through its indices or grey levels; scenes-a describes how): 4x upscales for the first two; the bump map stays computed from the original as a height map.

**Ends** at 50:60 (entry 166, 0x406a78): clears the routines, deletes the iso object (virtual destructor) and the material (0x4194c8); the scene, camera and emitter are not deleted. Entry 167 (0x4012bc) leaves no frame routine: the main loop then only ends frames (vtable +0x2c) until the script's end.

## 7. Verification

The models are in `models/fx2d/` (README there). Emulator dumps were made with `models/fx2d/run_fx2d.py` (a copy of run_hyper.py with a `--dumpspec` option) from the capture's snapshots, over 40 .. 45 records each; being the same emulator, they run exactly as the capture did.

| part | check | result |
|---|---|---|
| forcemap | `forcemap.py`: model frame vs capture records 2280 .. 2420 (no writer overlay), n = counter - 1 | 64,000 of 64,000 pixels equal in every record; with sprite 16 on screen only the sprite's 30,428 pixels differ |
| holemap | `holemap.py check runs/hole.dump` (snapshot f7317, records 7317 .. 7360, 24 frames): the camera state (Y, R, a, roll) stepped by the model from the first frame's values; the camera matrix; the three grids; the frame buffer before the writer | Y, R, a, roll bit-identical in all 24 frames; matrix within 1.8e-7; with the program's camera all grid texels and levels equal except at 1 .. 4 points in 2 frames; 4 frames have a counter tear (section 2), reproduced by switching to n + 1 at the tear's grid point; the frame built from the program's grids equals the frame buffer in all 24 frames (0 pixels differ) |
| holemap, late | `call_raytrace.py snaps/f7317.snap 10 300 600 700 800`: the raytrace 0x4032a4 run in the emulator with the model's camera at those n (one frame per refresh) | all hole and sky texels and all levels equal to the model, including the 1, 4 and 88 grid points without a hit at n = 600, 700, 800 |
| mulju | `mulju.py check runs/mulju.dump` (snapshot f8398, 40 frames); `mulju.py 8400 8420 ...` against the capture | grid 0 and the shade grid bit-identical (one frame: 78 shade words differ by 1 / 2^24 of a level); grid 1 equal at the texel level, the fraction bits differ at 40 .. 480 of 1066 points by up to 13 / 65536 texel (operation order of the float rounding); frames: 0 .. 3 pixels of 64,000 differ (by one texel's colour), from the program's grids 0. Against the capture the differences are the writer's sprite 23 and its blurred edges |
| mefis | `mefis.py check runs/mefis.dump` (snapshot f8636, 40 frames); `mefis.py start=9265 9280 9300 9330 9350` against the capture's second run (no writer overlay there) | dump: grid texels equal at all points (fraction bits differ at 100 .. 260 points); frames: 0 or 1 pixel differs, except 3 frames where n advanced during the cell loop (counter tear: the later cells use n + 1; 335 .. 3,308 pixels). Capture: 0 or 1 pixel of 64,000 differs in all four records, with n = record - 9265 |
| metamap | `call_field.py snaps/f8636.snap SEED 60`: the field function 0x406ac0 run 60 times in the emulator on the snapshot's beISO object, with the balls placed by the model of 0x406814 from a test seed | balls, rand() seed and all 4,913 field values bit-identical in all 60 calls (with balls wrapping) |
| metamap | `metamap.py check runs/meta.dump` (snapshot f10748, records 10748 .. 10800, 34 frames, dump_metamap.py) | field function: balls, seed and field bit-identical in all 34 frames; emitter 0x406d48: particle count trunc(dtn x 7), the seed after the call (7 rand() per particle) and the newest particle's colour, velocity and size equal in all 34 calls; start-up: the 20 rand() calls from seed 0x5c2dca63 give the snapshot's ball positions |

Not verified by a run: metamap's particle mover 0x40706c (read from the code), the beISO surface and the particle sprites (engine scope).

The capture's frame rate in these parts (draws per refresh, from full.log's draw counter): forcemap 1 per refresh in all 845 intervals (full.ticks); holemap 775 frames in 826 refreshes (52 two-refresh intervals, listed in section 2); mulju 1 per refresh in the dump (n 2 .. 41 consecutive); mefis about 1 per refresh (one refresh skipped in 40 frames of the dump). Frame-rate dependent: holemap's angle a, metamap's balls and particle random numbers; frame-rate independent: everything else here.

## 8. Pictures

All ten are 256 x 256 PNGs with a 256-colour palette in Hyper.dat, used as textures (4x upscales in the remake, AGENTS.md), none is shown as a picture by itself.

| file | size (bytes) | what it is | used by, as |
|---|---|---|---|
| holemap0.png | 34,649 | rendered: glossy organic metal blobs, brown and purple with white highlights | holemap: the funnel's texture, 2 repeats around |
| holemap1.png | 26,028 | photograph or render: a chrome sphere reflecting a landscape and sky, on black | holemap: the "sky" texture added on top |
| mulju00a.png | 50,483 | generated / rendered: green concentric pentagonal bands | mulju: first layer |
| mulju00b.png | 59,196 | generated / rendered: red and purple soft blobs | mulju: second layer |
| forcemap.png | 50,932 | rendered: orange glows joined by thin veins on brown | forcemap; the same file as MEFIS.PNG |
| MEFIS.PNG | 50,932 | identical to forcemap.png (same SHA-256) | mefis: the background layer |
| FORCEMAO.PNG | 46,170 | rendered: orange-yellow glowing spots on black | mefis: the halftone dot layer (its palette also builds an unused table) |
| metamap0.png | 49,123 | photograph / scan: crumpled red material | metamap: the metaballs' texture (material +0x24) |
| metaenv0.png | 13,550 | rendered: a shiny sphere (environment map) | metamap: environment map (material +0x2c) |
| Bump.png | 37,743 | generated: grey swirls; identical to MORBUMP.PNG (same SHA-256) | metamap: bump map (material +0x28), read as heights: keep computed from the original indices / grey levels |

## 9. What could not be determined

- Metamap's exact rand() replay over the whole part: the seed at the start-up is measured (0x5c2dca63, section 6), but the sequence then depends on the capture's frame steps (particles per frame) and on the writer's rand() calls per frame (writer scope); the frame steps of records after 10800 were not yet in full.ticks when these notes were written.
- How beISO turns the field into triangles (iso level, the +0x174 = 0.12 value, normals) and how the flares draw the particles (size, colour, life fade): engine scope.
