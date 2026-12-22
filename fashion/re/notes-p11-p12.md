# "sys", part 11 and part 12: the painting, the inside view, the boots, the tube

Both parts put the viewer inside an environment-mapped object. Part 11 also shows two still pictures, and it fades the picture that main has loaded as "sys". The remake's scenes are `remake/src/scenes/sys.cpp`, `p11.cpp`, `p12.cpp` and the header that parts 11 and 12 share, `p11_p12_levels.h`. The routines named here without an address are the shared library's (notes-engine.md; addresses in NOTES.md). `models/p11-p12/model.py` does the inside view and the tube in integers.

r = program time × 70.0863. The palette fade is palFade (0xf75b in part 11): level 256 is the target colour (black in all three uses), level 0 is the palette.

# "sys" (main 0x18390, esi = 1)

```
0x1898c: load overlay file 02 (or 01 when [0x18231] is not 1: no VESA)
0x1803c: set VESA mode 0x101, 640x480 with 256 colours
0x17fdc -> 0x17f0e:
    all 256 colours black
    source = picture + 0x3e80 (25 lines of 640);  copy 640 x 480 bytes into the banks 0..4
```

File 02 is 640x512 bytes without a header. The screen shows its lines 25..504. Main then loads files 12 and 11. Nothing is visible until part 11 loads the picture's palette. The mode has 59.94 Hz.

In the complete capture: called at 89.8203 s, the mode changes at 89.9171 s, part 11 starts at 90.0296 s.

# Part 11 (overlay file 11, entry 0x1227c)

## Data (addresses in file 11)

| address | what |
|---|---|
| 0x8263 | the palette of the painting, 256 colours |
| 0x8564 | the object header: 244 vertices, 484 faces; vertices 0x8578, output 0x8b30, faces 0x92d0, normals 0xb110 |
| 0x11f0c | the environment axes |
| 0x12710 | the palette of the inside view, 64 colours: black, blue, teal, near white |
| 0x12a10 | the environment map, 256x195, levels 1..63; the engine reads 186x186 of it |
| 0x1ed10, 0x1f010 | the palette and the 320x200 pixels of the boots |
| 0x23464 | the pixel (212, 54) of the boots, which is black: the zoom ends in it |
| 0xd7d4, d8, dc | the angles a, b, c; c starts at 0x400 |
| 0xd7ea | rotate's post z, -600 |
| 0xf66a | the timer ticks since the last frame |

## Sequence

```
waitMusic 28:00;  level = 256;  until level < 0:  palFade, vsync, DAC;  level -= 2      (59.94 Hz: about 2.1 s)
waitMusic 2e:02;  level = 0;    until level = 250: palFade, vsync, DAC;  level += 1     (about 4.2 s)
mode 13h;  CRTC register 9 = (old & 0x60) | 2: three scan lines per row, 133 1/3 rows   (as part 07)
the inside view, until its fade to black is complete
register 9 back;  black;  copy the boots to the screen
level = 256;  until level < 0:  palFade, vsync, DAC;  level -= 2                        (70.09 Hz: about 1.8 s)
waitMusic 3a:08;  the zoom;  fill the screen with the pixel [0x23464];  return
```

## The inside view

```
do:
    if level:  level -= dt (0 at least);  palFade, 64 colours to the DAC                 (fades in from black)
    if musicReached 37:20:
        if dark == 0: leave
        dark -= 4 * dt (0 at least);  palFade with level 256 - dark                      (fades to black)
    a += 10;  b += 14;  c += 12   (& 0x7fe, per drawn frame, not per tick)
    rotate, project, envSetup, envMap, faces, sort, drawFaces
    vsync;  the trail (0xbc80)
until Esc
```

- The object is a closed shape round the viewer. rotate gives it post z -600 and no other offset, so its walls stand on all sides.
- project is the variant for this mode: y is 5/8 as high (part 07); the centre is (160, 66), the window 0..319 by 0..133.
- project reads the perspective table at (z + 0x4000) >> 3, up to z = 640. Vertices nearer than that get the scale of 640. This shows here and in part 12, because walls pass the viewer: the remake's `projectClamped`.
- The key's upper limit is 1000 (640 in the shared library).
- The angles go on by one step per drawn frame. The capture has one frame in each refresh (1,267 frames in the 1,267 refreshes from record 7393 to 8659), so the remake uses r.

## The trail 0xbc80 (jumps to 0xbcd8)

The new picture s is in [0x807e], the buffer b in [0x8076]; four pixels at a time:

```
b = ((s + 3 * b) & 0xfc of each byte) >> 2;   copy b to the screen;   clear s
```

This is (s + 3 b) / 4 rounded down, on palette indices. The rounding takes 0, 1/4, 1/2 or 3/4, which is 3/8 in the mean. A picture that stands still comes to rest up to three levels below s, but where s is 1 or more, a buffer of 1 or more never falls to 0: (1 + 3) / 4 is 1. The map has no level 0, so the screen has no black pixels once the trail is full. The remake works with numbers instead of integers: it subtracts 3/8 and keeps the result at min(s, 1) or more. Without that limit the darkest places were black holes. Compared with the integers in 40 frames at each of four places (both calculated from the model's pictures), the mean error is below 0.01 levels and the rms 0.43 levels.

The code before 0xbcd8 (a plain copy, and a blur of each pixel with its neighbours) is not reached.

## The zoom 0x12227

`step` starts at 255 and falls by 3 per timer tick; the loop ends when it is negative, 86 pictures in all.

```
source = boots + (212 * (256 - step) >> 8) + 320 * (54 * (256 - step) >> 8)
each of the 200 rows and 320 columns:  copy a pixel;  add step to an 8-bit counter;  go to the next pixel on a carry
```

One screen pixel is step / 256 of a picture pixel, and the point (212, 54) stays where it is. The remake takes the middle of that pixel, (212.5, 54.5), as the fixed point. The redraw of the boots has a larger eyelet there with a brown inside; the last three pictures are therefore darker than the original's. The fill at the end uses the original's pixel in both.

## Times in the complete capture

| program time (s) | record | what |
|---|---|---|
| 90.0296 | 6259 | the part starts (music 27:1f) |
| 108.9082 | 7390 | mode 13h |
| 108.9356 | 7393 | the first drawn frame (2f:38) |
| 126.9990 | 8659 | the last one (37:39) |
| 133.2188 | 9094 | the screen is filled; part 12 starts (3a:2a) |

# Part 12 (overlay file 12, entry 0x23098)

## Data (addresses in file 12)

| address | what |
|---|---|
| 0xa080 | the object header: 620 vertices, 1,200 faces; vertices 0xa094, output 0xaf1c, faces 0xc27c, normals 0x10d7c |
| 0x22e10 | the order of the shapes, 11 dwords, ended by -1 |
| 0x22e40 | five pointers to {vertices, normals}: five tubes some 4,000 wide and 16,500 long |
| 0x22e54, 58, 5c | the morph's place in the order (in bytes), its phase 0..511, its step 51 per drawn frame |
| 0x22e00 | the flight's z, -2500 |
| 0x22e04, 08, 0c | the phases of the three waves in the offset |
| 0x2307d.., 0x23089.. | the base angles (0, 0, 0) and the phases of the three waves in the angles |
| 0x228b4 | the environment axes |
| 0x23330 | the palette, 256 colours; colour 0 is not quite black |
| 0x2fc30 | the first texture, 256x195: a round glow, levels 0..15 |
| 0x23630 | the second texture, 256x195: clouds, levels 0..15 |

## Main loop

```
load the palette, both textures twice, 0x10000 apart
do:
    morph (0x22e60)
    z += 18 * dt;   leave the part at musicReached 3e:28
    angle phases += 0x14, 0xe, 0x10;  offset phases += 0x22, 0x1e, 0x1c          (& 0x7fe, per drawn frame)
    pre-offset = (sine >> 3, sine >> 4, (sine >> 2) + (sine >> 4) + z)           (512, 256 and 1280 wide)
    angles = base + (sine >> 4)                                                  (256 of 2048 wide)
    rotate, project, envSetup, envMap, faces, sort
    each face from the farthest: the filler 0x1f654
    vsync, copy to the screen
until Esc
```

- The keys Q to P and A to M move the object and turn it (0x22b90): left over from the making. The comparison of z with 0x2af8 has no jump after it.
- The first drawn frame has z = -2500 plus its waves; the capture has one frame in each refresh (624 frames in records 9096 to 9719).
- The end of the tube passes the viewer after frame 574. The last 50 frames show colour 0 only.

## The morph 0x22e60

```
phase += 51;   if phase >= 512:  phase &= 511;  go to the next shape in the order (after the last one, the first)
w = phase >> 1
vertex = (from * (256 - w) + to * w) >> 8;    normal = the same, & 0xfe
```

One shape becomes the next in about ten frames, a seventh of a second, so the tube never keeps a shape. The remake does this with fractions of a frame.

## The filler 0x1f654

It is the library's textured filler with two textures: the first read at the environment map's coordinates, the second at the face's own ones; the pixel is the sum of the two texels, 0..30. The object has no coordinates of its own: they are all 0. The clouds therefore give one texel for the whole tube, which is 1, and what is on the screen is the glow, one level brighter. The remake reads that texel from the file.

# The model

`models/p11-p12/model.py` against the complete capture (its README has the calls): in the inside view 1,400 to 5,900 of the 42,560 pixels differ, nearly all by one level (mean 0.04 to 0.22 levels); in the tube 0 to 5,900 of 64,000 (mean 0 to 0.09 levels). One frame earlier or later is much worse in both, so the pose and its frame are right.
