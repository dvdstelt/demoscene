# Scope "particles": the first part 0x5b4bc (IFS particles over the blurred logo)

Routines: set-up 0x5b359 (called by main at 0x3a834, before the music starts); part 0x5b4bc (called by main at 0x3a9dc in mode A); its retrace callback 0x5ba32 (called by the timer copy 0x3fd60..0x3fe9b through `call [0x3fd60]`, which holds 0x5ba32); the sine helpers 0x5b1b0 and 0x5b1dc (byte for byte copies of main's 0x3a092 and 0x3a0be); the AdLib writers 0x5b20e, 0x5b239, 0x5b2a2 (used only without a GUS). Addresses are code32 offsets (file offset in `unpacked/religion.bin` = 0xec0 + address, linear in the headless run = 0x8fc0 + address). "Record k" = record k of `full.frames` (refresh k; this part runs in mode A, 320x200 chained, 59.46 Hz). "Callback n" = the n-th call of 0x5ba32 (n = 1 is the first). Screen coordinates are original 320x200 pixels.

Verified against the capture (scripts in `models/particles/`, see its README):

- set-up 0x5b359: the model gives the 5600 target points at 0x4000c, the count `[0x3feb8]`, the final generator state `[0x40008]` = 0x3bb7a778 and the 64,000-byte background `[0xbbd4]` of `snaps/part_5b4bc.snap` exactly, from `snaps/part_5b359.snap`;
- part 0x5b4bc: the model, run from `snaps/part_5b4bc.snap` plus the callback count of every drawn frame and the music position every callback saw, renders **all 3955 records 213..4167 equal to the capture in all 64,000 indices and all 768 DAC bytes**; records 211 and 212 (before the first frame) are all index 0 with a black DAC, as main left them. The callback model reproduces the logged `[0x3fec4]`, `[0x3fea4]` and `[0xae8]` before every one of the 3954 callbacks.

The copy of `run_robot.py` used for the timing log reproduces `full.frames` and `full.ticks` for records 211..4167 byte for byte.

-----------------------------------------------------------------------------------------------------------------

## 1. What it shows

Records 211..4167 (3.01..69.54 s), music 00:01..12:3d. A dark blue background shows a part of the Orange logo ("r" and the stylised "A") magnified four times and blurred. Over it 5600 particles are drawn as small soft white dots with motion trails. The particles are the points of a **chaos game of a 2D iterated function system (IFS)** of four affine maps whose 24 coefficients move on sines, blended with 5600 points sampled inside the logo picture: the cloud takes the shapes of the animated IFS attractor (crossing streams, a fan, a large cloud, a bar), and at the morph's peak (around record 2631, 43.7 s) it forms the word "orange", rotating. There is no 3D: the cloud is 2D, rotated in the screen plane and squashed vertically by 3/4. In three stretches the IFS diverges and only a few stray dots are on screen. Captions in the bottom 20 rows: "You am I" fades in from 0b:00 and out from 0d:00, "See the Robot inside" fades in from 0f:00 and out from 11:00. The part fades in over its first 512 callbacks and fades out from order 0x12 (not to black: it ends at 188/1024 brightness).

## 2. Static data

| address | size, format | what |
|---|---|---|
| 0x4b24a | 64,000 bytes, 320x200, one byte per pixel, 0 or 255 | the Orange logo: "orange" in white on black, 4887 set pixels, bounding box x 36..283, y 78..122. Shape mask of the particles' targets; source of the background; the set-up also copies it to `[0xbbf4]` for the last part (read at 0x6b34c) |
| 0x50a10 | inside the logo | the background's source window: 0x50a10 = 0x4b24a + 70·320 + 70, an 80x50 crop at (70, 70) |
| 0x39e92 | 256 signed words | sine table, `round(32767 sin(2πi/256))` (main's; static in the file) |
| 0x3fec8 | 24 dwords | phases of the 24 IFS coefficients: 0x2000 each, except entries 10 and 11 (0) |
| 0x3ff28 | 24 signed dwords | their steps per callback: 6, -3, 0, 0, 0, -4, 18, 12, -17, -13, 40, 35, -5, 5, 0, 0, 3, 0, 4, 2, 0, 0, 0, 3 |
| 0x3ff88 | 24 dwords | the addresses of the 24 immediates the coefficients are patched into (section 4.3) |
| 0x3fea0 | word | morph phase, 0x8300 (the dword reads 0xffff8300; only the low word counts) |
| 0x3febc | dword | rotation angle, 0x3e80 |
| 0x3fec0 | dword | 7, the IFS weight multiplier |
| 0x4af0c | 200+ dwords | row offsets y·320 (static) |
| 0x5ac6f | 1 + 768 bytes | 0x5ac6f: 0 (the DAC start index); 0x5ac70..0x5ad2e: the 64-colour ramp (section 4.7); 0x5ad2f..0x5af6f: filled by the blends every frame (the file holds (23, 54, 63) repeated; only the last byte, 0x5af6f = 54, is never overwritten and is sent to the DAC) |
| 0x5ac4b | 36 bytes | per order: 0 x9, 1 x3 (orders 9..11), 0, 2 x4 (orders 13..16), 0...: only feeds the unused `[0x3fe9c]` |
| 0x4b22b | 31 bytes | the captions: `\0You am I\1See the Robot inside\1`; the printer skips the first byte of its pointer, so `[0xae8]` = 0x4b22b prints "You am I" and 0x4b234 (the `\1` ending the first) prints "See the Robot inside" |
| 0xbb3a, 0x23fa | | der piipo's font and its glyph table (core scope): 55 glyphs, A-Z, a-z, ".", 0x84, 0x94 |

## 3. The set-up 0x5b359

### 3.1 The target points (0x5b36b..0x5b420)

```c
memcpy(buf[0xbbf4], logo /*0x4b24a*/, 64000);           // for the last part
u32 r = [0x40008];                                       // 0 (file), not touched before
count = 0;                                               // [0x3feb8]
do {
    r = ror32(r + 0x9d, 13) ^ 0x13e4c;  row = (r & 0xffff) / 0x148;   // 0..199 (idiv of a zero-extended word)
    r = ror32(r + 0x9d, 13) ^ 0x13e4c;  col = (r & 0xffff) / 0xcd;    // 0..319
    if (logo[row * 320 + col] != 0) {
        pts[count].x = ((col - 0xa0) * 0xc2) >> 7;       // sar: (col - 160) * 194/128
        pts[count].y = ((row - 0x64) * 0xc2) >> 7;       // (row - 100) * 194/128
        count++;                                         // int32 pairs at 0x4000c
    }
} while (count < 0x15e0);                                // 5600 points
```

Rejection sampling of 5600 random logo pixels (in the capture: 73,331 tries, final `[0x40008]` = 0x3bb7a778, not used again: the part restarts the generator at 0). The points are integer pixel positions of the logo centred on (160, 100) and scaled by 194/128 = 1.516: x in -187..186, y in -32..33. Duplicates are possible (the same pixel drawn twice). Generator: `[0x40008]`, x = ror32(x + 0x9d, 13) ^ 0x13e4c, two calls per try.

### 3.2 The background (0x5b426..0x5b4bb)

```c
// 1. the 80x50 crop of the logo at (70, 70), each source byte >> 3 (255 -> 31), as 4x4 blocks: 320x200
for (r = 0; r < 50; r++) for (c = 0; c < 80; c++)
    for (dy = 0; dy < 4; dy++) for (dx = 0; dx < 4; dx++)
        B[(4 * r + dy) * 320 + 4 * c + dx] = logo[(70 + r) * 320 + 70 + c] >> 3;
// 2. three passes of a cross blur IN PLACE, in address order, 8-bit sums (never above 124: no wrap)
for (pass = 0; pass < 3; pass++)
    for (i = 0; i < 64000; i++)
        B[i] = (B[i - 6] + B[i + 6] + B[i + 0x780] + B[i - 0x780]) >> 2;    // +-6 pixels, +-6 rows
// 3. scale
for (i = 0; i < 64000; i++) B[i] = (B[i] * 0xaa) >> 8;                    // * 170/256
```

`B` = `[0xbbd4]`. The blur has no centre tap; it reads 1920 bytes before the buffer (the end of `[0xbbd0]`, which main clears just before the set-ups) and 1920 after it (the unused tail of the buffer's 64 KB and the start of `[0xbbd8]`: zero in the emulator; on a real machine this is whatever extended memory held, which could only touch the bottom 6 rows). The ±6 taps wrap across rows (x < 6 reads the previous row's right end). Result: indices 0..18, a blurred, 4x magnified "r" and part of the "A"; rows 0..21 are 0, the letters themselves fill rows 140..199 and the rows above get only the faint (index 1) halo.

The filter's impulse response (float version, `blur_kernel.py`): sum 1, centroid exactly on the pixel, σ = 6.0 px per pass in x and y (the in-place recursion doubles the variance of the 4-tap kernel), σ = 6√3 = 10.39 px after three passes, but only on a lattice of 6 px (every tap offset is a multiple of 6 in x and in rows). The integer version is on average 1.24 index levels darker than the float filter (up to 3.2; float peak 20.5, integer peak 18), from the three truncating `>> 2`.

## 4. The part 0x5b4bc

### 4.1 Start (0x5b4bc..0x5b521)

```c
memset(buf[0xbbcc], 0, 0x20000);       // the frame buffer AND [0xbbd0] (the trail buffer, the next 64 KB)
memset(buf[0xbbd8], 0, 0x10000);       // not used by this part
for (i = 0; i < 24; i++) phase[i] += speed[i] * 0xfe;    // [0x3fec8] += [0x3ff28] * 254: 254 callbacks ahead
[0xaf4] = 0;                           // the printer only fills its line buffer
[0x3d986] = 1;                         // the player's copy of the order index (main set it to 0)
0x3fd6c();  0x3fde7();                 // install the retrace timer (IRQ 0), measure the frame
[0xae8] = 0x4b22b;                     // caption "You am I"
```

### 4.2 The main loop (0x5b526..0x5ba27)

```c
for (;;) {
    while (!(inp(0x3da) & 8)) ;  while (inp(0x3da) & 8) ;   // wait for the START and then the END of the retrace
    if (!gus) { adlib_note(1, [0xaf8]); [0xaf8] = ror16([0xaf8] + 0x9d, 7) ^ 0x9d; }   // section 7
    printer_0x3a304();                 // the caption into the 320x20 line buffer L at 0xafa (core scope)
    palette();                         // section 4.7: blends and DAC
    memcpy(buf[0xbbcc], buf[0xbbd4], 64000);                 // the background
    patch_projection();                // section 4.4
    chaos_game_and_draw();             // sections 4.3 to 4.5
    output();                          // section 4.6: trails, caption, copy to video memory
    if ([0x3d986] >= 0x13 || ([0x3d986] >= 0x12 && [0x3d983] >= 0x3d)) break;
    if ([0x3fa59] == 1) { [0xbbfc] = 1; break; }             // Esc
}
0x3fdc0();  return;                    // restore the timer; near ret after main's push cs; call (as the set-up)
```

The loop waits for the retrace end, so a frame is drawn only if the loop is back before the 2-line retrace (lines 442..443) is over.

### 4.3 The chaos game (0x5b6c2..0x5b8af)

Every frame the coefficients are recomputed from the callback-stepped phases and patched into the four map blocks:

```c
for (i = 0; i < 24; i++) *(int32*)ptr[i] = sin7(phase[i]);   // [0x3ff88 + 4i] <- 0x5b1b0([0x3fec8 + 4i])

int S(u16 p) {                         // 0x5b1dc: 256-entry sine, high byte = entry, low byte = interpolation
    int a = sine[p >> 8], b = sine[(u8)((p >> 8) + 1)];
    return a + (((b - a) * (p & 0xff)) >> 8);                // sar
}
int sin7(u32 p) { return S(p & 0xffff) >> 7; }              // 0x5b1b0: -256..255
```

With n = the callback count when the frame is drawn, `phase[i] = phase0[i] + speed[i] * (254 + n)` (32-bit; only the low 16 bits count; unit 2π/65536). Coefficient i of map m is entry 6m + i, in the order a, b, c, d, e, f; the immediates:

| map | a | b | c | d | e | f | chosen when the low byte u of `[0x40008]` is |
|---|---|---|---|---|---|---|---|
| 0 (0x5b76a) | 0x5b777 | 0x5b77f | 0x5b78c | 0x5b794 | 0x5b7a1 | 0x5b7a7 | u < 0x1a (26/256) |
| 1 (0x5b7c5) | 0x5b7d2 | 0x5b7da | 0x5b7e7 | 0x5b7ef | 0x5b7fc | 0x5b802 | 0x1a <= u < 0xdc (194/256) |
| 2 (0x5b823) | 0x5b830 | 0x5b838 | 0x5b845 | 0x5b84d | 0x5b85a | 0x5b860 | 0xdc <= u < 0xf6 (26/256) |
| 3 (0x5b869) | 0x5b876 | 0x5b87e | 0x5b88b | 0x5b893 | 0x5b8a0 | 0x5b8a6 | u >= 0xf6 (10/256) |

The nine entries with step 0 (2, 3, 4, 14, 15, 17, 20, 21, 22) stay sin7(0x2000) = 181 (≈ 0.707·256). The others: map 0 a (period 10,923 callbacks), b (21,845), f (16,384); map 1 all six: a (3641), b (5461), c (3855), d (5041), e (1638), f (1873); map 2 a (13,107), b (13,107), e (21,845); map 3 a (16,384), b (32,768), f (21,845). Over the part: map 0 a -17..255, b -106..167, f -189..162; map 1 all -256..255; map 2 a -242..157, b 85..255, e 193..255; map 3 a 173..255, b 189..255, f 193..255.

```c
u32 r = 0;  int32 x = 0, y = 0;        // [0x40008], [0x3ffe8], [0x3ffec]: reset EVERY frame
for (i = 0; i < 5600; i++) {
    r = ror32(r + 0x9d, 13) ^ 0x13e4c;
    m = map_of(r & 0xff);              // table above
    int32 nx = (int32)(a[m] * x + b[m] * y) >> 8;            // 32-bit imul and add, wrapping, then sar 8
    int32 ny = (int32)(c[m] * x + d[m] * y) >> 8;
    x = nx + e[m];  y = ny + f[m];                           // wrapping adds
    draw_particle(i, x, y);            // sections 4.4, 4.5
}
```

The generator restarts from 0 every frame, so the sequence of maps is the same every frame (584, 4238, 564 and 214 uses of maps 0..3; it starts 1,0,0,3,1,0,1,1,1,0,...): particle i is always the image of particle i-1 under the same map, and as the coefficients move smoothly, every particle moves smoothly. The arithmetic is int32 and **it overflows**: the maps are not always contractive, and in records 213..504, 1701..2408 and 3334..4143 the chain diverges until the products wrap (the largest coordinate seen is 8,388,855, about 2^23, the most a wrapped sum shifted right by 8 can give). In those stretches most particles are far off screen and the few visible ones (2..20) are where wrapped values happen to land. A remake has to evaluate this chain exactly in int32 (wrapping multiplies and adds, arithmetic shifts) to get the same stray dots; it is only 5600 sequential steps per frame.

### 4.4 The projection (0x5b68e..0x5b72e, 0x5b8b5..0x5b915)

Patched once per frame:

```c
K1 = (S([0x3fea0]) >> 7) + 0x100;          // 0..511, into 0x5b8ce and 0x5b8d4
K2 = (0x202 - K1) * [0x3fec0];             // (514 - K1) * 7, into 0x5b8b7 and 0x5b8bd
SIN = S([0x3febc]) >> 5;                   // -1024..1023, into 0x5b8e5
COS = S([0x3febc] + 0x4000) >> 5;          // into 0x5b8ea
```

Per particle i, with (x, y) its IFS point and (px, py) = pts[i] (all products and sums int32, wrapping; every shift is sar):

```c
x0 = ((x * K2) >> 5) + px * K1;   x0 >>= 9;  // blend: IFS * (514 - K1) * 7/32 / 512 + text * K1/512
y0 = ((y * K2) >> 6) + py * K1;   y0 >>= 9;  // the IFS y has half the weight of its x
X = ((x0 * COS - y0 * SIN) >> 10) + 0xa0;            // rotation, scale 1023/1024
Y = ((3 * (y0 * COS + x0 * SIN)) >> 12) + 0x64;      // rotation, then 3/4 vertically
if (Y < 0 || Y > 0xc4 || X < 0 || X > 0x13c) skip;   // 0..196, 0..316: the whole 4x4 dot must fit
```

With n the callback count: morph phase `[0x3fea0]` = 0x8300 + 0x14 n (mod 65536), so K1 ≈ 256 - 256 sin(2π(0x300 + 20 n)/65536): 237 at the start, 0 around n = 781 (record 993: pure IFS, x scaled by 514·7/16384 = 0.22, y by 0.11), 511 around n = 2419 (record 2631: the logo points at scale 511/512 and the IFS at 21/16384 of its x: "orange"), back to 256 at n = 3238 (record 3451). Angle `[0x3febc]` = 0x3e80 + 0x13 n: 87.9° at the start, 19 units per callback (6.2° per second, one turn in 3449 callbacks = 58.0 s).

### 4.5 The particle (0x5b941..0x5b965)

```c
o = rowofs[Y] + X;                        // 0x4af0c: Y * 320
F32(o + 0x000) |= 0x071f1f07;             // bytes 07 1f 1f 07
F32(o + 0x140) |= 0x1f3f3f1f;             //       1f 3f 3f 1f
F32(o + 0x280) |= 0x1f3f3f1f;             //       1f 3f 3f 1f
F32(o + 0x3c0) |= 0x071f1f07;             //       07 1f 1f 07
```

A 4x4 dot ORed into the frame buffer `[0xbbcc]` (which holds the background), top-left corner at (X, Y), so its centre is at (X + 1.5, Y + 1.5). 0x07, 0x1f and 0x3f are nested bit masks, so overlapping dots combine as the maximum; with the background (0..18, below 32) the edges are always 31 and the core always 63, and a corner pixel becomes background | 7 (between 7 and 23). No additive blending, no saturation arithmetic.

### 4.6 Trails, caption and output (0x5b977..0x5b9e4)

```c
for (i = 0; i < 64000; i++) {             // dword-wise, but exact per byte (below)
    T[i] = (3 * T[i] + F[i]) >> 2;        // T = [0xbbd0], F = [0xbbcc]: lea eax,[ebx+2*ebx]; add; shr 2; and 0x3f3f3f3f
    vram[i] = T[i] | (i >= 57600 ? L[i - 57600] : 0);   // rows 180..199: OR the printer's line buffer L (0xafa)
}
```

The trail is a per-frame feedback, `T = floor((3T + F)/4)`. All values are at most 63, so 3T + F <= 252 fits in a byte and the dword arithmetic is exact per byte (the mask removes the bits shifted in from the next byte). Consequences: T never exceeds 60 (from below, floor((3·59 + 63)/4) = 60 is the fixed point), so indices 61..63 never appear; a pixel that only ever saw the background b settles at max(0, b - 3) (from below), and a pixel a dot has passed over settles at exactly b (from above). So the parts of the background that particles have swept are up to 3 levels brighter than the parts they have not. In the capture, of the 27,878 background pixels with b >= 3 in rows 0..179, 97 % are unswept at record 500, 37 % at record 800, 5 % at record 1200 and none from record 1600: in the first 20 seconds the swept regions stand out as brighter bands. The time constant is 1/ln(4/3) = 3.5 frames.

The caption: the printer's line buffer holds der piipo's font as 0x00/0x40/0x80/0xc0 (its two-bit coverage levels), and it is ORed only into the copy to video memory, in rows 180..199, never into T: the text has no trail. The OR sets index bits 6..7, so a text pixel of level k (1..3) shows colour 64k + T, the palette's k-th blend of the ramp colour T towards white (section 4.7). The strings are centred: x0 = (320 - width) >> 1 where width sums the glyph widths (8 for a space). "You am I": width 97, x 111..207, ink in rows 180..194. "See the Robot inside": width 231, x 44..274, ink in rows 180..194.

The whole frame (all 64,000 bytes of video memory) is rewritten every drawn frame.

### 4.7 The palette (0x5b570..0x5b659)

```c
u8 *P = (u8*)0x5ac6f;                     // P[0] = 0, the DAC start index; P[1..192]: the ramp
for (k = 1; k <= 3; k++) {                // [0x3fec4] = f, 0..256
    b = (0x15 * k * f) >> 8;              // 0x15, 0x2a, 0x3f times f / 256
    for (i = 0; i < 0xc0; i++)
        P[0xc0 * k + i] = (P[i] * (0x40 - b) + 0x3f * b) >> 6;
}
outp(0x3c8, P[0]);
for (j = 0; j < 768; j++) outp(0x3c9, (P[1 + j] * [0x3fea4]) >> 10);      // fade F = [0x3fea4], 0..1024
```

The ramp (DAC colours 0..63 = 0x5ac70..0x5ad2e): (0,4,7), (0,4,8), (0,5,9) ... through blues and lavender greys, (24,24,36) at 31, (60,60,61) at 51, and (63,63,63) from 52 to 62. Index = intensity on this ramp: the background uses 0..18 (dark blue), dots and trails up to 60 (white).

The blends read from 0x5ac6f, one byte before the colours, so they are shifted by one byte against the DAC data: colour 64k + c (c = 0..62) is exactly the blend k of colour c, `(v (64 - b_k) + 63 b_k) >> 6` per component; only the blue of colour 64k + 63 differs (it is the blend k+1 of P[0] = 0, and for colour 255 the static byte 54; colour 63 itself is (63, 63, blend_1(0)), yellow while f = 0). Colours c = 61..63 never occur (T <= 60), so this has no visible effect. With f = 256 the text levels 1, 2, 3 move the colour 21/64, 42/64 and 63/64 of the way to white; with f = 0 the text is invisible.

## 5. The callback 0x5ba32 (once per refresh)

```c
for (i = 0; i < 24; i++) phase[i] += speed[i];           // [0x3fec8] += [0x3ff28]
if ((++[0x3feb4] & 7) == 0 && [0x3d99c] != 0x3f) [0x3d99c]++;   // master volume: 0 (set by main 0x3a6dc) to 63,
                                                          // +1 every 8 callbacks: 63 at callback 504
(u16)[0x3fea0] += 0x14;                                   // morph phase
[0x3febc] += 0x13;                                        // angle
if ((++[0x3feb0] & 7) == 0) [0x3fea8] = [0x3feac];          // unused (below)
o = [0x3d986];                                            // the player's copy of the order (1 in order 0)
if (tab_5ac4b[o] == 1 && (o > 9 || [0x3d983] >= 0x36) && [0x3fe9c] > 0) [0x3fe9c] -= 1;   // unused
if (tab_5ac4b[o] == 2) [0x3fe9c] += 4;                                                    // unused
if (o < 0x12 && F < 0x400) F += 2;                        // F = [0x3fea4]: fade in
if (o >= 0x12 && F > 0) F -= 4;                           // fade out
if (0x0b <= o && o < 0x0d && f < 0x100) f += 1;           // f = [0x3fec4]: caption
if (0x0d <= o && o < 0x0f && f > 0) f -= 2;
if (o == 0x0f) [0xae8] = 0x4b234;                         // "See the Robot inside"
if (0x0f <= o && o < 0x11 && f < 0x100) f += 1;
if (o >= 0x11 && f > 0) f -= 2;
if (!gus) fake_clock();                                   // section 7
```

`[0x3d986]` is the player's copy of the order index (okean's `[0x12b76]`, "written only" there): main sets it to 0, this part to 1, and the player writes the new order into it at every order change (0x3e2c3). So order 0 reads as 1 here; nothing in this part depends on orders below 9, so that does not matter with a GUS. The row word `[0x3d983]` is only read for the end test and the unused `[0x3fe9c]`.

## 6. Time bases, records and music events

- **Per callback** (closed forms in n, the number of callbacks so far): the 24 IFS phases `phase0 + speed (254 + n)`, the morph phase 0x8300 + 20 n, the angle 0x3e80 + 19 n, the master volume min(63, n / 8). The fade F and the caption brightness f step per callback while the music position allows (below).
- **Per drawn frame**: only the trail feedback T. On a machine that draws fewer frames than refreshes, T steps fewer times per second: the trails last longer in time and break into separate dots. Positions and colours do not depend on the frame rate.
- **Random numbers**: `[0x40008]` (x = ror32(x + 0x9d, 13) ^ 0x13e4c), restarted at 0 every frame and called 5600 times per frame (once per particle): the same sequence every frame; the set-up used it from 0 as well (146,662 calls). `[0xaf8]` (x = ror16(x + 0x9d, 7) ^ 0x9d) is called only without a GUS, once per drawn frame.
- **Which record shows what**: callback n runs at line 442 of its refresh (14.19 ms into it); the loop then draws, writing the DAC within about 1.3 ms after the callback and copying to video memory early in the next refresh (3 to 6 ms into it). So the record of the callback's refresh shows the new frame's DAC with the previous frame's pixels, and the next record shows that frame's pixels. In the capture callback n runs in refresh 212 + n for n <= 2825 and 213 + n from n = 2826 (refresh 3038 has no callback: the timer interrupt came after that refresh's retrace, delayed by the GUS interrupt handler, and the timer handler waited for the next retrace); 63 callbacks have no drawn frame (171, 212, 308, 349, ... the first ones 41 and 96 apart): the main loop missed the 2-line retrace while the GUS handler ran, and the record shows the previous frame again. Both are timing accidents of the emulated machine; the model takes the drawn callback counts from the run's log.

Music events (the order is `[0x3d986]`; records are those of the capture):

| from | order | callback | record | time (s) | event |
|---|---|---|---|---|---|
| part start | (1) | 1 | 213 | 3.04 | F += 2 per callback: brightness F/1024 from 0, full (1024) at callback 512, record 724 (11.64 s) |
| 0b:00 | 0x0b | 2213 | 2425 | 40.25 | f += 1 per callback: "You am I" fades in, f = 256 at callback 2468 (record 2680) |
| 0d:00 | 0x0d | 2651 | 2863 | 47.61 | f -= 2 per callback: fades out, f = 0 at callback 2778 (record 2990) |
| 0f:00 | 0x0f | 3088 | 3301 | 54.98 | caption pointer 0x4b234 "See the Robot inside"; f += 1, 256 at callback 3343 (record 3556) |
| 11:00 | 0x11 | 3527 | 3740 | 62.36 | f -= 2: fades out, 0 at callback 3654 (record 3867) |
| 12:00 | 0x12 | 3746 | 3959 | 66.04 | F -= 4 per callback: fade out, F = 188 at the last callback (3954) |
| 12:3d | 0x12 | 3954 | 4167 | 69.54 | end test true after the frame of callback 3954 is copied (in refresh 4168, where main changes the mode: that frame is not in the capture) |

The morph and the rotation are not tied to the music: K1 = 0 around record 993 (16.2 s), "orange" around record 2631 (43.7 s).

## 7. Without a GUS

Each drawn frame 0x5b2a2(bx = 1, ax = `[0xaf8]`) writes the low byte of the generator into AdLib register 0xa1 and the high byte into 0xb1 (channel 1 frequency, block and key-on) through 0x5b20e (port 0x388/0x389, with 7 and 30 reads of the port as delays, 0x5b239), then steps `[0xaf8]`: random notes on channel 1. The instrument set-up 0x5b23d (data at 0x5b2ba) and a random helper 0x5b332 are never called. The callback runs a fake music clock: `[0xbbac]` += 0x40; when it reaches 0xe5 it drops by 0xe5 and the row word `[0x3d983]` steps (mod 64), and at each wrap `[0x3d986]` steps: one row per 3.58 callbacks, starting from order 1, so the part takes about (17·64 + 61)·3.58 = 4111 callbacks.

## 8. Shortcuts for a high-resolution remake

- **Particle positions**: integer screen pixels from `>> 9`, `>> 10`, `>> 12`. Keep the int32 IFS chain and the integer target points (they are the content, including the stray dots of the divergent stretches); compute the final blend and rotation with fractions for sub-pixel positions where no wrap occurs (in the divergent stretches use the wrapped int32 results).
- **The dot**: a 4x4 OR stamp (core 63, edge 31, corner b | 7, combined as max). Draw an anti-aliased round dot about 4 px (original pixels) across, peak 63 on the ramp, combined with max; the original's centre is at (X + 1.5, Y + 1.5). Dots are dropped whole when they would cross the right or bottom edge (X > 316, Y > 196) or start left of or above it: clip at the screen edges instead.
- **Trails**: T = floor((3T + F)/4) per drawn frame. Use T = 0.75 T + 0.25 F in floats per refresh (59.46 Hz; for another rate, the factor 0.75^(59.46 dt)). The integer version's memory of swept background (b - 3 against b, section 4.6) is an 8-bit artefact. A seek has to replay the trail: 32 frames are enough in floats (0.75^32 < 0.0001); the integer original depends on the whole history only through that swept/unswept difference.
- **Background**: 4x block magnification and three in-place 4-tap blurs on a 6-px lattice, then * 170/256, truncated at each step. Equivalent: the crop upscaled smoothly, a Gaussian of σ = 10.4 original pixels in x and in rows (the pixel is 1.2 times as tall as wide on the 4:3 screen), times 170/256 · 31/255 of the logo value, as a continuous intensity on the ramp; the original is about 1.2 levels darker than this from truncation.
- **Palette**: the index is an intensity on the 64-entry ramp (0..60 used); evaluate the ramp with interpolation between entries. The caption is white text over the frame with opacity level/3 · 63/64 · f/256 (blend weights floor(21 k f/256)/64), then everything times F/1024.
- **Text**: der piipo's font at 320x200 with two-bit coverage: a redraw of the font (core scope) drawn with the same opacity rule, rows 180..199, centred.

## 9. Pictures

- **The Orange logo at 0x4b24a** (320x200, one byte per pixel, 0/255, hand-drawn, presumably by der piipo): a redraw candidate. Here it is used as a shape mask (the 5600 target points sample its pixels; keep the original's sample set, which defines the particles' motion) and, cropped, magnified and blurred, as the background; under σ = 10.4 px of blur a redraw changes little, but the remake can use it for the crop. The last part uses the same picture (`[0xbbf4]`).
- **The background** is generated from the logo (section 3.2).
- **The palette ramp** at 0x5ac70 is static; the three blended banks are generated every frame.
- **The font** (core scope) is hand-drawn.

## 10. Unused and unknown

- `[0x3fe9c]` (0x100 in the file) is written by the callback (table 0x5ac4b) and never read. `[0x3fea8]`, `[0x3feac]`, `[0x3feb0]` and the loads `mov edx, 0x9d; mov ebp, 0x0f0f0f0f` at 0x5b666..0x5b670 are leftovers of a noise fill (as in okean's parts); they change nothing.
- The memory after the background buffer read by the blur is zero in the emulator; on real hardware it is uninitialised extended memory (bottom 6 rows only).
- The part and the set-up end with a near `ret` (0xc3) although main calls them with `push cs; call`: 4 bytes stay on main's stack per call (core scope).
- Not determined: whether the drawn-frame skips of the capture (63 of 3954) happen on a real machine; they depend on how long the GUS interrupt handler runs near the retrace.
