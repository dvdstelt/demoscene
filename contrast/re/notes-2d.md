# Scope "2d": part 4 (metaballs and greetings, final.gif) and part 6 (ball-sprite objects)

Routines: part 4 0x184a0 with the bob adder 0x18b38 and the two pixel-list routines 0x10010 / 0x10064; part 6 0x18ba0 with the morph 0x194a0, the point-file reader 0x19654, the dissolves 0x19718 / 0x19768, the transform and projection 0x197c2, the screen copies 0x19b85 / 0x19bda and the ball drawer 0x19c45. Shared helpers by what goes in and out (NOTES.md, notes-core.md): 0x10490 arena allocation, 0x104c4 open an archive file by name, 0x1a52e `fread(ptr, size, n, file)`, 0x11340 GIF loader `(name, pixels, palette or NULL, &width or NULL, &height or NULL)`, 0x10ee0 set the whole DAC (8-bit components written >> 2; NULL = black), 0x10f30 set one DAC entry, 0x10f64 build 64 fade palettes, 0x10254 clear the back buffer, 0x101ef copy it to VGA memory, 0x10208 copy it and clear it, 0x102cb wait until the refresh counter changes, 0x1de08 the music information.

Clock names: **refresh** = one screen refresh (70.086 Hz) = one record of the `.frames` capture; **counter** c = the refresh counter [0x44e20] (+1 per refresh in the timer interrupt, reset by the parts); [0x44e2c] counts the same refreshes but is never reset. A part's loop starts each frame with 0x102cb, so "the frame at counter c" is the loop iteration that starts when the counter becomes c.

**The sine tables** (notes-core.md section 6): 0x3ae0c holds trunc(32768 cos(2πk/4096)) and 0x40e0c holds trunc(32768 sin(2πk/4096)), k = 0..4095, both exact (truncated toward zero, checked against snapshot f3398, `models/2d/part4.py` regenerates them). This notes file calls them COS[] and SIN[].

**Verified** (scripts in `models/2d/`, README there; section 9): part 4's model reproduces every record of the reference capture exactly (all pixels and the DAC of A, B and C); part 6's model reproduces the program's variables, morph frames, projected points and drawn frame buffers exactly in a run from a snapshot, and explains every checked part 6 record of the reference capture as a whole model frame or a tear between two (with the DAC exact).

---------------------------------------------------------------------------------------------------------------

## Summary for the remake

### Part 4 (0x184a0)

- **A. Metaballs under the greetings** (from the XM's sync command W04, order 42 row 0, for 1,750 refreshes = 24.97 s). Ten soft balls, each the 96 × 96 field f(r) = 50 (1 − 3 (r/47)²) for r < 47/3, 75 (1 − r/47)² for r ≤ 47, 0 beyond (the Wyvill "soft object" falloff, maximum 50), are **added** into a cleared screen; the sum is the pixel's index into greets.gif's palette: black (0..14), blue (15..31), purple, red (40..63), orange, yellow, white (95), then a grey ramp from white down to black (96..255). Where two or more balls overlap the sum passes 95 and the overlap turns white and grey (the sum reaches 174 at most in the whole part, so the 8-bit sum never wraps). The balls move on Lissajous paths: ball i's centre = (160 + 56 (cos α + cos β), 100 + 26 (sin γ + sin δ)), the four angles stepping by small integers (1/4096 turn) once per refresh. Over them, greets.gif (128 × 200, the group names and "we love you") is drawn at x 96..223, its index 0 transparent. The palette fades in from black over the first 64 refreshes and out over refreshes 1,680..1,743.
- **B. final.gif appears** (256 refreshes): the screen starts black with final.gif's palette, and at each drawn frame k = 0..255 the pixels whose fond7.gif value is k get final.gif's pixels: a dissolve whose order is the grey swirl picture fond7.gif.
- **C. final.gif vanishes**: after fond3.gif is loaded and sorted (a pause that depends on the CPU: about 1.6 s at 100 MIPS, the picture stays on screen), the picture is held for 550 refreshes, then at each frame the pixels whose fond3.gif value is k (k = 0..255) are set to colour 0 (black): a dissolve to black in the order of the grey streak picture fond3.gif. The part ends at counter 806 of this phase, on a black screen.
- **Time base**: everything is counted in refreshes. The ball angles step once per refresh (with catch-up for slow frames); phases B and C step their index k once per **drawn frame** (frame-rate dependent; one frame per refresh in the capture).
- **Timeline** in the reference capture, counted from A's first refresh (the refresh after W04): B starts 1,751 refreshes later (music 47:20), C 2,120 later (47:43), part 5 2,925 later (48:49).
- **No random numbers** in part 4 or part 6.
- **Where it draws**: into the back buffer [0x44e38], copied to VGA memory at the start of the next frame right after the retrace wait (A: copy and clear; B, C: copy); the capture's records are whole frames. Every pixel is written every frame.
- **Pictures**: final.gif (320 × 200, a drawn picture: a biomechanical head and a woman's face, signed "Mon") and greets.gif (drawn text) are shown as they are: redraw candidates. fond7.gif and fond3.gif are order maps read through their indices (keep them as data: the remake thresholds a filtered map). The balls are generated.

### Part 6 (0x18ba0)

Three objects made of shaded ball sprites (bobz.bin), each point of a point list (`*.3dm` here are simple point lists, not the engine's `3DM!` format) rotated, projected and drawn as a fixed-size sprite with a **depth buffer** (a 16-bit word per pixel: high byte depth, low byte colour; the sprite adds a dome-shaped height to the point's depth, so balls intersect like spheres).
- **Phase 1** (from the sync command W06, order 79 row 0): over boite21.gif (a dark swirl picture), the 773 small balls of debut.3dm slide down from above the screen into the centre (refreshes 64..320, eased), spinning in the screen plane (2/4096 turn per refresh), and morph into debut2.3dm (a sea urchin of radiating lines; refreshes 141..267). From refresh 842 they dissolve away in rip3.gif's order (one grey level per refresh, the background stays); the phase ends at refresh 1,097 or 1,098.
- **Phase 2**: the 200 balls of fleur.3dm rise from below into place (refreshes 64..320), turning about the screen's vertical axis (4/4096 turn per refresh), and open as a flower: morph to fleur2.3dm (refreshes 420..547), then to fleur3.3dm (refreshes 980..1,107). From refresh 1,262 the whole screen (balls and background) dissolves to black in rip3.gif's order; the phase ends at refresh 1,517.
- **Phase 3**: on black, the 586 balls of final.3dm (an insect-like figure of four ball kinds) tumble about three axes; the palette fades in over the first 64 refreshes and out over refreshes 1,680..1,743; the part ends when the counter reaches 1,750.
- **Timeline** in the reference capture, counted from phase 1's first refresh (the refresh after W06): phase 2 starts 1,099 refreshes later (music 81:2), phase 3 2,617 later (83:55), part 7 4,367 later (86:55); the pauses between the phases (file loads and morph frames) are one or two refreshes.
- **Where it draws**: into a 16-bit frame buffer (depth and colour per pixel); the next frame starts by copying its low bytes straight into VGA memory (all 64,000 pixels) and restoring it from the background. The copy is still running when the display starts, so the capture's records are torn between two frames (section 9). **Time base**: every variable steps once per refresh (the catch-up loop), so the motion does not depend on the frame rate (0.6 frames per refresh in phase 1, 1 in phase 2, 0.5 in phase 3 at 100 MIPS).
- **Pictures**: boite21.gif is shown as it is (redraw candidate; its palette also colours the balls, so the palette must stay). The five ball sprites of bobz.bin are small pictures of shaded, textured spheres (15, 23 and 31 pixels wide) drawn in boite21's palette: redraw candidates, keeping their dome height maps. rip3.gif is an order map (data).

---------------------------------------------------------------------------------------------------------------

## 1. Files and static data

| what | where | format, use |
|---|---|---|
| `greets.gif` | archive | 128 × 200, GIF87a, 256-colour palette. Text: 9 group names (EKO, HALCYON, IMPACT, MELON, NOOON, ORANGE, PULSE, SYNDROME, VALHALLA) in white capitals with a dark outline, then "we love you" in smaller lower case. Uses 32 indices: 0 (background, blue (0, 0, 255) in the file, made black and transparent by part 4) and 31 indices of the grey ramp 95..251 (anti-aliased letters: 244 (dark outline, 3,223 pixels), 95 (white, 933), 134, 178, 214, ...). Its palette is the palette of part 4 A (the ball colours) |
| `final.gif` | archive | 320 × 200, own palette (147 indices used, 0..231). The picture of part 4 B / C |
| `fond7.gif` | archive | 320 × 200, grey ramp palette (index = grey level), 253 indices used, 0..255. The appearance order of part 4 B (a swirl) |
| `fond3.gif` | archive | 320 × 200, grey ramp palette, 228 indices used, 19..246. The disappearance order of part 4 C (streaks) |
| ball paths | image 0x3028c .. 0x303cc | 10 × 32 bytes, int32 each: B, A, dB, dA, D, C, dD, dC (section 2.3). The running values live there: part 4 overwrites them (it runs once) |
| field constants | image 0x3a4ea .. 0x3a4fd | floats 75.0, 3.0, 50.0, 47.0, 15.666667 (47 / 3) |
| `boite21.gif` | archive | 320 × 200, own palette (128 indices used, 0..249). Background of part 6 phases 1 and 2; its palette is part 6's palette (balls included) |
| `rip3.gif` | archive | 320 × 200, grey ramp palette, 254 indices used, 1..254. The dissolve order of part 6 phases 1 and 2 (diagonal ripples) |
| `bobz.bin` | archive | 16,384 bytes: 8 sprites of 2,048 bytes; sprites 0..4 used, 5..7 empty (section 5.5) |
| `debut.3dm`, `debut2.3dm` | archive | point lists, 773 points each, sprite 0 |
| `fleur.3dm`, `fleur2.3dm`, `fleur3.3dm` | archive | point lists, 200 points each, sprite 3 |
| `final.3dm` | archive | point list, 586 points, sprites 1, 2, 3, 4 |
| 512 · cos, 512 · sin | image 0x303d2, 0x323d2 | 4096 int16 each: trunc(512 cos(2πk/4096)), trunc(512 sin(2πk/4096)); 109 and 112 entries are 1 more than that (values within 0.02 of an integer, computed in lower precision) |
| part 6 angles | image 0x303cc, 0x303ce, 0x303d0 | int16 a1, a2, a3 (initial values 0) |

The part 6 `.3dm` files are not the 3D engine's `3DM!` files: **int16 n, then n × (int16 x, int16 y, int16 z, int16 sprite)**, nothing else (the file sizes are exactly 2 + 8n). 0x19654 reads them with one `fread(&v, 2, 1, f)` per value into a buffer of int16: buf[0] = n, buf[1 + 4i .. 4 + 4i] = x, y, z, sprite.

---------------------------------------------------------------------------------------------------------------

## 2. Part 4 (0x184a0)

### 2.1 Set-up

```c
void part4(void)                                       // 0x184a0
{
    back = alloc(64000);                               // [0x44e38]
    setDac(NULL); clearBack(); showBack();             // black DAC, black screen (0x10450 = 0x101ef)
    pal    = alloc(768);                               // [0x4c7e8]
    fades  = alloc(64 * 768);                          // [0x4c7b0]
    greets = alloc(128 * 200);                         // [0x62a84]
    mask   = alloc(0xc800);                            // [0x62a78] (25,600 bytes used)
    bob    = alloc(96 * 96);                           // [0x62a94]
    loadGif("greets.gif", greets, pal, NULL, NULL);
    pal[0] = pal[1] = pal[2] = 0;                      // index 0: blue in the file, now black
    makeFades(NULL, pal, fades);                       // 0x10f64, 2.6
    setDac(NULL);
    for (i = 0; i < 128 * 200; i++) mask[i] = greets[i] == 0 ? 0xff : 0x00;
    n = 0;
    for (y = -48; y < 48; y++)                         // the ball, 2.2
        for (x = -48; x < 48; x++) bob[n++] = ballField(x, y);
    final = alloc(64000);                              // [0x62a80]
    order = alloc(64000);                              // [0x62a70]
    list  = alloc(64000 * 2);                          // [0x6290c] uint16
    start = alloc(0x400);                              // [0x62a9c] uint16 [256]
    count = alloc(0x400);                              // [0x62a7c] uint16 [256]
    loadGif("fond7.gif", order, NULL, NULL, NULL);
    loadGif("final.gif", final, pal, NULL, NULL);      // pal is final.gif's palette from now on
    sortByIndex(order);                                // 2.4
    do gmpGetInformation(handle [0x69768], &info);     // 0x1de08 (cdecl), info pointer in [0x44e3c]
    while (info->sync != 4);                           // info + 0x14 = [handle + 0x50]
    ...
```

The sync value is the parameter of the last MIDAS sync command (XM effect W, 0x20) the player has read; CONTRAST.XM has **W04 at order 42, row 0** (channel 1) and W06 at order 79, row 0 (channel 3) (`models/core/xmscan.py 20`). Part 4 polls in a busy loop (no retrace wait), so A starts at the first refresh after the player reads that row. If W04 had passed before the part reached the loop, the loop would never end (it does not happen: part 3 ends before order 42).

### 2.2 The ball (0x185a3 .. 0x18659)

```c
uint8 ballField(int x, int y)                         // x, y = -48..47; bob[(y + 48) * 96 + x + 48]
{
    float r = sqrt(x * x + y * y);                     // fild, fsqrt, kept as float
    float d = r / 47.0f;                               // kept as float
    float v;
    if (r < 15.666667f)  v = (1 - d * d * 3) * 50;     // r < 47 / 3
    else if (r <= 47.0f) v = (1 - d) * 75 * (1 - d);
    else                 v = 0;
    return (int)v;                                     // truncated (0x1f3d0 sets the FPU to chop for the fistp)
}
```

Both pieces meet at r = 47/3 (value 33.3) with the same slope: this is f(d) = 50 (1 − 3d²) for d < 1/3, 75 (1 − d)² for 1/3 ≤ d ≤ 1, the soft-object (Wyvill) falloff scaled to 50. The centre is bob[48][48] = 50 (offset (48, 48) from the top-left); row 0 and column 0 (x or y = −48, r ≥ 48) are all zero, so the ball fills a 95-pixel square around the centre. Remake: evaluate f(|p − centre| / 47) in float, no truncation.

### 2.3 Loop A: the balls (0x187a6 .. 0x1896c)

```c
    counter = 0; t0 = 0; k = 0;                        // [0x44e20], [0x44e14], [0x62a98]
    do {
        waitRefresh();                                 // 0x102cb
        t0 = refreshes;                                // [0x44e2c]
        setDacEntry(0, 0x000000);                      // colour 0 black
        if (counter <= 63)                       setDac(fades[counter]);
        if (counter - 1680 >= 0 && counter - 1680 <= 63) setDac(fades[63 - (counter - 1680)]);
        showAndClear();                                // 0x10208: VGA = back (dwords), back = 0
        for (i = 0; i < 10; i++) {                     // ball i: int32 at 0x3028c + 32 i
            B = p[0]; A = p[1]; dB = p[2]; dA = p[3]; D = p[4]; C = p[5]; dD = p[6]; dC = p[7];
            y = (int16)(((SIN[C & 0xfff] + SIN[D & 0xfff]) * 0x34) >> 16);   // -52 .. 52
            x = (int16)(((COS[A & 0xfff] + COS[B & 0xfff]) * 0x70) >> 16);   // -112 .. 112
            addBall(x, y);                             // 0x18b38
        }
        for (y = 0; y < 200; y++)                      // the greetings, 32-bit and / or per 4 pixels
            for (x = 0; x < 128; x++)
                back[y * 320 + 96 + x] = (back[y * 320 + 96 + x] & mask[y * 128 + x]) | greets[y * 128 + x];
        n = refreshes - t0 + 1;                        // 1 + the refreshes that passed while drawing
        while (n-- > 0)
            for (i = 0; i < 10; i++) { B += dB; A += dA; D += dD; C += dC; }   // in place, int32, never wrapped
        if (key == 0x39) setDacEntry(0, 0x00003f);     // Space: colour 0 dark blue (CPU time bar, a debug aid)
    } while (key != 1 && counter < 1750);              // Esc ends A early (B and C still run)

void addBall(int16 x, int16 y)                         // 0x18b38
{
    uint8 *d = back + (y + 0x34) * 320 + x + 0x70;     // top-left; the centre is at (x + 160, y + 100)
    for (row = 0; row < 96; row++, d += 320)
        for (j = 0; j < 24; j++) ((uint32 *)d)[j] += ((uint32 *)(bob + row * 96))[j];
}
```

The ball table (static, 0x3028c; B, A, dB, dA, D, C, dD, dC):

| i | B | A | dB | dA | D | C | dD | dC |
|---|---|---|---|---|---|---|---|---|
| 0 | 0 | 0 | 1 | 2 | 0 | 0 | 2 | 1 |
| 1 | 100 | 1000 | 4 | 3 | 100 | 1000 | 8 | 2 |
| 2 | 200 | 2000 | −10 | −2 | 200 | 2000 | −8 | −3 |
| 3 | 300 | 3000 | 5 | 1 | 300 | 3000 | −4 | −2 |
| 4 | 400 | 4000 | 6 | −4 | 400 | 4000 | 5 | −2 |
| 5 | 500 | 5000 | 7 | 5 | 500 | 5000 | 10 | 4 |
| 6 | 600 | 6000 | 8 | 6 | 600 | 6000 | 9 | −3 |
| 7 | 700 | 7000 | 9 | 7 | 700 | 7000 | 4 | 2 |
| 8 | 800 | 8000 | 10 | 1 | 800 | 8000 | −1 | −4 |
| 9 | 900 | 9000 | 0 | −2 | 900 | 9000 | 2 | 0 |

(the remake reads them from the image at 0x3028c + 32 i: B, A, dB, dA, D, C, dD, dC as int32).

The 32-bit adds would carry from one pixel into the next if a byte passed 255; over the whole part the sum stays at or below 174 (checked for every refresh of A), so the adds are plain per-pixel sums. With the greetings drawn over the sum, the frame overwrites every pixel (the clear covers the rest).

**Time base.** The frame at counter c sees the angles after c − 1 steps: angle(c) = angle0 + (c − 1) · d (the catch-up loop keeps one step per refresh even when a frame takes longer than a refresh; the step count is read from [0x44e2c], which the part never resets). Since 0x10208 copies the buffer at the start of the next frame, **the screen at counter c shows the balls after c − 2 steps**, with the palette fades[min(c, 63)] (set before the copy in the same frame). In the remake, with t in refreshes since the W04 row (counter c ≈ t): ball i's centre in original pixels is

    x = 160 + 56 (cos(2π (A + n dA) / 4096) + cos(2π (B + n dB) / 4096)),
    y = 100 + 26 (sin(2π (C + n dC) / 4096) + sin(2π (D + n dD) / 4096)),   n = c − 2 (continuous)

(56 = 0x70 / 2 and 26 = 0x34 / 2: the int16 >> 16 of a sum of two 32768-scaled values times 0x70 or 0x34). The original truncates the position to whole pixels (>> 16 of a signed product: floor).

### 2.4 The pixel lists (0x186e7 .. 0x18772 and 0x18a1e .. 0x18aa9): "the pixel tables at 0x62a7c .. 0x62a9c"

```c
void sortByIndex(uint8 *order)                         // a counting sort by index, 256 passes over the picture
{
    n = 0;
    for (v = 0; v < 256; v++) {
        start[v] = n; count[v] = 0;                    // uint16 [0x62a9c], [0x62a7c]
        for (p = 0; p < 64000; p++)
            if (order[p] == v) { count[v]++; list[n++] = p; }   // uint16 screen offsets, [0x6290c]
    }
}
void drawIndex(void)  { v = k & 0xff; for (j = 0; j < count[v]; j++) back[list[start[v] + j]] = final[list[start[v] + j]]; }   // 0x10010
void clearIndex(void) { v = k & 0xff; for (j = 0; j < count[v]; j++) back[list[start[v] + j]] = 0; }                         // 0x10064
```

(both read k [0x62a98] as a byte; they are assembler routines with `pushad`/`popad` and `loop`). The sort makes 16.4 million comparisons: with the GIF decoding about 1.6 s at the capture's 100 MIPS (113 refreshes for fond3). For the remake the lists are just "the pixels whose order-map value is v".

### 2.5 Loops B and C (0x18972 .. 0x18b0a)

```c
    waitRefresh(); setDac(NULL);
    memset(back, 0, 64000); showAndClear();            // black screen
    setDac(pal);                                       // final.gif's palette (immediately, no fade)
    counter = 0; k = 0;
    do {                                               // B
        waitRefresh();
        setDacEntry(0, 0);
        showBack();                                    // 0x101ef: VGA = back (no clear)
        if (counter < 260) { drawIndex(); k++; }       // always true inside the loop
        if (key == 0x39) setDacEntry(0, 0x3f);
    } while (counter < 256);
    loadGif("fond3.gif", order, NULL, NULL, NULL);
    sortByIndex(order);                                // the picture stays on screen meanwhile
    counter = 0; k = 0;
    do {                                               // C
        waitRefresh();
        setDacEntry(0, 0);
        showBack();
        if (counter > 550) { clearIndex(); k++; }
        if (key == 0x39) setDacEntry(0, 0x3f);
    } while (counter < 806);
}
```

**Time base: k steps once per drawn frame**, not per refresh (frame-rate dependent). In the capture each frame takes less than a refresh, so k = c − 1 in B's frame at counter c, and the screen at counter c shows final.gif where fond7 < c − 1 (the copy comes before the draw). Index 255 is drawn at counter 256 and first shown by C's first copy. A machine that drops frames would leave the pixels of the last fond7 levels black (the loop ends at counter 256 whatever k is). In C the screen at counter c shows final.gif without the pixels whose fond3 value is below c − 551 (c > 551); fond3 has no values below 19 or above 246, so the first pixels go at counter 571 and the screen is black from counter 798 to 806.

Remake: B: pixel visible when fond7(p) < t − 1 (t = refreshes since B started; with a filtered fond7 map and continuous t this is a smooth threshold dissolve); C: pixel black when fond3(p) < t − 551.

### 2.6 Palettes

- A: greets.gif's palette with index 0 black. `makeFades(NULL, pal, fades)` (0x10f64 with a NULL first palette) builds 64 palettes: fades[k][i] = (k · (pal[i] << 2)) >> 8 = floor(k · pal[i] / 64), 8-bit; the DAC gets them >> 2. fades[63] = floor(63 · v / 64): **the fade-in ends one step short of the palette** (most entries above 64 stay one 6-bit level below the file's value for the whole of A, e.g. 255 → 62 instead of 63; an integer artefact, the remake can fade to the full palette). Fade-in: counter 0..63 (fades[c]); fade-out: counter 1680..1743 (fades[63 − (c − 1680)]); black (fades[0]) from 1743 to the end of A.
- Every frame sets colour 0 to black (0x10f30 with 0); Space sets it to 0x00003f (6-bit (0, 0, 15)) after the frame's work (debug).
- B and C: final.gif's palette, set at once at the start of B (the screen is black then).
- What A shows: index = ball sum (0..174) or a greetings index. Ramp (8-bit values in the file): 1..14 black, 15..31 blue from (0, 0, 27) to (67, 51, 203), 32..39 purple to dark red, 40..63 red to pink (95, 19, 47) → (255, 147, 151), 64..95 orange, yellow, white (255, 255, 255 at 95), 96..255 a grey ramp from 251 down to 0 (about −1 level per index). So a ball alone is blue at its rim and red in its middle (50); two overlapping balls reach the yellow-white band; three or more turn grey.

### 2.7 How part 4 ends

At counter 806 of C. VGA memory: all black except the pixels of fond3 value 255 (none: fond3's maximum is 246), so a black screen; the DAC: final.gif's palette with colour 0 black. Part 5 starts from that.

Timeline in the reference capture (`full.*`, records = refreshes): the routine starts at record 12,889 (music 41:8) and is ready for W04 about 120 refreshes later (GIF decoding, the ball table, the fond7 sort); A's counter 1 is record 13,132, the first refresh after the player read order 42 row 0; A ends at record 14,881 (counter 1,750), record 14,882 is the black frame between A and B; B's counter 1 is record 14,883 (music 47:20), B's last frame (counter 256) record 15,138, then fond3 is loaded and sorted while final.gif stays on screen (counter 257..369, 113 refreshes = 1.61 s); C's counter 1 is record 15,252 (47:43); the screen is black from record 16,049 (counter 798); part 5 starts at record 16,057 (48:49). So, from A's first refresh: B starts 1,751 refreshes later, C 2,120 later, and part 5 2,925 later.

---------------------------------------------------------------------------------------------------------------

## 3. Part 6 (0x18ba0): set-up

```c
void part6(void)                                       // 0x18ba0
{
    back = alloc(64000); memset(back, 0, 64000);       // [0x44e38]; part 6 does not use it otherwise
    pal   = alloc(768);                                // [0x4c7e8]
    fades = alloc(64 * 768);                           // [0x4c7b0]
    frame = (int16 *)(alloc(0x3fc00) + 0xc000);        // [0x696f4] the frame buffer
    bg    = (int16 *)(alloc(0x3fc00) + 0xc000);        // [0x696e4] the background
    list  = alloc(64000 * 4);                          // [0x6290c] uint32
    start = alloc(256 * 4);                            // [0x62a9c] uint32
    count = alloc(256 * 2);                            // [0x62a7c] uint16
    sprites = alloc(16384);                            // [0x696b4]
    frames  = alloc(0x64000);                          // [0x696fc] (also [0x696f8], [0x62a70]): pictures, then the morph frames
    proj = alloc(0x1860); objA = alloc(0x1860); objB = alloc(0x1860); objC = alloc(0x1860);   // [0x696dc], [0x69710], [0x6970c], [0x69708]
    loadGif("boite21.gif", frames, pal, NULL, NULL);
    for (y = 0; y < 200; y++) for (x = 0; x < 320; x++)
        bg[(y + 32) * 384 + 32 + x] = 0x8100 | frames[y * 320 + x];        // depth byte 0x81 (the lowest), colour
    loadGif("rip3.gif", frames, NULL, NULL, NULL);
    n = 0;                                             // counting sort as in part 4, entries are frame-buffer word indices
    for (v = 0; v < 256; v++) {
        start[v] = n; count[v] = 0;
        for (y = 0; y < 200; y++) for (x = 0; x < 320; x++)
            if (frames[y * 320 + x] == v) { count[v]++; list[n++] = (y + 32) * 384 + 32 + x; }
    }
    clearBack();
    makeFades(NULL, pal, fades);                       // black → boite21's palette, as in part 4 (2.6)
    setDac(NULL);
    fread(sprites, 1, 16384, open("bobz.bin"));
    load3dm("debut.3dm", objA); load3dm("debut2.3dm", objB);
    N = objA[0];                                       // [0x696cc] = 773
    morph(objA, objB, frames, 64);                     // 5.1
    do gmpGetInformation(handle, &info); while (info->sync != 6);   // W06: order 79, row 0
    ...
```

**The frame buffer** ([0x696f4], same layout for the background [0x696e4]): int16 words, 384 per row (0x300 bytes); the screen is rows 32..231, columns 32..351. The margins (32 columns left and right, 32 rows above, 45 below, plus 0xc000 bytes before row 0) let sprites be clipped by their top-left corner only. Each word: **high byte = depth (signed), low byte = colour index**. The background words are 0x81xx (depth −127, below anything a ball can have).

**Showing a frame** (both write straight into VGA memory 0xa0000, at the start of the frame right after the retrace wait):
- 0x19bda (phases 1, 2): for the 200 × 320 screen words: VGA = low byte, then the word = the background word (restores the visible part; the margins keep whatever was drawn into them, which is never shown);
- 0x19b85 (phase 3): VGA = low byte, then the word = 0x8100 (colour 0, depth 0x81).

The copy takes about 270,000 instructions (17 per 4 pixels): at 100 MIPS that is longer than the vertical blank, so **the capture's records show the copy in progress** (the top of the screen from the new frame, the bottom from the frame before; section 9). A real VGA would show the same tear wherever the copy is when the beam passes. The remake draws whole frames.

---------------------------------------------------------------------------------------------------------------

## 4. Part 6: the three loops

### 4.1 Phase 1: debut → debut2 (0x18ed8 .. 0x1909a)

```c
    D = 400; a1 = a2 = 0;                              // [0x696b0]; [0x303cc], [0x303ce]; a3 [0x303d0] keeps its value (0)
    cx = 0xc0; cy = 0x84;                              // [0x696c8], [0x696c4]: buffer coordinates of the screen centre (160, 100)
    phase = 0; amp = 256;                              // int16 [0x6971e], [0x6971c]
    k = -1;                                            // [0x696bc]
    counter = 0; t0 = 0;
    do {
        waitRefresh(); t0 = refreshes;
        setDacEntry(0, 0);
        if (counter < 64) setDac(fades[counter]);
        showRestore();                                 // 0x19bda: shows the frame drawn by the previous iteration
        cy = 0x84 - ((COS[phase & 0xfff] * amp) >> 15);
        f = counter <= 140 ? 0 : min((counter - 140) >> 1, 63);
        points = frames + f * N * 8;                   // [0x69704]
        transform(points);                             // 0x197c2, 5.2
        drawBalls();                                   // 0x19c45, 5.3
        if (k >= 0 && k < 256) restoreUpTo(k);         // 0x19768: for v = k .. 0: frame[list[start[v] + j]] = bg[...]
        n = refreshes - t0 + 1;
        while (n-- > 0) {
            a3 += 2;
            if (counter > 63 && amp > 0) { phase += 4; amp--; }
            if (counter > 840) k++;
        }
        if (key == 0x39) setDacEntry(0, 0x3f);
    } while (k < 256);
    k = 255; restoreUpTo(255);                         // the buffer is the background only
```

### 4.2 Phase 2: fleur → fleur2 → fleur3 (0x1909f .. 0x192f0)

```c
    load3dm("fleur.3dm", objA); load3dm("fleur2.3dm", objB); load3dm("fleur3.3dm", objC);
    N = objA[0];                                       // 200
    morph(objA, objB, frames, 128);
    morph(objB, objC, frames + N * 8 * 128, 128);      // frames 128..255
    showRestore();                                     // shows the background, restores
    D = 300; cx = 0xc0; cy = 0x84; a3 = 0x400; amp = 256; counter = 0; a2 = a1 = 0; phase = 0; k = -1;
    do {
        waitRefresh(); t0 = refreshes;
        setDacEntry(0, 0);
        showRestore();
        cy = 0xa4 + ((COS[phase & 0xfff] * amp) >> 15);
        if (counter < 420) f = 0;
        else if (counter < 980) f = min(counter - 420, 127);
        else f = 128 + min(counter - 980, 127);
        points = frames + f * N * 8;
        transform(points); drawBalls();
        if (k >= 0 && k < 256) clearUpTo(k);           // 0x19718: for v = k .. 0: frame[list[start[v] + j]] = 0
        n = refreshes - t0 + 1;
        while (n-- > 0) {
            a1 += 4;
            if (counter > 63 && amp > 0) { phase += 4; amp--; }
            if (counter > 1260) k++;
        }
        if (key == 0x39) setDacEntry(0, 0x3f);
    } while (k < 256);
```

No palette writes in phase 2 (the DAC keeps fades[63] from phase 1).

### 4.3 Phase 3: final (0x192f6 .. 0x19474)

```c
    setDac(NULL);
    load3dm("final.3dm", objA); N = objA[0];           // 586
    showRestore();                                     // shows the (black) buffer left by phase 2; restores boite21 into it
    a1 = a2 = a3 = 0; cy = 0x84; k = -1; D = 300; phase = 0; amp = 256; counter = 0; cx = 0xc0;
    do {
        waitRefresh(); t0 = refreshes;
        setDacEntry(0, 0);
        showClear();                                   // 0x19b85: shows the frame, fills it with 0x8100
        if (counter < 64) setDac(fades[counter]);
        if (counter >= 1680 && counter - 1680 < 64) setDac(fades[63 - (counter - 1680)]);
        points = objA + 1;                             // the file's points, no morph
        transform(points); drawBalls();
        n = refreshes - t0 + 1;
        while (n-- > 0) { a1 -= 3; a2 -= 1; a3 += 2; }
        if (key == 0x39) setDacEntry(0, 0x3f);
    } while (counter < 1750);
}
```

(the first frame of phase 3 shows boite21 restored by the showRestore before the loop, but with fades[1], which is black for every entry. Likewise the first frame of phase 1 copies whatever the arena held in the frame buffer, under fades[1]: black.)

### 4.4 Time bases, closed forms

Every variable steps once per refresh (catch-up as in part 4), and the conditions read the counter of the frame that does the steps. The frame drawn at counter c therefore sees (clamp(x, lo, hi) limits x to lo..hi):

| variable | phase 1 | phase 2 | phase 3 |
|---|---|---|---|
| a1 | 0 | 4 (c − 1) | −3 (c − 1) |
| a2 | 0 | 0 | −(c − 1) |
| a3 | 2 (c − 1) | 1024 | 2 (c − 1) |
| m = amp steps | clamp(c − 64, 0, 256) | same | (unused) |
| amp, phase | 256 − m, 4m | same | |
| cy (buffer) | 132 − ((COS[4m] · (256 − m)) >> 15) | 164 + ((COS[4m] · (256 − m)) >> 15) | 132 |
| morph frame f | c ≤ 140: 0; else min((c − 140) >> 1, 63) | c < 420: 0; c < 980: min(c − 420, 127); else 128 + min(c − 980, 127) | none |
| dissolve k | −1 + max(0, c − 841) | −1 + max(0, c − 1261) | none |
| D, cx | 400, 192 | 300, 192 | 300, 192 |

The screen at counter c shows the frame drawn at counter c − 1 (or the last frame drawn before c, when frames take longer than a refresh: phases 1 and 3 in the capture, section 9). Angles are in 1/4096 turn (& 0xfff when read). In screen pixels the object's centre is (160, cy − 32): phase 1 starts at y = −156 (off screen above) and eases into y = 100 between counter 64 and 320 (offset 256 · (1 − m/256) · cos(2π m / 1024), from 256 down to 0 with zero speed at the end); phase 2 comes from y = 388 (below) into y = 132.

Phase lengths: a loop ends at the end of the first frame whose steps bring k to 256 (phase 1: the frame started at counter 1,097, or the one before it when frames are skipped; phase 2: 1,517) or, in phase 3, that ends with the counter at 1,750 or more. Between the phases only files are read and morph frames made: one or two refreshes at 100 MIPS (section 9). Part 6's first phase waits for W06.

For the remake (c = the counter of the drawn frame, continuous; the screen at time t shows c = t − 1): the morph is a lerp with fraction min((c − 140) / 128, 63/64) in phase 1 (the original steps it every second refresh, the `>> 1`), and in phase 2 min((c − 420) / 128, 127/128) from fleur to fleur2, then from c = 980 min((c − 980) / 128, 127/128) from fleur2 to fleur3 (so at 980 the shape jumps by 1/128 of the first motion); the dissolves hide the pixels with rip3 ≤ c − 842 (phase 1) or rip3 ≤ c − 1262 (phase 2), one grey level per refresh.

### 4.5 How part 6 ends

When a phase 3 frame ends with the counter at 1,750 or more (in the run: the frame started at counter 1,749, which ends at 1,750; part 6 then returns at once). In the reference capture phase 2 starts 1,099 refreshes after phase 1's first refresh (W06), phase 3 2,617 after it and part 7 4,367 after it (section 9). The DAC is black since counter 1,743 (fades[0]; the record at 1,744 can still show fades[1], section 9); VGA memory holds the last copied frame of final.3dm (invisible). Part 7 starts from that.

---------------------------------------------------------------------------------------------------------------

## 5. Part 6: the routines

### 5.1 morph (0x194a0): linear interpolation in 8.8 fixed point

```c
void morph(int16 *a, int16 *b, int16 *out, int16 steps)   // EAX, EDX, EBX, CX
{
    n = a[0];                                          // b's count is not read
    for (i = 0; i < n; i++) for (c = 0; c < 3; c++) {  // x, y, z; tables at 0x67ab0 / 0x66ab0 / 0x65ab0 (cur) and 0x63ab0 / 0x64ab0 / 0x62ab0 (delta), 1024 int32 each
        cur[c][i]   = a[1 + 4 * i + c] << 8;
        delta[c][i] = ((b[1 + 4 * i + c] - a[1 + 4 * i + c]) << 8) / steps;   // idiv: toward zero
    }
    for (s = 0; s < steps; s++)
        for (i = 0; i < n; i++, out += 4) {
            out[0] = cur[0][i] >> 8; out[1] = cur[1][i] >> 8; out[2] = cur[2][i] >> 8;   // floor
            out[3] = a[1 + 4 * i + 3];                 // sprite number from a
            cur[0][i] += delta[0][i]; cur[1][i] += delta[1][i]; cur[2][i] += delta[2][i];
        }
}
```

Frame s ≈ a + (b − a) · s / steps (s = 0 .. steps − 1): the last frame is one step short of b. Remake: lerp in float.

### 5.2 transform (0x197c2): rotation, projection, depth

Runs with interrupts disabled (`cli` … `sti`). The matrix uses the int16 tables C = 0x303d2 (512 cos) and S = 0x323d2 (512 sin):

```c
c1 = C[a1 & 0xfff]; s1 = S[a1 & 0xfff];  c2 = C[a2 & 0xfff]; s2 = S[a2 & 0xfff];  c3 = C[a3 & 0xfff]; s3 = S[a3 & 0xfff];
t = (int16)((s1 * s2) >> 9);  u = (int16)((s1 * c2) >> 9);
m0 = (c2 * c3 - t * s3) >> 9;   m1 = (-(c1 * s3)) >> 9;   m2 = (s2 * c3 + u * s3) >> 9;
m3 = (c2 * s3 + t * c3) >> 9;   m4 = (c1 * c3) >> 9;      m5 = (s2 * s3 - u * c3) >> 9;
m6 = (-(c1 * s2)) >> 9;         m7 = s1;                   m8 = (c1 * c2) >> 9;     // int32 at 0x343d2 .. 0x343f2
```

This is M = Rz(a3) · Rx(a1) · Ry(a2) scaled by 512 (Rz(θ) = [[c, −s, 0], [s, c, 0], [0, 0, 1]], Rx(θ) = [[1, 0, 0], [0, c, −s], [0, s, c]], Ry(θ) = [[c, 0, s], [0, 1, 0], [−s, 0, c]]). With a1 = a2 = 0 it is a rotation in the screen plane by a3 (phase 1); phase 2 is Rz(90°) · Rx(a1).

Per point (x, y, z, sprite) of the frame [0x69704], written to [0x696dc] as int16 (sprite, sx, sy, depth):

```c
X = m0 * x + m1 * y + m2 * z;                          // computed as (y + m0)(x + m1) - m0 m1 - x y + z m2 (16 × 16-bit imuls)
Y = m3 * x + m4 * y + m5 * z;
Z = (m6 * x + m7 * y + m8 * z) >> 9;                   // object units
depth = (((int16)Z >> 1) & 0xff) << 8;
q = (int16)(2 * Z - D);                                // D = 400 (phase 1) or 300
sx = (int16)(X / q) + cx;                              // idiv of the 32-bit X by the 16-bit q: toward zero
sy = (int16)(Y / q) + cy;
```

In screen pixels (buffer − 32): sx = 160 − 256 · X'/(D/2 − Z'), sy = (cy − 32) − 256 · Y'/(D/2 − Z') with (X', Y', Z') = M · p / 512: a perspective with the eye at distance D/2 (200 or 150 object units) and focal length 256 pixels; the minus signs turn the picture by 180° (not a mirror). The 16-bit sums such as y + m0 never overflow here (|coordinates| ≤ 99, |m| ≤ 512), so X, Y and Z are the exact integer dot products. **The sprites do not scale with depth**: perspective moves the balls, it does not size them.

### 5.3 drawBalls (0x19c45): sprites with a depth test

```c
for (i = 0; i < N; i++) {                              // proj entries in [0x696dc]
    uint8 *s = sprites + proj[i].sprite * 2048;
    h = *(uint16 *)s; rows = s[2];
    x0 = (int16)(proj[i].sx - h); if (x0 < 0 || x0 > 383) continue;
    y0 = (int16)(proj[i].sy - h); if (y0 < 0 || y0 > 231) continue;
    int16 *d = frame + y0 * 384 + x0;
    uint8 *q = s + 4;
    for (r = 0; r < rows; r++, d += 384) {
        cnt = q[0]; off = q[1] / 2; q += 2;            // off is a byte offset into the word row
        for (j = 0; j < cnt; j++, q += 2) {
            int16 v = *(uint16 *)q + proj[i].depth;    // sprite word: height << 8 | colour
            if (d[off + j] < v) d[off + j] = v;        // signed compare, the larger word stays
        }
    }
}
```

The result is independent of the drawing order: every pixel ends as the maximum of the background word and all sprite words over it. The high byte compares first: depth = (Z >> 1) + sprite height (0..15), so a ball is a dome that bulges 15 units (30 Z units) towards the viewer at its centre; between equal high bytes the larger colour index wins. The clip tests only the sprite's top-left corner, but the buffer's margins are wide enough that nothing visible is ever cut (a sprite whose corner is out of range lies entirely outside the screen area).

### 5.4 The dissolves (0x19718, 0x19768)

```c
void restoreUpTo(int k) { for (v = k; v >= 0; v--) for (j = 0; j < count[v]; j++) { p = list[start[v] + j]; frame[p] = bg[p]; } }   // 0x19768
void clearUpTo(int k)   { for (v = k; v >= 0; v--) for (j = 0; j < count[v]; j++) frame[list[start[v] + j]] = 0; }        // 0x19718
```

Applied after the balls are drawn: phase 1 hides the balls where rip3 ≤ k (the background shows), phase 2 blacks out everything where rip3 ≤ k (colour 0; the word 0 also makes the pixel's depth 0, irrelevant as the frame is shown next). Remake: per pixel, rip3(p) ≤ k with k = c − 842 (phase 1) or c − 1262 (phase 2) for the frame drawn at counter c, continuous with a filtered rip3.

### 5.5 bobz.bin: the ball sprites

Sprite s at s · 2048: uint16 hotspot h; uint8 rows (the byte after it is not read); then per row uint8 count, uint8 start (byte offset: start / 2 pixels), count uint16 words (high byte height, low byte colour index in boite21's palette). The top-left is drawn at (sx − h, sy − h), so the ball's centre is at (sx − 1, sy − 2) for all five.

| sprite | size (w × h) | hotspot | colours | look | used by |
|---|---|---|---|---|---|
| 0 | 15 × 13 | 8 | 9..159 | beige, white highlight top right | debut, debut2 |
| 1 | 15 × 13 | 8 | 159..221 | violet, white highlight | final |
| 2 | 31 × 29 | 16 | 74..159 | dark red marbled, two highlights | final |
| 3 | 23 × 21 | 12 | 52..254 | grey-violet marbled | fleur*, final |
| 4 | 15 × 13 | 8 | 159..187 | magenta-violet, pink highlight | final |

The rows are 2 fewer than the columns: round on the 4:3 screen (pixels 1.2 times as tall as wide). Heights 1..15: a dome, 15 over the middle, falling to 1..3 at the rim, close to 15 cos(π r / (2R)) (a fit, not exact). These are drawn (or pre-rendered) pictures used as they are, colour by colour through boite21's palette: redraw candidates (keep the dome height map for the depth test, or compute it).

---------------------------------------------------------------------------------------------------------------

## 6. Pictures for the remake

| picture | kind | how it is used | redraw? |
|---|---|---|---|
| final.gif | drawn (biomechanical head left, a woman's face right, signed "Mon") | shown as it is, full screen, own palette (part 4 B, C) | yes |
| greets.gif | drawn text (anti-aliased capitals with a dark outline) | shown as it is over the balls at x 96..223, y 0..199, index 0 transparent; its palette is the ball palette | yes (the letters' indices sit in the grey ramp; keep index 0 = transparent) |
| boite21.gif | drawn or rendered (a dark swirl, reddish-brown and lilac) | background of part 6 phases 1 and 2, shown as it is; its palette colours the balls | yes, keeping the palette for the balls |
| bobz.bin sprites 0..4 | pre-rendered shaded balls, 15 to 31 pixels | ball sprites, colours through boite21's palette, height bytes for the depth test | yes (with height maps) |
| fond7.gif, fond3.gif, rip3.gif | generated-looking grey maps (swirl, streaks, diagonal ripples) | dissolve orders, read only through their indices | no: keep as data, sample filtered |

---------------------------------------------------------------------------------------------------------------

## 7. For the remake: shortcuts to evaluate exactly, and what stays

- Part 4 A: the ball table is a truncated 96 × 96 sampling of f(r): evaluate f per output pixel in float; ball positions are truncated to whole pixels: use the continuous position; the index sum is an integer per pixel: use the float sum and interpolate the palette between entries (the ramp is smooth; the step at 95 → 96 from white to the grey ramp is part of the look). The greetings are drawn over the sum with index 0 transparent (with a redraw: alpha). The fade ends at 63/64 of the palette (drop).
- Part 4 B, C: a threshold dissolve on an 8-bit order map, one level per refresh: sample the map filtered and compare with a continuous time; keep the order maps' grain (the maps are smooth, there is no dither to keep).
- Part 6: morph frames in 8.8 fixed point, the morph stepped every second refresh in phase 1: lerp continuously; the 512-scaled trig tables and the 16-bit matrix: float rotation; the projection truncated to whole pixels: continuous; the depth quantised to whole units (Z >> 1, one byte): a float depth buffer with the sprite's height map (depth = Z/2 + h(r), larger is nearer), the colour tie-break disappears; sprites drawn at fixed size (keep: they do not scale with distance).
- The tearing in the capture (part 6's copies; part 4's records are whole frames) is not part of the look.
- The Space-key colour-0 bar (debug) and the Esc exit of part 4 A are not needed.

---------------------------------------------------------------------------------------------------------------

## 8. Not determined

- How the player sets the sync value (info + 0x14, [handle + 0x50]): the parts only see its value; the music scope has the player.
- The length of the loading pauses on the original hardware (part 4's fond3 sort, part 6's loads between the phases): they depend on the CPU; the capture's values at 100 MIPS are given (2.7, section 9).
- What boite21.gif and the ball sprites were made with (drawn or rendered): they look pre-rendered (a twirled photo or render, shaded and textured spheres); a guess.

---------------------------------------------------------------------------------------------------------------

## 9. Verification

Models in `models/2d/` (README there). `part4.py` and `part6.py` compute everything from the archive files and the program image (the 32768 · cos / sin tables are regenerated, the 512 · cos / sin word tables and the ball paths are read from the image).

**Part 4, against the reference capture** (`python3 models/2d/part4.py verify --frames full.frames`, and the C records by record number because `full.ticks` lagged behind): **every record of A, B and C is exact in all 64,000 pixels and all 768 DAC bytes**: A 1,750 records (counter 1..1,750; the 1,751st is the black frame after the loop), B 369 (256 + the 113 of the fond3 pause), C 805. That covers the ball table, the positions (screen at counter c = balls after c − 2 steps), the 32-bit adds, the greetings mask, both fades, both dissolves and their time bases. One frame per refresh in all three loops.

**Part 4, internal state** (a run of the scope's `run_contrast.py` copy from snapshot f6634, calling 0x184a0 at once with the sync forced to 4, `--grab` at 0x18778, 0x188d6, 0x189c9, 0x18ad7, 0x18aaf; `python3 models/2d/verify4.py models/2d/runs/p4`): the ball table [0x62a94] exact; the fond7 and fond3 pixel lists (count, start, list) exact; the ball angles of all 1,750 frames = initial + (counter − 1) steps; 218 drawn back buffers exact; B's k = counter − 1 and C's k = counter − 551 at every frame; the B and C buffers exact; the run's VGA records and DAC exact as in the capture (`part4.py verify --frames models/2d/runs/p4.frames`).

**Part 6, internal state** (the same kind of run, calling 0x18ba0 with the sync forced to 6; `python3 models/2d/verify6.py models/2d/runs/p6`; the runs `p6b` grabbed the morph buffer and the projected lists):
- the 64 debut → debut2 morph frames [0x696fc]: exact (197,888 values);
- the projected lists [0x696dc] (sprite, x, y, depth) of 231 phase 1 frames: exact;
- the variables before the transform (a1, a2, a3, D, cx, cy, k, morph frame) of every frame of all three phases: exact against the closed forms of 4.4 (phase 1: 659 frames over counters 1..1,097, so about 0.6 frames per refresh with 773 balls at 100 MIPS; phase 2: 1,517 frames, one per refresh; phase 3: 875 frames over counters 1..1,749, one per two refreshes);
- the frame buffer after drawing and dissolving (200 screen rows × 384 words, every 8th counter): 137 (phase 1), 189 (phase 2) and 218 (phase 3) buffers, all exact;
- the run's VGA records (`verify6.py models/2d/runs/p6 records`, every 3rd record): every record is either the last drawn frame whole or torn (rows above a line from the newest frame, below from the one before it; the line moves between rows 0 and 198 because the copy 0x19bda / 0x19b85 is still running when the display starts); the DAC matches the model at the record's counter, except phase 3 records during the fades, which show the palette of the last drawn frame's counter (phase 3 draws one frame per two refreshes and only drawn frames write the DAC).

**Part 6, against the reference capture** (`python3 models/2d/verify6.py full.frames capture 3`: every 3rd record of the three phases, without grabs; the drawn counters are not known there, so each record is compared with the model's frames drawn at c − 1 .. c − 3 and with every tear between two of them): **all 1,450 records checked are explained**, 472 as one whole model frame and 978 as a tear between two consecutive model frames (phase 1: 364 records, phase 2: 504, phase 3: 582; none unexplained). The DAC of every part 6 record (all 4,510) matches the model: phases 1 and 2 at the record's counter; in phase 3 at the counter of the last drawn frame (c, c − 1 or c − 2: the fades are written by drawn frames only, one per two refreshes), and the record before phase 3 (counter 1,518 of phase 2) is black from phase 3's setDac(NULL).

Part 6 timeline in the capture: the routine starts at record 22,641 (music 78:48) with the DAC black (VGA memory still holds part 5's last picture, invisible); phase 1's counter 1 is record 22,784 (79:0, the refresh after W06); phase 1's counter runs to 1,099 (the last frame started at 1,097 or 1,098), phase 2's counter 1 is record 23,883 (81:2); phase 2's counter runs to 1,518, phase 3's counter 1 is record 25,401 (83:55); phase 3's counter 1,750 is record 27,150 and part 7 starts at record 27,151 (86:55). So, from phase 1's first refresh: phase 2 starts 1,099 refreshes later, phase 3 2,617 later, part 7 4,367 later.

---------------------------------------------------------------------------------------------------------------
