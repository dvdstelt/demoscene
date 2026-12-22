# Part 13: the wasp

Overlay file 13, entry 0x2a6c8. A golden, environment-mapped wasp with flapping wings flies on black, then in front of a shaft with a turning fan at its end; a counter in the corner says "23807 faces". At the end the counter runs down while 68 splinters of a picture fly out of the fan, and they come together on the screen; a white flash, and the whole picture (a green woman under a blue sky) stands on the screen in the 320x256 mode until part 14 draws. The remake's scene is `remake/src/scenes/p13.cpp`. Shared routines have the names of notes-engine.md; all addresses are near pointers of file 13. `models/p13/p13.py` makes the part's frames in integers and gives the capture's to within a few pixels.

## Data

| address | what |
|---|---|
| 0x18db8, 0x1c2e0 | the wasp's two meshes: each {pointer to 0x46d (1133) vertices of 3 words, pointer to 1133 normals of 3 words (2 * component, as envMap wants them)}; the pointers are listed at 0x2a149 |
| 0xdd3c | the wasp's 0x7b6 (1974) faces; vertices go to 0x9f44, the output array is 0xb9d4, normals go to 0x1589c. Vertices 0..0x428 are the body, 0x429..0x46c (68) the wings |
| 0x29e04 | the path: 22 keys of 6 dwords {a, b, c, x, y, z}; [0x2a014] = 0x210 its size in bytes, [0x2a01c] = 17 its speed |
| 0x2a13d | the order of the meshes: 0, 1, -1 (= from the start) |
| 0x1f81c, 0x1fce4, 0x20344 | the splinters: 68 x 3 vertices (words, z = 0), the output array with their texture coordinates in the file (bytes 6 and 7 of each vertex), 68 faces |
| 0x289fb, 0x289ff, 0x28a03 | the random generator's three seeds |
| 0x2ae88, palette 0x2ad08 | the wasp's environment map, 256x195, colours 0x80..0xbf; rendered or painted |
| 0x37c28, palette 0x373c8 | the splinters' texture: 240x240 pixels, 320 bytes from line to line, colours 0xc0..0xff. It is the part at (32, 6) of the picture below, reduced to 64 colours |
| 0x4b788, palette 0x4b488 | the picture, 320x256, 256 colours; hand-drawn, signed Danny |
| 0x5fa88, palette 0x5f788 | the shaft: 8 pictures of 320x200, colours 1..0x7f; rendered (light and shadows of the fan turn on the walls) |
| 0xdca88 | the counter's letters: a picture of 212x16, "1234567890faces", 15 pixels per digit, 62 for the word, colours 5, 14, 33, 57, 62, 96 of the shaft's palette, 0 = transparent; the glyphs' addresses are at 0x2a4b9 (0, 1 .. 9, the word) |
| 0x28744, 0x27f40 | envSetup's axes (0, -500, 0) and (-500, 0, 0) and the centre of its squares table, as in every part |

Work memory (0x9b000 bytes, cleared): [0x8078] the frame buffer, [0x29cc0] = + 0x10000 the splinters' texture, [0x29cbc] = + 0x30000 the wasp's map, [0x9eec] = + 0x50000 the divTable.

## Start (0x2a6c8, 0x2a5c1)

```
mode 13h; clear the work memory; post z = -2000 (not used: the path sets it)
0x2a5c1: shaftPalette = palFade(0x5f788, 128 colours, level 20, towards 63,63,63) at 0x28d9f:  each byte = (s * 236 >> 8) + 4
         DAC 0..0x7f = black, 0x80..0xbf = 0x2ad08, 0xc0..0xff = 0x373c8
         the wasp's map to [0x29cbc] and again 0x10000 further (0x30c0 dwords = 195 rows each)
         the splinters' texture, 240 rows, to [0x29cc0] (256 bytes per row, columns 240..255 stay 0);
         then only its first 0x30c0 dwords = 195 rows 0x10000 further
0x29c60: for each of the 68 splinters: {z = -11000, ka, kb, kc}, three numbers of random():  k = (n & 0x7f) | 0x20, negative if n & 0x400000
divTable; waitMusic 3f:00; timerReset
```

The screen is black until 3f:00. `random` 0x28a07, with a, b, c the three seeds (32 bits, the product signed 64):

```
hi:lo = a * b;  hi += c;  lo = (lo - hi) ^ b;  hi = rol(hi, 4) + a;  lo ^= hi;  a = hi;  b = lo
result = ror(lo, 19);  c = rol(hi - result, 7)
```

## The loop (0x2a7dd)

```
do:
    dt = timerDelta
    if music at or past 46:30: leave
    background()                                0x29d22
    blend the wasp's meshes                     0x2a169
    move along the path                         0x2a024
    angles = path angles + (sin[w] >> 5)        w = [0x2a6b8..c0], which are 0 and never change: nothing is added
    rotate, project, faces, envSetup, envMap, sort
    if number == 0x21c84601 and key >= 0x90:  number = 0x5cff (23807)
    if key >= 0x168:  splintersOn = 1
    draw the counter                            0x2a52e
    if splintersOn and number >= 0:  if step < 411: step += 7;   number -= step        (step starts at 3)
    draw the wasp's faces                       0x29cc4
    if splintersOn: splinters()                 0x2a93a
    vsync; copy the frame buffer to the screen
while the path has not come to its end and no key
```

key = [0x2a018] is the byte offset of the path's key: 0x18 * the number of keys passed.

One frame per refresh in the capture. x = refreshes since the first picture (drawn frame x + 1). In the full capture the first picture is record 9781 (r = 10022.88), the refresh in which the music reaches 3f:00; the refreshes begin at r = n + 0.88 there. The timer (70.002 Hz) is a little slower than the screen, so the ticks that a frame has counted are floor(0.9988 x - 0.276): x - 1 up to x = 603, x - 2 after it (the preview, with another phase, has x and loses its tick at x = 660). Below, the events have the full capture's x. The part leaves the loop at 46:30, x = 1,221 (record 11002, r = 11243.88). The path would end 1,326 ticks after the start: it never does.

**Path** (0x2a024): `f += 17 * dt; if f >= 1024: f &= 1023, key += 0x18` (one key at most per frame; past the last key: back to 0 and the part ends). Each of the six values = (v[key] * (1024 - f) + v[key + 1] * f) >> 10; the angles & 0x7fe. So the position on the path is ticks * 17 / 1024 keys, linear between the keys: the wasp changes its direction with a visible jerk every 60 refreshes. That is part of its flight.

**Blend** (0x2a169): vertices and normals between the two meshes, `(m0 * (256 - w) + m1 * w) >> 8`. The body and the wings have a phase of their own, stepped per frame and not by dt: the body (legs, feelers, abdomen) 51 ([0x2a159]), the wings 150 ([0x2a165]); 512 steps lead from one mesh to the other and 512 back, w = phase / 2. In frame n = x + 1 the phase is 51 n or 150 n (mod 1024): the wings beat 10.3 times per second, the body moves 3.5 times. The normals are not made unit length again.

**Background** (0x29d22), before the path moves on, so it sees the key of the frame before:

```
if no background yet:  if key >= 0x60: the background starts, else: fill the frame buffer with 0, return
if fading: level -= 7 (from 256);  level >= 0: DAC 0..0x7f = palFade(shaftPalette, level, towards black);  else the whole palette
counter k = (k + 1) & 7;  copy shaft picture k
```

So it starts at x = 243 with shaft picture 1 and level 249 and is at full light from x = 279. A new shaft picture every frame (without dt): the fan passes 70 pictures per second, a loop of 0.114 s.

**The counter** (0x2a52e, 0x2a4ed) is a joke of the demo: it counts nothing. The number is a constant, 23,807, put in at key 6 (x = 363); the wasp has 1,974 faces. NoooN's STARS (Assembly '95) shows "23806 faces" during its bee: Fashion's insect claims one more. It is hidden as long as the number, taken without a sign, is above 0x10000: at first by the start value 0x21c84601, at the end because it has become negative. It starts to run down in the frame after key 15 (x = 906) by 10, 17, 24, .. 416 and then by 416 per frame; 00008 (x = 992) is the last value shown. Five digits with leading zeros at (16 + 15 i, 176), the word at (99, 176); behind the wasp, in front of the shaft.

**Splinters** (0x2a93a): [0x2981c] of them fly, 1 at first and one more after every frame, up to 68. For each, once per frame:

```
if z < -1100:
    z += 10 * dt;  q = z >> 5;  z += (q >> 2) - q;  if z >= -1100: z = -1100       (the beta: 200 instead of 10)
e = z + 1100
a = sin4096((ka * e >> 6) & 0x7fe) >> 5;  b = the same with kb;  c = kc * e >> 8       (all & 0x7fe)
rotate its 3 vertices with post = (0, 0, z), about the middle of the whole picture; project
```

then faces, sort, triangle for all together, over the wasp. Per step z goes (z + 10) * 125/128: from -11,000 to -1,100 in 86 steps, the same for all splinters, each a frame behind the one before; the last one rests at x = 1,058. a and b swing within 128/2048 of a turn, c turns the splinter around the picture's middle. At rest all angles are 0: the splinters form the picture with gaps between them and miss parts of it.

## Faces: the sort key (0x25c6c, in the shared library)

At 0x25eff the key is made with `ax = z0 >> 1; ebx = [v1 + 4]; bx >>= 2; ax += bx; ebx += [v2 + 4]; bx >>= 2; ax += bx`: bx still holds z1 / 4 when z2 is added. So the key is `z0/2 + z1/4 + (z1/4 + z2)/4` = z0/2 + 5 z1/16 + z2/4: for a small face z * 17/16. (All parts have this code; notes-engine.md has the key without the extra z1/16.) The model gives the capture's order only with it. It moves the limits, too: with this part's limits -11000 .. 640 a face is drawn for z between about -10,353 and 602. So the wasp disappears into the fan face by face between x = 1,090 and 1,130, and the splinters appear out of nothing at z = -10,353, when they are a few pixels large.

## The filler reads the second copy of a texture

`triangle` 0x26018 adds the texel offset of a pixel, counted from the row's right end, to the offset of the right end's texel without a wrap at 0x10000. When v grows to the right the offsets to the left are negative (0xff..), the sum goes beyond 0x10000, and the second copy is read, 0x10000 further. That is what the second copies are for, but the splinters' second copy has only 195 of the 240 rows. So a splinter whose v grows to the right by a texel or more along its widest row is black (index 0) where v >= 195, except at the right end of its rows (offset 0): in the assembled picture five splinters at the bottom are black in part, with single picture pixels along their right edges. A splinter whose v falls to the right shows the picture there.

Some corners have coordinates below 0 that are stored as bytes (252, 253): the small splinter at the far left shows the whole width of the picture squeezed and mirrored.

## End (0x2aab5)

```
DAC 0..255 = 63 (white) at once; vsync
setMode, 0x8334: the 320x256 mode; vsync; blitPlanar of 0x4b788
for level = 256, 252, .. 4:  DAC = palFade(0x4b488, level, towards white), after a vsync
the whole palette; vsync; return
```

0x8334: on a big screen ([0x8046] = 0) it only sets the character height to one line; in monitor mode it writes 7 CRTC registers from the table 0x836b: 546 lines in all, 511 of them shown (255.5 rows of 2 lines). So the mode has 25.175 MHz / (800 * 546) = 57.635 Hz, and the fade takes 1.11 s. The picture stays through the loading of part 14.

## In the remake

- Everything is a function of x: path, blend phases and the splinters' z (a table of the 86 steps, interpolated) are evaluated with its fraction, and the path with the timer's even count, 0.9988 x - 0.776, instead of whole ticks (half a tick off at most); the shaft picture and the counter change once per refresh, as in the original.
- The shaft's pictures are not blended: a mix of two would make the walls' grain pulse. The palette's mix with white is done by the scene (236/256 of the colour + 3.5/63, the mean of the truncation), so the art files hold the colours of the raw palette.
- The filler covers the pixels at both ends of a row, so faces are a pixel wider than their corners span. The scene moves each edge half a pixel outwards along the row: it sets the width of the gaps between the splinters and of the wasp's legs and feelers. The wasp's widened faces are drawn first and its exact faces over them, so only the outline gets the rim and the shading stays smooth.
- Kept: the sort key, the black parts of the splinters, the squeezed splinter, the flight's jerks. Dropped: the single picture pixels at the right edges of black splinters.
- Pictures: `p13_font` has a redraw; `p13_gold` and `p13_shaft0` .. `7` have 4x upscales. `p13_picture` and the splinters' texture cut from it, `p13_glass`, have neither: the scene always shows their original pixels, filtered.

## Not found out

- What the zero offsets [0x2a6b8..c0] were for: probably a wobble of the wasp that was turned off.
