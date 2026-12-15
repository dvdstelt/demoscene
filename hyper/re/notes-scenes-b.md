# Scope "scenes-b": the 3D parts of the second half (fil, blob, ball2, tvfin; morph is dead code)

Addresses are linear addresses (NOTES.md). "Refreshes" are screen refreshes (59.94 Hz in the capture). `t` is [0x45db9c], the refreshes since the part's routines were set (0x40128c / 0x40129c reset it; NOTES.md, "Clock"). Positions are `order:row`, `pos = order * 64 + row`. The engine calls are described by what goes in and out; `notes-engine.md` (3DS loader, keyframes, camera, transform and polygon lists, flares, particles) and `notes-raster.md` (the polygon and sprite fillers) have their insides; the 2D grid mapper and shade tables that fil and blob share with the fx2d parts are in `notes-fx2d.md` section 1. Models, hooks and runs are in `models/scenes-b/` (README there).

**Summary.**

- **morph** (0x40409c .. 0x404350) is dead code: its scene is loaded and never drawn; fil loads `MORPH.3DS` again for itself (section 7).
- **fil** (34:56 .. 35:58) and **blob** (37:58 .. 39:00) draw a full-screen 2D field: a 256 x 256 texture (`FIL.PNG`, `blob.png`) lying 1:1 under the screen, displaced radially by 2 or 4 moving poles (`u += dx * s / (r^2 + 500)`) and darkened near them, mapped on an 8 x 8 grid and shaded to at most 63/128 (fil) or 47/128 (blob) of the texture's colour; then a morphing 3DS object over it at keyframe t. Everything is a function of t (refreshes since the start); no `dt`, no `rand()`. `field.py` reproduces the poles, the grids and the field picture bit for bit (24-bit chopped x87 arithmetic), and the frames match the capture.
- **ball2** (39:00 .. 40:00, 40:50 .. 43:00; mefis in between) copies the photograph `raita.png` and draws three reflection-mapped balls of `BALL2.3DS` at keyframe `trunc(12.5 * (order * 64 + row - 2495))`: the time base is the music row, so the 3D picture steps about 18 times per second.
- **tvfin** (43:00 .. 47:00) plays `TVFIN.3DS` at keyframe t: a rolling camera among seven TV sets whose screens show the previous frame (material "feedback"), in a room that covers every pixel; the camera position and roll loop at 501 while the target holds frame 500. A particle system emits `trunc(2 * dt)` particles per frame from the camera (8 `rand()` calls each, life 120 refreshes, gravity (0, 40.1, 0), drag 0.01 / mass per frame); `check_particles.py` reproduces every particle of all 692 frames. The particle count per frame, the corners used and the drag depend on the frame rate (0.82 frames per refresh in the capture).
- All four parts run with the x87 at 24-bit precision and chop (control word 0x1c7f), overwrite the whole picture every frame, and hand over to the next part in the same iteration as their end.

---

## 1. Overview

| part | routines | script entries | on screen |
|---|---|---|---|
| morph | initialiser 0x40409c, start-up 0x4040b8, frame 0x404254, end 0x404320 | none | never: dead code (section 7) |
| fil | initialiser 0x408020, start-up 0x408060, frame 0x4084a8 (grid 0x40822c), end 0x4081d4 | 103 (34:56) start, 110 (35:58) end | a 2D "field" warp of `FIL.PNG` with two moving poles, and the morphing ball of `MORPH.3DS` over it |
| blob | initialiser 0x408540, start-up 0x408580, frame 0x408ac8 (grid 0x408738), end 0x4086fc | 118 (37:58) start, 121 (39:00) end | the same field effect with four poles on `blob.png`, and the bump-mapped morphing object of `MORPH2.3DS` |
| ball2 | initialiser 0x407c90, start-up 0x407ce8, set-up 0x407d9c, frame 0x407f08, end 0x407fc0 | 122 (39:00) start, 126 (40:50) set-up again, 129 (43:00) end | three environment-mapped balls (`BALL2.3DS`) over the photograph `raita.png` |
| tvfin | initialiser 0x404350, start-up 0x40436c, set-up 0x40444c, frame 0x4045b8, emitter 0x404670, end 0x404628 | 131 (43:00) start, 155 (47:00) end | a rolling camera among seven TV sets whose screens show the previous frame (`TVFIN.3DS`), with a stream of green particles from the camera; the writer shows the credits over it |

Between them run the fx2d parts: mulju (35:58 .. 37:02), mefis (37:02 .. 37:58, and again 40:00 .. 40:50, over ball2's time: ball2 is not drawn then), and after tvfin metamap (47:00).

"engine" below is the video object [0x45db60] (beVESA, vtable pointer at +0x64; notes-core.md, "R" in notes-engine.md). Every part here draws into its current back buffer, which `engine->vtable[+0x10]` (0x40d8e0) returns: the 320 x 200 picture area of a 320 x 240 buffer, 32-bit pixels 0x00RRGGBB (bytes B, G, R, 0), pitch 1280 bytes. The engine's frame begin (`+0x34`, 0x40cb44) only clears the z buffer ([0x4988e8], 0x1f400 bytes set to 0xff); it does not clear the picture.

## 2. What every start-up does (shared pattern)

All four live parts (and the dead morph) start the same way; the differences are listed per part.

```
scene = the part's scene ([..], loaded by the initialiser with 3DS loader 0x40ef23(Q = [0x45db64], name, 1.0f))
reset_transform(scene + 8);  reset_transform(scene + 0x38)    // 0x4131d4: identity 3x3 + zero translation
scene[+0x48] = 1.0f; scene[+0x5c] = scene[+0x60] = scene[+0x64] = 0      // the same identity again
camera = scene[+0xa0]                       // the scene's first camera
set_routines(...)                           // 0x40128c per-refresh routine, 0x40129c frame routine: t = 0
scene_environment(scene)                    // 0x4148cc: the scene's fog / distance cue / background into the engine
camera_activate(camera)                     // 0x41502c: projection constants of this camera
// polygon-list state (Q = [0x45db64], the polygon-list object; setters in notes-engine.md section 9), the same in every part here:
0x40dd68(Q, 0)      [0x498a00] = 0          (called twice)
0x40ddf8(Q, 0)      [0x498950] = 0
0x40de08(Q, 1)      [0x498a04] = 1
0x40de10(Q, 0)      [0x49894c] = 0
0x40dd78(Q, 1)      [0x455a98] = 1
0x40dd88(Q, 0, 0)   [0x498a0c] = [0x498a10] = 0
0x40dda0(Q, 0)      [0x498a08] = 0
0x40ddd0(Q, 1)      Q[+0x38] = 1         (polygon add routine 1)
0x40ddac(Q, 7)      Q[+0x3c] = 7         (list mode 7)
engine->vtable[+0x44](engine, {0,0,0,0})    // [engine+0x38] = 0x000000: black
engine->vtable[+0x58](engine, 8, f8)        // engine flag bit 8: tvfin and ball2 1, fil, blob, morph 0
engine->vtable[+0x58](engine, 0x10, 0)      // engine flag bit 0x10 off
```

The flag bits 8 and 0x10 are read by the light-flare renderer 0x414180 (`engine->vtable[+0x5c]`, notes-engine.md section 11); none of the scenes here has a light named glow, flare or flash, so 0x414180 draws nothing in ball2 and tvfin, and fil and blob do not call it.

FPU: tvfin and ball2 call 0x40c010 (rounding control = chop) and then clear the precision bits (24-bit precision); main did the same at start-up (0x400108 .. 0x400118), so all four parts run with **24-bit precision and truncation** (fil and blob do not change the control word). Every `fistp` here truncates toward zero, and every add, subtract, multiply and divide result is truncated to a 24-bit mantissa.

## 3. The per-frame calls of a 3D frame

```
camera->vtable[+8](camera, frame)          // 0x415128: evaluate the camera's tracks at the integer keyframe 'frame'
                                           //   (position, target, roll, FOV) and make its matrix
scene_update(scene, camera, frame)         // 0x414148: scene[+0xe4] = frame; scene[+0x98]->vtable[+0xc]():
                                           //   evaluates every node at 'frame', transforms and lights the meshes
                                           //   and puts their polygons into the polygon lists
engine->vtable[+0x34](engine)              // begin the frame: clear the z buffer
flush_lists(Q)                        // 0x40de88: mode 7 draws the lists (bucket 0..4999 of list [0x4987fc],
                                           //   then of [0x498800]) through engine->vtable[+0x60], then empties them
scene_particles(scene, camera)             // 0x414168: scene[+0xd8] (a particle system) ->vtable[+0xc]: emit, step,
                                           //   draw (tvfin only; nothing in the other scenes)
scene_flares(scene)                        // 0x414180: the lights' glows / flares (called by tvfin and ball2; nothing to draw)
writer_draw()                              // 0x405a48: the writer's sprites (notes-writer.md)
engine->vtable[+0x2c](engine)              // end the frame: blur, flash, line jitter, zoom pulse (notes-core.md), flip
```

The keyframe number is an integer in every part here. A track whose last key is at frame L and that loops (3DS flags & 3 == 3, "loop3" in `models/engine/dump3ds.py`) is evaluated at `frame % (L + 1)`; a track that does not loop holds its last key (0x41bfc0, notes-engine.md).

## 4. fil (34:56 .. 35:58) and blob (37:58 .. 39:00): the field warp

### 4.1 What is on screen

**fil** (script entry 103 at 34:56 to entry 110 at 35:58; capture records 8143 .. 8397, t = 1 .. 255; 245 frames drawn in 255 refreshes). The whole 320 x 200 picture is the field: `FIL.PNG`, a green and white swirled texture, lies 1:1 under the screen (wrapping every 256 texels) and is sucked into and thrown out of two poles that circle around the middle of the screen (x 120 .. 200, y 60 .. 140, the second pole 20 refreshes behind the first on the same path). Around the poles the field is black, fading up to half brightness about 115 px away; the texture streaks radially and swirls where a pole's strength changes sign. Over it the ball of `MORPH.3DS` turns and morphs (section 4.6): a lumpy chrome-like ball, its texture (`DOOM.GIF`) mixed with the reflection map (`ENVPLANE`). The script adds a white flash at the start (entry 105, 0x4011d0: level 255, times 0.96 per refresh, notes-core.md), the writer fades out the photograph `abba45.png` (entry 104, command 5 with 70) over the first frames and shows lyric cards (sprite 21, replaced by sprite 22 at 35:02, entries 106 and 107; notes-writer.md), and the song's sync values blur the picture horizontally now and then (records 8180, 8200 of the capture).

**blob** (entry 118 at 37:58 to entry 121 at 39:00; records 8822 .. 9052, t = 1 .. 231; 230 frames drawn in 231 refreshes). The same effect with four poles on `blob.png`, an organic texture of olive, yellow and pink cells, at most a third of its brightness: a dark tunnel-like hole around the poles (two pairs of poles, 40 px apart within a pair, between x 65 and 255, y 70 and 130) with the texture streaming into it. Over it the morph object of `MORPH2.3DS`: a pink, bump-mapped spiky star that tumbles and morphs into flatter, rounder shapes and back (section 4.6). The writer shows a lyric card over it (sprites 25 and 26; notes-writer.md); the sync values blur it (records 8840 .. 8940).

Both parts overwrite all 64000 pixels every frame (the field), then draw the object with the z buffer, then the writer.

### 4.2 Data

| what | where | format |
|---|---|---|
| fil texture | `FIL.PNG` (archive), loaded by 0x408020 into a `beBITMAP` [0x4809cc] (0x416114) | 256 x 256, 8-bit indices with a 256-colour palette (stored B, G, R, 0 at bitmap+0x18; indices at bitmap+0x14 equal the PNG's) |
| blob texture | `blob.png`, loaded by 0x408540 into [0x483bd4] | the same format |
| fil scene | `MORPH.3DS`, loaded a second time by 0x408020 into [0x483bcc] (camera [0x483bd0]) | section 4.6 |
| blob scene | `MORPH2.3DS`, loaded by 0x408540 into [0x486dd4] (camera [0x486dd8]) | section 4.6 |
| fil poles | two 28-byte records at 0x45560c: `float x, y, fx, fy, phx, phy, s`; fx = 0.0212 (0x455614), fy = 0.0301 (0x455618), phx = 1300 (0x45561c), phy = 1030 (0x455620). The code uses record 0's fx, fy, phx, phy for both poles; record 1's (0.0212, 0.0301, 320, 600) are unused. x, y, s are written every frame | |
| blob poles | four records at 0x455644: record 0 fx, fy, phx, phy = 0.0212, 0.0301, 1300, 1030 (0x45564c ..), record 2 = 0.0492, 0.0334, 120, 710 (0x455684 ..). Poles 0 and 1 use record 0's, poles 2 and 3 record 2's; records 1 and 3's own values (0.0212, 0.0301, 320, 600 and 0.0092, 0.00364, 120, 740) are unused | |
| work buffers | fil: [0x4809d0], blob: [0x483bd8]: 0xfa00 bytes (320 x 200 8-bit indices), malloc'd at start-up, freed at the end. UV grid fil 0x481a7c, blob 0x484c84 (41 x 26 points of `int U, V`, row stride 0x148); shade grid fil 0x4809d4, blob 0x483bdc (41 x 26 `int`, row stride 0xa4) | |
| shade table | grid 0 of the bitmap module: [0x56a314] (64 KB), made by 0x417bd4(bitmap, 0) at start-up from the bitmap's palette, freed by 0x417d4c(0) at the end (blob frees it first, in case another part left one) | `table[s][c] = (B * s >> 7, G * s >> 7, R * s >> 7, 0)` for s = 0 .. 63, c = 0 .. 255 |

All other numbers are code constants (immediates and doubles at 0x450c82 .. 0x450cfe for fil, 0x450d1a .. 0x450dba for blob), listed in the pseudo-C.

### 4.3 The poles (per frame, from t)

`t` = [0x45db9c] (int; refreshes since the start-up, which set both routines). `k(a)` below is `a * pi` computed once in 24-bit precision and stored as a double; every other operation is truncated to 24 bits (section 2).

```
// fil (0x40822c)
kx = 0.0212f * pi;  ky = 0.0301f * pi
P0.x = cos((t + 1300 + 40) * kx) * 40 + 160
P0.y = cos((t + 1030 + 40) * ky) * 40 + 100
P0.s = cos((t + 200) * 0.02) * 150 * 16777216 - 150
P1.x = cos((t + 1300 + 20) * kx) * 40 + 160
P1.y = cos((t + 1030 + 20) * ky) * 40 + 100
P1.s = cos(t * 0.03) * 180 * 16777216 - 140

// blob (0x408738)
k0x = 0.0212f * pi;  k0y = 0.0301f * pi;  k2x = 0.0492f * pi;  k2y = 0.0334f * pi
P0 = ( cos((t + 1300) * k0x) * 35 + 100,        cos((t + 1030) * k0y) * 30 + 100,        cos((t + 0.82) * 0.043) * 130 * 2^24 - 150 )
P1 = ( cos((t + 1300 - 0.2) * k0x) * 35 + 140,  cos((t + 1030 - 0.2) * k0y) * 30 + 100,  cos(t * 0.06) * 100 * 2^24 - 120 )
P2 = ( cos((t + 120) * k2x) * 35 + 180,         cos((t + 710) * k2y) * 30 + 100,         cos((t + 0.82) * 0.043) * 130 * 2^24 - 140 )
P3 = ( cos((t + 120 - 0.2) * k2x) * 35 + 220,   cos((t + 710 - 0.2) * k2y) * 30 + 100,   cos(t * 0.06) * 105 * 2^24 - 120 )
```

x, y are in original pixels (320 x 200 picture); s is a signed strength in 16.16 texel units times pixels (the 2^24 = 256 * 65536 scale); the "- 150" etc. are negligible next to it. The pole positions move on Lissajous paths of +-40 (fil) or +-35 / +-30 (blob) pixels; fil's two poles follow the same path 20 refreshes apart, blob's poles 0 / 1 and 2 / 3 0.2 refreshes apart (almost on top of each other) but with different strengths.

### 4.4 The grid (per frame)

```
for (j = 0; j < 26; j++) for (i = 0; i < 41; i++) {      // grid point at x = 8 i, y = 8 j (x 0..320, y 0..200)
    float u = 0, v = 0;
    float w = fil ? 4194303.0                              // float 0x4a7ffffc: shade 63 at most
                  : 3145727.0;                             // double 0x4147ffff80000000: shade 47 at most
    for (k = 0; k < npoles; k++) {                         // fil 2, blob 4
        dx = 8 i - P[k].x;  dy = 8 j - P[k].y;
        d2 = dx * dx + dy * dy + 500;
        u += dx * P[k].s / d2;                             // computed as (dx * s) * (1 / d2)
        v += dy * P[k].s / d2;
        f = fil ? (d2 + 200) * 7.14285714e-05              // (d2 + 200) / 14000
                : d2 * 6.66666667e-05;                     // d2 / 15000
        if (f < 1) w *= f;                                 // darker near a pole
    }
    if (blob && w < 2048) w = 2048;                        // blob only
    U[j][i] = (int)(i * 524288.0 + u) << 8;                // 524288 = 8 pixels in 16.16; << 8: 8.24 texel units
    V[j][i] = (int)(j * 524288.0 + v) << 8;
    W[j][i] = (int)w << 8;                                 // shade in 8.24: bits 24..31 = w >> 16 = 0 .. 63
}
```

The conversions truncate (chop). U, V wrap in 32 bits: only the low 8 integer bits (texel 0 .. 255) and the fraction matter. So the texel coordinate of a grid point is `(x + u / 65536) mod 256`, `(y + v / 65536) mod 256` in texels (one texel per pixel at rest): the texture lies 1:1 under the screen and every pole pushes it radially by `s / 65536 * r / (r^2 + 500)` texels (r = distance in pixels), up to `|s| / 65536 / (2 * sqrt(500))` = about 860 texels at |s| = 150 * 2^24 for r = 22.4 px; with strengths swinging through zero the texture is sucked into and pushed out of the poles. The shade is `w / 65536`: 63.99 (fil) or 47.99 (blob) away from the poles, and it drops near a pole: fil `prod_k min(1, (r_k^2 + 700) / 14000)`, i.e. darker inside a radius of 115 px around each pole (`r^2 + 700 < 14000`) and black at the pole (`700 / 14000 * 64 = 3.2`); blob `prod_k min(1, (r_k^2 + 500) / 15000)`, a radius of 120 px. Blob's floor of 2048 is below one shade step (`2048 / 65536 = 0.03`), so it changes nothing visible.

### 4.5 Drawing the grid (0x417db4, then 0x417d0c)

`grid_map(esi = UV grid, edi = 8-bit buffer, ebx = texture indices)` (0x417db4, self-modifying assembler, shared with holemap, mulju, forcemap and mefis; notes-fx2d.md section 1.2) fills the 320 x 200 8-bit buffer cell by cell, column by column (40 columns of 25 cells of 8 x 8 pixels):

```
for (i = 0; i < 40; i++) for (j = 0; j < 25; j++) {
    L  = U[j][i];   dL  = (U[j+1][i]   - U[j][i])   >> 3;     // arithmetic shifts, 32-bit wrap
    R  = U[j][i+1]; dR  = (U[j+1][i+1] - U[j][i+1]) >> 3;     // (the same for V: LV, dLV, RV, dRV)
    for (k = 0; k < 8; k++) {
        L += dL; R += dR; LV += dLV; RV += dRV;               // stepped BEFORE the line: row k uses (k + 1) / 8
        su = (R - L) >> 19;  sv = (RV - LV) >> 19;             // per pixel, 8.8
        cu = (unsigned)L >> 16;  cv = (unsigned)LV >> 16;      // 8.8
        for (p = 0; p < 8; p++, cu += su, cv += sv)
            buf8[(8 j + k) * 320 + 8 i + p] = tex[((cv >> 8) & 255) * 256 + ((cu >> 8) & 255)];   // nearest
    }
}
```

`grid_shade(eax = 32-bit picture, edx = 8-bit buffer, ebx = shade grid, ecx = 0)` (0x417d0c → 0x417fb2) walks the same cells with the shade grid (same edge stepping, `s = ((L >> 16) + p * ((R - L) >> 19)) >> 8 & 255`) and writes `picture[y][x] = table[s][buf8[y][x]]` = palette colour * s / 128, each channel truncated. **The brightest the field can be is 63/128 of the palette colour in fil and 47/128 in blob** (about half and a third of the texture's brightness): that is the look in the capture, and the remake keeps it (`colour * w / 2^23`).

So every pixel of the 320 x 200 picture is written (section 4.8).

### 4.6 The 3D objects

The scene is updated and drawn as in section 3 with `frame = t` ([0x45db9c] read after the field was drawn), without 0x414168 and 0x414180 (no particles, no flares). Neither scene switches fog or distance cue on (the files have the values but not the 0x2201 / 0x2301 chunks), and the engine flag 8 is 0.

| | fil: `MORPH.3DS` | blob: `MORPH2.3DS` |
|---|---|---|
| object | `ball` (164 vertices, 324 faces), material `1`: texture `DOOM.GIF` (in the archive `DOOM.PNG`, 64 x 64) and reflection `ENVPLANE.BMP` (`ENVPLANE.PNG`, 256 x 256) | `morph` (130 vertices, 256 faces), material `MORFFI`: texture `MORMAP.PNG`, bump `MORBUMP.PNG`, reflection `MORENV.PNG` (each 256 x 256) |
| morph targets | `ball000`, `ball000000` (hidden: flags1 & 0x800) | `morph01`, `morph01000` (hidden) |
| morph keys (loop 0 .. 1300 / 0 .. 500) | 0 ball, 200 ball000, 320 ball000000, 460 ball, 600 ball000, ... | 0 morph, 100 morph01000, 200 morph01, 300 morph, 400 morph01000, 500 morph |
| rotation | 10 keys, loop 0 .. 1300 | 6 keys, loop 0 .. 500 |
| position | fixed | fixed (pivot (1.228, -7.496, 0)) |
| camera | position keys 0, 600, 1300 (loop), target fixed, FOV 63, roll 67.25 | fixed: position (-380, -830, 0), target (-120, 20, 20), FOV 76.4, roll 0 (file coordinates) |
| lights | none (ambient 0.169) | `Light01` (1.0, 0.706, 0.831), ambient 0.039 |
| frames used | t = 1 .. 255: from `ball` to `ball000` (200) and on toward `ball000000` | t = 1 .. 231: `morph` → `morph01000` (100) → `morph01` (200) → toward `morph` |

### 4.7 Time base

Everything in fil and blob is a function of t = [0x45db9c] (int, refreshes since the start-up), read once per drawn frame: the poles, the field and the object's keyframe. Neither part uses `dt` or `rand()`. The per-refresh routines are empty (0x408204 and 0x408720 are a `ret`). The remake evaluates the poles and the object at the fractional t of its frame.

### 4.8 Overwrite, start and end

- Every frame writes all 320 x 200 pixels (the field), so nothing of the previous part or frame remains; the 3D object, the writer's sprites and the end-of-frame effects go over it.
- Start-up: fil 0x408060 (script type 3: called with the arguments 0, 0, 0, which it ignores), blob 0x408580 (type 0): the shared pattern of section 2 (flag 8 = 0), malloc of the 8-bit buffer, the shade table 0x417bd4(bitmap, 0) (blob first frees any old table with 0x417d4c(0)).
- End (fil 0x4081d4, blob 0x4086fc): 0x4012bc (no routines), free the 8-bit buffer; fil destroys its scene (vtable[0](2)) and bitmap, blob only its bitmap (the `MORPH2.3DS` scene stays in memory to the end); then 0x417d4c(0) frees the shade table. The next part starts in the same iteration (fil → mulju 0x404b44, blob → ball2 0x407ce8), so the last field frame is on screen until the next part's first frame.

### 4.9 For the remake

- Evaluate the field per pixel instead of on the 8 x 8 grid: for each output pixel at original coordinates (x, y), sum the poles' displacements and multiply the shades at (x, y) with the formulas of 4.4 (x, y continuous), sample the texture with a filter at `(x + u / 65536, y + v / 65536)` modulo 256, and scale the colour by `w / 2^23`. The grid's linear interpolation inside a cell, the 8.8 stepping, the shade's 6 bits and the nearest-texel read are low-resolution shortcuts.
- The grid mapper steps its edges before each line, so original row y shows the field of row y + 1 (row 8 j + 7 uses the next grid row's values exactly). To keep the original's position the remake evaluates the field at (x, y + 1) for original pixel (x, y): a shift of one original row (4 output pixels at 4x). Across a row there is no such shift (column p of a cell uses p / 8).
- The texture wraps in both directions (U, V modulo 256 texels): `FIL.PNG` and `blob.png` both tile without a visible seam, so their 4x upscales must be made with wrap-around padding to keep tiling.
- Near the poles the displacement reaches about 860 texels and changes by tens of texels from one pixel to the next, so the original's texture there is noise (one texel per pixel from far-apart places). It is black there anyway (shade near 0), so a mip-mapped or limited-footprint filter is enough.
- 24-bit precision: `models/scenes-b/field.py` needs the x87 chop to reproduce the integer grids exactly, but the differences are below a texel; the remake uses float or double.
- The object: an ordinary 3DS scene (notes-engine.md) evaluated at the fractional t; the bump and reflection mapping are the raster scope's.

### 4.10 Verification

`models/scenes-b/check_field.py` on hooked runs from the snapshots at fil's and blob's start (`runs/fil.hk.pkl`, 228 frames; `runs/blob.hk.pkl`, 230 frames): the pole records and the U, V and W grids equal the model's in every frame, and the 320 x 200 picture after the shade pass equals the model's pixel for pixel (checked every 15th frame of fil and every 10th of blob). `check_capture.py`: the back buffer before the end of the frame equals the capture's record of the same refresh period exactly (fil from t = 130, when the flash and the writer's photograph are gone; blob in all 12 frames checked). The x87 control word in all four parts is 0x1c7f (24-bit precision, chop).

## 5. ball2 (39:00 .. 40:00 and 40:50 .. 43:00)

### 5.1 What is on screen

Script entry 122 at 39:00 to entry 129 at 43:00, with a gap: at 40:00 (entry 123, 0x408d0c) mefis's routines replace ball2's and mefis is on screen until 40:50, when entry 126 (0x407d9c) sets ball2's routines again. Capture records 9053 .. 9264 (39:00 .. 40:00; 211 frames drawn in 212 refreshes) and 9430 .. 9900 (40:50 .. 43:00); 469 frames drawn in 471 refreshes, keyframe 1437 at 40:50 and 3212 at 43:00 (hooked runs `runs/ball2a`, `runs/ball2b`; the back buffer before the end of the frame equals the capture's record for all 23 frames checked).

The background is the photograph `raita.png` (a person in a black-and-white striped jumper against a flat pink background, blurred and tinted pink; 320 x 200, copied 1:1). In front of it three balls with dimpled, golf-ball-like surfaces float on a dark ground of shadow: the middle one (`ball`, reflection map `Ballmid.png`) dark red and fixed at the origin, the two others (`ball01`, `ball02`, reflection map `BALL.PNG`) brown, swinging back and forth along x and z while the camera circles around them. The balls are lit by two coloured lights (no ambient to speak of: 0.039), so the side turned away is black; the dark round shapes at the bottom of the picture are balls seen from their unlit side (my reading of the frames). The writer shows lyric cards (sprite 26 until 40:00; notes-writer.md) and from 40:50 `code.png` (sprite 27, until 43:00) over it; the sync values blur it now and then (records 9431, 9433, 9800).

### 5.2 Initialiser 0x407c90 and start-up 0x407ce8 / 0x407d9c

```
// initialiser (main's 16th)
[0x4809b4] = load_3ds(Q, "ball2.3ds", 1.0f)
[0x4809c0] = new beBITMAP("raita.png")                 // 0x416114: 320 x 200 true colour PNG
convert([0x4809c0], 320, 200, 8)                         // 0x41704c: format 8 = 32-bit B, G, R, 0 (already that size)

// start-up 0x407ce8 (script entry 122, 39:00)
reset the scene's transforms, camera = [0x4809b8] = scene[+0xa0]
ps = [0x4809bc] = new particle system (0x110 bytes, 0x4138c0); ps[+0xa0] = 500 (max particles); position (0, 0, 0)
     // never given an emitter, never attached to the scene (scene[+0xd8] stays 0), never drawn: unused
[0x4809c8] = [0x45dba0]                                  // refresh at the start
0x407d9c()

// set-up 0x407d9c (also script entry 126, 40:50, after mefis's end 0x408d20)
per-refresh routine = 0, frame routine = 0x407f08 (t = 0)
FPU: chop, 24 bits;  scene_environment; camera_activate(camera); the shared polygon-list / flare state; black;
engine flag 8 = 1, flag 0x10 = 0
[0x45db9c] = [0x45dba0] - [0x4809c8]                     // t = refreshes since 39:00 (ball2 does not use t)
```

### 5.3 Frame routine 0x407f08

```
pos  = [0x45db78] * 64 + [0x45db80] - [0x455608];         // [0x455608] = 2495 = 38:63 (a static int)
[0x4809c4] = pos;
frame = (int)(pos * 12.5);                                 // fistp: truncates (RC = chop)
memcpy(backbuffer, raita.pixels, 0x3e800);                 // the photograph, 320 x 200, every pixel
camera->setframe(frame); scene_update(scene, camera, frame);
begin; flush_lists; scene_flares(scene); writer_draw(); end
```

**Time base: the music position.** The keyframe advances by 12.5 per row and only when the row changes (`trunc(12.5 n)` at the n-th row after 38:63). Between rows the 3D picture stands still (the frames drawn in between are identical apart from the writer and the end-of-frame effects). In the capture (hooked run `runs/ball2a`, 211 frames): 39:00 → keyframe 12, 39:01 → 25, 39:02 → 37, 39:03 → 50, ..., 39:63 → 800, 40:00 → 812; a row lasts 3 player ticks (55.1 ms, 3.3 refreshes), so the scene changes every 3 or 4 refreshes, about 18 times per second. The steps alternate 12 and 13 keyframes (12.5 truncated). The remake can keep the stepping (the original's motion, to the row) or evaluate `12.5 * (pos + fraction of the row)` for smooth motion; the stepping is not a resolution artefact, it is how the original moves, so keeping it is the faithful choice (to be decided by the lead; a "Known differences" entry either way). `t` and `dt` are not used; nothing in ball2 calls `rand()`.

### 5.4 The scene (`BALL2.3DS`, keyframes 0 .. 1200)

Read from `BALL2.3DS` (notes-engine.md; `models/engine/dump3ds.py BALL2.3DS -v`):

| node | what | tracks |
|---|---|---|
| `ball` | 130 vertices, 256 faces, material `PAIKKA` (reflection `BALLMID.PNG`, archive `Ballmid.png`, 128 x 128) | fixed at (3.6, -2.6, 0.2) (file coordinates) |
| `ball01` | the same mesh shape, material `BALL` (reflection `BALL.PNG`, 128 x 128) | position keys 0, 100, 200 (loop 0 .. 200): x 396 → 700 → 396 |
| `ball02` | material `BALL` | position keys 0, 100, 200 (loop): z -859 → -403 → -859 |
| `Camera01` | FOV 84 (file lens 28.57 mm), roll -48.25 | position 7 keys 0, 200, .., 1200 (loop 0 .. 1200), target fixed at (40.5, 0.2, -142.8) |
| `Light01`, `Light02`, `particle` | lights of colour (1.0, 0.706, 0.565), (0.239, 0.706, 0.373), (0.839, 0.753, 0.4) | fixed; none is named glow / flare / flash, so 0x414180 draws nothing |

Ambient 0.039; the fog and distance-cue values are in the file but neither is switched on. With 12.5 keyframes per row the balls swing once every 16 rows (0.88 s) and the camera goes round once every 96 rows (1.5 orders); keyframe 3212 at 43:00 is the camera's frame 810.

**Overwrite and end.** Every frame starts with the copy of `raita.png` over all 64000 pixels. The end (0x407fc0, entry 129 at 43:00): 0x4012bc, destroy the scene, the bitmap and the unused particle system; tvfin starts in the same iteration (entries 130, 131).

**For the remake.** `raita.png` is a photograph: a high-resolution redraw (or upscale) replaces it 1:1. The balls are ordinary 3DS meshes with reflection maps (raster scope); evaluate the tracks at the stepped (or fractional) keyframe as decided above.

## 6. tvfin (43:00 .. 47:00): the TV room and the credits

### 6.1 What is on screen

Script entry 131 at 43:00 (after ball2's end and 0x401254, which stops the blur from pulsing the zoom) to entry 155 at 47:00; capture records 9901 .. 10747, t = 1 .. 847; 692 frames drawn in 847 refreshes (0.82 per refresh; 540 frames after one refresh, 153 after two): tvfin is the slowest part of this scope.

A dark room whose walls are a grid of small lit windows (`box`, texture `0IKKUNA`); in the middle seven TV sets with chrome-like frames (reflection-mapped) on a pipe, their screens showing the picture of the previous frame, so they repeat the room, the particles, the credits and themselves, a little delayed; in the first frames they still show ball2's pink picture. The camera stays among the TVs and rolls round slowly while it looks about. Soft green-blue glows (particle sprites, added) stream out from just above and below the camera and drift through the picture. Over it the writer shows the credits (sprites 28 .. 38 from 44:00 to 47:00: `mrsex`, `gurdan`, `gfx`, `mistral`, `mike`, `jate`, `musa`, `yolque`, `and`, `lebeau`, `purple`; notes-writer.md), and the sync values blur it now and then. At 47:00 the writer's red flash (entry 154) and metamap take over.

### 6.2 Initialiser 0x404350, start-up 0x40436c and set-up 0x40444c

```
// initialiser (main's 15th)
[0x475ce8] = load_3ds(Q, "tvfin.3ds", 1.0f)

// start-up 0x40436c (script entry 131, 43:00, after ball2's end 0x407fc0 and 0x401254)
reset the scene's transforms; camera = [0x475cec] = scene[+0xa0]
ps = [0x475cf0] = new particle system (0x110 bytes, constructor 0x4138c0)
ps[+0xa0] = 2000                       // most particles alive at once
reset_transform(ps + 8); ps position (ps[+0x2c], [+0x30], [+0x34]) = (800.0, 100.0, 800.0)
ps[+0x88] = camera                     // owner: the emitter copies the camera's position into ps[+0x2c..]
ps[+0x108] = 0x404670                  // 0x41399c: the emitter, called once per drawn frame
scene[+0xd8] = ps                      // so 0x414168 updates and draws it
[0x475cf8] = [0x45dba0]                // refresh at the start
0x40444c()

// set-up 0x40444c
per-refresh routine = 0, frame routine = 0x4045b8; FPU chop, 24 bits; scene_environment(scene);
camera_activate(camera); the shared polygon-list / flare state; black; engine flag 8 = 1, flag 0x10 = 0
[0x45db9c] = [0x45dba0] - [0x475cf8]   // 0: t counts refreshes since the start-up
```

### 6.3 Frame routine 0x4045b8

```
frame = t;                                         // [0x45db9c], refreshes since 43:00's start-up
camera->setframe(frame); scene_update(scene, camera, frame);
begin; flush_lists;
scene_particles(scene, camera);                    // ps: emitter 0x404670, then step and draw every particle (0x413a44)
scene_flares(scene); writer_draw(); end
```

No background is drawn and nothing clears the picture, but the room (`box`) surrounds the camera: in a hooked run (`runs/tvz`, 78 frames from 43:00) every one of the 64000 z-buffer values is written in every frame (none is left at 0xffff), so every pixel is drawn every frame. The TV frames' material has the 3DS "additive" flag (material +0x20 |= 0x80), but the filler uses it only together with bit 8 (the transparent list), which neither the material nor [0x498950] (0 here) sets: the frames are drawn opaque like everything else (notes-raster.md sections 3.1 and 9: no additive or transparent polygons occur in the demo).

### 6.4 The particle emitter 0x404670 (per drawn frame)

```
static float r0 = 5.0, g0 = 64.0, b0 = 50.0;        // function statics 0x475cd4, 0x475cd8, 0x475cdc (set once)
cam = [0x475cec];                                   // the camera, already set to this frame
fwd   = cam row 2 (cam[+0x20], [+0x24], [+0x28]);   // the rows of the 3x3 at cam+8 are the camera's right, up and
                                                    //   forward axes in world space (row 2 = the unit vector to the
                                                    //   target: checked at t = 100, 200, 300)
up    = cam row 1 (cam[+0x14 ..]) * 15;  right = cam row 0 (cam[+8 ..]) * 15;
corner[0] = campos - up; corner[1] = campos + up; corner[2] = campos - right; corner[3] = campos + right;
                                                    // campos = cam[+0x2c], [+0x30], [+0x34]
ps.position = campos                                // because ps[+0x88] is set
n = (int)([0x498948] * 2.0);                        // 2 particles per refresh since the last frame
for (k = 0; k < n && ps.count < ps.max; k++) {
    p = particle from the pool [0x4988bc] (0x40e22c); stop if none; link at the head of ps's list; count++
    a = (rand() % 1000) * 0.1f * 0.002 - 0.1f;      // 3 values in [-0.1, 0.0998]
    b = (rand() % 1000) * 0.1f * 0.002 - 0.1f;
    c = (rand() % 1000) * 0.1f * 0.002 - 0.1f;
    p.colour = (R, G, B) = clamp0_255((int)(a * 128 + r0), (int)(g0 + b * 128), (int)(b0 + c * 128))
                                                    // bytes p[+0x2e], [+0x2d], [+0x2c]: R 0..17, G 51..76, B 37..62
    p.pos (p[+8 ..])  = corner[k & 3];              // k counts within this frame: with 1 refresh per frame (n = 2)
                                                    //   only corners 0 and 1 (below and above the camera) are used
    p.acc (p[+0x20 ..]) = 0;
    p.vel.x = (rand() % 256) * (1 / 512.0) + (fwd.x - 0.25);   // likewise .y, .z (3 rand() calls): forward
                                                    //   + a random offset of -0.25 .. +0.248 per axis
    s = 1 + (rand() % 1000) * 0.04;                 // 1 .. 40.96
    p.vel *= s;                                     // p[+0x14 ..]
    p[+0x38] = (rand() & 0xffff) * (1 / 65536.0) + 4.1;   // rand() is 15 bits: 4.1 .. 4.6, "mass"; p[+0x3c] = 1 / p[+0x38]
    p[+0x30] = p[+0x34] = 120;                      // life in refreshes (+0x34 counts down)
    p[+0x40] = 2.0f;                                // size
}
```

8 calls of `rand()` per particle, 2 particles per elapsed refresh: the emitter advances the generator by 16 calls per refresh, in bursts per drawn frame (the limit of 2000 particles is never reached). The end of the frame calls `rand()` too while the blur or the line jitter runs (notes-core.md), so the numbers each particle gets depend on how many frames were drawn.

The step 0x413a44 (engine, per drawn frame, `dt` = [0x498944] = refreshes / 70): `life -= refreshes; if life <= 0: free; vel += (gravity [0x498904..] + acc (0 here)) * dt; vel += (wind [0x4988f8..] - vel) * drag [0x4988f4] / mass` (not scaled by dt: frame-rate dependent); `pos += vel * dt + gravity * dt^2 / 2`; then 0x415f10 draws it as a sprite (notes-engine.md). The globals are left by earlier parts: piikit2's set-up at 27:00 (notes-scenes-a.md) is the last to set them before tvfin (metamap's set-up 0x406620, the only other caller of 0x40e328 / 0x40e348, runs at 47:00, after tvfin). The snapshot at tvfin's start (`snaps/f9901.snap`, 43:00) has **drag [0x4988f4] = 0.01, wind [0x4988f8..] = (0, 0, 0), gravity [0x498904..] = (0, 40.1, 0)**: the particles accelerate upward (engine y is up) at 40.1 units per second squared (seconds of 70 refreshes) and lose 0.01 / mass = 0.22 % .. 0.24 % of their speed per drawn frame.

### 6.5 The scene (`TVFIN.3DS`, keyframes 0 .. 500)

Read from `TVFIN.3DS` (`models/engine/dump3ds.py TVFIN.3DS -v`; coordinates as in the file, the engine swaps y and z):

| nodes | what |
|---|---|
| `Object`, `tv01`, `Object01` .. `Object05` | seven TV cabinets (24 vertices, 43 faces each), material `6ENVI`: reflection map `ENVPLANE.BMP` (archive `ENVPLANE.PNG`, 256 x 256); its "additive" flag has no effect (6.3) |
| `pinta`, `pinta01` .. `pinta06` | the seven screens (8 vertices, 2 faces each), material `FEEDBACK`: no maps, flat; the loader gives a material named "feedback..." the flags 0x88, and its polygons are filled from the previous frame's picture (engine vtable +0x14, notes-core.md; filler 0x4260b8, notes-raster.md section 3.7): the screen's own texture coordinates (folded to |u|, |v| by 0x415e00) span the whole 320 x 200 picture, so each screen shows the entire previous frame, shrunk and in perspective, and the screens repeat the room, the particles, the writer's credits and themselves (at 43:00 the first frames' screens show ball2's last picture). The filler reads 64 pixels to the right of the mapped point (a raster quirk that notes-raster.md says to keep) |
| `putki` | a pipe (48 vertices, 96 faces), `6ENVI` |
| `box` | the room around them (216 vertices, 300 faces), material `GRID`: face-mapped texture `0IKKUNA.BMP` (archive `0IKKUNA.PNG`, 64 x 64, a small window), so every face shows the whole little picture: a wall of small windows |
| `Light01`, `particle03`, `Light02`, `Light03` | lights of colour (0.435, 0.337, 0.435), (0.192, 0.239, 0.478), (0.914, 0.204, 0.094), (0.49, 0.49, 0.49); none is named glow / flare / flash, so 0x414180 draws nothing |
| `Camera01` | position keys 0, 200, 500 (loop 0 .. 500): it hardly moves, (730, 790, -1465.9) → (726.8, 767.5, -1475.7) → back; target 7 keys 0, 100, 200, 239, 300, 400, 500 (not looping: holds key 500 from frame 500 on), all within about 60 units of the camera; FOV 94.3; roll keys 0, 70, 190, 300, 350, 0 degrees at 0, 100, .., 500 (loop): measured from the camera matrices of the hooked run, the roll follows the numbers, so from frame 400 to 500 the camera rolls back through 350 degrees, almost four times as fast as before (with a small overshoot of the spline around the keys, e.g. -13 degrees at frame 25) |

Every object is static (one key); only the camera animates. Ambient (0.047, 0.055, 0.043); distance cue on (near dim 0 %, far dim 100 %: engine flag 0x20 and `+0x54(0, 1.0)`, surfaces fade to black toward the far plane, which is the camera's far range 1477.3; notes-engine.md section 8.1). The frame runs from 1 to 847 (43:00 .. 47:00), so the camera position and roll loop at 501 (frame 501 = frame 0) while the target holds key 500: after frame 500 the camera looks at one fixed point and keeps rolling.

### 6.6 Time base

- Camera and scene: `frame = t` = [0x45db9c], the integer refreshes since 43:00, once per drawn frame (checked in the hooked run: the frame passed to the camera equals t).
- Particles: per drawn frame, `n = trunc(2 * dt)` new particles (dt = [0x498948], refreshes since the last frame), 8 `rand()` calls each; each particle lives 120 refreshes (life -= dt); its motion integrates with `fdt` = [0x498944] = dt / 70 seconds and a drag of 0.01 / mass per drawn frame (frame-rate dependent).
- Screens: the previous drawn frame, 1.22 refreshes (20 ms) earlier on average in the capture.
- The end-of-frame effects (blur, flash) use `rand()` too (notes-core.md), so the particles' random numbers depend on the frame timing before and during the part.

### 6.7 End

The end (0x404628, entry 155 at 47:00): 0x4012bc (no routines), destroy the scene (vtable[0](2)) and the particle system; metamap's start-up (entry 156) runs in the same iteration, so the last tvfin frame stays until metamap's first.

### 6.8 For the remake

- The scene is an ordinary 3DS scene evaluated at the fractional t. The camera position and roll loop at 501, the target holds key 500 (frames 500 .. 847 look at one point).
- The screens: use the previous output frame as the texture of the `pinta` polygons, mapped by their own texture coordinates (the whole picture on each screen), with the original's shift of 64 original pixels to the right (notes-raster.md section 3.7). At a higher frame rate the delay is shorter than the original's (1.22 refreshes, about 20 ms, on average in the capture); the content is the same. A "Known differences" entry.
- Particles: replay the emitter and the step per refresh (dt = 1) from the part's start, with Watcom's generator from the seed the original has at that point (the seed at the first emitter call in the capture is 0xd231a358; on real hardware it differs from run to run, notes-core.md), and interpolate by the fraction of a refresh. With dt = 1 the emitter makes 2 particles per refresh from corners 0 and 1 only (15 units below and above the camera); the capture, at 0.82 frames per refresh, also has frames with dt = 2 that make 4 particles from all four corners (left and right as well), about 18 % of the particles. The drag per drawn frame cannot be the same at another frame rate; per refresh it is 0.01 / mass, which the remake can apply per refresh (a speed loss of 0.22 .. 0.24 % per refresh). These are known differences, small next to the particles' spread (speeds 1 .. 41 units per second, 120 refreshes of life).
- The particle sprites are `particle.png` (16 x 16, a soft white dot) added in the particle's colour (R 0 .. 17, G 51 .. 76, B 37 .. 62 of 255): draw them as filtered, scaled sprites (notes-engine.md 0x415f10 for the size, notes-raster.md section 4 for the blit: the texel index times the colour is added).

### 6.9 Verification

- `models/scenes-b/check_particles.py` on the hooked run from 43:00 (`runs/tvfin.hk.pkl`, all 692 drawn frames to 47:00): the model of the emitter (from the recorded seed, dt and camera) and of the step reproduces every particle of the next frame: the same count, the same life, positions within 0.0004 units, velocities within 0.00002, colours within 1 (the emitter's rounding), the same mass. 540 frames had dt = 1 and 153 dt = 2; at most 238 particles were alive (the limit of 2000 is never reached). The physics globals in the run are those of section 6.4.
- The frame passed to the camera equals t in every frame; the camera's roll and view direction from the recorded matrices are as in section 6.5.
- `check_capture.py`: the back buffer before the end of the frame equals the capture's record for 17 of the 18 frames checked (the other is the first frame, t = 1, which differs on screen by an end-of-frame effect; presumably the blur the sync values run then: records 9902 .. 9920 look smeared).
- Z buffer: no value left at 0xffff in 78 frames (`runs/tvz`).

## 7. morph (0x40409c .. 0x404350): dead code

The initialiser 0x40409c (the third of main's 17) loads `MORPH.3DS` into [0x475c84] (3DS loader with Q and 1.0f). Nothing else ever uses it: the start-up 0x4040b8 and the end 0x404320 are referenced nowhere (no call, no pointer in the image, not in the script), and fil loads its own copy of `MORPH.3DS`. The scene stays in memory to the end. The remake does not need it.

For the record, the unused start-up is the shared pattern of section 2 (flag 8 = 0) and then stores 100.0f, 2, [0x475c8c], 80.0f, 50.0f, 160.0f, 0.5f into [0x475cb4], [0x475cbc], [0x475c90], [0x475c98], [0x475c9c], [0x475cb0], [0x475cb8], fields of a global object at 0x475c8c that its static constructor 0x404050 initialises and nothing reads. Its frame routine 0x404254 would copy 0x3e800 bytes from `[[0x475c8c] + 0x14]` (a bitmap's pixels: a full 320 x 200 background) into the back buffer, but [0x475c8c] is never written (0), and then play the scene at frame t like tvfin (camera, 0x414148, begin, 0x40de88, 0x414168, 0x414180, writer, end), with an unused accumulator [0x475c80] += change of t. Two camera-switch routines, 0x404580 (tvfin: next camera in the list [camera+0x80], wrapping to scene[+0xa0], then 0x41502c) and 0x407ed0 (the same for ball2), are dead too: the sync callback [0x45dbbc] that they look made for is only ever cleared (0x4012bc).

## 8. Pictures

| file (archive) | size, format | what it is | use |
|---|---|---|---|
| `FIL.PNG` | 256 x 256, 8-bit palette | generated texture: green and white swirls, like a painting smeared with a twirl filter; tiles without a seam | fil's field, read through its indices (section 4.5); equivalent to colour times shade, no palette effects, so a 4x upscale (made with wrap-around) is usable as is |
| `blob.png` | 256 x 256, 8-bit palette | generated texture: organic cells in olive, yellow, pink and black outlines; tiles | blob's field, as above |
| `raita.png` | 320 x 200, RGB | photograph: a person in a striped jumper against pink, blurred and tinted pink | ball2's background, copied 1:1 every frame; a redraw or upscale replaces it |
| `DOOM.PNG` (`DOOM.GIF` in the 3DS) | 64 x 64, palette | texture: dark green crumpled pattern | fil's ball, texture map (4x upscale) |
| `ENVPLANE.PNG` (`ENVPLANE.BMP`) | 256 x 256, palette | rendered or photographed chrome sphere reflecting sky and a landscape | reflection map of fil's ball and of tvfin's TVs and pipe (4x upscale) |
| `MORENV.PNG` | 256 x 256, palette | the same file as `ENVPLANE.PNG` (identical bytes) | reflection map of blob's object |
| `MORMAP.PNG` | 256 x 256, palette | texture: red and purple crumpled paper | blob's object, texture map (4x upscale) |
| `MORBUMP.PNG` | 256 x 256, palette | generated grey swirl | blob's object, bump map (4x upscale) |
| `BALL.PNG`, `Ballmid.png` | 128 x 128, palette | rendered dimpled balls on pink (brown, and red with a highlight) | reflection maps of ball2's balls (4x upscale) |
| `0IKKUNA.PNG` (`0IKKUNA.BMP`) | 64 x 64, palette | drawn or generated grid of small lit windows | tvfin's room, face-mapped (4x upscale) |
| `particle.png` | 16 x 16, palette | generated soft white dot | tvfin's particle sprites (engine) |

How the 3DS map names (.BMP, .GIF) find the .PNG files in the archive is the engine / core scopes' (notes-engine.md section 14). The writer's pictures over these parts (lyric cards, `abba45.png`, `code.png`, the credits) are in notes-writer.md.

## 9. Unknowns

- How the bump and reflection maps of `MORPH2.3DS` and the reflection maps of the other scenes are drawn (raster scope); I describe only which maps each material has.
- ball2's per-row stepping: whether the remake keeps it (faithful) or smooths it is a decision, not an unknown; both are described in 5.3.
- The dark shapes at the bottom of ball2's picture: my reading is balls seen from their unlit side (not checked against the geometry).
- tvfin's particles on real hardware: the frame rate (and with it the number of particles per frame, the corners used and the drag) depends on the machine; the capture's emulated machine draws 0.82 frames per refresh. The intended machine is unknown.
- The morph targets' shapes (which of `ball`, `ball000`, `ball000000` and `morph`, `morph01`, `morph01000` looks like what) are described only from the capture's frames (blob's `morph` is the spiky star at t = 0).

