# Scope "intro": part 1 (the twirl and the OXYGENE logo) and part 2 (the bump-mapped water and the credits)

Routines: part 1 0x11720 with its four drawers 0x11fb7, 0x12141, 0x122cd, 0x12459 (0x1261e is a byte-for-byte copy of 0x12459); part 2 0x127f0 with 0x12f58 (the per-frame set-up) and 0x13047 (the drawer). The drawers are hand-written assembler that patch their own immediates at entry. Shared helpers are used by what goes in and out (notes-core.md): 0x10490 arena allocation, 0x104c4 file by name + `fread` 0x1a52e, 0x11340 GIF loader (EAX name, EDX pixels out, EBX palette out (8-bit components) or 0, ECX 0, one stack argument 0), 0x10ee0 set the whole DAC (each 8-bit component >> 2; NULL = black), 0x10f30 set one DAC entry, 0x10f64 fade table, 0x10254 clear the back buffer, 0x10450 copy the back buffer [0x44e38] to 0xa0000 (`rep movsd`, no wait), 0x102cb wait until the refresh counter [0x44e20] changes, 0x1de08 the music info block.

Both parts use integer arithmetic only (no FPU). Clock names as in NOTES.md: **refresh** = one screen refresh (70.086 Hz) = one record of `full.frames`; **counter** = [0x44e20] (+1 per refresh, reset by the parts); [0x44e2c] counts on without resets. Record numbers are those of `full.frames` / `full.ticks`.

Two facts about shared data that the formulas below depend on (for the core scope to confirm): the 4096-entry tables built by 0x107ac are **C[a] = [0x3ae0c + 4a] = trunc(32768 cos(2πa/4096))** and **S[a] = [0x40e0c + 4a] = trunc(32768 sin(2πa/4096))**: 0x3ae0c holds the cosine (C[0] = 32768) and 0x40e0c the sine, and both are truncated toward zero, not rounded (all 2 × 4096 values checked against the snapshot). The value 0x1de08 returns at info + 0x14 (the play handle's +0x50) is the parameter of the last XM effect **W** (effect number 32 in the file; entry 28 of the player's command tables at 0x39be8, whose handler 0x24474 writes it), -1 before the first; the parts use it as a sync signal.

Checked against the emulator (scripts in `models/intro/`, README there):
- every table and buffer the two inits build, against dumps taken when each init ends (`run_contrast.py --intro`, a copy of the runner with hooks): the twirl table (65,536 words), the logo, its mask, the texture, the 7 palettes and their 7 fade tables of part 1; the luminance table, the bump table (65,536 words), the light picture, bump2's pixels, the four names, cpalcred and the 5 fade tables of part 2: **all identical** to the formulas below;
- a Python model of the part 1 drawers and the logo overlay, against the back buffer after every draw of the hooked run: **3,351 of 3,351 frames bit-exact** (all four drawers, all ten stages);
- the same for part 2's drawer and name overlay: **3,195 of 3,195 frames bit-exact**;
- the whole of each main loop modelled from the refresh count alone (the per-refresh stepping from the start values, the stage changes at the records where the capture shows the counter reset, part 2's name hides at the iterations the hooked run logged, the palette from the counter), against `full.frames`: **part 1: records 48..3397, pixels and DAC exact in 3,350 of 3,350; part 2: records 3438..6633, pixels and DAC exact in 3,196 of 3,196**;
- the hooked runs (resumed from `snaps/f19.snap` and `snaps/f3398.snap`) reproduce `full.frames` byte for byte (records 19..3399 and 3398..6639), so the hooks do not disturb the timing.

---------------------------------------------------------------------------------------------------------------

## 1. What is drawn, and when

| part | records (full.ticks) | music | on screen |
|---|---|---|---|
| 1 | 19..3397 (init 19..46, black; main loop 47..3397) | 0:00 .. 9:48 | a rotating "twirl": a tunnel seen head-on (rings that close in towards the centre and a spiral twist), textured with `textdeb5.gif`, at x 32..287; it rotates, flies forward or backward and slides round, and every 64 rows of music it changes palette (fading in from black over 126 refreshes) and sometimes its distortion. From 1:25 the logo `oxygene.gif` appears letter by letter, one letter per stage (O, X, Y, G, E, N, E), then "contrast" under it; at 9:25 the logo goes and the twirl fades to black over 127 refreshes |
| 2 | 3398..6633 (init 3398..3437, black; main loop 3438..6633) | 9:48 .. 19:07 | a bump-mapped plane in perspective (the rendered water ripples of `bump2.gif`, rotating and sliding, a moving highlight), at x 32..287; fades in from black over 64 refreshes; the credit names OXBAB, SPIRAL, MON, CLAWZ (white letters, bottom right) appear one per two orders while the palette fades through four colourings (blue, lilac, green, purple); at 18:25 it fades to black over 253 refreshes |

Stages of part 1 (stage s begins in the iteration whose sync check, at its start, first sees the W00 of row 25 of order s after the W01 of row 24: the first refresh after the player has played that row; record = that iteration, where the capture shows the counter reset, from `full.ticks`). The new stage's first frame is drawn in that iteration and shown at the next record; the palette goes black at that record already (§3.6):

| stage | from record | music | drawer | palette (fades in from black) | step per refresh: angle, U, V | logo shown (width x height) |
|---|---|---|---|---|---|---|
| 0 | 47 | 0:04 | plain | textdeb.bin | +6, 0, -2.0 | none |
| 1 | 506 | 1:25 | add + row ramp | textdeb2.bin | +6, +2.0, -1.0 | 68 x 50: O |
| 2 | 851 | 2:25 | no Y step | textdeb6.bin | +8, 0, -2.0 | 104 x 50: OX |
| 3 | 1197 | 3:25 | add + row ramp | textdeb4.bin | +6, 0, -2.0 | 140 x 50: OXY |
| 4 | 1542 | 4:25 | plain | textdeb5.gif's own palette | -10, 0, -1.0 | 192 x 50: OXYG |
| 5 | 1888 | 5:25 | add, no X step | textdeb3.bin | +6, +1.0, +2.0 | 224 x 50: OXYGE |
| 6 | 2234 | 6:25 | add + row ramp | textdeb7.bin | +8, -2.0, +1.0 | 272 x 50: OXYGEN |
| 7 | 2579 | 7:25 | no Y step | textdeb.bin | +6, -2.0, +1.0 | 320 x 50: OXYGENE |
| 8 | 2925 | 8:25 | plain | textdeb6.bin | 0, 0, +2.0 | 320 x 86: OXYGENE + contrast |
| 9 | 3270 | 9:25 | plain | textdeb6.bin, fading out | 0, 0, +2.0 | none, side columns cleared |

(U and V in texels; the original keeps them as 8.8 words and uses only the integer part.)

Part 2's events, all from the W effect (W02 at row 24 then W00 at row 25; W03 at row 20 then W00 at row 21). Iteration = the record of the main-loop iteration whose sync check (after its draw) first sees the W00; the change shows from the next record:

| music | what | iteration |
|---|---|---|
| 9:56 (W0F) | the main loop starts: the init waits for it | 3438 = the first record of the loop |
| 10:25 | stage -1 → 0: OXBAB shown; the palette stays at the end of the fade-in (bump2.gif's) | 3616 |
| 12:21 | name hidden | 4285 |
| 12:25 | stage 1: SPIRAL, the palette fades bump2 → bump3 over 64 refreshes | 4307 |
| 14:21, 14:25 | hidden; stage 2: MON, bump3 → bump4 | 4976, 4998 |
| 16:21, 16:25 | hidden; stage 3: CLAWZ, bump4 → bump5 | 5668, 5689 |
| 18:21, 18:25 | hidden; stage 4: no name, bump5 → black over 253 refreshes; the part ends when the counter reaches 253 | 6359, 6380; last record 6633 |

## 2. Files

| file | size | format | use |
|---|---|---|---|
| `oxygene.gif` | 320 x 86 | GIF87a, indices 0..15 (its own palette, a grey ramp, is not loaded) | the logo: "OXYGENE" in thin rounded capitals across rows 0..47 (letters at x 17..64, 69..102, 105..138, 142..189, 197..222, 229..264, 274..299), "contrast" in lower case at rows 55..85, x 78..235; white letters with a dark anti-aliased rim; index 0 = transparent |
| `textdeb5.gif` | 256 x 256 | GIF87a, indices 16..254, own palette (loaded) | the twirl's texture: a painted abstract picture of vertical streaks around a bright cloud, read through the twirl table and shown in eight different palettes |
| `textdeb.bin`, `textdeb2.bin`, `textdeb3.bin`, `textdeb4.bin`, `textdeb6.bin`, `textdeb7.bin` | 768 | palettes, 8 bits per component | part 1's colourings; entries 0..15 are a grey ramp in all (black to white; textdeb.bin reaches white at 12, textdeb6.bin stops at 0xe6), entries 16..254 colour the texture |
| `bump2.gif` | 256 x 256 | GIF87a, indices 8..255, own palette (loaded) | part 2's texture: rendered water with concentric ripples (blue, white crests); both the height field (through its palette's luminance) and the colour index (through cpalcred) |
| `bumpecla.gif` | 256 x 256 | GIF87a, indices 0..63 | the light picture: an elliptical cone, 63 at (128, 128), falling linearly to 0 at about ±80 columns and ±65 rows (0 outside x 49..207, y 63..193); ±1 irregularities (a rendered picture, not an exact formula) |
| `bump3.bin`, `bump4.bin`, `bump5.bin` | 768 | palettes, 8-bit | part 2's later colourings (entries 0..15 the same grey ramp, 255 near white) |
| `cpalcred.bin` | 16,384 | 64 x 256 bytes: [light 0..63][index] → index | part 2's highlight table (§4.4) |
| `oxbab.gif`, `spiral.gif`, `mon.gif`, `clawz.gif` | 160 x 32 | GIF87a, indices 0..15 (mon and clawz also 15 and 4 pixels of index 255) | the credit names: "OXBAB", "SPIRAL", "MON", "CLAWZ" in thin capitals, right-aligned (x 59..159 / 65.. / 86.. / 60..159, rows 3..28), white with a dark anti-aliased rim; index 0 = transparent |

All loaded from `CONTRAST.BIN` by name. The `.bin` palettes are read with `fread(buf, 1, 768, f)`.

## 3. Part 1 (0x11720)

### 3.1 Init (records 19..46)

```
back = alloc(64000); memset(back, 0, 64000);         // [0x44e38]
table = alloc(0x20000);                               // [0x4c7a0] 256 x 256 uint16
logo = alloc(320*86); mask = alloc(320*86);           // [0x4c7a4], [0x4c788]
tex = alloc(65536);                                   // [0x4c794]
pal[7] (768 each), fade[7] (0xc000 each = 64 palettes)
build_table();                                        // 3.2
read textdeb2.bin, textdeb3.bin, textdeb4.bin, textdeb.bin, textdeb6.bin, textdeb7.bin
gif("textdeb5.gif", tex, pal_textdeb5); gif("oxygene.gif", logo, NULL);
for (i = 0; i < 320*86; i++) mask[i] = logo[i] ? 0x00 : 0xff;
set_dac(NULL);                                        // black
fade[p] = fade_table(NULL, pal[p]) for the 7 palettes  // 0x10f64: from black
clear(back);
counter = 0;                                          // [0x44e20] = 0 at record 46
```

`fade_table(from, to)` (0x10f64): 64 palettes, `out[k][i] = (from[i]*256 + k*(to[i] - from[i])*4) >> 8` (NULL = 0), i.e. floor(from + k (to - from) / 64): k = 0 is `from`, k = 63 is 63/64 of the way (the fade never reaches `to`). The DAC then gets each value >> 2.

### 3.2 The twirl table (0x11864 .. 0x11907)

```
for (r = 0; r < 180; r++) {                 // radius in texels
    q = 4000 / (r + 10);                    // integer division: 400 .. 21
    for (a = 0; a < 4096; a++) {            // angle, 4096 per turn
        x = ((C[a]*2*r) >> 16) + 128;       // arithmetic shifts (floor)
        y = ((S[a]*2*r) >> 16) + 128;
        if (x < 0 || x > 255 || y < 0 || y > 255) continue;
        table[y*256 + x] = ((q << 8) + ((((q >> 1) & 0xff) + (a >> 4)) & 0xff)) & 0xffff;
    }
}
```

So each texel of the 256 x 256 table holds, for the polar coordinates (r, a) around (128, 128) of the last write (the largest r reaching it, then the largest a): **high byte = q mod 256** (depth: the texture row), **low byte = (q/2 + a/16) mod 256** (the texture column: one turn of the texture per turn, plus a twist of half the depth: the spiral), with q = 4000 / (r + 10) and q/2 both integer. Twelve texels in the corners (distance > 179) are never written and keep the arena's contents (zero in the emulator); the screen never reads them (§3.4). Measured over the table: r = distance from (128, 128) to the texel's centre + 0.16 on average (-0.45 .. +0.70), a = the centre's angle + 3.7 units on average. The rows wrap for q ≥ 256, i.e. r < 6 (the eye of the tunnel).

The continuous function for the remake, at a point (X, Y) of table space: r = |(X - 128, Y - 128)|, a = atan2(Y - 128, X - 128) · 4096 / 2π (mod 4096), v = 4000 / (r + 10), u = v/2 + a/16, both mod 256.

### 3.3 The main loop (0x11af2 .. 0x11f89)

```
stage = 0 ([0x30098], word); prev_sync = -1 ([0x3009a], word)
A = 0 ([0x4c784], dword: angle, 4096 per turn); U = 0, V = 0 ([0x30094], [0x30096]: 8.8 words)
do {
    wait_refresh();                                    // counter changes
    set_dac_entry(0, 0x000000);
    start = [0x44e2c];
    info = music_info();                               // 0x1de08
    if (prev_sync == 1 && info.sync == 0) { counter = 0; stage++; }
    prev_sync = info.sync;
    if (counter < 127) switch (stage) {                // 64 steps, 2 refreshes each
        case 9:  set_dac(fade[textdeb6][(126 - counter) / 2]); break;     // fading out
        default: set_dac(fade[STAGE_PAL[stage]][counter / 2]);            // fading in from black
    }
    copy_back_to_screen();                             // 0x10450: the frame drawn in the previous iteration
    kc = (C[A & 0xfff] << 9) / 325;  ks = (S[A & 0xfff] << 9) / 325;     // idiv, truncation; 16.16, |.| = 0.7877
    off = (V & 0xff00) | (U >> 8);                     // texture offset: row V>>8, column U>>8
    xacc = 0x800000 + 100*ks;  yacc = 0x800000 - 100*kc;                 // [0x4c798], [0x4c79c]
    [0x3008c] = [0x30090] = 0x800000;                  // (part 2's start values)
    DRAWER[stage]();                                   // 3.4
    if (stage < 9) logo_overlay(min(stage, 8));        // 3.5
    else clear columns 0..31 and 288..319 of all 200 rows;
    n = [0x44e2c] - start + 1;                         // refreshes since this iteration began, + 1
    while (n--) { A += dA[stage]; U += dU[stage]; V -= dV[stage]; }      // 16-bit U, V
    if (last_scancode == 0x39) set_dac_entry(0, 0x00003f);   // Space: index 0 dark blue (a CPU-time meter)
} while (!(stage == 9 && counter >= 127));
```

STAGE_PAL and the steps are in the table of section 1. The steps are 6-byte entries at **0x3009c + 6·stage**: int16 dA, uint16 dU, uint16 dV (V is decreased by dV: 0x200 moves the texture by -2 rows per refresh, 0xfe00 by +2). The logo sizes are uint16 pairs (width, height) at **0x300d8 + 4·stage** (stage clamped to 8; stage 0: 0 x 0). The remake reads both tables from the image.

### 3.4 The drawers (0x11fb7, 0x12141, 0x122cd, 0x12459 / 0x1261e)

All four walk the screen from the bottom right corner: 100 computed rows, each written to two screen rows, 256 pixels from x = 287 down to x = 32 (four per loop, packed in a dword). Two coordinates in texel units of the table, X (8.16: integer in AL, fraction in ECX's high word) and Y (8.8: CH.CL), both wrapping at 256:

```
for (k = 0; k < 100; k++) {                     // screen rows 199-2k and 198-2k
    Y = yacc - 128*ks;  X = xacc - 128*kc;      // row start (16.16)
    xacc -= 2*ks;  yacc += 2*kc;
    for (j = 0; j < 256; j++) {                 // screen x = 287 - j
        P = (Y.int << 8) | X.int;               // 8-bit integer parts
        switch (kind) {
            plain, noy: i = table[P] + off;                          // 16-bit sum
            add_nox:  i = P + table[P] + off;
            addcnt:   i = P + table[P] + off + (((j + 1) & 0xff) << 8);
        }
        back[199-2k][287-j] = back[198-2k][287-j] = tex[i & 0xffff];
        X += kc (0 for add_nox);  Y += ks (0 for noy);   // per pixel; Y's step keeps 8 fraction bits (ks >> 8)
    }
}
```

| routine | stages | kind | what it looks like |
|---|---|---|---|
| 0x11fb7 | 0, 4, 8, 9 | plain | the tunnel: rotation of the table by A, texture scrolled by (U, V) |
| 0x12141 | 2, 7 | noy: the patched Y step is 0 | each row keeps the Y of its right end: the tunnel smeared into diagonal streaks |
| 0x122cd | 5 | add_nox: X step 0, and the texel address is added to the table value | each row keeps the X of its right end; the texture is shifted by the table position too |
| 0x12459 = 0x1261e | 1, 3, 6 | addcnt: address added, and the texture row raised by the pixel's count from the right edge (1..256, a byte reset per row) | a strongly sheared, banded tunnel |

The 32-bit packing joins X's fraction and Y into ECX: `add ecx, step; adc al, kc >> 16` is exactly a 40-bit addition of (AL:ECX) + (kc.int:step), so the carry out of Y's 8.8 part adds 1/65536 to X (negligible). The 16-bit sums carry the column (low byte) into the row (high byte).

Geometry, with c = kc/65536 = 0.7877 cos(2πA/4096), s = ks/65536 = 0.7877 sin(2πA/4096), j = 287 - x, 2k = 198.5 - y for a screen pixel (x, y) (the original evaluates each pair of rows at its centre):

```
X = 128 + c (j - 128) + s (100 - 2k)       (noy:  Y = Y at j = 0, i.e. 128 - 128 s - c (100 - 2k))
Y = 128 + s (j - 128) - c (100 - 2k)       (add_nox: X = 128 - 128 c + s (100 - 2k))
```

The screen point (x, y) = (159, 98.5) maps to the table centre; one screen pixel is 0.7877 texels in both directions (the screen region 256 x 200 fits in a circle of radius 128 texels: the corners of the table are never read). In polar terms the plain drawer shows texel angle = A - φ, where φ = atan2(y - 98.5, 159 - x) (the screen pixels are square here; on a 4:3 display the tunnel is 1.2 times taller than wide, which the remake keeps by mapping the original 320 x 200 coordinates).

### 3.5 The logo (0x11dee .. 0x11ee3)

```
w, h = logo_size[min(stage, 8)];          // 0x300d8: 0x0, 68x50, 104x50, 140x50, 192x50, 224x50, 272x50, 320x50, 320x86
for (y = 0; y < h; y++) for (x = 0; x < w; x += 4)       // dwords; w is a multiple of 4
    *(u32*)&back[57+y][x] = (*(u32*)&back[57+y][x] & mask) | logo;   // index 0 transparent
```

The logo is drawn at (0, 57) over the twirl after every draw, its left w columns and top h rows: the widths cut between the letters, so one more letter shows per stage (O, OX, OXY, OXYG, OXYGE, OXYGEN, OXYGENE), and at stage 8 the full height adds "contrast" (screen rows 112..142). Its indices 0..15 go through the stage palette's grey ramp (entries 0..15), so it fades in from black with each stage's palette like the twirl. In the columns 0..31 and 288..319, which the twirl never draws, the back buffer is black (cleared at init) apart from the logo. At stage 9 the logo is not drawn: the twirl overwrites x 32..287 and the side columns are cleared, so the logo disappears in the first frame of stage 9.

### 3.6 Palettes and the time base

Every palette is set from a fade table at the start of an iteration (before the copy), so it is on screen with the frame drawn in the previous iteration. Stage s's palette at counter c: fade[s][c/2] for c < 127, then unchanged (63/64 of the palette, the last step). Every stage starts black (the counter is reset in the first iteration of the stage) and fades in over 126 refreshes; entry 0 is black in every palette and set black every frame. Stage 9: fade[textdeb6][(126 - c)/2]: from 63/64 to black at c = 126.

Everything is counted in refreshes:
- **A, U, V**: one step per refresh, exactly (the loop steps n = refreshes elapsed + 1 times after each draw). In the capture the part draws exactly one frame per refresh (3,351 frames over 3,351 refreshes), but the stepping keeps the motion locked to the refresh at any frame rate. The state in iteration k (record k) is the sum of the steps of all earlier iterations: A(k) = Σ dA[stage(i)] for i = 47 .. k-1 (the same for U, V); verified exact for all 3,351 frames.
- **the stage**: from the music (W01 at row 24, W00 at row 25 of orders 1..9; the change happens in the first iteration after the player has played row 25, the first refresh after it).
- **the palette**: the counter since the stage began, 2 refreshes per fade step.
- No random numbers.

The start of the stepping (record 47) is the end of the init, which depends on the CPU speed (27 refreshes in the capture at 100 M instructions per second); stage 0 lasts until 1:25 whatever the init took, so A, U, V at stage 1 depend on it. The remake should start at record 47 as in the capture.

### 3.7 What a high-resolution remake should evaluate exactly

- The table: per pixel with the continuous r and a (3.2) instead of the stored integer ones (integer radius, angle in 1/256 turns, integer 4000 / (r + 10)).
- The screen walk: X, Y per pixel from the formulas of 3.4, at every screen row (the original computes one row per two), without the 8.8 truncation of Y's step (an error of up to 1 texel across a row) and without the 1/65536 carry.
- The texture read: the original reads the nearest texel (integer parts of the table value and of U, V); read `textdeb5.gif` filtered, with the fractional U/256 and V/256 (U and V move by 1 or 2 texels per refresh; the integer offset makes the texture jump by whole texels).
- The 16-bit carries (column into row, at the seam where the column wraps) are artefacts of the packing: drop them.
- Keep: the four drawer kinds and the per-pixel counter of addcnt (they are the look of the stages), the 0.7877 scale, the centre at (159, 98.5), the rotation direction, the palettes and the fade steps (or fade continuously: brightness c/128 of the palette from 0 to 126/128, the original's steps are k/64 every 2 refreshes).

### 3.8 Coverage and end

Both parts draw into the back buffer [0x44e38] only; 0x10450 copies it to VGA memory at the start of the next iteration, right after the refresh interrupt and before the display starts (no tearing in the capture; no retrace wait of its own). Every frame the drawers overwrite x 32..287 of all 200 rows; x 0..31 and 288..319 stay black except for the logo. The part ends after the iteration in which stage = 9 and counter ≥ 127 (record 3397: the frame drawn in it is never shown). It leaves on screen the last twirl frame (drawn in iteration 3396) with a black DAC (the fade reached k = 0 at counter 126). Part 2's init sets the palette black, clears its back buffer and copies it (record 3398: black). Part 1 leaves A = 13,114 in [0x4c784] and 0x800000 in [0x3008c] and [0x30090], which part 2 continues from.

## 4. Part 2 (0x127f0)

### 4.1 Init (records 3398..3437)

```
back = alloc(0x14000) + 0x1400;             // [0x44e38]; the 0x1400 bytes (16 rows) before it are never used
set_dac(NULL); clear(back); copy_back_to_screen();       // black from record 3398
light = alloc(65536)  [0x4c820]  <- bumpecla.gif (pixels only)
bump  = alloc(65536)  [0x4c794]  <- bump2.gif, palette -> pal2 [0x4c7e8]
tab   = alloc(0x20000) [0x4c82c] (256 x 256 uint16)
names: 4 x 160*32: [0x4c830] oxbab.gif, [0x4c828] spiral.gif, [0x4c81c] mon.gif, [0x4c804] clawz.gif
cpal  = alloc(16384)  [0x4c7f4]  <- cpalcred.bin
pal3, pal4, pal5 [0x4c7c4], [0x4c7c8], [0x4c7bc] <- bump3.bin, bump4.bin, bump5.bin
fade_in  [0x4c808] = fade_table(NULL, pal2)     fade_23 [0x4c7d4] = fade_table(pal2, pal3)
fade_34  [0x4c7d0] = fade_table(pal3, pal4)     fade_45 [0x4c7dc] = fade_table(pal4, pal5)
fade_out [0x4c7d8] = fade_table(pal5, NULL)
lum[i] = pal2[i].r^2 + pal2[i].g^2 + pal2[i].b^2        // [0x4c858], 256 dwords, 8-bit components
build_bump_table();                                      // 4.2
while (music_info().sync != 15) ;                        // busy wait for W0F (order 9 row 56)
counter = 0;
```

### 4.2 The bump table (0x12b0b .. 0x12c48)

```
a1 = 0;
for (y = 0; y < 256; y++) {
    a1 = (a1 + 64) & 0xfff;                  // so row y uses (y + 1) * 64
    for (x = 0, a2 = 0; x < 256; x++, a2 = (a2 + 64) & 0xfff) {
        p  = y*256 + x;
        h0 = lum[bump[p]];
        dy = (h0 - lum[bump[(p + 0x400) & 0xffff]]) / 768;       // 4 rows down (wrapping), idiv: truncation
        dx = (h0 - lum[bump[(p + 4) & 0xffff]]) / 768;           // 4 columns right (wrapping into the next row)
        tab[p].lo = ((dy * S[a1] * 2) >> 15) + 0xb0;             // bytes, wrapping
        tab[p].hi = ((dx * S[a2] * 2) >> 15) + 0xb0;
    }
}
```

The height field is the luminance R² + G² + B² of bump2.gif's own palette at each texel (0 .. 195,075; /768 gives -254 .. 254), differenced over 4 texels. The two slopes are weighted by sines of the texel position with a period of 64 texels: 2 sin(2π(y + 1)/64) for the vertical slope and 2 sin(2πx/64) for the horizontal one, so the relief changes sign every 32 texels in both directions (bands where the ripples look raised and bands where they look sunk; it is in the original's look). The bias 0xb0 only moves the highlight (4.3).

### 4.3 The main loop and the drawer (0x12c89 .. 0x12f2a, 0x12f58, 0x13047)

```
stage = -1 ([0x30120]); shown = 0 ([0x3011c]); prev = 0 ([0x4c840])
A = part 1's last value ([0x4c784], 13,114 in the capture); Q = P = 0x800000 ([0x3008c], [0x30090], left by part 1)
B1 = B2 = 0 ([0x30130], [0x30134])
do {
    wait_refresh(); start = [0x44e2c]; set_dac_entry(0, 0);
    if (stage == -1 && counter < 64) set_dac(fade_in[counter]);       // one step per refresh
    if (stage == 1  && counter < 64) set_dac(fade_23[counter]);
    if (stage == 2  && counter < 64) set_dac(fade_34[counter]);
    if (stage == 3  && counter < 64) set_dac(fade_45[counter]);
    if (stage == 4  && counter < 253) set_dac(fade_out[counter >> 2]); // 4 refreshes per step
    copy_back_to_screen();                                            // the frame of the previous iteration
    draw_bump();                                                      // 0x12f58 + 0x13047
    info = music_info();
    if (prev == 2 && info.sync == 0) { counter = 0; shown = 1; stage++; }
    if (prev == 3 && info.sync == 0) shown = 0;
    prev = info.sync;
    if (!shown) clear back x 288..319, y 168..199;
    else if (stage != 4) blit name[stage] (0 oxbab, 1 spiral, 2 mon, else clawz) at (160, 168), 160 x 32, index 0 transparent;
    n = [0x44e2c] - start + 1;
    while (n--) { A += 3; Q += 0x8000; P += 0x4000; B1 += 14; B2 += 18; }
    if (last_scancode == 0x39) set_dac_entry(0, 0x00003f);           // Space: CPU-time meter
} while (!(stage == 4 && counter >= 253));
```

0x12f58, per frame:

```
kc = C[A & 0xfff] * 11520;  ks = S[A & 0xfff] * 11520;   // 16.16: 5760 cos, 5760 sin texels
yacc = Q; xacc = P;
Lx = (64*(C[B1 & 0xfff] + C[B2 & 0xfff]) + 0x400000) >> 16;      // 64 + 32 (cos b1 + cos b2), integer part
Ly = (64*(S[B1 & 0xfff] + S[B2 & 0xfff]) + 0x600000) >> 16;      // 96 + 32 (sin b1 + sin b2)
zacc = 0x780000;  lrow = Ly << 8;
```

0x13047 draws 200 rows from the bottom (k = 0 is screen row 199), each 128 pairs of pixels from x = 287 down to x = 32:

```
for (k = 0; k < 200; k++) {
    z = zacc >> 16;                         // 120 at the bottom .. 28 at the top, integer
    t = kc / z;  u = ks / z;                // idiv, truncation
    X = xacc - t;  Xstep = t >> 6;          // 16.16, per pair of pixels
    Y = yacc - u;  Ystep = u >> 6;          // used as 8.8, like part 1
    yacc += t / z;  xacc -= u / z;          // the next row: perpendicular to the row direction
    lw = lrow + Lx;                         // 16-bit light coordinate: row high byte, column low byte
    for (pair = 0; pair < 128; pair++) {
        P = (Y.int << 8) | X.int;
        e = (lw + tab[P]) & 0xffff;
        i = bump[P];
        back[199-k][286 - 2*pair] = cpal[light[e] * 256 + i];
        back[199-k][287 - 2*pair] = cpal[light[(e + 1) & 0xffff] * 256 + i];
        lw += 2;
        X += Xstep;  Y += Ystep;            // the same 40-bit AL:ECX packing as part 1
    }
    lrow += 0x100;  zacc -= 0x7530;
}
```

What it is: a texture-mapped plane in perspective with 2D bump mapping against a screen-space light picture.
- **The plane**: row k is scaled by 1/z_k with z_k = 120 - k·30000/65536 (its integer part in the original): a plane in perspective whose horizon lies above the screen; the row's texture span is centred on (P_k, Q_k) and runs along (cos α, sin α), α = 2πA/4096, half-width 5760/z_k texels (48 texels at the bottom, 206 at the top: the 256-texel texture repeats across the top rows); from row to row the centre moves by 5760/z_k² texels along (-sin α, cos α) (0.4 texels at the bottom, 7.3 at the top; 342 texels from the bottom row to the top one). The plane turns with A (3/4096 turn per refresh, one turn in 19.5 s) and slides with P, Q (0.25 and 0.5 texels per refresh).
- **The light**: the light picture's coordinate is the screen position mirrored (column Lx + 287 - x, row Ly + 199 - y) plus the bump table's two bytes at the texel (+0xb0 each), mod 256. The highlight (the cone at (128, 128) of `bumpecla.gif`) therefore sits near screen (79 + Lx, Ly - 9) where the texture is flat, and its two circles (B1: 14/4096 turn, B2: 18/4096 turn per refresh) move it on a Lissajous-like path over x 79..207, y 23..151; the ripples' slopes push it around. The light picture wraps at 256 in both directions and the drawn width is 256 columns, so a spot near one side continues at the other.
- **The colour**: cpalcred[light][index of bump2 at the texel], through the current palette.
- Two pixels share one texel step (the plane is sampled at 128 points per row); the light column advances by 2 per pair and the pair's right pixel takes the next light column, so within a pair the light is read left to right while the pairs go right to left (a pairwise swap of light columns).

### 4.4 cpalcred.bin

cpalcred[l][i] (l = 0..63, i = 0..255) is an index of bump2.gif's palette: l = 0 is the identity, and the colour gets brighter with l: 43% of the entries are white (index 15) at l = 32, 84% at l = 48, 97% at l = 56. It approximates **the nearest colour (Euclidean, 8-bit components) of bump2.gif's palette to pal2[i] + 4l (per component, not clamped)**: that rule gives the table's entry for 88.8% of the 16,384 entries (100% for l ≤ 4, 97% at l = 8, 75% around l = 32..40, 98% from l = 56). So the light picture adds a white highlight of up to 4 · 63 = 252 per component, an additive (saturating) light. The table is a file: the remake reads it. With the palette fades, the result goes through the faded palette (pal3, pal4, pal5 are recolourings with the same index layout).

### 4.5 Time base

- **A, Q, P, B1, B2**: one step per refresh (the same "elapsed + 1" stepping as part 1), exactly; the capture draws one frame per refresh (3,196 frames over 3,196 refreshes). In iteration k: A = 13,114 + 3 (k - 3438), Q = 0x800000 + 0x8000 (k - 3438), P = 0x800000 + 0x4000 (k - 3438), B1 = 14 (k - 3438), B2 = 18 (k - 3438). A's start value is part 1's end value, which depends on how long part 1's stages lasted (part 1's init time, 3.6): the remake takes 13,114.
- **stage and name**: the music (W effects, table in section 1); the name changes in the frame drawn in the iteration that sees the W00 (shown at the next record).
- **palette**: the counter since the stage change: one fade step per refresh (64 refreshes) for the fade-in and the three cross-fades; 4 refreshes per step for the fade-out (253 refreshes). Stage 0 keeps the end of the fade-in (63/64 of pal2); each cross-fade starts from the full previous palette (its first step, k = 0, is never shown: the first frame of a stage shows k = 1) and ends at 63/64 of the way.
- No random numbers.

### 4.6 What a high-resolution remake should evaluate exactly

- z continuous (z = (0x780000 - k·0x7530)/65536, with k = 199 - y continuous) instead of its integer part, and the row centre's motion as the sum (or integral) of 5760/z²; the original's integer z groups rows into bands of the same scale, so the perspective changes in visible steps.
- One texel sample per pixel instead of one per pair; the coordinate at x: pair = (287 - x)/2.
- The texture read: bump2's index at a continuous position cannot be filtered as an index: evaluate the colour (pal[cpal[l][i]]) at the four neighbouring texels and blend.
- The light: a filtered read of `bumpecla.gif` (or its formula, §5) at the continuous coordinate (Lx + 287 - x + b0, Ly + 199 - y + b1), with Lx, Ly continuous (the original uses their integer parts) and the bump bytes b0, b1 computed from a filtered height field with the same 4-texel differences and sine weights. Drop the pairwise swap of light columns and the 16-bit carry of the light column into the light row.
- The highlight levels: interpolate between the table's levels l and l + 1 (or use the additive rule min(1, colour + 4l/255)).
- Y's step keeps only 8 fraction bits (up to half a texel of drift across a row at the bottom): drop.

### 4.7 Coverage and end

The drawer overwrites x 32..287 of all 200 rows every frame; x 0..31 stay black (cleared at init); x 288..319 are black except rows 168..199 while a name is shown (the name's right part; cleared when the name is hidden). The name overlays the bump at (160..319, 168..199). The part ends after the iteration in which stage = 4 and counter ≥ 253 (record 6633). It leaves the last bump frame (drawn in iteration 6632) on screen with a black DAC (fade_out[63] is black: 255/64 >> 2 = 0). Part 3 starts at record 6634.

## 5. Pictures

| picture | kind | how it is used | for the remake |
|---|---|---|---|
| `oxygene.gif` (320 x 86) | drawn (lettering) | at (0, 57), as it is, index 0 transparent, through the grey ramp (entries 0..15) of the stage palette (faded with it); revealed by width per stage, cut between letters at x = 68, 104, 140, 192, 224, 272, 320, then rows 50..85 ("contrast") | redraw candidate: white letters with a dark anti-aliased rim on a transparent background; the redraw's grey level can be looked up in the palette's 0..15 ramp; the reveal widths stay in original pixels |
| `oxbab.gif`, `spiral.gif`, `mon.gif`, `clawz.gif` (160 x 32) | drawn (lettering) | at (160, 168), as they are, index 0 transparent, grey ramp 0..15 (the same in all of part 2's palettes); `mon` and `clawz` have 15 and 4 pixels of index 255 inside the letters (near white, 0xfff6ff in pal2) | redraw candidates, like the logo |
| `textdeb5.gif` (256 x 256) | drawn or rendered texture | read through the twirl table (a tunnel), its indices shown in eight palettes (one per stage) | an effect reads it through indices: no redraw; keep the original indices (a 4× upscale would have to keep them in every palette) |
| `bump2.gif` (256 x 256) | rendered (water ripples) | height field through its palette's luminance and colour index through cpalcred and four palettes | read through tables: no redraw; same as above |
| `bumpecla.gif` (256 x 256) | generated (a light cone) | light level 0..63 through cpalcred | ≈ round(max(0, 63 (1 - sqrt(((x - 128)/80.5)² + ((y - 128)/66)²)))) (90% of the texels exact, all within ±1): the remake can compute it or read it filtered |

No picture is mapped on 3D geometry; part 2's plane is a 2D perspective mapping.

## 6. Open points

- The twelve corner texels of the twirl table that no radius reaches keep whatever the arena held (zero in the emulator); the screen never reads them, so it does not matter.
- The init durations (27 refreshes for part 1, the W0F wait for part 2) are those of the capture at 100 M instructions per second; on a real PC part 1's init time changes A, U, V at every later moment of part 1 (and A in part 2). Part 2 is not affected otherwise: its loop starts at W0F.
- Not determined: how cpalcred.bin was made exactly (the additive nearest-colour rule above fits 88.8%); it is read from the file anyway.
