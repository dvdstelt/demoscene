# Part 03: the logo

Overlay file 03, entry 0x16e54. Two environment-mapped objects, a metal emblem and a pink plate, fly in on black, turn and come to rest; the group's name fades in below them; everything fades to black. The remake's scene is `remake/src/scenes/p03.cpp`. The routines named here are the shared library's (notes-engine.md).

## Data (addresses in file 03)

| address | what |
|---|---|
| 0xa07c | the object header rotate reads: 0x1da vertices, 0x3d4 faces; vertices 0xa090, output 0xabac, faces 0xba7c, normals 0xf7bc |
| 0x16db3 | the materials: {0x3c00, 0x16dc3}, {0x140, 0x16dc7}: faces 0..959 use the metal map, 960..979 the plate's (the first number is 16 × the number of faces) |
| 0x16dcb, 0x16dcf | the countdown's start 2148 and its step 5 |
| 0x17254 | palette, 256 colours; 0x174f4 is its colour 0xe0 |
| 0x17554 | the title picture, 320x200: the resting objects (colours below 0xe0) and the name (0xe0..0xff) |
| 0x27254, 0x33854 | the environment maps of the metal and the plate, 256x195 (0x30c0 dwords); rendered, not hand-drawn |

## What it does

```
clear the screen; load the palette; copy each map twice, 0x10000 apart; divTable; centre y [0x10e0e] = 0x42; timerReset
do:
    dt = timerDelta
    t = max(0, t - 5 * dt)
    emblem (vertices 0 .. 0x1cd):   angles = (0x1e, 0x1000, 0xbb8) * t >> 11,  post = (-0x3ac, 0x254, 0x1b8) * t >> 11
    plate (0x1ce .. 0x1d9):         angles = (0x960, 0x190, 0x1f4) * t >> 11,  post = (0x8c0, 0x3d4, -0x500) * t >> 11
    rotate, project, envSetup, envMap for each; faces, sort, drawFaces for both together
    vsync; boxCopy (no background: black)
while t != 0 and no key
colours 0xe0..0xff = black; vsync twice; copy the title picture to the screen
waitMusic 02:38;  for level = 256, 249, .. 4: colours 0xe0.. = palette * (256 - level) / 256, vsync first;  then the whole palette
waitMusic 03:2a;  for level = 0, 7, .. 252: all colours = palette * (256 - level) / 256
clear the screen
```

In the capture the first picture is record 41 (t = 2148), record R shows t = 2148 - 5 (R - 41), and the objects rest from record 471 on. The angles are byte offsets into the sine table (2048 = a full turn).

## In the remake

- The objects are drawn with their exact, fractional t. The resting objects of the title picture are the same picture as the last 3D frame, cleaned by hand in places, so the remake keeps drawing the objects and takes only the name from the picture.
- The name (its place: x 48..271, y 128..191) is hand-drawn lettering with a soft shadow: it has a redraw (`p03_name`). The maps have 4x upscales.
