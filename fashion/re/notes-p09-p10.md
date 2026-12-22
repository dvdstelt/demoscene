# Parts 09 and 10: the head and the rock

Overlay file 09 (entry 0x35004) and overlay file 10 (entry 0x15fac). Part 09 reveals a purple picture with painted curls by growing squares; an environment-mapped head flies along a path in front of it, shakes, grows and loses long spikes, then splits in two halves that fly apart while everything fades to white, and the white fades to black. Part 10 is one crumpled, flesh-coloured, environment-mapped ball that slides in over black, tumbles and sways, and slides out. The remake's scenes are `remake/src/scenes/p09.cpp` and `p10.cpp`. The routines named here are the shared library's (notes-engine.md, addresses per part in NOTES.md); neither part has a variant of an engine routine. "Record k" is a record of `dump/full.frames`; times are r (PORT.md) with main's call of part 09 at r 4227.40 (60.3170 s) and of part 10 at r 5610.17 (80.0466 s).

## The timer is a little slower than the refresh

Main programs the timer with the count 0x4295 = 17045 (0x603d), which is 1193182 / 17045 = 70.002 interrupts per second; the refresh is 70.086 Hz. So a part that draws a frame per refresh loses one tick in about 830 frames: dt is then 0 once. In the capture part 09 loses it around its frame 780 and part 10 around its frame 215. A variable that is stepped by dt falls behind r by 0.12 %, one that is stepped per frame does not. The remake uses ticks = refreshes x 0.99880 + a phase, fitted to the counts in `dump/full.clock` (0.4 for part 09, -0.2 for part 10), which is within about half a tick of the capture everywhere.

# Part 09

## Data (addresses in file 09)

| address | what |
|---|---|
| 0x3418c | 160 records of the squares, 5 bytes: byte countdown, dword offset on the screen (16 columns, 10 rows of 20x20 pixels); the countdown is 7 + column + 2 x row |
| 0x3578c, 0x4518c | the background, 320x200, hand-painted (colours 160..178), and the palette, 256 colours |
| 0x3548c | the palette of the fade to white: the same, except that colours 0..9 (the darkest of the head's map, black to dark green) are lighter: (4,17,12) .. (6,19,15) |
| 0x4548c | the head's environment map, 256x195, rendered or generated, not painted (colours 0..155); drawn through the engine from two copies 0x10000 apart |
| 0xa16c | the head's object header: 945 vertices, 1820 faces; vertices 0x10cf8 and normals 0xb7a6 (dwords) are written by the morph, output 0x145d8, faces 0x16360 |
| 0x34e3e | the two shapes of the morph, pointers to {vertices, normals}, all signed words: 0xa164 = {0xa180, 0x1d520} the bald head, 0x1eb48 = {0x1eb50, 0x20178} the same with spikes |
| 0x34e2a | the order of the shapes: 0, 0, 1, 1, then -1 (from the start again) |
| 0x34e46..0x34e52 | the morph's state: place in the order (bytes), phase, speed 17, running (0) |
| 0x34968 | the head's path: 12 keys of 6 words: angles a, b, c, position x, y, z; [0x349f8] = its size 144, [0x349fc] place, [0x34a00] speed 10, [0x34a04] phase |
| 0x217a0 | the halves' object header: 838 vertices, 1372 faces; vertices 0x217b4, output 0x22b58, faces 0x24588, normals 0x29b48. Vertices 0..463 are one half, 464..837 the other |
| 0x34b4c, 0x34b80 | the paths of the two halves, 4 keys each, 0x34 bytes apart; [0x34bb0] place, [0x34bb4] speed 11, [0x34bb8] phase. Their size [0x34b7c] is 532, far too large, but the part ends during the first key |
| 0x34e1d, 0x34e21, 0x34e25 | the phases of the shaking about a, b, c; only the second is ever stepped |
| 0x33c40 | the environment axes, as in every part |

## What it does

```
set mode 13h (clears the screen); copy the background to the frame buffer; load the palette 0x4518c; copy the map twice; divTable; timerReset

do:                                                      the reveal (0x344ac)
    vsync three times
    for each square: if countdown != 0:
        countdown -= 1
        if countdown < 5: copy the background's middle 4 x (5 - countdown) pixels square to the screen      (4, 8, 12, 16, 20)
while the last square's countdown != 0                   40 steps, 3 refreshes each

timerReset
do:                                                      the head
    dt = timerDelta                                      0 in the first frame
    boxReset
    morph                                                (0x34e56, below) into the object's vertices and normals
    if flag [0x34967]: break
    path                                                 (0x34a08, below): angles pa, pb, pc and post
    if key == 4 (byte offset 0x30) and never before: let the morph run ([0x34e52] = 2)
    shake = (shake + 0x16) & 0x7fe                       per frame, not per tick
    a = pa,  b = pb + (sin(shake) >> 5),  c = pc         sin is 4096 high: 128 units = 22.5 degrees each way, a period of 93.1 frames
    rotate, project, faces, envSetup, envMap, sort, drawFaces1; vsync; boxCopy (over the background)
while no key

level = 0
do:                                                      the halves (uses the dt the loop above ended with)
    level += 4 * dt;  if level > 256: break
    palFade(0x3548c, white, level); load it at once      so the palette is a picture ahead of the drawing
    the halves' paths (0x34bbc)
    shake as before, and the same shake about b for both halves
    vertices 0..463 with path A, 464..837 with path B: rotate, project, envSetup, envMap for each (the program moves the object header's pointers by 0xae0, 0xe80 and 0x15c0 in between)
    faces, sort, drawFaces1 for both together; vsync; boxCopy
    dt = timerDelta; boxReset
while no key

all colours white; clear the screen (colour 0); vsync 6 times
for l = 63 .. 1: colour 0 = (l, l, l); vsync
colour 0 = black
```

**The path** 0x34a08: `phase += 10 * dt; if phase >= 0x400: phase &= 0x3ff, next key`. The value is linear between the key and the next: `(key * (0x400 - phase) + next * phase) >> 10`, the angles then `& 0x7fe`. When the key is the last (the 12th), the next one wraps to the first and the flag is set: the path is over at the first tick T with 10 T >= 11 x 1024, T = 1127. That frame is still drawn, with 6/1024 of the first key mixed in, a jump of about two pixels in one picture; the remake holds the last key there. The two paths of the halves (0x34bbc) are the same with the speed 11, and start at the head's last key: one goes to x -3776, the other to x 4416, so the halves leave the picture sideways.

**The morph** 0x34e56: `phase += 17 * dt; if phase >= 0x200: phase &= 0x1ff, and if it runs: the next place in the order (at -1: the first)`. The shape is linear between shape order[i] and order[i+1] (after the last: order[0]) with the weight `phase >> 1` of 256; positions and normals alike, the normals are not made unit length again, so the environment coordinates of a half-grown spike are a little off the sphere's (engine.h's formula takes the length into account). One place takes 512 / 17 = 30.1 ticks: rest, grow, stay, shrink. It is free from tick 410 on (10 T >= 4 x 1024), so it advances first when 17 T passes 14 x 512, at tick 421.6, and the spikes start to grow there. At the end of the path the head is bald, as the halves are.

**The squares** 0x344ac draw the countdowns 4, 3, 2, 1, 0 as 4x4, 8x8, 12x12, 16x16 and 20x20 pixels in the middle of the cell (offsets 0xa08, 0x786, 0x504, 0x282, 0), so the front runs diagonally from the top left to the bottom right corner.

## Timing in the capture

| record since the part's start | what |
|---|---|
| 9 | step 3: the first square (4x4); step s is shown from record 3 s |
| 120 | the last square is full |
| 121 | the head's first picture (T = 0; it is outside the picture until about 130) |
| 1249 | the last picture of the whole head (T = 1127), already in the fade's first palette (level 4) |
| 1250..1313 | the halves; the palette's level in record 1248 + k is 4 k, all white from 1312 on |
| 1319..1382 | colour 0 from 63 to 0 |
| 1382 | part 10 starts |

## Quirks

- The faces are sorted by a depth of their three corners (notes-engine.md) and drawn without a depth buffer, so a farther face can show through where large faces cross. It is part of the look and the remake keeps the order.
- The map outside its sphere is black (colours 0..9). In the original single black pixels appear on thin faces, probably where the filler's texel is off by one: dropped.
- The fade truncates twice (palFade), so its colours are up to 2/63 darker than the exact mix: the remake is exact, which shows as a difference of up to 8 of 255 on the background during the fade.
- The two halves are open shells: only their outsides are drawn, so one looks through the cut to the background.

## In the remake

- A square grows evenly over the three refreshes of a step, with anti-aliased edges.
- The background has a redraw (`p09_background`), the map a 4x upscale (`p09_head`). The lighter colours 0..9 of the fade's palette are a lower limit, max(colour, colour 0 of 0x3548c), on the head's texture during the fade.
- No face comes near the filler's limit of 300 pixels: at its nearest (z = -3200) the whole object is about 330 pixels high with its spikes.

# Part 10

## Data (addresses in file 10)

| address | what |
|---|---|
| 0x82e8 | the object header: 452 vertices, 900 faces; vertices 0x82fc, output 0x8d94, faces 0x9bb4, normals 0xd3f4. A ball with a radius of 423 to 500 |
| 0x161f8, 0x164f8 | the palette and the environment map, 256x195: skin with red veins on a sphere, black outside; rendered or photographed, not painted |
| 0x15f60 | word: the offset x of the entrance, -190 |
| 0x15fa1, 0x15fa5, 0x15fa9 | the phases of the sway in x and y (dwords, 0), and the offset x of the exit (word, 0) |
| 0x10680, 0x10698 | the angles (0, 0, 0) and the centre (160, 100) |

## What it does

```
clear the buffers; palLoad (0x15f62): the palette, the map twice; divTable          (still in part 09's mode 13h, black)
waitMusic 24:00; timerReset
do:
    dt = timerDelta; boxReset
    if enter != 0: enter = min(0, enter + 5 * dt)                                    from -190: 38 ticks
    if musicReached 26:30:
        leave += (0x380 * dt) >> 8                                                   3.5 pixels per tick, cut off: 3 when dt = 1, 7 when dt = 2
        if leave >= 0x136: break
    a += 12 * dt,  b += 10 * dt,  c += 6 * dt                                        (& 0x7fe)
    p += 14 * dt,  q += 10 * dt
    centre x = 160 + (sin(p) >> 6) + leave + enter                                   64 pixels each way, 146 ticks
    centre y = 100 + (sin(q) >> 6)                                                   64 pixels each way, 205 ticks
    rotate, envSetup, envMap, project, faces, sort, drawFaces1; vsync; boxCopy (no background: black)
while no key
set mode 13h (a black screen)
```

The object is not moved in space (post = 0): only the centre of the projection moves, so its perspective does not change with its place. All angles are functions of the ticks since the first picture.

## Timing in the capture

The first picture (T = 0) is record 5711 (r 5760.26), the record in which the music gets to 24:00 (r 5760.40): a picture is copied in the vertical retrace at the end of a record. The music gets to 26:30 at r 6192.13, just before the part asks for it in the retrace that ends record 6142; record 6143 is the first with leave = 3, record 6244 the last picture (leave = 306). The picture with 309 is copied in the retrace of record 6245 and the mode set follows at once: the screen is black from record 6245 (r 6294.26) on. The rock is not quite outside then: a strip of 15 pixels disappears with the cut.

## In the remake

Everything is evaluated from the ticks as above. The leave is 3 pixels per refresh, as in the capture (a slower machine gives up to 3.5 per tick). The map has a 4x upscale (`p10_rock`).

# What I could not find out

- Whether the environment maps were painted, rendered or photographed is a guess from how they look.
