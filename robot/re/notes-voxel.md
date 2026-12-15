# Scope "voxel": the voxel landscape (third part 0x63069, set-up 0x62fad)

Routines: set-up 0x62fad (projection table, palette copy, squares), shade table 0x629dc, terrain 0x62e44 (midpoint displacement 0x6268e, smoothing 0x62992); the part 0x63069 (frame set-up 0x62b07, column caster 0x62d35, sine 0x62535), its retrace callback 0x631b4 (timer copy 0x61b00..0x61c3b), and the AdLib writes 0x6256a, 0x62595, 0x625fe of the no-GUS path. Addresses are code32 offsets (file offset in `unpacked/religion.bin` = 0xec0 + address, linear in the headless run = 0x8fc0 + address). "Record k" = record k of `full.frames` (refresh k; this part runs in mode B, 320x240 mode X at 59.71 Hz); "callback n" = the n-th call of 0x631b4. "Window" = the 320x200 area the part draws, screen rows 20..219.

Verified against the capture (scripts in `models/voxel/`, see its README):

- set-up: a Python model of 0x62fad builds the height map, the colour map, the shade table and the projection table equal in every byte to `snaps/part_5b4bc.snap` (taken right after the set-up) and to `snaps/part_63069.snap`, and ends with the same random state;
- part: a Python model started from the file's initial values (equal to `part_63069.snap`) renders **all 1548 drawn frames of records 5936..7593 equal to the capture in all 76,800 indices of the 320x240 screen** (the bands included), and **the DAC of all 1661 records 5933..7593**. Its only inputs besides the file are the callback count of each drawn frame (always the rule in section 8) and the music order seen by each callback.

-----------------------------------------------------------------------------------------------------------------

## 1. What it draws (records 5933..7593, music 1a:3e..22:21)

A voxel landscape flown over at low height: brown and grey rocky mountains rising from flat plains, coloured by a mirrored 64x64 rock texture shaded by the slope, drawn as 160 columns of 2 pixels with a y buffer. The camera weaves left and right, and because it looks in 3/4 of its direction of travel it often flies partly sideways. The landscape fills the 320x200 window in the middle of the 240-line screen; the 20 rows above and below, window row 0 and the sky above the terrain are palette index 0, a dark brown. A few cells on the steepest slopes facing away from the light are index 255, black: these are the black spots in the terrain. The palette fades in over the first 128 callbacks and fades out from music order 0x22; the part ends at 22:21 before the fade-out is complete.

| records | music | callbacks n | on screen |
|---|---|---|---|
| 5933..5934 | 1a:3e | 0 | page 0xa000, cleared by main: the whole screen index 0 in main's palette (brown 16,10,8) while the part installs its timer and measures a refresh |
| 5935 | 1a:3e | 0 | the part's first DAC write (fade 0): black |
| 5936..6063 | 1a:3e..1b:24 | 0..127 | the landscape fades in (4/512 per callback) |
| 6064..7480 | ..22:00 | 128..1544 | the flight at full brightness |
| 7481..7593 | 22:00..22:21 | 1545..1657 | fade-out, 4/512 per callback; it reaches 56/512 when the part ends |

Nothing is printed: the part does not call the text printer 0x3a304.

## 2. Data, buffers and variables

| what | where | format |
|---|---|---|
| palette | 0x3970a, 768 bytes (0x39709 holds the DAC start index 0 that main writes first) | 6-bit RGB; entries 0..142 brown and grey colours, darkest (16,10,8) to brightest (43,39,34), roughly by brightness; 143..255 black |
| texture | 0x38708, 64 x 64 bytes | palette indices 0..141 (128 distinct values): a hand-made rock texture with cracks (der piipo's, drawn or digitised: cannot be told). Main 0x3a51a doubles it to 128x128 and mirrors it four ways into the 256x256 map `[0xbbdc]` (section 3.4) |
| sine table | 0x39e92, 256 signed words | `round(32767 sin(2 pi i / 256))` exactly; shared with main and other parts |
| random seed | `[0x61c3c]` = 0x0011247f in the file | the terrain generator's state |
| projection constant | `[0x61ef4]` = 70 | |
| initial camera | `[0x61ebc]`, `[0x61ec0]` = 0xe40000 (x, y = 228.0); target `[0x61eb0]` = 0x780000 (120.0), `[0x61eb4]` = 0x790000 (121.0); heading `[0x61eec]` = 0, its rest value `[0x61ee8]` = 0; eye filter `[0x61c68]` = 0x370; angles `[0x61c48..0x61c58]` = 0; fade `[0x61c44]` = 0 | 16.16 map cells; heading in 1/65536 turn |
| pages | `[0x62228]`, `[0x6222c]`, `[0x62230]` = 0, 0x4b00, 0x9600 | mode X start addresses (one page = 320x240/4 = 0x4b00 bytes per plane) |
| height map | `[0xbbe0]` (code32 0x140000 in the run, 64 KB aligned) | 256x256 bytes, row = y, column = x, wraps; a **depth**: 0 = highest, 175 = lowest |
| colour map | `[0xbbe4]` = `[0xbbe0]` + 0x10000 (the caster reads it as `[ebx + 0x10000]`) | 256x256 palette indices |
| shade table | `[0xbbe8]` (0x1c0000), rows 0..127 used | 128 x 256 palette indices |
| projection table | `[0xbbec]` (0x1d0000), 511 x 256 dwords = 523,264 bytes | runs past its 64 KB buffer up to 0x24fc00, into memory no buffer pointer of main points into (the next one, `[0xbbc4]`, starts at 0x250000) |
| mirrored texture | `[0xbbdc]` (0x170000), read once by the set-up | built by main 0x3a51a |
| palette as dwords | `[0x61c80]` = PMODE's low-memory getmem 0x2a1 (0x10010 bytes) rounded up to 16 bytes (0x70750 in the run; the carry is not checked) | 768 dwords |
| squares | 0x61c88, 129 dwords | `(i - 64)^2` |
| faded palette | 0x62234 (start index 0) + 0x62235, 768 bytes | written to the DAC every frame |

Unused leftovers: a table of `y * 80` at 0x61ef8 (200 dwords, never read), `[0x61eb8]` = `[0x61ec4]` = 0x100 (never read), sine and cosine of `[0x61ef0]` (= 0) computed into `[0x61ea0]`, `[0x61ea4]` by 0x62b07 and never read, `[0x61c64]` (a copy of the projection row pointer), `[0x61c5c]` (set to 0 by 0x62d35), `[0x61c84]` (set to 0 every frame, decremented by every callback, never read).

## 3. The set-up 0x62fad (called by main before the music starts)

```c
void voxel_setup(void)                                   // 0x62fad
{
    palw = (getmem(0x10010) | 0xf) + 1;                  // PMODE 0x2a1; [0x61c80]
    s32 *t = [0xbbec];
    for (c = -128; c != 383; c++)                        // projection table, section 3.1
        for (e = 200; e != -56; e--, t++) {
            if (2 * e == 0) continue;                    // entry not written (never read)
            q = idiv((c - 20) * [0x61ef4], 2 * e) - 13;  // idiv truncates towards zero
            if (q >= 199) q = 199;
            if (q <= 0) q = 0;
            *t = q * 80;                                 // byte offset of window row q
        }
    for (i = 0; i < 768; i++) palw[i] = pal[i];          // 0x3970a, bytes to dwords
    for (i = 0; i < 129; i++) sq[i] = (i - 64) * (i - 64);   // 0x61c88
    shade_table();                                       // 0x629dc, section 3.2
    terrain();                                           // 0x62e44, sections 3.3, 3.4
}                                                        // near ret (main called it with push cs; call, like every part)
```

### 3.1 The projection table

`T[c + 128][200 - e]` (index `(c + 128) * 256 + (200 - e)`) = 80 * clamp(trunc(70 (c - 20) / (2e)) - 13, 0, 199). The caster reads it with `c + 128 = row0 + h` (row0 the eye height, h the depth of the sample) and `200 - e = 199 - k` (k the sample number, 0..198), so only `e = 1..199` are used, and the window row of sample k is

```
r(k) = clamp(trunc(35 * (h + row0 - 148) / (k + 1)) - 13, 0, 199)
```

(70 (c - 20) / (2e) and 35 (c - 20) / e are the same rational, so the truncation is the same). The table is a lookup of a perspective division: depth difference times 35 over the distance, with the horizon at window row -13. A remake computes it.

### 3.2 The shade table 0x629dc

```c
void shade_table(void)                                   // 0x629dc
{
    u8 *out = [0xbbe8];
    for (r = 0; r < 128; r++) {                          // [0x61c78]
        for (c = 0; c < 256; c++) {                      // [0x61c7c] counts down from 256
            for (ch = 0; ch < 3; ch++)
                tgt[ch] = min((palw[3c + ch] * K) >> 16, 63);   // unsigned; tgt - 64 is patched into the
                                                         // immediates of the subs at 0x62a79, 0x62a7f, 0x62a85
            best = 10000;
            for (j = 0; j < 256; j++) {                  // dl wraps after 256
                d = sq[palw[3j] - tgt[0] + 64] + sq[palw[3j+1] - tgt[1] + 64] + sq[palw[3j+2] - tgt[2] + 64];
                if (d <= best) { best = d; bi = j; }     // jl skips only if d > best: ties go to the highest j
            }
            *out++ = bi;
        }
        K += 0x328;                                      // K = [0x61c74], 0 in the file, never reset
    }
}
```

So `S[r][c]` = the palette entry nearest (squared RGB distance, ties to the highest index) to palette colour c scaled by `808 r / 65536` (r = 0: 0, r = 81: 0.999, r = 127: 1.566), each channel clamped to 63. Scaled colours darker than about half the darkest palette colour become index 255 (black, the last of the black entries): for the texture's colours that is r below 14..46 (median 21). Scaled colours brighter than the palette's brightest entry stay at the brightest entries: the palette tops out at (43,39,34), so the shading cannot brighten beyond it.

### 3.3 Midpoint displacement 0x6268e

The height map is addressed as `[ebx + disp32]` with `bh` = row and `bl` = column, so it wraps in both directions. The 13 disp32 fields hold 0x12345678 in the file and get `[0xbbe0]` from 0x62e7a..0x62ebb: the instructions at 0x626ce, 0x626dc, 0x626ee, 0x626fc, 0x6270d, 0x62783 (store), 0x6278b, 0x62801 (store), 0x62810, 0x62886 (store), 0x62892, 0x62908 (store), 0x62930 (store), fields at +2. Arguments: columns `x0` in eax, `x1` in ecx; rows times 256 `y0` in `[0x61c6c]`, `y1` in `[0x61c70]`; `m(r, c)` = `map[(r & 255) * 256 + (c & 255)]`; random state `[0x61c3c]`.

```c
u32 rnd(void) { s = ror32(s + 0x9d, 11) ^ 0x9d; return s; }  // the same generator as okean's noise, own state
u8 mid(int a, int b, int size) {                         // an edge midpoint
    int d = (((rnd() & 0x1ff) + 0x88) * size) >> 9;      // 0.27..1.26 * size: always UPWARDS in value (deeper)
    int v = ((a + b) >> 1) + d;
    return v <= 1 ? 1 : v >= 255 ? 255 : v;
}
void subdivide(x0, x1, y0, y1) {                         // 0x6268e, recursive
    size = x1 - x0;  h = size >> 1;  if (h == 0) return;  // [0x61e9c] = size
    xm = x0 + h;  ym = y0 + ((y1 - y0) >> 1);
    c00 = m(y0,x0); c10 = m(y0,x1); c11 = m(y1,x1); c01 = m(y1,x0);   // [0x61e8c] [0x61e90] [0x61e98] [0x61e94]
    if (m(ym,x0) == 0) m(ym,x0) = mid(c00, c01, size);   // left
    if (m(ym,x1) == 0) m(ym,x1) = mid(c10, c11, size);   // right
    if (m(y0,xm) == 0) m(y0,xm) = mid(c00, c10, size);   // top
    if (m(y1,xm) == 0) m(y1,xm) = mid(c01, c11, size);   // bottom
    m(ym,xm) = (c00 + c10 + c01 + c11) >> 2;             // centre: plain average, always written
    subdivide(x0, xm, y0, ym);  subdivide(x0, xm, ym, y1);   // top-left, bottom-left,
    subdivide(xm, x1, ym, y1);  subdivide(xm, x1, y0, ym);   // bottom-right, top-right
}
terrain: memset map 0; y0 = 0; y1 = 0x10000; subdivide(0, 0x100, 0, 0x10000);
```

It differs from okean's generator (okean/re/notes-landscapes.md section 2) in the random generator (`ror 11`, `^ 0x9d`, okean `+0x3b76`, `ror 13`, `^0x2cfb`), the displacement (always positive, `((s & 0x1ff) + 0x88) * size >> 9`, okean signed `((s & 0xff) - 0x80) * size >> 5`) and the clamps (1..255, okean 30..225). The four corners of the whole map are the cell (0, 0), never set (0), and the centre (128, 128) is their average 0; every edge midpoint is larger than the average of its ends and the centres are plain averages, so values grow away from the coarse grid's centres: the raw map is mostly high (156 cells at the clamp 255) with deep pits at the centres of the coarse squares (two zeros). The generator calls `rnd()` 43,690 times and leaves `[0x61c3c]` = 0xf5faf5ff.

### 3.4 Clamp, smoothing, power curve, light and colour (0x62e44 after the generator)

```c
for (i = 0; i < 65536; i++) if (m[i] >= 200) m[i] = 200;
smooth(); smooth();                                      // 0x62992 twice
for (i = 0; i < 65536; i++) { a = m[i]; a = (a * a) >> 8; m[i] = (a * a) >> 7; }   // 200 -> 190
for (i = 0; i < 65536; i++)                              // into [0xbbe4]
    light[i] = clamp(2 * (m[i] - m[(i + 0x402) & 0xffff]) + 0x80, 0, 255);   // si, dx wrap in 16 bits
for (i = 0; i < 65536; i++)
    col[i] = S[light[i] >> 1][tex[i]];                   // S = [0xbbe8] (bh = light >> 1, bl = texture index)

void smooth(void)                                        // 0x62992, in place, memory order (Gauss-Seidel)
{
    for (i = 0; i < 65536; i++) {
        s = m[i] + m1 + m[(i - 1) & 0xffff] + m[(i + 1) & 0xffff] + m[(i - 256) & 0xffff];
        m[i] = (s * 0x33) >> 8;                          // weights 1, 2 (right), 1 (left), 1 (above): about /5
    }   // m1 = m[i + 1] from a word load: for i = 0xffff it is the byte after the map, [0xbbe4][0] = 0 (cleared)
}
```

The result `H` (the height map the part reads) is 0..175 (mean 103). The clamp at 200 (30 % of the cells) makes flat plateaus: 196 after the two smoothings, 175 after the power curve (18,728 cells, 29 %). With depth meaning "down" (section 6) these are the **plains**, and the pits of the raw map are the **mountain peaks** (the cross of mountains through the map centre and the corners in `models/voxel/heights.png`, dark = high). The power curve `h^4 / 2^23` keeps low depths (peaks) near 0 and sharpens the transition to the plains.

The light is a directional difference: the depth of the cell minus the depth of the cell 4 rows down and 2 columns right (+y 4, +x 2). With altitude A = -H: `light = 128 + 2 (A(x+2, y+4) - A(x, y))`, so slopes rising towards +x +y (facing -x -y) are bright, the light comes from the -x -y side at a low angle. Flat ground: light 128, shade row 64, factor 0.79. 30 % of the map is flat; 0.5 % of the cells are black (index 255); 2,658 cells are index 0 (the dark brown of the sky and the bands).

The mirrored texture: `tex[y][x] = T64[f(y) >> 1][f(x) >> 1]` with `f(v) = v < 128 ? v : 255 - v` (main 0x3a51a writes each texel as 2x2 cells into four mirrored quadrants), so one texel covers 2x2 cells and the 256-cell map period holds the texture four times, mirrored.

### 3.5 With looping

Main runs the set-up again on every loop of the intro ("yes looping"). Nothing resets the generator's state, the shade factor `[0x61c74]` or the part's camera and fade: a second pass gets a different landscape (the generator continues from 0xf5faf5ff), a much brighter shade table (rows use factors 1.58..3.15, so nearly everything maps to the brightest palette colours), the camera continues from where it stopped and the fade starts at 56. The set-up also takes another 0x10010 bytes of low memory with getmem 0x2a1 every pass, without checking for failure. (Read from the code; the capture does not loop.)

## 4. The part 0x63069: main loop

```c
void voxel(void)                                         // 0x63069
{
    timer_install();                                     // 0x61b0c (callback pointer [0x61b00] = 0x631b4, static)
    timer_measure();                                     // 0x61b87
    for (;;) {
        for (i = 0; i < 768; i++) fpal[i] = min((pal[i] * fade) >> 9, 63);   // fade = [0x61c44], 0..512
        outb(0x3c8, 0); outsb(0x3c9, fpal, 768);         // DAC, at the start of the frame (not in the retrace)
        [0x61c84] = 0;
        frame_setup();                                   // 0x62b07, section 6
        outw(0x3c4, 0x0302); columns(0);                 // map mask planes 0,1: rays 0, 2, .. 158 (0x62d35)
        outw(0x3c4, 0x0c02); columns(1);                 // map mask planes 2,3: rays 1, 3, .. 159
        crtc_start(page[0]);                             // 0x0c = high, 0x0d = low byte of [0x62228]
        while (!(inb(0x3da) & 8)) ;  while (inb(0x3da) & 8) ;   // retrace start (the callback runs), end
        if (![0xbbfd]) adlib_noise();                    // no GUS only, section 9
        rotate(page[0], page[1], page[2]);               // [0x62228] <- [0x6222c] <- [0x62230] <- [0x62228]
        if (order >= 0x23 || (order >= 0x22 && rowword >= 0x21)) break;   // order = [0x3d986], rowword = [0x3d983]
        if ([0x3fa59] == 1) { [0xbbfc] = 1; break; }     // Esc
    }
    timer_restore();                                     // 0x61b60
}                                                        // near ret
```

`order` is the player's copy `[0x3d986]` of the order, written with `[0x3d985]` when the order advances (0x3e2c3); equal to it here. Triple buffering: the page drawn is never the page shown or the page latched; the start address is written before the retrace and latched by the VGA at its start, so every drawn frame is shown from the next refresh on. Main cleared video memory and wrote the full palette before the part (NOTES.md).

## 5. The retrace callback 0x631b4 (once per refresh)

`S(a)` = 0x62535, the sine of a 16-bit angle (only ax is used; 65536 = one turn):

```c
int S(u32 a) {                                           // 0x62535
    i = (a >> 8) & 255;  f = a & 255;
    t0 = sin_tab[i];  t1 = sin_tab[(i + 1) & 255];       // 0x39e92; inc bl wraps
    return (t0 + (((t1 - t0) * f) >> 8)) >> 7;           // arithmetic shifts: about 256 sin - 0.5, -256..255
}

void callback(void)                                      // 0x631b4
{
    speed = (S(a1) + S(a2) + 0xaa5) * 0x35;              // [0x61c60]: 117,000..171,500
    heading += (S(a3) + S(a4) + S(a5)) * 10;             // [0x61eec]
    tx += (S(heading) * speed) >> 9;                     // [0x61eb0], 32-bit imul, sar
    ty -= (S(heading + 0x4064) * speed) >> 9;            // [0x61eb4]; note 0x4064, not 0x4000
    py = (py * 31 + ty) >> 5;                            // [0x61ec0], 32-bit wrap-around, sar
    px = (px * 31 + tx) >> 5;                            // [0x61ebc]
    [0x61c84]--;
    heading = (heading * 3 + [0x61ee8]) >> 2;            // [0x61ee8] = 0: damps the heading to 3/4
    a1 += 0x71; a2 += 0x3b; a3 += 0x35; a4 += 0x11f; a5 += 0x86;   // [0x61c48] .. [0x61c58]
    if (order < 0x22 && fade < 0x200) fade += 4;         // fade in
    if (order >= 0x22 && fade > 0) fade -= 4;            // fade out
    if (![0xbbfd]) fake_music_clock();                   // no GUS: [0xbbac] += 0x40; if >= 0xe5: -= 0xe5,
}                                                        // rowword = (rowword + 1) & 0x3f, if 0: [0x3d986]++
```

Closed forms and recurrences (callback n = 1, 2, ..; all variables start at the file values of section 2):

- angles: callback n uses `a_j = d_j (n - 1)` with d = 0x71, 0x3b, 0x35, 0x11f, 0x86 (periods 580, 1111, 1237, 228, 489 callbacks);
- `speed_n = 53 (S(113 (n-1)) + S(59 (n-1)) + 2725)`;
- turn `T_n = 10 (S(53 (n-1)) + S(287 (n-1)) + S(134 (n-1)))`;
- motion heading `M_n = H_{n-1} + T_n`, view heading `H_n = (3 M_n) >> 2`, `H_0 = 0`. The heading does not accumulate: it settles at `H = 3T` (view) and `M = 4T` (motion) within a few callbacks. Over the part the view heading ranges -124..+109 degrees, the motion heading -165..+145 degrees; the camera looks in 3/4 of the direction it travels in, so in turns it flies partly sideways;
- target `t_n = t_{n-1} + speed_n (S(M_n), -S(M_n + 0x4064)) / 512` (16.16 cells; 0.93..1.30 cells per callback, 56..77 cells per second); the cosine argument carries an extra 0x64 (0.55 degrees);
- camera `p_n = (31 p_{n-1} + t_n) >> 5`: a first-order lag of 32 callbacks behind the target. It starts at (228, 228) with the target at (120, 121), so during the fade-in the camera first sweeps about 108 cells towards -x -y (3.4 cells per callback at first) while looking towards -y. Over the part the camera travels about 1,715 cells (6.7 map periods; the map wraps). `31 p` overflows 32 bits after a while; the error is a multiple of 2^27 (2048 cells, a multiple of the 256-cell map period) and invisible;
- `fade_n = min(4n, 512)` until the first callback that sees order 0x22 (callback 1545 in the capture), then 4 less per callback: `fade_n = 512 - 4 (n - 1544)`, 56 at the last callback 1658.

## 6. The frame set-up 0x62b07 (once per drawn frame)

```c
void frame_setup(void)                                   // 0x62b07
{
    [0x61ea0] = S([0x61ef0]); [0x61ea4] = S([0x61ef0] + 0x4000);   // unused
    g = 0x100 - H[((py >> 16) & 255) * 256 + ((px >> 16) & 255)];  // altitude of the cell under the camera
    g = clamp(g, 0, 255) << 2;
    if (g >= v) v = (v * 15 + g) >> 4;                   // v = [0x61c68], 0x370 in the file:
    else        v = (v * 31 + g) >> 5;                   // up by 1/16, down by 1/32 PER DRAWN FRAME
    row0 = v >> 2;                                       // [0x62d9d] = [0xbbec] + row0 * 1024 (patched lea)
    s = S(heading);  c = S(heading + 0x4000);            // [0x61ea8], [0x61eac]
    (rx1, ry1) = ((0xde00 * c - s * 0xc700) >> 1, (0xc700 * c + s * 0xde00) >> 1);    // P1 = camera + this
    (rx2, ry2) = ((-0xde00 * c - s * 0xc700) >> 1, (0xc700 * c - s * 0xde00) >> 1);   // P2 = camera + this
    step0 = (idiv(-rx1, 199), idiv(-ry1, 199));          // [0x62220], [0x62224]; patched into 0x62dcb, 0x62dd5
    dstep = (idiv(idiv(-rx2, 199) - step0.x, 160), idiv(idiv(-ry2, 199) - step0.y, 160));   // [0x62218], [0x6221c]
    ray position start = (px, py);                       // [0x61ec8], [0x61ecc]
}
```

(The program computes `camera - P` from the stored corners `[0x61ed0..0x61edc]`; with 32-bit wrap-around that is exactly `-r`.) Ray i (0..159) steps by `step0 + i * dstep` per sample, in 16.16 cells:

```
step_i ~ 0.5 * (c / 256) * [ (sin H, -cos H) + (222/199) * u_i * (cos H, sin H) ],   u_i = -1 + i / 80
```

forward is `(sin H, -cos H)` (heading 0 looks towards -y), screen right is `(cos H, sin H)`; 0xc700 = 199 * 256 and 0xde00 = 222 * 256 make the forward step 0.5 cells (0.498 with the table's peak 255) and the half width 222/199 = 1.116 times the distance: a horizontal field of view of 96.3 degrees. The rays span u = -1 .. +0.9875: ray 80 (screen pixels 160, 161) looks straight ahead, so the centre of the projection is at x = 161 in pixel-centre coordinates, one pixel right of the middle.

**Eye height.** The depth difference used by the projection is `h + row0 - 148`, with `row0 = v >> 2` close to `256 - H(camera cell)` (smoothed). With altitude A = -H: the eye is `(v >> 2) - 148` above depth 0, about **108 units above the smoothed ground under the camera**. The filter follows rising ground with 1/16 and falling ground with 1/32 per drawn frame, so the camera climbs faster than it sinks. In the capture `row0` ranges 81..247, and the clearance above the camera's own cell never drops below 30 units.

## 7. The column caster 0x62d35 (twice per frame)

```c
void columns(int half)                                   // 0x62d35; map mask 3 (half 0) or 0x0c (half 1)
{
    u8 *dst = 0xa0000 - [0x18] + page[0] + 0x640;        // window row 0 = screen row 20
    for (col = 0; col < 80; col++, dst++) {
        i = 2 * col + half;                              // the ray
        (sx, sy) = step0 + i * dstep;                    // the immediates at 0x62dcb / 0x62dd5 (+2 dstep per column,
        (x, y) = (px, py);                               //  restored and +dstep after the 80 columns)
        ybuf = 199;                                      // esi = 199 * 80
        for (k = 0; k < 199; k++) {                      // cl = 199 - k
            cell = ((y >> 16) & 255) * 256 + ((x >> 16) & 255);   // [0x61ece], [0x61eca]: nearest cell
            r = T[row0 + H[cell]][199 - k] / 80;         // window row of this sample's top, distance k + 1
            if (r < ybuf) {                              // above everything drawn so far in this column
                for (yy = r + 1; yy <= ybuf; yy++) dst[yy * 80] = C[cell];   // C = [0xbbe4]
                ybuf = r;
            }
            x += sx;  y += sy;                           // 32-bit
            if (ybuf <= 0) goto next;                    // column full
        }
        for (yy = ybuf; yy > 0; yy--) dst[yy * 80] = 0;  // sky: index 0 (cl = 0 after the loop)
      next: ;
    }
}
```

Each byte goes to two planes: ray i fills screen columns 2i and 2i + 1. So a column is the classic front-to-back voxel column: sample k at `camera + k * step_i`, its top at window row `r(k) = clamp(trunc(35 (H + row0 - 148) / (k + 1)) - 13, 0, 199)` (section 3.1), and window row y (1..199) gets the colour of **the first sample with r(k) < y**, or index 0 if none of the 199 samples reaches it. Window row 0 (screen row 20) is never written. Details:

- the first sample (k = 0) is the camera's own cell at distance 1; the distance used for sample k is k + 1 while it lies k steps from the camera: as if the eye were half a cell behind the point the rays fan out from;
- no interpolation: height and colour are the nearest cell (integer part of the 16.16 position), and every sample fills whole rows;
- the depth range is 199 samples, 98.6 cells ahead; terrain beyond it is not drawn (sky). The horizon (distance to infinity) is at window row -13, above the window: the far plains reach window row 5 or so, and the sky shows only above mountains and near the top;
- no fog and no shading by distance; the shading is the slope light baked into the colour map.

The window covers screen rows 21..219 every frame (all 320 columns); screen rows 0..20 and 220..239 keep index 0 from main's clear.

## 8. Records, callbacks and the palette

In the capture callback n is counted by record 5935 + n (the timer's interrupt count rises by one per refresh from record 5935). **Record k shows the frame drawn after k - 5936 callbacks** (the first frame, n = 0, from the file's initial state, is record 5936), or repeats the previous record: the emulated machine missed 110 of the 1658 refreshes (1548 frames drawn), either because a frame took longer than a refresh or because the main loop missed the short retrace while the GUS interrupt ran. The next new frame then skips a callback count. A remake draws every refresh.

The DAC of record k holds the fade of the frame started during refresh k, the one shown in record k + 1: `fade_{k - 5935}` (1642 records), or the previous value when that frame started late (17 records). So the palette leads the picture by one callback (4/512 brightness during the fades); the remake can use `fade_n` with frame n. Records 5933 and 5934 show main's palette (full brightness), record 5935 the first fade 0.

**Pixel index.** Terrain: `C[cell]` = `S[light >> 1][tex]`, the palette entry nearest to the texture colour times `808 (light >> 1) / 65536`. Sky, bands, window row 0: index 0. The DAC: `min(63, (pal * fade) >> 9)` per channel, fade 0..512.

## 9. Time bases and music events

- Retrace callback (per refresh, 59.71 Hz): angles, speed, heading, target, camera position, fade (section 5).
- **Per drawn frame:** the eye height filter `v` (section 6). On a machine that draws every second refresh the camera follows the ground twice as slowly in time (and differently: the filter is not linear). In the capture 93 % of the refreshes were drawn; the model reproduces the capture only with the actual drawn-frame sequence. A remake steps `v` once per refresh (callback). Also per drawn frame: the DAC write (its value is callback-based) and, without a GUS, the AdLib noise.
- Music (`order` = `[0x3d986]`, `rowword` = `[0x3d983]`): the first callback that sees order 0x22 starts the fade-out (22:00; callback 1545, record 7480, first darker DAC in record 7481); the main loop ends after the frame in which it sees order >= 0x23, or order 0x22 and row >= 0x21 (22:21: the last frame is record 7593; part 0x61640 follows at record 7594). The fade-in does not wait for the music. The fade-out lasts 128 callbacks but the part ends after 114 (at fade 56/512), so the picture is cut at 11 % brightness.
- Random numbers: the terrain generator `s = ror32(s + 0x9d, 11) ^ 0x9d`, state `[0x61c3c]`, seed 0x11247f, 43,690 calls in the set-up only. Without a GUS the main loop also steps part 1's generator `[0xaf8]` (`x = ror16(x + 0x9d, 7) ^ 0x9d`, continuing from the earlier parts) once per drawn frame.

**No-GUS path (sound).** Without a GUS (`[0xbbfd]` = 0) the main loop writes OPL2 channel 1 every drawn frame through 0x625fe with bx = 1 and ax = `[0xaf8]`: register 0xa1 = low byte (F-number low), register 0xb1 = high byte (key on, block, F-number high), each through 0x6256a (`out 0x388` register, 7 reads of the port, `out 0x389` value, 30 reads; 0x62595 is the read loop). The instrument set-up 0x62599 (registers 0x01 = 0x20, 0x08 = 0, 0xbd = 0, nine channels from the operator offsets at 0x62616 and the pointer table at 0x62637) has no caller, so whether anything sounds depends on the OPL's state. The callback runs the fake music clock (as in the other parts: a row every 0xe5/0x40 = 3.58 callbacks). 0x62ae1 (a DOS print through `int 33h`) has no caller either.

## 10. Shortcuts a remake evaluates exactly

- 160 rays, each 2 pixels wide, with linearly interpolated steps: one ray per output column, `u` continuous (keep the centre at x = 161 of 320, or centre it: one pixel).
- 199 integer samples 0.5 cells apart with nearest-cell lookups: march continuously (finer steps, same 99-cell range, same `k + 1` distance law) and interpolate height and colour (bilinear or better, wrapping).
- The projection table (integer rows, trunc, clamp to the window): `y = 35 (H + row0 - 148) / (t + 1) - 13` in window rows of 1/200 of the window height, as a float; the y buffer per sub-pixel.
- `row0 = v >> 2` in steps of 4 filter units: use `v / 4` continuously, stepped per refresh.
- The sine table with linear interpolation and `>> 7`: float sin (amplitude 256, the -0.5 bias of the shift is negligible).
- The shade table (nearest palette colour): evaluate `pal[tex] * 808 (light >> 1) / 65536` in true colour. To stay faithful, keep two effects of the palette: the result cannot be brighter than the palette's brightest colours (clamp to about (43,39,34)), and very dark results become black (r below about 21, the black spots).
- The light from a 4-row, 2-column depth difference with factor 2, then halved: at higher resolution the same directional difference over the same distance in cells (`light = 128 + 2 (A(p + (2, 4)) - A(p))`) on the interpolated height map.
- The fade `(pal * fade) >> 9` on 6-bit values: a continuous brightness `fade / 512`.
- The height map itself is a 256x256 integer map: regenerate it exactly (cheap and deterministic, it decides where the mountains are) and interpolate it smoothly for rendering; the colour map is then computed per sample from the interpolated height and the texture.

Keep: the 3/4 view heading, the 0x4064 offset, the camera lag and its start sweep, the asymmetric eye filter, the horizon above the window, the index-0 sky and bands, the cut at 22:21 during the fade-out.

## 11. Pictures and textures

- The 64x64 texture at 0x38708 is hand-made (a rock surface; der piipo drew the graphics) and is read through tables (the shade table, by palette index): a candidate for a 4x upscale, whose detail the remake adds to the colour it computes from the original's indices. Doubled and mirrored by main into 256x256.
- The height map, the light, the colour map, the shade table and the projection table are generated (sections 3.1 to 3.4).
- The palette 0x3970a is static.

## 12. Whole frame

Yes for the window: every frame writes screen rows 21..219 in all 320 columns. Screen rows 0..20 and 220..239 are never written and keep index 0 from main's clear.

## 13. Not determined

- Whether the 64x64 texture was drawn or digitised.
- What the no-GUS AdLib writes sound like on real hardware (they depend on the OPL state left by other programs).
- The looping behaviour of section 3.5 is read from the code, not run.
