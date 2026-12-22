# The parts' shared library and its 3D engine

Eleven of the twelve parts are linked with the same library, so the same routines are in each of them at other addresses. The table in NOTES.md gives each routine's address per part; here the names of that table are used, with part 03's addresses (`0x....` is a near pointer of part 03 unless another part is named). The tables were compared: the sine, perspective and squares tables are identical in all parts (`models/engine/tables.py`).

## Start, frame loop, time

- **Entry**: stores main's parameters (NOTES.md, "A part"): [0x8026] the image's linear address, [0x803e] = pointer to the music position (byte +0 order, byte +1 row), [0x8042] = pointer to the timer count (dword). `init` 0x8046: [0x806b] = the screen (linear 0xa0000 as a near pointer).
- **getmem** 0x8057: edx bytes; returns the near pointer in edx. A part gets one block and cuts it up: [0x8077] is the frame buffer it draws in (320 bytes per line), the rest are texture copies, tables and work buffers.
- **vsync** 0x81d5: waits until bit 3 of port 0x3da is 0, then until it is 1: the start of the next vertical retrace. A part calls it once per frame, so a frame takes a whole number of refreshes (70.086 Hz).
- **key** 0x8095: looks for a key (int 16h AH=01 through main's service); ends the part on Esc. Once per frame: the capture's frame clock.
- **timerReset** 0x8280: [0x825e] = 0 and the timer count [[0x8042]] = 0. **timerDelta** 0x8297: `dt = count - last; last = count`, dt in [0x825a]: the timer interrupts since the last call: 1 for a frame per refresh, and 0 once in about 830 refreshes, because the timer (70.002 Hz) is a little slower than the screen. Parts step their variables by `constant * dt`; a variable that is stepped without dt runs at the frame rate.
- **waitMusic** 0x82c7 (al = order, ah = row): waits in a loop until the music is at that position or later. **musicReached** (part 04 0x120ee and others): the same as a question, ZF = reached. Part 04's version compares order and row separately: `order >= al and row >= ah`; the 10-instruction versions of parts 08 and 10 to 14 compare properly: `order > al or (order == al and row >= ah)`.
- **palFade** 0x16a33: writes a mixed palette to memory: n = [0x169d8] colours, source [0x169cc], destination [0x169d4], level l = [0x169da], colour c = 3 bytes at [0x16a30..32]. l = 0: a copy; l >= 256: all c; else each byte = (s * (256 - l) >> 8) + (c * l >> 8). The part then writes the result to the DAC (6-bit values) after a vsync.
- **boxCopy** 0x830b, **boxReset** 0x82e6: copies only the union of this frame's and the previous frame's bounding box ([0x11944..0x1194a] this frame's y min, y max, x min, x max; grown by `triangle`) from the frame buffer to the screen, then restores that box in the frame buffer from the background picture [0x82e1], or fills it with the colour index [0x82e5] when there is none. The screen shows the same as a full redraw over the background.
- **setMode** (part 05 0x81e0) turns mode 13h into the unchained mode with one scan line per pixel row doubled off as the caller asks; **blitPlanar** (part 05 0x853d) copies a 320x256 picture from memory to the four planes (two versions, chosen by the monitor flag [0x8046]).

## Angles

An angle is a byte offset 0 .. 0x7fe (always even) in a table of 1024 words: angle in radians = offset * 2π / 2048. The table (0x8598) is round(4096 sin), the cosine is read 0x200 bytes further (0x8798). Three angles: a = [0x10df4], b = [0x10df8], c = [0x10dfc].

## rotate 0x10e10

The object: [0xa07c] vertices (word), [0xa07e] faces (word), [0xa080] vertices (3 signed words x, y, z each), [0xa084] output (8 bytes per vertex: x, y, z words, then the texture coordinates: byte u, byte v), [0xa088] faces, [0xa08c] normals.

With s, c the sines and cosines (Q12) of the angles a, b, c:

```
M = | cb*cc   sa*sb*cc - ca*sc   ca*sb*cc + sa*sc |        = Rz(c) * Ry(b) * Rx(a)
    | cb*sc   sa*sb*sc + ca*cc   ca*sb*sc - sa*cc |        (Q8 in the program: 256 = 1)
    | -sb     sa*cb              ca*cb            |
out = M * (v + pre) + post        pre = words [0x10e00..04], post = words [0x10e06..0a]
```

The program multiplies with Winograd's trick (it subtracts x*y and the row's m0*m1), which gives the same result, truncated to integers. The matrix has 8 fractional bits, so objects tremble by up to a unit; the remake evaluates it exactly.

## project 0x110e4

For each vertex, z = its z (towards the viewer is larger): `k = clamp(z + 0x4000, 0, 0x4280) >> 3`, r = word k of the table at 0x8f98.

```
r = 16501271 / (1147.37 - z)          (the table's closed form, max error 1.8 of up to 32523)
screen x = (x * r >> 16) + [0x10e0c]
screen y = (y * r >> 16) * 7/8 + [0x10e0e]
```

So the focal length is 251.79 pixels and the viewer is 1147.37 units in front of z = 0. The coordinates are integers; the pixel (x, y) is meant, so the remake puts the vertex at its centre (x + 0.5, y + 0.5) without the truncation. Variants (`project*` in parts 07, 08 and 11): see those parts' notes.

## envSetup 0x166f8, envMap 0x16900: environment mapping

Normals: 3 dwords per vertex at [0xa08c], each 2 * component (a byte offset in a table of words); all normals are 498 units long. Two axes (6 words at 0x166d4): U = (0, -500, 0), V = (-500, 0, 0), the same in every part. envSetup turns both by the inverse of the object's rotation (the angles' sines and cosines as rotate left them), so p = R^T U and q = R^T V. envMap reads a table of squares, sq(i) = i² / 21 (centre 0x15ed0, one word per i, -1023 .. 1008):

```
u = (sq(p.x - n.x) + sq(p.y - n.y) + sq(p.z - n.z)) >> 8         v the same with q
  = (|p|² + |n|² - 2 p·n) / 5376 = 92.63 - 92.63 cos(angle between the axis and the normal)
```

So with n' = the rotated unit normal, u = 92.63 (1 + n'.y) and v = 92.63 (1 + n'.x): both 0 .. 185.3, and the environment map's part that is used is 186 x 186 texels (u across, v down the 256-wide texture). u and v go to bytes 6 and 7 of the vertex output.

## faces 0x13bfc: culling and the sort key

A face is 4 dwords: near pointers to its three vertices in the output array [0xa084], then a work dword. From the last face to the first: drop it if its bounding box is outside the window (words [0x11158] x min, [0x1115a] x max, [0x1115c] y min, [0x1115e] y max: 0..319 and 0..199, or 0..133 in parts 07, 08 and 11); sort the vertices by y; drop it if its height is 0; compute the long edge's x at the middle vertex; drop it if the signed width there is <= 0 (back faces, and faces thinner than a pixel); drop it if `zavg = z0/2 + z1/4 + (z1/4 + z2)/4` (the program leaves z1/4 in the register to which it adds z2, 0x13ea6, so it is z0/2 + 5 z1/16 + z2/4 and not a mean) is outside -0x4000 .. 640 (other limits: part 04 5000, part 11 1000, part 13 -11000 .. 640, part 14 320). The key is zavg + 0x8000.

The visible side: a face is drawn when its three projected vertices, in the order of the face record, turn clockwise on the screen (y down); see `front` in `models/engine/engine.py`.

## sort 0x13eeb

A radix sort (two passes) of the visible faces by zavg, smallest (farthest) first. Faces are drawn in that order without a depth buffer: a painter's algorithm, whose order errors are part of the picture only where large faces cross. (With fewer than 2 faces it does nothing.)

## triangle 0x13fa8: the affine texture filler

- A face taller or wider than 300 is not drawn.
- Texture coordinates: the bytes u and v of the three vertices, read from the vertex output at the offset [0x1114e] (6). They are interpolated linearly on the screen (no perspective), in 8.8 fixed point, with slopes from a table that `divTable` 0xa042 builds: trunc(256 d / h) for d = -256 .. 255, h = 1 .. 300 (the change per row or per pixel in 8.8).
- Rows from y0 to y2 and pixels from the left to the right edge, both ends included; so a face covers its integer corners.
- The texel: `texture[int(v) * 256 + int(u)]`, 256 bytes per row. The byte is written as it is: a palette index. No shading. The program follows u and v (+ 0x20 in 8.8, an eighth of a texel) along the *right* edge ([0x156c4], [0x156c6]) and reads every row through one list of texel offsets, made once per face from the widest row (its middle vertex) and patched into the unrolled pixel loop: the pixel k places left of the right end reads `texture[(v << 8 | u) + (dv(k) << 8 | du(k))]`, with whole texels for both terms, so the texel is up to one off and a carry of u goes to v. The remake interpolates exactly.
- The texture's address [0x13fa4] is a table entry per face (drawFaces, below) or fixed.
- The mapping goes through a byte's wrap: the textures are copied twice, one copy 0x10000 after the other, so a v beyond the end reads the next copy.
- `models/engine/engine.py` does all of this in integers and gives part 03's frames of the capture except for a few dozen to about a thousand pixels (of 17,000 to 22,000 drawn).

**drawFaces** 0x1698c walks the sorted list. The object's materials: a table of {dword 16 * number of faces, dword pointer to the texture's pointer} (0x16db3): face i has the material whose range it is in. **drawFaces1** (part 04 0x14b0c and others) uses one texture for all.

## What the remake evaluates exactly

- Rotation, projection and the environment coordinates in floats; vertices at sub-pixel positions, edges anti-aliased.
- The texel read filtered. The colour of a texel is its palette entry; the remake builds true-colour textures from index and palette (and adds the 4x upscales' detail), except where the part processes the indices of its frame buffer (blurs, feedback): there the index is the quantity, and the palette is applied last.
- The painter's order stays: draw the faces in the order of zavg, computed in floats.
- The dropped thin faces and the 300-pixel limit do not matter, except that a face over the limit is missing in the original (rare; the parts' notes say when it is visible).
