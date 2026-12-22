# Parts 04, 05 and 06: the credits, the girl, the shards

The remake's scenes are `remake/src/scenes/p04.cpp`, `p05.cpp`, `p06.cpp` and, for what 04 and 06 share, `p04_p06_levels.h`. Routines that are not explained here are the shared library's (notes-engine.md has what they do, the table in NOTES.md their addresses per part). `dt` is the timer interrupts since the last frame, r counts refreshes of 70.0863 Hz (PORT.md). `models/p04-p06/` has integer models of parts 04 and 06 that reproduce the capture.

# Part 04 (overlay file 04, entry 0x14c2c)

One environment-mapped object turns and wanders over the screen. The buffer it is drawn into is never cleared but blurred along the rows once per frame, and the screen shows the slow average of that buffer, so the picture is a soft, dark, slate-blue smear on teal. Six red names come and go on it with the music.

## Data (addresses in file 04)

| address | what |
|---|---|
| 0x82e8 | the object header: 394 vertices, 784 faces; vertices 0x82fc, output 0x8c38, faces 0x9888, normals 0xc988 |
| 0x14854 | the environment map's axes, (0, -500, 0) and (-500, 0, 0) |
| 0xdc00, 0xe600, 0x14050 | the tables of sines, 1 / z and squares |
| 0x349b0 | palette, 256 colours; 0..60 are the ramp from teal (18, 24, 23) over slate blue to black; the green colours from 61 on are not used |
| 0x34cb0 | the environment map, 256x195, levels 1..60: a cracked, veined stone ball |
| 0x15280 | 16 colours of the names, for DAC 0xf0..0xff |
| 0x12103 | seven pointers to the names' pictures, 320x50, index 0 is transparent: 0x152b0 "JACE *CODING", 0x19130 "BALANCE*CODING", 0x1cfb0 "DANNY *GRAPHS", 0x20e30 "LOWLIFE*GRAPHS", 0x24fb0 "ROGUE *MUSIC", 0x28e30 "JENKINS*MUSIC", 0x2ccb0 nothing |

Memory (0xab000 bytes, cleared): the average A at [0x8070], the drawn buffer D at +0x10000 [0x8078], the output O at +0x20000 [0x14c1f], the map twice from +0x30000 [0x12124], divTable at +0x50000 [0x120ac].

## Main 0x14c2c

```
palLoad 0x14b30 (palette 0x349b0; the map twice, 0x10000 apart); divTable; timerReset
post z [0xf6ba] = 0xf18c (-3700); DAC 0xf0.. = 16 colours of 0x15280; DAC 0x64 = black; border (attribute 0x31) = 0x3c, black
picture [0x1211f] = 6 (nothing)
do:
    dt = timerDelta
    picture: see below
    a += 0 * dt;  b += 2 * dt;  c += 4 * dt                         [0xf6a4], [0xf6a8], [0xf6ac], & 0x7fe
    p1 [0x14c23] += 0x16;  p2 [0x14c27] += 0x1c                     per frame, without dt, & 0x7fe
    cx [0xf6bc] = 160 + (sine[p1] >> 6);  cy [0xf6be] = 100 + (sine[p2] >> 6)          -64 .. 64 pixels
    rotate, envSetup, envMap, project, faces (near limit 5000 = 0x1388 instead of 640), sort, drawFaces1 0x14b0c, into D
    vsync
    feedback 0x14b6f
while no key (and the last picture's time is not over)
```

## The feedback 0x14b6f

```
D, in place, 0x3e7f dwords:   D[x] = (D[x - 2] + 2 * D[x] + D[x + 2]) >> 2       bytes; the four of a dword from the old values
A = (D + 3 * A) >> 2
O = A;   O[row 75 .. 124] = the picture [0x12103 + 4 * [0x1211f]] where it is not 0
O to the screen
```

D is one run of 64000 bytes: the first two pixels of a row read the last two of the row above, so the picture's right side seeps in at the left edge and the other way round. The last dword is not blurred.

The object covers about 86 % of the screen, and what it does not cover keeps the blurred trail of earlier frames, up to 89 frames old.

## The pictures

`musicReached 0x120ee` compares the order and the row each on its own (order >= and row >=), which makes no difference for these positions. Picture 6 goes to 4 at 0d:00, 5 at 0c:00, 3 at 0a:00, 2 at 08:00, 1 at 06:00, 0 at 04:00 (the latest is tested first, and at the four end positions below nothing happens). The pictures end:

| picture | from | to | records of the capture |
|---|---|---|---|
| 0 jace | 04:00 | 05:20 | 709 .. 943 |
| 1 balance | 06:00 | 07:20 | 1025 .. 1258 |
| 2 danny | 08:00 | 09:20 | 1341 .. 1574 |
| 3 lowlife | 0a:00 | 0b:20 | 1656 .. 1890 |
| 5 jenkins | 0c:00 | 0d:00, straight to rogue | 1972 .. 2129 |
| 4 rogue | 0d:00 | 0e:00, the part ends | 2130 .. 2286 |

A change shows on the first whole refresh that is 0.75 r or more after the music position: ceil(musicAt + 0.75) gives all twelve records. The positions are in hexadecimal.

## Times

The part's frame n (1, 2, ..) is record 689 + n, r = 689 + n; there are 1598, one per refresh. The screen is already the flat teal of level 0 from record 688 on. The timer count that frame n sees is 0 for n = 1 and floor((n - 1) * 0.9988 + 1.43) from then on.

## In the remake

The two buffers are stepped once per frame, in float levels: the object (anti-aliased) over the blurred D, a Gaussian along the row of variance 2 pixels² (the variance of the three spikes), then the average. The ends of the rows are joined as in the original. The palette comes last, as a smooth ramp. Between two frames the picture is a mix of both. The buffers are 640 wide, enough for that blur, and as high as the picture (at most 1920 rows), because nothing blurs the columns.

Both shifts round down, towards teal, and that is visible: without it the remake's picture is 5 % darker than the capture (a mean colour of 60.8 instead of 63.7 of 255 at record 1000). A fit against the model gives a loss of min(3/8, |D[x + 2] - D[x - 2]| / 2) for the blur and min(3/8, |D - A| / 2) for the average: nothing where the values are equal, 3/8 on average elsewhere (mean error left 0.15 levels, mean absolute error 0.48).

After a seek the last 160 frames are drawn again from empty buffers. Starting 100 frames back leaves a difference of 2 levels in 6 pixels, 80 frames back in 523.

# Part 05 (overlay file 05, entry 0x869c)

A painted girl with long red curls, a striped hat and a green coat with a daisy patch, on magenta, fades in from white.

| address | what |
|---|---|
| 0x8cd8 | palette, 256 colours |
| 0x8fd8 | the picture, 320x256, one byte per pixel |
| 0x82f0 | seven CRTC words {11:00, 06:20, 07:3e, 10:ff, 12:fe, 15:ff, 16:10}; the old values are saved at 0x82fe |

```
all colours = 63, 63, 63; border = 0
vsync;  0x81e0: unchained mode;  vsync;  0x82b9: 256 rows (below)
wait 12 vsyncs (0x816a);  blitPlanar 0x853d (0x8fd8);  vsync
waitMusic 0e:00                                     already reached: part 04 ends at it
white [0x8434 .. 0x8436] = 63, 63, 63
level [0x83de] = 0x100
do:
    palFade 0x8437: colour = (palette * (256 - level) >> 8) + (white * level >> 8);  vsync;  to the DAC
    level -= 4
while level >= 0
the palette itself to the DAC;  vsync twice
```

0x82b9 depends on the flag [0x8046] that main passes in bl, from its question "[M]onitor / [B]igscreen". Monitor (not 0, the capture's): the CRTC words give 546 lines of which 511 show the 256 rows doubled, at 57.635 Hz, so a frame is 546 / 449 = 1.21604 r. Bigscreen (0): the mode keeps 449 lines and 70.0863 Hz, only register 9 is changed (&= 0x60), and the other blit 0x8838 repeats rows (a counter in bh that grows by 0x90 carries) to stretch 256 rows to 400 lines. The remake shows the monitor's version.

Capture: white from record 2287 to 2301; record 2302 (r 2305.02) has level 252, record 2365 (r 2381.63) level 0. The picture stays on the screen when the part returns.

In the remake the level is continuous, 4 / 256 per frame of 1.21604 r, from 16.56 r after the part's start, and white is mixed over the picture. The picture is stretched to the whole 4:3 frame, as on a monitor.

# Part 06 (overlay file 06, entry 0x1079c)

Black bars wipe the girl away. Then 250 loose triangles, shards, drift about, and a feedback zooms what they leave behind towards the viewer. Teal on black. At the end they disappear one by one.

## Data (addresses in file 06)

| address | what |
|---|---|
| 0x9e80 | the object header; the program writes its counts and its output pointer as it goes |
| 0x9e94 | one triangle's 3 vertices: (0, 180, 0), (-20, -100, 0), (20, -60, 0) |
| 0xc5b6 | their normals, dwords, doubled: (35, -35, 247.5) and so on |
| 0xb616 | 250 faces: the output vertices 3i, 3i + 1, 3i + 2; output 0x9ea6 |
| 0x1023c | the environment map's axes |
| 0x839c, 0x8d9c, 0xfa38 | the tables of sines, 1 / z and squares |
| 0x10afc | palette: 0..63 are a ramp from black to pale teal |
| 0x110fc | the environment map, 256x195, levels 0..63: a ball with a bright spot |
| 0x10518 | the 16 bars' counters: 0, fifteen times -1; then 17 |
| 0x1059e, 0x105a2, 0x105a6 | the random numbers' state |

Memory (0x9f400 bytes): two mix buffers at +0 [0x807b] and +0x10000 [0x807f], the drawn buffer at +0x20000 [0x8077], the map twice from +0x30000 [0xdb0c], divTable at +0x50000 [0x9e3e], the shards' tables at +0x9b000 [0xc5da].

## Main 0x1079c

```
waitMusic 0f:1c, with part 05's picture and mode on the screen
write to all planes;  do { vsync; bars 0x1055c } while the last bar is not done ([0x10554] < 16)
mode 13h; clear;  palLoad 0x1075b;  divTable;  shards' tables 0x105ea;  count [0x8083] = 250
waitMusic 10:00;  timerReset
do:
    dt = timerDelta
    750 angles += speed * dt;  750 phases += speed * dt             & 0x7fe
    if order >= 12 and row >= 28:   count -= 3 * dt;  if count <= 0: skip the drawing; after the 9th such frame: end
    for i in 0 .. count - 1:
        a = b = 0;  c = angle[3i + 2]                                a and b are worked out from the tables, then set to 0
        cx = centre x[i];  cy = centre y[i]
        post x = sine[phase[3i]] * size[3i] >> 16;  post y the same with 3i + 1
        post z = 2 * (sine[phase[3i + 2]] * size[3i + 2] >> 16) + z0[i]
        rotate, envSetup, envMap, project                            the output pointer moves on by 3 vertices
    faces, sort, drawFaces1 0x104f4, into the drawn buffer
    vsync
    x phase [0x1069b] += 0x22;  y phase [0x1069f] += 0x2a             per frame, & 0x7fe
    offset [0x106a3] = 0xf14 + (sine[x phase] >> 8) + 320 * (sine[y phase] >> 9)
    feedback 0x106a7
while no key
```

The order and the row are compared each on its own, so at 13:00 the row is too small again: 67 shards stay until 13:28.

## The bars 0x1055c

Bar e starts at row 16 e of 256. In every vsync each running bar draws one row of zeros (80 bytes in all planes) below its last one, and in the vsync of its third row the next bar starts. So m vsyncs after the start bar e is clamp(m - 2e, 0, 16) rows high; m = 1 is record 2471 (r 2510.53). They run at part 05's 57.635 Hz.

## The random numbers 0x105aa and the tables 0x105ea

```
random():   (three dwords a, b, c)
    edx:eax = a * b (signed);  edx += c;  eax = (eax - edx) ^ b
    edx = rol(edx, 4) + a;  eax ^= edx;  a = edx;  b = eax
    eax = ror(eax, 19);  c = rol(edx - eax, 7);  return eax
```

| table | offset | entries | value of v = random() |
|---|---|---|---|
| angle | 0 | 750 | v & 0x7fe |
| angle speed | 0xbb8 | 750 | (v >> 25) * 2, signed: -128 .. 126 |
| centre | 0x1770 | 250 pairs | x = 160 + (v >> 24) * 3/2, y = 100 + (v' >> 25) * 3/2 |
| phase | 0x1b58 | 750 | v & 0x7fe |
| phase speed | 0x2710 | 750 | (v >> 26) * 2, signed: -64 .. 62 |
| size | 0x32c8 | 750 | (v >>> 20) + 0x200, unsigned |
| z0 | 0x3e80 | 250 | 0x1f4 - (v >>> 21) |

A table is filled completely before the next one, so the order of the draws matters.

## The feedback 0x106a7

`out = (new + 3 * old[source]) >> 2 & 0x3f`, to the other mix buffer and the screen; then the drawn buffer is cleared. The source runs at 7/8 of the output's speed in both directions (seven source pixels make eight, seven rows make eight), from `offset`. In continuous coordinates an output point p reads (7/8 px + 20 + 16 sin, 7/8 py + 12 + 8 sin): a zoom of 8/7 per frame about a centre that wanders.

## The wrong square

envMap looks a square up as `[squares + n]` with the doubled normal as the byte offset. The z of these normals is 495, an odd number, so it reads the high byte of one table word and the low byte of the next: 0x5a0b instead of the square. As all shards lie in the plane of the screen the mistake is the same for all: a constant 90.04 texels in both coordinates. It decides what the shards look like: they only use about texels 128 .. 147 of the map in both directions. The remake reads the same misaligned word from the file.

## Times

Frame n is record 2552 + n; frame 1 is at r 2602.26. The capture takes its picture while the program copies the frame, so in its records the rows above about 105 belong to frame n and the ones below to frame n - 1; the program's picture is whole. The first shards go in frame 414 (r 3015.26), 67 are left from frame 474 to 571, none from frame 594 (r 3195.26), and the part ends after frame 602 on a black screen.

## In the remake

The bars grow evenly over part 05's scene. For the shards the feedback is unrolled: the picture is the sum of the shards of the last 15 frames, frame n - k with the weight 1/4 (3/4)^k and k times enlarged, so the remake draws every layer as triangles, at its own time, moved through the zooms since then. That keeps the old layers as sharp as the new one, needs no state, and moves evenly between frames. Layers 0 .. 2 are drawn at the full size, 3 .. 8 at half of it and the others at a quarter, three per texture. Rounding down takes (1 - (3/4)^n) * 1.5 levels off the sum after n frames.

A shard is a few pixels wide, so the filler's habit of drawing both ends of a row matters: it makes a shard one pixel wider than its triangle, on the left. Without that pixel the picture is an eighth too dark; the remake moves the left edges out by one pixel of the original.

The program's timer counts whole interrupts, so its shards sometimes stand still for a frame or jump by two (the count is between 0.8 behind and 0.2 ahead of an even clock). The remake's clock is even.

# Checks

- `models/p04-p06/part04.py` against the capture, every 100th of its 1598 frames: 380 to 3,360 of the 64,000 pixels differ, by at most 0.03 levels on average over the picture and 11 in one pixel; the name shown is always right.
- `part06.py`, every 43rd of its 602 frames: 75 to 1,090 pixels differ, by at most 0.015 levels on average and 25 in one pixel.
- `check06.py` (the remake against the model's whole frames; the mean difference of 0..255 colour values, averaged down to 320x200): 3.7 in frame 1, 10 to 13 while all shards fly, 4.4 in frame 500; the frames before and after are worse (13.7 to 20 while all shards fly), and so are shifts by a pixel up, down or to the right; a pixel to the left is the same within 0.1 in frames 200, 300 and 440 and worse in the others. The mean brightness is 0.5 to 4 % below the model's until the shards leave (39.2 against 40.0 in frame 20), 9.4 against 10.3 in frame 500.
- `remake/tools/compare.py --score`: part 04 0.3 to 2.8 over its whole length; part 05 0 to 5.8; the bars 3.6 to 6.1; the shards 7 to 21 (torn records, and older copies that stay sharp).

# Pictures

Redraws: the six names (`p04_text_*`) and the girl (`p05_girl`). Upscales of levels: `p04_map` and `p06_map`. All are in `pictures.py`.
