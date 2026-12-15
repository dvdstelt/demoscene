# Scope "tunnels": the second part (0x5e143) and the fifth part (0x675a5)

Routines: part 2 0x5e143 (set-up 0x5e143..0x5e234, main loop 0x5e239..0x5eaa8), its callback 0x5eaa9 and its retrace timer copy 0x5bc60..0x5bd9b; part 5 0x675a5 (set-up 0x675a5..0x676b9, main loop 0x676be..0x67e4b), its callback 0x67e4c and its timer copy 0x63350..0x6348b; main's tunnel table 0x3a259 / 0x3a18f with the plane reorder 0x3a5d7 and main's spot map 0x3a0e7 (all called from 0x3a51a at start-up); the text printer 0x3a304 (core scope). The routines 0x5dfd1, 0x5dffc, 0x5e065 (and part 5's copies 0x6738d, 0x673b8, 0x67421) are AdLib register writes used only without a GUS (section 0.7). Addresses are code32 offsets (file offset in `unpacked/religion.bin` = 0xec0 + address, linear in the emulator and snapshots = 0x8fc0 + address). Both parts run in **mode B** (320x240 mode X, 59.71 Hz); "refresh" is one refresh of mode B, "record k" is record k of `full.frames`, "callback n" is the n-th call of the part's retrace callback (n = 1 is the first). Screen coordinates are pixels of the 320x240 frame; "tunnel coordinates" (x, y) are pixels of the 320x200 picture the parts draw, which sits at frame rows 20..219 (frame row = y + 20).

Verified against the capture (scripts in `models/tunnels/`, see its README):

- main's tunnel table, rebuilt in Python from 0x3a259 / 0x3a18f / 0x3a5d7, equals `[0xbbc4]` in `snaps/part_5e143.snap` in all 128,000 bytes; main's spot map 0x3a0e7 equals `[0xbbc8]` in `snaps/part_675a5.snap` in all 65,536 bytes, its ramp at 0x39a0a in all 256 bytes, and the closed form of the ramp (section 0.5) gives the same 256 values;
- part 2: a Python model run from `snaps/part_5e143.snap` plus the callback count renders **all 1763 records 4170..5932 equal to the capture in all 76,800 indices** (captions included), and 1761 of their 1763 DACs; the two other DACs (records 4611, 5918) are refreshes in which the GUS interrupt held the main loop between the start of a frame and its palette write until after the record was taken (the record has the previous palette, which the model also has, one refresh later);
- part 5: the model run from `snaps/part_675a5.snap` renders **all 1758 records 9459..11216 equal to the capture**, and 1757 DACs; the other one (record 10754) is the same GUS delay;
- the inputs of both models besides the snapshot are the music position each callback sees and, because the capture drops frames (section 0.3), which callback count each drawn frame was drawn at. Both come from a logpoint run of a copy of `run_robot.py` (`models/tunnels/run_robot.py --logpoints`), not from the capture; taking the position from `full.ticks` instead (the position at the end of the callback's refresh) changes the caption of 17 of part 2's records;
- the continuous formulas of sections 1.6 and 2.6, evaluated at the 320x200 pixel centres, differ from the exact indices by 2.0..2.2 palette steps on average in part 2 and 1.0..1.3 in part 5, without bias (`cont.py`, images `runs/cont_*.png`); evaluated at the original's own integer table coordinates part 2 still differs by 1.9 steps: the rest is the original's integer arithmetic (truncated sums, byte coordinates), not a different formula.

---------------------------------------------------------------------------------------------------------------

## 0. What both parts share

The two parts are the same program with different per-pixel colouring: both read main's tunnel table (one word per pixel: a depth byte and an angle byte), both build per frame 256-entry tables of sums of cosines indexed by the two "spiral" coordinates depth + angle and depth - angle, both scroll the depth by a per-refresh counter, both scale a static grey ramp palette with three slowly cycling RGB gains, both draw the 320x200 picture at full resolution into rows 20..219 of a mode X back page, and both print captions with the shared printer into rows 200..219 by ORing the font's 2-bit values into the palette indices, which selects whitened copies of the palette. Part 2 folds the sum of three tables through a triangle into 64 intensities; part 5 looks two sums up in main's 256x256 radial spot map, which gives smooth highlights.

### 0.1 The tunnel table `[0xbbc4]` (main 0x3a259, 0x3a18f, 0x3a5d7)

Main builds it once per pass at start-up (0x3a51a calls 0x3a259 after clearing 0xbd00 dwords at `[0xbbc4]`). It is 320x200 words; byte 0 of a word is a depth, byte 1 an angle. A flag byte per pixel at `[0xbbc4] + 0x1f400` makes the first ring that reaches a pixel win.

```c
// 0x3a259: a 4096-entry cosine in words at 0xbc00, from a 32-bit recurrence in a temporary 16 KB getmem buffer
int32 c[4096]; c[0] = 0x1000000; c[1] = 0xffffec;            // 2^24, 2^24 - 20 (immediates at 0x3a27a, 0x3a280)
for (n = 2; n < 4096; n++) c[n] = (int32)(((int64)c[1] * c[n-1]) >> 23) - c[n-2];   // imul, shrd eax,edx,0x17
int16 S[4096]; S[n] = c[n] >> 14;                             // stosw, words at 0xbc00 (8 KB before the module)
for (r = 0; r < 0x271; r++) {                                 // [0xbbbc]
    v = (uint8)(0x1e00 / ((r >> 1) + 0x13));                  // [0xdc01]: idiv cx, low byte of the quotient
    ring(R = r + 1, v);                                       // 0x3a18f
}

void ring(int R, uint8 v)                                     // 0x3a18f
{
    uint32 acc = R << 8;                                      // [0xbbc0]; its high word [0xbbc2] is the angle
    for (k = 0; k < 2048; k++) {                              // bx = 2k, the sine index
        int y = floor(R * S[2k] / 4096.0) + 100;              // imul si (16-bit), shrd ax,dx,11, sar ax,1
        if ((unsigned)y < 200) {
            int x = floor(R * -S[(2k + 0x400) & 0xfff] / 2048.0) + 160;   // neg ax, imul bp, shrd ax,dx,11
            if ((unsigned)x < 320 && flag[320y + x] == 0) {
                flag[320y + x] = 1;
                uint16 h = acc >> 16;                         // 0..258: low byte = angle, high byte = carry
                word[320y + x].byte0 = (h >> 8) + v;          // depth (+1 where the angle passed 255)
                word[320y + x].byte1 = h & 0xff;              // angle = floor(R / 256 + k / 8) mod 256
            }
        }
        acc += 0x2000;
    }
}
// 0x3a5d7: reorder into planes, through [0xbbcc]: plane p word j = pixel 4j + p (j < 16000), planes one after another
// part 2's set-up (0x5e1cf): byte0 >>= 1 for all 64,000 words (part 5 reads the halved table)
```

Every pixel of the 320x200 picture is reached (checked). The planar layout means plane p, word j is tunnel pixel (x, y) = (4 (j mod 80) + p, j div 80): exactly what the parts write to byte j of plane p at row 20.

**The geometry.** The recurrence is not exactly a cosine: each step's truncation (shrd floors) adds -0.5 on average, which makes c[n] = 2^24 ((1 + e) cos(n w) - e) with w = acos(1 - 20 / 2^24) = 0.001544081 rad and e = 0.5 / (2 - 2 cos w) / 2^24 = 0.0125 (S matches 1024 ((1 + e) cos(n w) - e) to within 4.1). So with θ = 2 k w (0 .. 6.3215 rad, a little more than a full turn: 4096 w = 6.324556):

```
x = 160 + (R/2) (1.0125 sin(θ + δ) + 0.0125)     δ = +0.010343 for θ < 3072 w = 4.7434, -0.031027 above (index wrap)
y = 100 + (R/4) (1.0125 cos θ - 0.0125)
```

The tunnel is an ellipse **twice as wide as tall** on the square-pixel mode X screen (radius R/2 across, R/4 down), centred on (160, 100) in tunnel coordinates = (160, 120) in the frame. θ = 0 points straight down, θ = π/2 to the right (clockwise on screen). The drift makes the right and top halves 2.5% larger than the left and bottom ones (the centre of a ring sits 0.00625 R right of and 0.003125 R above (160, 100), at most 4 pixels at the corners). The ring index runs to R = 625, which covers the corners (R = 512 at the corner).

**The depth** of ring R is v = floor(7680 / (floor((R - 1)/2) + 19)) mod 256, continuously v = 15360 / (R + 37); the parts use d = byte0 >> 1 (0..127). For R <= 24 (an ellipse of 24x12 pixels around the centre) v is 256 or more and wraps: d jumps from 123 (R = 25) to 0 (R = 24 and 23), so the vanishing point has a small inner disc whose pattern does not continue the outer one. Where the angle passes 255 (rings with R >= 32, at the end of the sweep; what is not hidden under the pixels the start of the sweep already took is a sliver at most 0.02 rad wide just left of straight down) the depth byte is one larger.

**The angle** is floor(R/256 + k/8) mod 256: 256 θ / 6.324556 + R / 256. A full turn of the parameter covers 0..254.3 instead of 0..256, but the table has no seam: the ring plotter reads y at index 2k and x at (2k + 0x400) & 0xfff, so x runs at the angle θ' + δ, with δ = 1024 w - π/2 = +0.0103 before x's index wraps (θ' < 3072 w, the left of the screen) and δ - (4096 w - 2π) = -0.0310 after it (w = 2π / 4069.21, the cosine's step). That wrap closes the turn: in the table the angle runs 255, 0, 1 straight down. Where x decides the direction (top and bottom) the plotted angle is θ' + δ, where y does (left and right) it is θ', so the angle of a pixel at direction θ is that of the parameter θ' = θ - δ(θ) cos²θ. The R/256 term twists the angle by up to 2.4 units at the corners.

**Which sample a pixel keeps**: the first ring (smallest R) that lands in the pixel, and on it the first k. Compared with the pixel centre, the stored ring is smaller by 2.3 on average (standard deviation 1.6; a ring step is half a pixel across and a quarter pixel down), the stored angle sample lies within 0.012 rad of the centre's direction. Compared with the continuous formulas below at the pixel centre, the stored angle byte is 0.53 lower on average (the floor) with standard deviation 0.55, the halved depth byte 0.17 lower with standard deviation 0.48 (pixels with R > 40; `tunnel_table.py`).

**Continuous form for the remake** (per output point; (x, y) in tunnel coordinates, pixel n covering [n, n + 1)):

```
a = 2 (x - 160);  b = 4 (y - 100);  e = 0.0125;  f = 1 + e;  q = f*f - 2*e*e
R = (-e (a - b) + sqrt(e*e (a - b)^2 + q (a*a + b*b))) / q        // inverse of the drifted ellipse
θ = atan2(a - e R, b + e R) mod 2π                                  // 0 = down, π/2 = right
θ' = θ - δ(θ) cos²θ                                                 // δ = +0.0103 for θ' < 3072 w, else -0.0310
u = 256 θ' / 6.324556 + R / 256                                     // angle coordinate, used mod 256
d = (15360 / (R + 37) mod 256) / 2                                  // depth coordinate after part 2's halving, 0..128
```

Without the drift (R = sqrt(a² + b²), θ = atan2(a, b)) the ellipse is symmetric; the difference is at most 4 pixels at the corners. Against the exact table, the angle of this form errs by -0.03 on average with standard deviation 0.21 and is continuous straight down; without the δ term the error has standard deviation 0.47 and a seam of 1.7 units straight down (+1.15 / -0.46 on either side), which the table and the capture do not have. The inner disc (R <= 24) and the 2:1 ellipse are part of the original's look and come out of these formulas.

### 0.2 Each part's cosine table and its looping bug

Each part has its own 1024-dword table (part 2 at 0x5be04, part 5 at 0x63500); the file holds the first two dwords, c[0] = 0x01000000 and c[1] = 0x00fffec4 (2^24 - 316), and the set-up runs the same recurrence for c[2..1023] (part 2 0x5e185, part 5 0x675dd), then scales **in place**: T[n] = ((c[n] >> 16) * A) >> 8 with A = 0x4c = 76 (part 2, 0x5e1c2) or 0x64 = 100 (part 5, 0x67637), arithmetic shifts. T[n] is 76 cos(2π n / 1024) (or 100 cos) to within 1.4 (0.7 lower on average, from the floors); the recurrence's period is 1023.7 entries, but every index is taken mod 1024 and c[1023] = 0.99994 c[0], so the table is periodic. A remake uses A cos(2π φ / 1024) for a phase φ in table units.

Because the scaling overwrites c[0] and c[1], a second run of the set-up (the "yes looping" answer runs every part again) starts the recurrence from 76 and 75: T is then 0 or -1 everywhere, the patterns and the colour cycling of both parts collapse (derived from the code, not run). The parts' other variables are initialised data that no code resets either: a second pass would continue with the first pass's final phases, caption positions and fades.

### 0.3 Drawing, the flip, and which record shows which callback

The retrace timers are the usual copies (NOTES.md): part 2: install 0x5bc6c, restore 0x5bcc0, measure 0x5bce7, IRQ 0 handler 0x5bd38, real-mode stub 0x5bd74, count word 0x5bd8d, callback pointer `[0x5bc60]` = 0x5eaa9; part 5: install 0x6335c, restore 0x633b0, measure 0x633d7, handler 0x63428, stub 0x63464, count word 0x6347d, pointer `[0x63350]` = 0x67e4c. The callback runs at the start of the vertical retrace (line 490 of 527). The vertical retrace of mode B lasts only 2 lines (CRTC 0x10 = 0xea, 0x11 low nibble 0xc: lines 490..491).

Each drawn frame (both parts):

1. palette (section 0.5) and its DAC write (all 768 bytes from index 0, `outsb`);
2. the per-frame tables from the callback's phases;
3. the four planes: map mask 1, 2, 4, 8 (sequencer register 2); for plane p, 4000 dword writes of 4 bytes each, from the 16,000 table words of plane p, to page + 0x640 (row 20) .. page + 0x44bf (row 219). Each output byte is one tunnel pixel from its own table word: the effect is computed at the full 320x200 resolution, nothing is doubled;
4. (part 2 only) rows 220..239 of the page cleared (0x190 dwords, all planes);
5. the caption (section 0.4) into rows 200..219 of the page;
6. the flip: CRTC 0x0c / 0x0d = page, and the pages rotate: `[0xbbb0]` (drawn) becomes `[0xbbb4]`, `[0xbbb8]` becomes the next back page `[0xbbb0]`, `[0xbbb4]` becomes `[0xbbb8]`;
7. wait for the retrace to start and to end (part 2 right after the flip, part 5 at the top of the loop, before step 1), so at most one frame per refresh, drawn after the callback of the retrace just waited for.

Pages: part 2 uses main's values 0, 0x5000, 0xa000 (`[0xbbb0..0xbbb8]`, not set by the part); part 5 sets 0, 0x4b00, 0x9600. Main clears all of video memory (0x4000 dwords with all planes) before each part, so rows 0..19 (and in part 5 rows 220..239) stay index 0.

A frame takes about 0.6 refresh at the emulator's 100 MIPS (from line 492 to about line 280 of the next refresh), so normally the frame drawn after callback n is latched at the next retrace and shown during the refresh after it. In the capture: **part 2: record k shows the frame of callback n = k - 4170** (frame 0, drawn before the first callback, is record 4170); **part 5: n = k - 9458** (its loop waits first, so its first frame is drawn after callback 1 and shown in record 9459). The palette is written at the start of a frame, so a record's DAC holds the palette of the next frame: colours change one refresh before the picture they belong to (on real hardware too).

Frames are dropped whenever the main loop misses the 2-line retrace, which in the capture happens when the GUS interrupt (the player's tick) runs across it: the previous frame then stays for a second refresh, the callback count still advances, and the next frame skips one callback. This happened at 132 of part 2's 1763 refreshes and 133 of part 5's 1758; in 31 of part 2's frames and 17 of part 5's a callback came while the frame was being drawn, always after its tables and depth offset had been read, so that only the caption came from the newer state (the models do the same). All motion is stepped by the callback, so a dropped frame does not change the speed; a remake draws every refresh. (One emulator detail: a start address written in the same 0.2 ms emulation slice as the retrace start is latched with it; the models pick the shown frame by the latched start address in `full.ticks`, which covers this.)

Exit: part 2 leaves when the order `[0x3d986]` >= 0x1b, or = 0x1a and the row word `[0x3d983]` >= 0x3e (records end at 5932, 1a:3e); part 5 when the order >= 0x33 (records end at 11216, 32:3f). Both also leave on Esc (`[0x3fa59]`, sets `[0xbbfc]`), restore the timer (0x5bcc0 / 0x633b0) and return with a near `ret` (0x5eaa8, 0x67e4b). The test comes after the flip, so the last frame drawn (after the callback that saw the end position) is flipped but main changes the video mode right away: in part 5 that frame carries the caption "auralworks", which is never seen (section 2.7). `[0x3d986]` is the byte after the order `[0x3d985]` and equal to it in the capture; the parts compare it.

### 0.4 Captions

Both parts call the shared printer 0x3a304 once per drawn frame, after the planes, with `[0xaf0]` = 1 (centred), `[0xaf4]` = 1 (copy to video memory), `[0xaec]` = 0x3e80 (set by main before part 2 and by part 5's set-up) and `[0xae8]` = the string address minus 1 (the printer starts at `[0xae8]` + 1 and stops at the byte 1). The printer (core scope) clears its 320x20 line buffer at 0xafa, lays the glyphs of der piipo's font out from x0 = (320 - width) >> 1 (width = sum of the glyph widths from the table at 0xbb3a, 8 for a character not in it, such as the space), ORing the font bytes 0x00 / 0x40 / 0x80 / 0xc0 (2-bit pixels, pre-shifted by main), then ORs buffer byte 4i + p into plane p at `[0xaec]` + page + i (i < 1600): **frame rows 200..219**, the bottom 20 rows of the tunnel picture, centred. No caption in either part is wider than 320 pixels.

The tunnel's indices are 0..63, so a caption pixel of font value f (1, 2, 3) turns index c into 64 f + c. Entries 64..255 are rebuilt with the palette every frame as blends of entries 0..63 towards white:

```c
for (j = 1; j <= 3; j++) {
    b = (21 * j * W) >> 8;                                    // 0x15, 0x2a, 0x3f times W, shr 8
    for (c = 0; c < 64; c++)
        pal[64 j + c][ch] = (pal[c][ch] * (64 - b) + 63 * b) >> 6;   // each of R, G, B
}
```

So a caption is white text laid over the tunnel with a strength of f/3 of W/256: anti-aliased edges (f = 1, 2) are lighter, the core of the letters (f = 3) reaches white when W = 256. W is the fade (part 2, section 1.5) or a per-row envelope (part 5, section 2.5). For the remake: colour = lerp(tunnel colour, white, (f/3) (W/256) (63/64)), where (63/64) is the original's 6-bit white over 64; the font is a hand-drawn bitmap (redraw candidate, core scope).

### 0.5 Palettes and the colour cycle

Each part has a 768-byte palette in the file whose first 64 entries are a grey ramp from 0 to 63 (part 2: 0x5ce16, a bluish grey: blue 1..3 steps above red and green from entry 5 to entry 58; part 5: 0x6665c, a neutral grey with green one step above red and blue at entries 6, 10 and 40..59, then 64 entries of (0x1f, 0x35, 0x1b)); the set-up copies entries 127..0 to 128..255 (a mirror, without effect on what is shown, 0x5e14d / 0x675a5). Only entries 0..63 are used: per frame

```c
for (ch = R, G, B) {
    g[ch] = T[p1[ch]] + T[p2[ch]] + 0x2c8;                    // 712 +- 2A
    g[ch] = (g[ch] * K) >> 4;                                 // K = 0x1e = 30 (part 2), 0x15 = 21 (part 5)
    g[ch] = (g[ch] * bright) >> 8;                            // part 2 also: (g * fade) >> 8
}
for (c = 0; c < 64; c++) pal[c][ch] = clamp((base[c][ch] * g[ch]) >> 10, 0, 63);
// then the three whitened copies, section 0.4
```

The six phases are the same sequence in both parts (initial values in the file, one step per callback n, mod 1024): red p1 = 0x92 + 3n, p2 = 0x3da - 2n; green p1 = 0x7d + 4n, p2 = 0x19e - n; blue p1 = 9 - n, p2 = 0xac + 2n (part 2: `[0x5bde8]`, `[0x5bdf4]`, `[0x5bdec]`, `[0x5bdf8]`, `[0x5bdf0]`, `[0x5bdfc]`; part 5: `[0x634e0]`, `[0x634ec]`, `[0x634e4]`, `[0x634f0]`, `[0x634e8]`, `[0x634f4]`). So gain = (712 + A cos(2π p1/1024) + A cos(2π p2/1024)) K / 16384: part 2 1.03..1.58 (the ramp's top clips at 63, a washed-out brightening), part 5 0.66..1.17. The six terms have periods of 256..1024 refreshes (4.3..17.1 s) and beat against each other: grey, purple, green, brown, bluish tints in turn, the same sequence in both parts (part 5 restarts it from n = 0). Part 2 computes the 64 entries, part 5 all 256 (entries 64..255 then overwritten by the blends).

### 0.6 The spiral coordinates and the motion

In both parts a pixel with table coordinates (d, u) reads its tables at

```
i0 = (d - dh + u) & 255        i1 = (d - dh - u + dl) & 255
```

where dh is a byte decremented every callback (part 2 by 1, part 5 by 2) and dl is 0 (part 2) or a slow oscillation (part 5). Lines of constant d + u and d - u are opposite logarithmic-looking spirals (d falls with the radius as 7680 / (R + 37), u grows with the angle); decreasing dh moves both families outward, so the viewer moves into the tunnel, part 2 at 1 depth unit per refresh, part 5 at 2. The table phases (below) slide the patterns along the spirals, which turns them.

### 0.7 Dead code, and the parts without a GUS

- 0x5e000 / 0x673bc (AdLib set-up), 0x5e0f6 / 0x67557 (swaps bytes between 2x2 words of `[0xbbc4]`), 0x674b4 (a copy of main's spot map builder with `shr al, 1`, writing the ramp to 0x6651c): never called. Part 2's `[0x5be00]` = `[0xbbd4]` + 0x100 and the ramp 0..127, 127..0 at `[0xbbd4]` + 0x400, part 5's c >> 19 bytes at `[0xbbe0]` + 0x100 (overwritten every frame), its ramp at `[0xbbe0]` + 0x400, its fourth table at `[0xbbe0]` + 0x200 (computed every frame from `[0x634b4..0x634c0]`, never read) and the clearing of `[0xbbcc]` (both parts) have no effect on the picture. Part 2's `[0x5bdd4]`, `[0x5bdd8]` and part 5's `[0x634c4]`, `[0x634cc]` feed a table read whose result is overwritten (0x5e588, 0x67a47). Part 5's `[0x634f8]` (x = ror32(x + 0x60f, 1) ^ 0x2cfb per callback; the rotate count 0x21 is taken mod 32), `[0x64510]` (+8 mod 4096) and `[0x6450c]` (+1) are stepped but never used. The 128 bytes after part 2's event table (0x5db5a..0x5dbd9, another pattern of 0/1) are not read.
- Without a GUS (`[0xbbfd]` != 1) each callback runs the fake music clock (`[0xbbac]` += 0x40; at 0xe5 or more: -= 0xe5, row word + 1 mod 64, order byte `[0x3d986]` + 1 at the wrap: a row every 3.58 refreshes, against 3.44 with the module), and each frame sets AdLib channel 1's frequency from the random word `[0xaf8]` (register 0xa1 = low byte, 0xb1 = high byte, through 0x5e065 / 0x67421 and the port writer 0x5dfd1 / 0x6738d with delay loops 0x5dffc / 0x673b8), then steps it: x = ror16(x + 0x9d, 7) ^ 0x9d. The AdLib's instrument is never set (its set-up routine is not called). The capture runs with the GUS: none of this runs.
- Part 2's set-up sets the player's master volume `[0x3d99c]` to 63.

---------------------------------------------------------------------------------------------------------------

## 1. Part 2 (0x5e143): the folded tunnel with flashing captions

### 1.1 What it draws

A twisted elliptical tunnel moving towards the viewer, filled with an interference pattern of two families of opposite spirals and a slowly turning angular brightness lobe, folded through a triangle into contour-like bands of 64 grey levels, tinted by the cycling RGB gains (grey, purple, green, brown, blue). Over its bottom 20 rows, words from a list of 52 flash up for one music row each, in time with the music. It fades in at the start and out from order 0x1a.

| records | music | what |
|---|---|---|
| 4168 | 12:3d | main calls 0x5e143 (after clearing video memory, `[0xaec]` = 0x3e80); set-up, DAC black, timer |
| 4170 | 12:3d | first frame (state after 0 callbacks), black (fade 0) |
| 4170..4426 | 12:3d..14:08 | fade in: fade = n (n = callbacks), the captions' whitening with it |
| 4170..4182 | 12:3d..13:00 | caption "human resources" (from the start) |
| 4183.. | 13:01.. | captions change at the event rows (section 1.7) |
| 5719 | 1a:00 | callback 1550: fade out starts, fade = 256 - (n - 1549) |
| 5932 | 1a:3e | last record (fade 43 of 256); 5933 is the next part |

One pattern (64 rows) lasts 220 refreshes (3.68 s) in this part of the module.

### 1.2 Static data and variables

| what | where | format |
|---|---|---|
| base palette | 0x5ce16, 768 bytes | 6-bit RGB; entries 0..63 used (bluish grey ramp); 64..254 zero, 255 = (0x1f, 0x35, 0x1b) in the file |
| working palette | 0x5d116, 768 bytes | rebuilt every frame and sent to the DAC |
| cosine | 0x5be04, 1024 dwords | file: c[0] = 0x01000000, c[1] = 0x00fffec4; T after the set-up (section 0.2), amplitude 76 |
| triangle P | 0x5da16, 256 bytes | 0..63, 63..0, 0..63, 63..0 |
| dl, dh | 0x5db16, 0x5db17 (bytes) | dl = 0 (never written), dh = copy of `[0x5db18]` made once per frame (0x5e58f) |
| depth counter | 0x5db18 (byte) | 0 in the file, -1 per callback |
| caption event table | 0x5db1a, 64 bytes | 1 at rows 0, 1, 2, 3, 6, 7, 10, 11, 12, 13, 18, 19, 22, 23, 26, 27, 28, 29, 32, 33, 34, 35, 38, 39, 42, 43, 44, 45, 50, 51, 54, 55, 58, 59, 60, 61; 0 elsewhere (no 2) |
| last caption row | 0x5ce14 (word) | 0 in the file |
| caption list | 0x5dbda..0x5dfc3 | 52 strings, each followed by the bytes 1, 1; the byte 2 at 0x5dfc3 ends the list |
| variables | 0x5bd9c.. (dwords, initial values) | `[0x5bd9c]` bright 0x100, `[0x5bda0]` caption offset 0, `[0x5bda4]` white 0, `[0x5bda8]` fade 0, `[0x5bdac]` 0, `[0x5bdb0]` 0x0b, `[0x5bdb4]` 0, `[0x5bdb8]` 5, `[0x5bdbc]` 0, `[0x5bdc0]` 0x13, `[0x5bdc4..0x5bdd8]` 0, colour phases section 0.5 |
| per-frame tables | `[0xbbd4]` + 0, + 0x100, + 0x200 | B0, B1, A: 256 bytes each |

The 52 strings, in order: human resources, robot invaders, evil duplicates, human facilities, solar sequences, robot facilities, neurologicity, ancient artillery, parallax multilingual, planet earth gone, afx, metric system, plasticity, australian aboriginals, tax raises, french nuclear tests, chinese war drill, american ninjas, AFX, injection engine, strained testicles, agent mulder has died, what could happen if.., war zones among us, civil disorder anywhere, neural inactivity, custodian discounts, rare animal species, overpolluting cities, corrupted government, disrespect of the law, zone wars, sixteen innocent kids, watch me. no brains, underestimation, what has this world come, comet planet hollywood, erase your mind, fall behind the curtains, robot masters, mass producing of robots, attacking machines, innocent victims around, neutron acid milk kiss, foresea attractions, beneathe the waves, distorted minds, absorbed thoughts, stolen visions, wholesale greediness, upgradeable robots, acknowledgementalists. (The remake reads them from the list.)

### 1.3 Set-up (0x5e143..0x5e234)

```c
master_volume[0x3d99c] = 0x3f;
mirror base palette entries 127..0 into 128..255;              // no visible effect
DAC = 768 zeros;
build T (section 0.2, A = 76);
[0x5be00] = [0xbbd4] + 0x100;                                 // unused
for (all 0xfa00 words of [0xbbc4]) byte0 >>= 1;               // the depth: 0..127 from here on (part 5 too)
[0xbbd4] + 0x400: 0..127, 127..0;                             // unused
clear 64 KB at [0xbbcc];                                      // unused
[0xaf0] = 1; [0x5bda0] = 0;
install timer (0x5bc6c), measure (0x5bce7);
```

### 1.4 The callback 0x5eaa9 (once per refresh)

```c
b0 = (b0 - 1) & 0x3ff;  b8 = (b8 + 3) & 0x3ff;  c0 = (c0 + 2) & 0x3ff;     // [0x5bdb0], [0x5bdb8], [0x5bdc0]
ac = (ac + (T[b0] >> 5) + 1) & 0x3ff;                                      // [0x5bdac]  (sar: floor)
b4 = (b4 + (T[b8] >> 5) - 2) & 0x3ff;                                      // [0x5bdb4]
bc = (bc + (T[c0] >> 5) + 3) & 0x3ff;                                      // [0x5bdbc]
d4 = (d4 + 7) & 0x3ff;  d8 = (d8 - 13) & 0x3ff;                            // unused
dh_counter[0x5db18] -= 1;                                                  // byte
c4 -= 1; c8 += 2; cc -= 2; d0 += 1;     (all & 0x3ff)                      // [0x5bdc4..0x5bdd0]
colour phases: +3, -1, +4 / -2, +2, -1 (section 0.5)
if (bright > 0x100) bright -= 4;                                           // never above 0x100 here
if (order > 0x12) {
    row = row word [0x3d983];
    if (row != last && events[row]) {                                      // last = [0x5ce14]
        last = row;
        str = next(str);                                                    // [0x5bda0], below
        if (events[(row + 1) & 63] == 2 && order > 0x16) bright = 0x182;   // a flash: no 2 in the table, never
    }
}
if (order < 0x1a) { if (fade < 0x100) { fade += 1; white += 1; } }        // [0x5bda8], [0x5bda4]
else              { if (fade > 0)     { fade -= 1; white -= 1; } }
no-GUS clock (section 0.7);

int next(int i)                                                            // 0x5ec72
{
    for (;;) { b = list[i++]; if (b == 1) { if (list[i] == 2) i = 0; return i; } if (b == 2) return 0; }
}
```

Closed forms in n (callbacks since the part's start, initial values from the file): dh = -n mod 256; b0 = 0x0b - n, b8 = 5 + 3n, c0 = 0x13 + 2n; c4 = -n, c8 = 2n, cc = -2n, d0 = n; fade = white = min(n, 256) until order 0x1a. ac, b4 and bc are sums: ac(n) = Σ_{j<=n} (floor(T(0x0b - j) / 32) + 1), and so on; floor(T/32) takes the values -3..2 and sums to -517 over a 1024-refresh cycle, so ac advances 507 per 1024 refreshes on average with a swing of about ±387 (2.375 x 1024 / 2π) over the cycle; b4 advances -2048 - 517, bc 3072 - 517 per cycle. A remake steps these three integer recurrences per refresh exactly as here (1764 steps for the whole part) and interpolates between refreshes.

### 1.5 One frame (main loop 0x5e239)

```c
palette (section 0.5, K = 30, gains times bright and fade; W = white for the caption entries);
for (i = 0; i < 256; i++) {                                                // 0x5e45b
    B0[i] = (T[(ac + 64 i) & 0x3ff] + T[(b4 + 32 i) & 0x3ff] + T[(bc + 32 i) & 0x3ff]) >> 4;
    B1[i] = (T[(ac + 32 i) & 0x3ff] + T[(b4 + 16 i) & 0x3ff] + T[(bc + 32 i) & 0x3ff]) >> 4;
    A[i]  = (T[(c4 + 4 i) & 0x3ff] + T[(c8 - 4 i) & 0x3ff] + T[(cc + 4 i) & 0x3ff] + T[(d0 - 4 i) & 0x3ff]) >> 3;
}                                                                          // stored as bytes
dh = [0x5db18]; dl = 0;                                                    // 0x5e58f: once per frame
for (plane p, word j) {                                                    // 0x5e5a5.., four unrolled copies
    d = byte0, u = byte1 of the table word;
    s = A[u] + B0[(d - dh + u) & 255] + B1[(d - dh - u + dl) & 255];       // byte arithmetic
    plane p [page + 0x640 + j] = P[s & 255];                               // 0..63
}
rows 220..239 of the page = 0;
caption: list + [0x5bda0] (section 0.4, W = white);
flip, wait for the retrace; exit test (section 0.3);
```

The three tables are periodic in their index with period 256 (16, 8, 8 cycles in B0; 8, 4, 8 in B1; one cycle per 256 for each term of A, i.e. one per turn of the tunnel). B0 and B1 range ±14, A ±38; the triangle P folds the sum: P(s) = s for s mod 128 in 0..63, 127 - (s mod 128) for 64..127.

### 1.6 Per pixel, continuous (for the remake)

With d, u from section 0.1 at the output point, n the callback count (fractional between refreshes), and phases in table units:

```
T(φ)  = 76 cos(2π φ / 1024)
i0 = d + n + u;   i1 = d + n - u                                  // dh = -n
B0 = (T(ac + 64 i0) + T(b4 + 32 i0) + T(bc + 32 i0)) / 16
B1 = (T(ac + 32 i1) + T(b4 + 16 i1) + T(bc + 32 i1)) / 16
A  = (T(-n + 4u) + T(2n - 4u) + T(-2n + 4u) + T(n - 4u)) / 8
s  = A + B0 + B1
index = 63.5 - | (s mod 128) - 63.5 |                             // the triangle, 0..63.5; equal to P at integers
colour = palette(index) (interpolated between entries), then the caption blend
```

The original quantises d and u to integers and truncates each table (>> 4, >> 3), which shows as steps along the spirals; the continuous form is the same picture without them (`cont.py`). The triangle's corners (s = 63.5 and 127.5) are the bright and black contour lines of the pattern; a remake should evaluate it per output pixel (not through a 64-entry texture) so the contours stay sharp. Near the centre the spirals get arbitrarily dense (d changes by about 2 per pixel at R = 24); at high resolution the inner disc (R < 23) and the region around it alias unless filtered.

### 1.7 Captions in part 2

The caption state is an offset into the list. Each string is followed by the bytes 1, 1, so stepping to the next entry alternates between a string and an empty string (the second 1). At every callback with order > 0x12 whose row word differs from the last row that stepped and has a 1 in the event table, the offset steps once. The last row starts at 0, so row 0 of order 0x13 does not step: "human resources" (shown from the start, faded) lasts to 13:01, where the blank comes; then, in every pattern, each of the 18 pairs of event rows (0,1), (2,3), (6,7), (10,11), (12,13), (18,19), (22,23), (26,27), (28,29), (32,33), (34,35), (38,39), (42,43), (44,45), (50,51), (54,55), (58,59), (60,61) shows the next string at its first row and blanks it at its second: each word is visible for one music row (3 or 4 refreshes), 18 words per pattern, through the list 2.75 times by the end (288 caption changes in the capture: "robot invaders" from callback 16 at 13:02, blank at 13:03, "evil duplicates" at 13:06, ...). When the list's end (1, 1, 2) is reached it starts again at "human resources". The whitening W = white follows the fade (0..256), so the words fade in and out with the tunnel. The caption seen in a frame is the one the printer reads at the end of the frame (a callback during the frame can change it).

---------------------------------------------------------------------------------------------------------------

## 2. Part 5 (0x675a5): the tunnel lit through the spot map

### 2.1 What it draws

The same tunnel geometry and spiral motion, twice as fast, but each pixel is a lookup of two smooth spiral functions into a soft round light spot, which gives broad glossy highlights and dark creases that twist around the vanishing point (a bent, shiny surface rather than a pattern), tinted by the same colour cycle. Under it, one caption per pattern from a list of lyrics, fading in over the first half of the pattern and out over the second.

| records | music | what |
|---|---|---|
| 9456 | 2b:00 | main clears video memory, copies `[0xbbf0]` to `[0xbbc8]`, calls 0x675a5; set-up writes the unscaled base palette to the DAC (the page is black) |
| 9459 | 2b:01 | first frame (state after callback 1), bright = 4 |
| 9459..9522 | 2b:01..2b:13 | fade in: bright = min(4n, 256) |
| 9459.. | 2b | "float Robot float" |
| 9675 | 2c:00 | "and the Robot floats" (the records in this column are the first that show each line) |
| 9895 | 2d:00 | "let it float" |
| 10115 | 2e:00 | "it floats back to you" |
| 10335 | 2f:00 | "duplication process" |
| 10555 | 30:00 | "human robots" |
| 10777 | 31:00 | "you am I" |
| 10997 | 32:00 | "you am the Robot" |
| 11216 | 32:3f | last record; at 33:00 the part ends ("auralworks" is drawn into the last frame, never shown) |

### 2.2 Static data and variables

| what | where | format |
|---|---|---|
| base palette | 0x6665c, 768 bytes | entries 0..63 used (neutral grey ramp) |
| working palette | 0x6695c, 768 bytes | rebuilt every frame |
| cosine | 0x63500, 1024 dwords | same two seed dwords as part 2; amplitude 100 after the set-up |
| caption envelope | 0x6661c, 64 bytes | 8 r for row r < 32, 8 (63 - r) for r >= 32 (0, 8, .., 248, 248, .., 0) |
| caption list | 0x67260..0x67380 | 18 strings, each followed by one byte 1, two of each: "float Robot float", "and the Robot floats", "let it float", "it floats back to you", "duplication process", "human robots", "you am I", "you am the Robot", "auralworks"; the byte 2 at 0x67380 ends the list |
| caption offset, last row | `[0x64514]` 0, `[0x64518]` (word) 0 | |
| depth counter | 0x6725e (byte) | 0, -2 per callback; copied to 0x6725d (dh) per frame; dl at 0x6725c |
| variables | 0x63494.. (dwords) | `[0x63494]` bright 0, `[0x63498]` white 0, `[0x6349c]` 0, `[0x634a0]` 0x0b, `[0x634a4]` 0, `[0x634a8]` 5, `[0x634ac]` 0, `[0x634b0]` 0x13, `[0x634b4..0x634dc]` 0, colour phases section 0.5, `[0x634f8]` 0 |
| per-frame tables | `[0xbbe0]` + 0, + 0x100 | U, V: 256 bytes each |
| spot map | `[0xbbc8]` = `[0xbbe0]` + 0x20000, 64 KB | main's map (section 2.5), restored from `[0xbbf0]` by main before the part |

### 2.3 Set-up (0x675a5..0x676b9)

```c
mirror base palette 127..0 into 128..255; DAC = base palette (unscaled);
build T (section 0.2, A = 100);                       // also writes c >> 19 to [0xbbe0] + 0x100 (overwritten)
pages: [0xbbb0] = 0, [0xbbb4] = 0x4b00, [0xbbb8] = 0x9600;
[0xbbe0] + 0x400: 0..127, 127..0 (unused); clear [0xbbcc] (unused);
[0xaf4] = 1; [0xaf0] = 1; [0xaec] = 0x3e80;
install timer (0x6335c), measure (0x633d7);
```

### 2.4 The callback 0x67e4c (once per refresh)

```c
a0 = (a0 - 1) & 0x3ff;  a8 = (a8 + 3) & 0x3ff;  b0 = (b0 + 2) & 0x3ff;     // [0x634a0], [0x634a8], [0x634b0]
p9c = (p9c + (T[a0] >> 5) + 1) & 0x3ff;                                    // [0x6349c]
pa4 = (pa4 + (T[a8] >> 5) - 2) & 0x3ff;                                    // [0x634a4]
pac = (pac + (T[b0] >> 5) + 3) & 0x3ff;                                    // [0x634ac]
white = envelope[row word [0x3d983]];                                     // [0x63498], 0..248
if (bright < 0x100) bright += 4;                                           // [0x63494]
c8 = (c8 + 1) & 0x3ff;  d0 = (d0 - 2) & 0x3ff;                             // [0x634c8], [0x634d0] -> dl
dh_counter[0x6725e] -= 2;                                                  // byte
colour phases (section 0.5); unused counters (section 0.7);
if (row != last && (row & 0x1f) == 0) { last = row; str = next(str); }    // [0x64518], [0x64514], next() as part 2
no-GUS clock;
```

Closed forms: dh = -2n mod 256; bright = min(4n, 256); dl(n) = (T((c8 + d0) mod 1024) >> 1) & 0xff = floor(T(-n) / 2), i.e. 50 cos(2π n / 1024), one cycle in 17.1 s; p9c, pa4, pac as part 2's ac, b4, bc (floor(T/32) now -4..3, -522 over a cycle; step them per refresh).

### 2.5 One frame (main loop 0x676be)

```c
wait for the retrace start and end;
palette (section 0.5, K = 21, times bright; W = white);
for (i = 0; i < 256; i++) {                                                // 0x67906
    U[i] = ((T[(p9c + 8 i) & 0x3ff] + T[(pa4 + 4 i) & 0x3ff] + T[(pac + 4 i) & 0x3ff]) >> 1) + 0x80;   // byte
    V[i] = ((T[(p9c + 4 i) & 0x3ff] + T[(pa4 + 8 i) & 0x3ff] + T[(pac + 4 i) & 0x3ff]) >> 1) + 0x80;   // byte
}
dh = [0x6725e]; dl = (T[(c8 + d0) & 0x3ff] >> 1) & 0xff;                   // 0x67a50..0x67a75, once per frame
for (plane p, word j) {                                                    // 0x67a99.., four copies
    d = byte0, u = byte1;
    row = (2 * U[(d - dh + u) & 255]) & 255;                               // bh = al + al
    col = V[(d - dh - u + dl) & 255];
    plane p [page + 0x640 + j] = M[row][col];                              // [0xbbe0] + 0x20000 + 256 row + col
}
caption: 0x67260 + [0x64514] (section 0.4, W = white);
flip; exit test;
```

The lookup address uses the high word of `[0xbbe0]`: it reaches `[0xbbc8]` because main allocated `[0xbbe0]`, `[0xbbe4]`, `[0xbbc8]` as consecutive 64 KB blocks.

**The spot map M** (main 0x3a0e7, at start-up; written to `[0xbbc8]` and saved to `[0xbbf0]` by 0x3a51a, because parts 3 and 4 reuse `[0xbbc8]`):

```c
ramp[n], n = 0..255: E(n) = 1500 n (n-1) + n (n-1) (n-2) (n-3) / 4;   // cubic forward differences: 0, 0, 3000, +6
                     ramp[n] = min(255, E(n) >> 22) >> 2;             // 0..63, at 0x39a0a
for (bh, bl = 0..255) {                                               // signed bytes x = bl, y = bh
    r = max(1, ceil(sqrt(x*x + y*y)));                                // counted by subtracting odd numbers
    M[((bh << 8 | bl) + 0x8080) & 0xffff] = ramp[(-r) & 0xff];        // = ramp[256 - r]
}
```

So M is a round spot centred at (row 128, column 128): 63 within radius 5, 62 at 6, 61 at 7, 58 at 10, 50 at 20, 35 at 40, 22 at 64, 10 at 100, 5 at 128 (the middle of the edges), 0 in the corners (181); the 16-bit add carries for negative x, so the left half (columns 0..127) sits one row lower than the right half. The values are 0..63, indices into the scaled palette, so the spot is the tunnel's brightness. (Part 5's own copy of this builder, 0x674b4, would make values 0..127; it is not called.)

### 2.6 Per pixel, continuous (for the remake)

```
T(φ) = 100 cos(2π φ / 1024)
i0 = d + 2n + u;   i1 = d + 2n - u + dl,   dl = T(-n) / 2
s0 = T(p9c + 8 i0) + T(pa4 + 4 i0) + T(pac + 4 i0)          // -300..300
s1 = T(p9c + 4 i1) + T(pa4 + 8 i1) + T(pac + 4 i1)
Y = (s0 mod 256) - 128                                      // row - 128: the spot's centre where s0 = 128 (mod 256)
X = ((s1 / 2 + 128) mod 256) - 128                          // column - 128: centre where s1 = 0
ρ = sqrt(X² + Y²)
index = min(255, E(256 - ρ) / 2^22) / 4                     // 0..63.75, E as above with real n
```

Bright where s0 is near ±128 and s1 near 0; s0 = 0 or ±256 is the map's edge (index about 5), so the wrap of Y is continuous in practice. The original quantises U and V to bytes (2U wraps the row, losing U's lowest bit), the distance to an integer and the ramp to 64 steps; the continuous form is smooth (`cont.py`: mean difference 1.0..1.3 steps).

### 2.7 Captions in part 5

The offset steps at rows 0 and 32 of each pattern (`row & 0x1f == 0`, a different row from the last step; the last row starts at 0, so 2b:00 does not step). Every string is in the list twice, so the visible change happens at row 0 of each order: one line per pattern, eight of them (orders 0x2b..0x32). The whitening W = envelope[row]: 0 at row 0, rising by 8 per row to 248 at rows 31 and 32, falling to 0 at row 63: each line fades in and out over its pattern (stepped per row, about 3.4 refreshes). "auralworks" (the ninth pair) would come at 33:00, where the part ends; it is printed into the last frame only.

---------------------------------------------------------------------------------------------------------------

## 3. Time bases and music events (both parts)

- Everything that moves is stepped by the retrace callback (once per refresh, 59.71 Hz): the depth scroll dh, the table phases, the colour phases, part 2's fade and part 5's fade-in and dl. The palette, the tables and the picture are computed per drawn frame from that state only: nothing depends on the frame rate.
- Music positions read by the callbacks (order byte `[0x3d986]`, row word `[0x3d983]`, as seen at the retrace): part 2: captions step from order 0x13 on at the event rows; fade in while the order is below 0x1a, fade out from 0x1a; end at 1a:3e. Part 5: caption step at rows 0 and 32, caption whitening from the row; end at order 0x33.
- No random numbers are used with a GUS (the AdLib noise of section 0.7 uses the generator at `[0xaf8]` only without one; part 5's generator at `[0x634f8]` is unused).

## 4. Rendering shortcuts a high-resolution remake evaluates exactly

- The tunnel table is a 320x200 grid of byte coordinates sampled by plotting 625 rings of 2048 points with first-hit wins: evaluate R, θ, u, d per output pixel (section 0.1).
- The depth is halved to 7 bits and the angle is a byte; the tables are 256-entry byte tables of truncated sums of a 1024-entry integer cosine: evaluate the cosine sums continuously (sections 1.6, 2.6).
- Part 2's triangle P is a 256-entry table; part 5's spot is a 256x256 byte map with an integer distance and a 64-step ramp: evaluate the triangle and the spot formula per pixel.
- The palette has 64 entries of 6 bits, scaled with integer gains: compute colours as floats (base ramp entry interpolated at the continuous index, times the gains, clamped at 1); the caption entries are a colour blend towards white.
- The phases are integer counters stepped per refresh (with the floor(T / 32) speed terms): step them exactly and interpolate between refreshes.
- The captions are bitmaps of a 2-bit font ORed into the indices: draw the (redrawn) font as a white overlay with the strength of section 0.4.

## 5. Whole frame

Both parts rewrite the whole tunnel picture (frame rows 20..219) every frame; rows 0..19 are never written (black from main's clear); part 2 clears rows 220..239 every frame, part 5 leaves them black from main's clear; the caption is ORed over rows 200..219.

## 6. Pictures and textures

Nothing in these two parts is hand-drawn except der piipo's font of the captions (core scope: the font at 0x23fa, glyph table 0xbb3a; a redraw candidate). The "texture" of both tunnels is generated: sums of cosines (part 2's tables, part 5's U and V) and main's spot map (generated from a polynomial ramp). The base palettes (0x5ce16, 0x6665c) are static data read from the file. The 64x64 texture at 0x38708, which main mirrors into the 256x256 map `[0xbbdc]`, is not read by these parts (only by the third part's code at 0x62f88).

## 7. Not determined

- How often frames drop on real hardware: it depends on how long the GUS interrupt takes on the machine; the capture's rate (one refresh in 13) is the emulator's at 100 MIPS.
- The second pass of the looping mode was not run (section 0.2 is from the code).
