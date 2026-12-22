# Parts 07 and 08: the hairy blob and the coloured lights

Two parts with one idea: an environment-mapped object is drawn into a small picture of levels 0..63, and that picture is mixed with the one of the frame before. In part 07 the mix draws the noise of the map out into hairs; in part 08 the old picture is also enlarged every frame, which makes streams of soft light. The remake's scenes are `remake/src/scenes/p07.cpp`, `p08.cpp` and the header they share, `p07_feedback.h`. The routines named here without an address are the shared library's (notes-engine.md; addresses in NOTES.md). `models/p07-p08/parts.py` does both parts in integers: from one record of the capture it makes the next one, except for a few pixels.

"Record" is a record of `dump/full.frames`; record k is on the screen from r = k + 49.256 in both parts (the 320x256 mode of part 05 shifted the count).

# Part 07 (overlay file 07, entry 0x15e80)

One object, a lump of 452 vertices and 900 faces, nearly convex. It does not change its shape: it turns, and because it is irregular it seems to. It comes down from above the screen, turns in the middle, and at the end flies away while the palette fades to black.

## Data (addresses in file 07)

| address | what |
|---|---|
| 0x825c | the object header rotate reads: 0x1c4 vertices, 0x384 faces; vertices 0x8270 (radius 488..700), output 0x8d08, faces 0x9b28, normals 0xd368 |
| 0xe9d0, 0xf3d0, 0x15278 | the library's tables: sine, perspective, squares |
| 0x10474, 78, 7c | the angles a, b, c (start 0) |
| 0x10480..84, 0x10486..8a | rotate's pre-offset (0, 0, 0) and post-offset (0, 0, z) |
| 0x1048c, 0x1048e | the centre x = 160 and y |
| 0x107dc..0x107e2 | the window: x 0..319, y 0..133 |
| 0x15a7c | the environment axes |
| 0x160e0 | the palette, 256 colours; the part uses 0..63: a ramp from black through brown to a pinkish white, (53, 48, 46) at 63 |
| 0x163e0 | the environment map, 256x195, levels 0..63: grey noise with a bright spot, in an ellipse on black. It looks generated, not drawn. The engine reads 186x186 of it |

Memory: [0x806f] the last picture (what is on the screen), [0x15d60] the faded palette, [0x8077] the buffer the object is drawn in, [0x1334c] two copies of the map, [0x13308] divTable.

## The screen mode

Mode 13h with CRTC register 9 = (old & 0x60) | 2: three scan lines per pixel row instead of two, so 400 / 3 = 133 1/3 rows of 320 pixels fill the screen. The program copies 0x2990 dwords = 133 rows; the one scan line below them stays black.

`project` 0x10764 is a variant for this mode. x is as usual; y is 5/8 as high instead of 7/8:

```
screen x = (x * r >> 16) + [0x1048c]
q = y * r >> 16;  h = q >> 1
screen y = q - h + (h >> 2) + [0x1048e]          (q * 5/8)
```

## Main loop

```
register 9; clear the memory; palLoad 0x15e3f: the palette to the DAC, the map twice, 0x10000 apart; divTable
z [0x1048a] = -0x78;  cy [0x1048e] = -0x55;  palFade: 0x40 colours, towards black (0, 0, 0)
waitMusic 13:3a;  timerReset
do:
    dt = timerDelta                                       (in 70.0014 Hz ticks: main sets the timer's divisor to 0x4295)
    a += 4 * dt;  b += 8 * dt;  c += 6 * dt               (& 0x7fe)
    if not [0x15e7e]:  cy += dt;  if cy > 0x42:  cy = 0x42, [0x15e7e] = 1
    if musicReached 17:28  (order >= 0x17 and row >= 0x28):
        z -= 75 * dt;  if z < -0xc00: leave the part
        palFade with level -z / 12;  colours 0..0x3f to the DAC at once (before the picture of this frame)
    rotate, project, envSetup, envMap, faces, sort, drawFaces1 (0x15d34)
    vsync;  mix (0xe91f)
until Esc
```

The key 'X' sets [0x15e7f], which nothing reads. The keys backspace, ',' and '.' print the angles and offsets (0x811f..0x8183): left over from the making.

## The mix 0xe91f (jumps to 0xe978)

Four pixels at a time, over 0x2990 dwords:

```
old = (new + 3 * old) >> 2        (new + old + 2 * old, & 0xfcfcfcfc, >> 2: levels are at most 63, so no carry leaves a byte)
copy old to the screen;  clear new
```

It works on palette indices, which is right because the palette is a ramp. The new object counts for a quarter, a picture k frames old for (1/4)(3/4)^k: the mean age is 3 frames. The map's noise is drawn out along the motion over about ten pixels: the hairs. The division drops the remainder: a level that rises stops up to 3 levels too low, one that falls gets to the exact value, so a moving picture is 1.5 levels darker on average than an exact mix.

## Times

In the capture the music is at 13:3a in record 3167, and record k shows the object after t = k - 3169 ticks (records 3194..3500; one more or less before and after, as the timer and the refresh are not locked). So t = 0 is 1.4 refreshes after the music position. cy reaches 0x42 at t = 151. 17:28 comes in record 3754; record 3755 has the first faded palette (level 195 / 12 = 16) and record 3756 the first object that has moved (z = -195). Record 3793 is the last: z = -120 - 75 * 38, level 253. Then part 08 sets its mode and the screen is black.

One frame per refresh in the whole capture. The angles and cy are a function of the timer, the mix is stepped per frame.

## In the remake

- The feedback works on levels in a float target, with the palette last. The original's ghosts are 1 to 6 pixels apart; at a high resolution they would show as steps, so the remake takes 3 steps per refresh, each with the object at its own time. The old picture's share per step is 9/10, which keeps the mean age of 3 refreshes, and 1.5 levels * (1 - 9/10) are taken off per step for the lost remainders.
- Between two steps the picture goes evenly from one to the next. After a seek the last 60 refreshes are replayed.
- The faces' edges are anti-aliased by moving the object by part of a pixel, another one in each step.
- The palette's rounding to 6 bits shows as contours of another hue when a level is spread over many pixels, so the ramp is smoothed (a triangle of up to 5 neighbours on either side).
- The palette's fade is continuous. The program's two truncations per colour make the faded original up to 2 (of 255) darker.

# Part 08 (overlay file 08, entry 0x10448)

Three lights, red, green and blue, on black. Each one is the same spiky object (130 vertices, 256 faces, not convex) with a soft glow as its environment map. Their pictures are 80 x 128 cells; the unchained 320x400 mode shows a cell of each light as a bar of 4 pixels by one scan line, three bars one below the other.

## Data (addresses in file 08)

| address | what |
|---|---|
| 0x9ef8 | the object header: 0x82 vertices, 0x100 faces; vertices 0x9f0c (radius 205..400), output 0xa218, faces 0xa628, normals 0xb628 |
| 0x8414, 0x8e14, 0xf0dc | the library's tables: sine, perspective, squares |
| 0xbc40, 44, 48; 0xbc58, 0xbc5a | the angles and the centre rotate and project read, set for each light |
| 0xbfac..0xbfb2 | the window: x 0..80 (the start sets 0x50), y 0..133 |
| 0xf8e0 | the environment axes |
| 0x10da4 | the environment map, 256x195, levels 0..63: a soft, slightly cloudy glow. It looks generated. The engine reads 186x186 of it |
| 0xfcde, 0xfd9e, 0xfe5e | the three lights' palettes, 64 colours each, for the fade at the end; within 1 of what 0x10351 computes |
| 0xff1e | the six orders of the three scan lines: 6 x 3 dwords, each 0, 0x50 or 0xa0 (bytes from the first line: 0, 1 or 2 lines) for R, G, B |
| 0xff66 | the sequence of the orders, 24 dwords 0..5; every order is in it four times |

Memory: [0xfca4] the mix table, 64 rows of 256; [0xfca8], [0xfcac], [0xfcb0] the new pictures of R, G, B side by side in a buffer of 320 bytes per line; [0xfcb8], [0xfcbc], [0xfcc0] their last pictures, [0xfcb4] a free one: the mix writes into the free one and the pictures change places.

## Palettes 0x10351 with 0x8227

0x8227 writes bp colours from index al on: red = bx >> 8, green = cx >> 8, blue = si >> 8, all three start at 0x80 and grow by [0x8254], [0x8256], [0x8258] per colour. So level i of a light is i times:

| colours | light | red | green | blue |
|---|---|---|---|---|
| 0x00..0x3f | R | 0x100 / 256 | 0x79 / 256 | 0x8e / 256 |
| 0x40..0x7f | G | 0x8e / 256 | 0x100 / 256 | 0x79 / 256 |
| 0x80..0xbf | B | 0x79 / 256 | 0x8e / 256 | 0x100 / 256 |

No light is pure: a red cell has about half as much green and blue. The routine also copies the map twice, 0x10000 apart.

## The mix table 0x10327

`table[new * 256 + old] = (7 * old + new) >> 3` for new, old = 0..63.

## Main loop

```
mode 13h; setMode 0x825a (unchained); register 9: 1 scan line per row (320x400); all four planes; clear; palettes; divTable; mix table
waitMusic 18:00;  timerReset;  page [0x10442] = 0
do:
    dt = timerDelta
    0xffce: the next order of the scan lines: i = (i + 1) % 24, [0xffca] = 0xff1e + 12 * sequence[i];  phase [0x10008] ^= 1
    the angles (all start at 0, all & 0x7fe) grow per frame, without dt:
        wobble  W1 [0x10436] 0x18, W2 [0x1043a] 0xe, W3 [0x1043e] 0x16
        x       X1 [0xfcc4] 0x1c,  X2 [0xfcc8] 0x18,  X3 [0xfccc] -0x1a
        y       Y1 [0xfcd0] 0x14,  Y2 [0xfcd4] -0x16, Y3 [0xfcd8] 0x1a
        turn    R [0x10412..] 0x14, 0x12, -0x1a;  G [0x1041e..] 0xe, -0x18, 0x14;  B [0x1042a..] 0x1e, -0x16, -0x1c
    if musicReached 19:2d: the fade (below)
    for each light:
        angles = turn + (sin(W1), sin(W2), sin(W3)) >> 5             (sin: 4096 = 1, so up to 128)
        centre x = 0xa0 + (sin(X) >> 8), y = 0x42 + (sin(Y) >> 8)    (up to 16); R: X1, Y1;  G: X2, Y2;  B: X3, Y3
        rotate, project (0xbf30), faces, envSetup, envMap, sort, drawFaces1 into its new picture
    show the page drawn last (CRTC start address 0 or 0x8000), change to the other page;  vsync
    0x101f0: mix and draw the three lights on the hidden page; clear the new pictures
until Esc
```

`project` 0xbf30: y as in part 07 (5/8); x = ((x * r >> 16) + centre x) >> 2, a column of four pixels.

## The mix 0x101f0, 0x10009

For each light, with sx = sin(..) >> 10 and sy = sin(..) >> 10 (-4..4), R: X2, Y3; G: X3, Y1; B: X1, Y2:

```
for column i = 0..79, row j = 0..127:
    old = last[8 + sy + j - j / 8][5 + sx + i - i / 8]          (whole numbers: 7 source cells for 8, nearest cell)
    level = (7 * old + new[j][i]) >> 3
    next[j][i] = level;   screen line 9 + order(light) + 3 * j - ((i + phase) & 1), column i = level + 0x40 * light
```

So the old picture is enlarged by 8/7 around the point (40 + 32 sin, 64 + 32 sin) cells, which wanders. The new object counts for an eighth, an old picture k frames old for (1/8)(7/8)^k, enlarged by (8/7)^k: the light falls off as 1 / distance from the wandering centre. The division drops the remainder, 3.5 levels on average.

The picture covers the scan lines 9..392 (every second column 8..391) of the 400; the rest stays black: 2 % at the top and at the bottom.

## The end

A counter f [0xfcdc] starts at 0 when 19:2d is reached and grows by 2 * dt:

```
f < 0x40:   palFade R (0xfcde) with level 4 * (f + 1),        colours 0x00..0x3f
f < 0x80:   palFade G (0xfd9e) with level 4 * (f - 0x3f),     colours 0x40..0x7f
otherwise:  palFade B (0xfe5e) with level 4 * (f - 0x7f),     colours 0x80..0xbf
f += 2 * dt;  leave the part when f > 0xbf
```

So red goes out in 32 refreshes, then green, then blue, while the picture keeps moving.

## Times

One frame per refresh in the capture. 18:00 comes in record 3816; record 3816 + n shows the state after frame n (n = 1, 2, ..), whose angles are n times the steps. The first faded palette is in record 4083 (19:2d comes in record 4082), green starts in record 4115, blue in 4147; the last picture is record 4177. Everything here is stepped per frame; only the fade counts dt.

## The three scan lines, and what the remake shows

The part makes true colour from 256 colours: the eye adds up three scan lines. The order of the three lines changes with every refresh, in a sequence of 24 that gives every line each light equally often (eight times), and every second column is one line higher, which changes sides every refresh. So over a third of a second the pattern averages out exactly: at 70 Hz a viewer sees plain colour, at most with a slight shimmer. A still picture shows a pattern of small bricks, which nobody sees in the running demo.

The remake shows the sum without the pattern. The lines add up as light, not as display values: colour = ((R^2.2 + G^2.2 + B^2.2) / 3)^(1/2.2) per channel, where R, G and B are the palette colours of the three lights. A light alone is then 0.61 of its palette colour in display values, not a third. A capture that is scaled down by averaging display values looks darker than both the original on a screen and the remake.

## In the remake

- The feedback works on three levels per pixel in a float target of up to 960 pixels wide, with 3 steps per refresh: enlarged by (8/7)^(1/3) each, 21/22 of the old picture (the mean age stays 7 refreshes), and 3.5 levels * 1/22 taken off. The old picture is read bilinearly, so the cells (4 pixels by 3 lines) and the stripes the nearest reads make of them are gone; the lights are as soft as they look from a distance.
- After a seek the last 100 refreshes are replayed.
- The black borders at the top and bottom are kept.

# Pictures

`p07_hair` and `p08_glow` in `pictures.py`: both are environment maps read as levels, so they get 4x upscales. There is nothing hand-drawn in these parts, so no redraws.
