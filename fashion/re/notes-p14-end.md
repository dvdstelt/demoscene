# Part 14 (the round room) and the end part

Part 14 is overlay file 14, entry 0x28434; the end part is main's own code, 0x1eb5a, with overlay file 15. Scenes: `remake/src/scenes/p14.cpp`, `remake/src/scenes/end.cpp`. The routines named without an address are the shared library's (notes-engine.md; their addresses in part 14 are in NOTES.md's table). Music positions are hexadecimal order:row. Models: `models/p14-end/`.

# Part 14

## What it shows

1. Part 13's last picture stays on the screen until 4b:00 and fades to black.
2. At 4d:03, 4e:03 and 4f:03 a still picture of the room comes up from black and goes back to black at once (1.23 s each).
3. At 50:03 the flight begins: the camera goes along a path through the room, 36 s long, without a cut. The picture comes up from black in 64 frames.
4. At 60:00 the screen turns white; a picture of a boy in a blue sweater comes out of the white in 2.2 s and stays until 61:00, when the part ends. The end part goes on with the same picture.

The room is one object: a round wall with arched windows (black: nothing is behind them), a floor of cobblestones, a ceiling with a round top, and a wooden wheel (rim, metal spokes, a hub with a dome in it) that hangs below the top. It is seen from inside.

## Data (addresses in file 14)

| address | what |
|---|---|
| 0xaf54 | the object: 0x5b3 vertices, 0x9c0 faces; vertices 0xaf68, output 0xd19c, faces 0xff34, normals 0x19b34 |
| 0xd19c + 8 i + 6, i = 0x43a .. 0x5b2 | texture coordinates (bytes u, v) of the wall and the floor, in the file's copy of the output array; envMap writes them only for the vertices before 0x43a |
| 0xaedc | the materials: {16 * number of faces, pointer to the map's pointer}, below |
| 0x1dfa4, 0x1dfaa | pre-offset (the camera's place, written by 0x27b62), post-offset (0) |
| 0x1dfb0 | the centre, 160, 100 |
| 0x1df98 | the angles a, b, c |
| 0x273b0 | envSetup's axes, as in every part |
| 0x8700, 0x9100 | the sine and perspective tables |
| 0x27a24 | the camera's path: 17 keys of 6 signed words {angles a, b, c, place x, y, z}; [0x27af0] = 204, its size in bytes |
| 0x27af4, 0x27af8, 0x27afc | the key (byte offset), the step 6, the position between two keys (0 .. 0x3ff) |
| 0x27a09 .. 0x27a11 | the interpolated angles; 0x27a15 .. 0x27a1d: three more angles that are added through the sine table / 32; they are 0 and nothing writes them |
| 0x28131 | the palette of part 13's last picture, for the fade at the start; after that the room's palette is put together at [0xa1e4] (0x27c8c) |
| 0x27e31 | the faded palette |
| 0x2885c, 0xa2df | the boy, 320x256, and its palette |
| 0xabdc | the faded palette of the boy |

The maps, all 256x195, copied to blocks of 0x10000 bytes twice, one after the other (0x278d7); each has its own palette, which is written at its first colour:

| pointer | pixels | palette | colours | what | faces |
|---|---|---|---|---|---|
| 0xa2cb | 0x3cb5c | 0x3c85c | 0x00..0x27 | grey metal ball (environment map) | 0..191: the spokes |
| 0xa2cf | 0x4915c | 0x48ed4 | 0x28..0x2f | cobblestones | 2384..2495: the floor (own texture coordinates, 13..182) |
| 0xa2d3 | 0x5575c | 0x554ec | 0x30..0x6f | wood with a light spot (environment map) | 192..711 and 1864..1927: the wheel and the hub |
| 0xa2d7 | 0x61d5c | 0x61bac | 0x70..0xbf | grey plaster with a light spot | 1928..2383: the wall (own texture coordinates, u to 194, v 66..152) |
| 0xa2db | 0x6e35c | 0x6e29c | 0xc0..0xff | brown plaster (environment map) | 712..1863: the ceiling and the dome |

The wood, the plasters and the metal look painted or rendered from photographs with a light spot; the stones are a photograph or a drawing of a wall in 8 greys (guesses). Colour 0 is black: the windows and the outside.

## Entry 0x28434

```
store main's parameters; [0x8046] = bl (0 = big screen, 1 = monitor)
init
waitMusic 4b:00
for level = 0, 4, .. 252: vsync; colours = 0x28131 palFade level to black          (still in part 13's 320x256 mode)
all colours black
mode 13h (int 10h); getmem 0xff000 bytes: frame buffer [0x8078], the five maps, palettes, divTable's table; clear them and the screen
0x278d7 maps; divTable; 0x27c8c palette
for (order, key offset) in (4d, 0x18), (4e, 0x60), (4f, 0x78):                       (keys 2, 8 and 10)
    waitMusic order:03; timerReset; [0x27af4] = key offset; timerDelta; 0x27b62; 0x27cff
waitMusic 50:03
[0x27af4] = 0; [0x27afc] = 0; timerReset; fade level [0xa1f2] = 0x100
do:                                                                                    (0x2869b)
    timerDelta; boxReset; 0x27b62 (path)
    if 0x8418(60:00) break                                                             (reached: order > or equal and row >=)
    if level != 0: level = max(0, level - 4); palFade the palette to black by level; write it to the DAC now
    angles = path angles + (0 from the sine table)
    rotate, project, faces; vertices [0xaf54] = 0x43a: envSetup, envMap; [0xaf54] = 0x5b3
    sort, drawFaces; vsync; boxCopy; key
while no Esc
all colours = 0x3f (white)
vsync; setMode; 0x8334 (320x256); vsync; blitPlanar(0x2885c); vsync
for level = 256, 254, .. 0: palFade 0xa2df to white by level; vsync; write it
write the palette 0xa2df
waitMusic 61:00; return
```

**0x27b62, the path**

```
p = [0x27afc] + 6 * dt                                   dt = the timer interrupts since the last frame
if p >= 0x400: p &= 0x3ff; key = key + 1, or 0 after the last
a = path[key], b = path[key + 1 (or 0)]
every value = (a * (0x400 - p) + b * p) >> 10             angles & 0x7fe; the place goes to the pre-offset
```

So the position on the path is 6 / 1024 of a key per timer interrupt: a key lasts 170.7 interrupts (2.44 s), and the flight from 50:03 to 60:00 covers 14.8 of the 17 keys. The interpolation is linear, so the direction of the flight changes suddenly at the keys: that is part of the look.

**The frame rate.** The flight is timed by the timer (dt), not by frames: a machine that needs two refreshes per frame shows every second picture of the same flight. In the capture a frame takes one refresh, and two where many faces are visible (over about 600: 200 of the first 1160 frames); then the picture on the screen is up to 2 refreshes older. Only the fade at the flight's start counts frames (64 of them, one refresh each in the capture). The timer: main sets the PIT to 0x4295 (0x603d), so it interrupts 70.002 times per second, a little less than the 70.086 refreshes; over the flight that makes 3 interrupts.

**0x27cff, a still picture**

```
all colours black (the DAC); boxReset
eax still holds the place's z from 0x27b62, its low byte cleared by the palette loop (al = 0)
a = (eax + a) & 0x7fe;  b = (a + b) & 0x7fe;  c = (b + c) & 0x7fe        ("add" where "mov" was meant)
draw the room as in the flight; boxCopy
for level = 256, 250, .. 4: palFade to black by level; vsync; write              43 refreshes
for level = 0, 6, .. 252: the same                                               43 refreshes
all colours black
```

The angles are a sum by accident, but they make the pictures: with key k's values the first angle is a + (z & ~0xff), the second adds b to it, the third adds c. `models/p14-end/room.py` shows that the capture has exactly this. The position between two keys stays 0 (dt is 0 right after timerReset).

**0x278d7** writes the five palettes to the DAC and copies the maps; **0x27c8c** copies the palettes to one block at [0xa1e4] for palFade. **0x8418** is musicReached with al = order, ah = row, ZF = reached.

**0x8334, the 320x256 mode** (after setMode). Big screen: CRTC 9 &= 0x60, so every line of the 400 is a row, and blitPlanar's second version (0xa73c) stretches 256 rows to 400 (a row is drawn twice when an 8-bit counter that grows by 0x90 per row overflows). Monitor: 7 CRTC registers from 0x836b {0x11 = 0, 6 = 0x20, 7 = 0x3e, 0x10 = 0xff, 0x12 = 0xfe, 0x15 = 0xff, 0x16 = 0x10}; the old values are kept at 0x8379. That is 546 lines of 800 clocks: **57.64 Hz**, not 59.94; 511 lines are shown, so 255.5 of the 256 rows. The same table is in parts 05 and 13 and in main (0x1f1f4).

## The engine's variants in part 14

- project (0x1e288): the perspective table is used up to z = 320 (0x4140 instead of 0x4280). A vertex that is nearer keeps the size it has at z = 320. This happens to up to 29 of the visible faces, near the edge of the picture.
- faces (0x248d8): the nearest zavg is 320 (0x24b92).
- triangle (0x24c84): a face may be 314 pixels high or wide (0x13a), and divTable goes up to 314. In the flight and the stills no visible face is larger (`models/p14-end/large.py`), so none is missing.
- drawFaces (0xaf14): the materials table above.

## Quirks that are seen

- The painter's algorithm has visible errors where the dome meets the hub and where the spokes meet the rim: a triangle of the thing behind lies over the thing in front for some frames (for example at 5d:10). The remake keeps the order and so the errors.
- The affine textures: the stones bend at the edges of the floor's triangles.
- The edge between the wall and the ceiling is a zigzag: the faces of the two overlap and lie over each other in the order of their depth. The remake has the same edge.

## In the remake

- Rotation, projection and environment coordinates in floats, the path at the fractional time, fades continuous. `z = min(z, 320)` for the projection stays. The position on the path is (r - r(50:03) - 0.8) * 70.002 / 70.086 interrupts: the average of the capture's frames of one and of two refreshes.
- The boy is the same drawing as picture 0 of the end part (only the background is 62/63 and the letters "LD" are paler), so the art of `end_00` is used for both.

# The end part (main 0x1eb5a)

## Data

| where | what |
|---|---|
| main 0x1e556 | the palette, 6 bits per colour: the PCX files' palettes (all the same) divided by 4 |
| main 0x1e856 | the faded palette |
| main 0x1e4de | the two pages: 0 and 0x7d00 |
| file 15 | 41 PCX files, one after the other: header 0x80 bytes (byte 3 = 8 bits, byte 0x41 = 1 plane), run-length coded pixels 320x256, 0x0c, 768 bytes of palette |

The pictures' offsets in file 15 are in `pictures.py` for those that have art; `models/p14-end/pcx.py` walks through the file as the program does and prints all of them, what changes from one to the next, and the show list below from main's code.

| pictures | what |
|---|---|
| 0 | the boy in the blue sweater looks at us; "LD" in orange at the lower right |
| 1 | the same with closed eyes: 72 pixels differ (x 149..175, y 28..47) |
| 2..12 | he sinks into the sweater, spreads the arms and falls backwards: every picture is a drawing of its own; "LD" gets paler from picture 4 on |
| 13 | the sweater lies flat, the shoes' soles in front of it. From here on the figure does not change |
| 14..24 | "FASHION" and "for men" fade in: 0.09, 0.16, 0.27, 0.36, 0.46, 0.57, 0.66, 0.74, 0.81, 0.90, 1; "LD" is gone at 21 |
| 24..33 | "by" is written, a stroke per picture (the first dash is in 24) |
| 34..40 | "Logic Design" fades in: 0.14, 0.29, 0.43, 0.59, 0.70, 0.85, 1 |

The figure is a photograph or a painting reduced to 256 colours and worked over by hand (a guess).

## Routines

```
0x1eb5a:
    border colour index = 0xdc (attribute register 0x11), white
    DAC = palette 0x1e556                                    the screen still shows part 14's boy: the same colours but for the background
    load file 15; getmem 0x14000
    for each show (picture, n): decode the next picture (0x1de5e); 0x1e4f6; 0x1e53e with ecx = n
    for level = 0, 4, .. 252: vsync; palFade (0x1f2b3) to black by level; write the DAC        64 refreshes
    all colours black; return (main sets the text mode)
0x1e4f6 show:  copy the picture to the page that is not shown (0x1dec0: as blitPlanar, both versions); swap the pages [0x1e4ee] ^= 8;
               vsync; CRTC start address = the page
0x1e53e wait:  4 * ecx times vsync (0xc1c)
```

So a picture is on the screen for 4 n + 1 refreshes (the one more is 0x1e4f6's own; decoding and copying take less than a refresh in the capture). The shows (picture x n): 0 x 30, 1 x 2, 0 x 7, 1 x 2 (after the second picture the program starts the file again: he blinks twice), 2..12 x 1, 13 x 2, 14..21 x 1, 22 x 11, 23..31 x 1, 32 x 2, 33..39 x 1, 40 x 50. Together 141 * 4 + 43 = 607 refreshes of 57.64 Hz, 10.53 s, then the fade, 1.11 s.

## The music

The end part stops the player for the boy's fall and goes on at another place of the song. With S = the instant main calls 0x1eb5a:

| what | where | instant |
|---|---|---|
| the player stops: [0x5dff] = 1 | 0x1ebc7, after the wait of the first show | S + 2.2555 s |
| the position: [0x6405] = 1 (ticks left in the row), [0x63fe] = 0x61, [0x63ff] = 0x20 | 0x1ed05, after the decoding of picture 9, before it is shown | S + 3.6794 s |
| the player goes on: [0x5dff] = 0 | 0x1ed42, after picture 10 is on the screen | S + 3.7824 s |
| main sets the text mode and stops the music | 0xe93 | S + 11.798 s |

At its next tick the player plays row 0x20 of order 0x61. All of this is only done with a sound card that is a Gravis Ultrasound ([0xec2] = 1; with a Sound Blaster the player stops and its buffer is cleared, and it is not started again).

S itself: part 14 returns when 61:00 is reached and its fade from white is over. Both happen at the same time: the fade (128 refreshes of 57.64 Hz after the switch of the mode) ends about 2 refreshes after 61:00, so S = the tick of 61:00 + 0.027 s (measured in `dump/p/p14.*`; a refresh more or less, depending on where 60:00 falls in a refresh). The remake's player has 61:00 at program time 219.6109 s, so **S = 219.638 s**, the player stops at 221.893, gets its position at 223.317, goes on at 223.420 and is stopped for good at 231.436 s. These four are computed, not read from the full capture, which had not come to part 14 when this was written: S from `dump/p/p14.*`, the distances from `models/p14-end/runs/cue.*`, and 61:00 from the remake's music clock, which agrees with the timer interrupts of `dump/full.*` to 0.2 ms at every third order from 01 to 37. S can be a refresh (0.017 s) off.

The first picture appears S + 0.1572 s (loading file 15 takes that long on the emulated machine); picture 1 replaces it 121 refreshes later.

## In the remake

- Pictures 0 to 12 are shown one after the other at the original's times.
- From picture 13 on the picture is made from the last one, 40: white lies over the lettering that is not there yet. How strong "FASHION for men", "Logic Design" and the letters "LD" are is measured at start-up from the darkness of each of the original's pictures, and changes evenly between two of them. The original's steps have wrong hues here and there (picture 14 is bluish, 19 brownish) because the 256 colours have no better greys: the remake fades in grey.
- "by": per pixel, how much of the last picture's ink a picture shows. Between two pictures the ink follows the stroke: the new pixels in the order of their distance along the stroke from the ink that is there already.

## Art

- `end_00` (on the screen for 5 s), `end_01` (only the eyes differ: make it from the redraw of `end_00`) and `end_40` (8 s, with all the lettering and the figure that lies flat) are worth a redraw.
- `end_02` .. `end_13` are on the screen for 87 ms each: a 4x upscale, which is the same for every picture, flickers less than twelve redraws. If the change from the redraw to the upscales is visible at picture 2, use the upscales for all.
- Pictures 14 to 39 need nothing: they are made from `end_40` (and "LD" from `end_13`).

# What is not certain

- Whether the angles of the still pictures were meant to be added up. The code does it, so the pictures are as the authors saw them.
- How the maps and the boy were made (painted, rendered or scanned).
- On a real machine the frames of the flight may take longer than in the emulator; the flight's path in time is the same.
