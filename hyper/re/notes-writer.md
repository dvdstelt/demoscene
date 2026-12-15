# Hyperventilation: the writer (writer scope)

The "writer" is the demo's overlay layer: a list of sprites (the photographs, the song-lyric cards, the credits, the title pictures), full-screen colour fades and flashes, and noise frames, drawn over whatever the current part has drawn, once per drawn frame. The script drives it with 13 commands (type-3 entries calling 0x4052c4), the music drives it with sync values (0x4007af → 0x4056d0). This file also describes the six small routines the script and the sync handling call (0x4011d0, 0x4011e4, 0x401210, 0x401248, 0x401254, 0x401260), which set parameters of the engine's end of frame.

**Verified.** A Python model of the per-frame draw 0x405a48 and everything it calls (`models/writer/writer_model.py`) was run inside the emulator on every call of 0x405a48 (`models/writer/run_hyper.py --check-writer`), starting from the snapshots, and compared with the program: the frame buffer after the call (the visible 320 x 200, low 24 bits of every pixel), every memory write the call makes (alpha bytes, sprite positions, task counters, the shake / noise / flash counters) and the `rand()` seed after the call. In 5,358 calls over nine ranges of the demo, from 0:00 to the end (listed in "Verification") every visible pixel, every memory write and the seed matched exactly.

## Where the code is

| address | what |
|---|---|
| 0x404fa0 | static initialiser (run by Watcom's start-up before main): constructs the two scratch bitmap headers 0x47b098 and 0x47b244, sets the sprite-renderer parameter block 0x47b26c (below), empties the task list |
| 0x405030 | the initialiser main calls second (NOTES.md): loads the 43 pictures and their layer masks, resolves the -1 / -2 positions, makes the alpha bytes |
| 0x405258 | frees the 43 pictures (no caller found) |
| 0x405290 | jump table of the 13 script commands (entries 0x4052e2 .. 0x405691) |
| 0x4052c4 | the script command `writer(cmd, a, b)` |
| 0x4056c0 / 0x4056d0 | jump table and routine `writer_param(cmd, a, b, c)` for commands 9 .. 12, called by the sync handling (0x40080e, 0x400bbc) |
| 0x405760, 0x4057cc, 0x4058c4, 0x4058dc, 0x405954, 0x405988 | stand-alone copies of commands 3, 1, 13, 4 / 5, 6 / 7, 2 (no callers) |
| 0x405a48 | the per-frame draw; every part's frame routine calls it after drawing and before the engine's end of frame (17 call sites: 0x401849, 0x4020a6, 0x4024e4, 0x402dbc, 0x403d6b, 0x404007, 0x404305, 0x404611, 0x404f89, 0x406568, 0x406a5a, 0x407622, 0x407c40, 0x407fa4, 0x408520, 0x408b40, 0x4092e9) |
| 0x405bf8 | draws one sprite of type 1 or 2 (shakes, jitter, flicker, motion, glitch blur), through the engine's sprite renderer |
| 0x405f18 | draws a full-screen picture with a layer mask (type 0x10000; no sprite uses it) |
| 0x405f64 | draws a full-screen picture (type 0x10001) with its alpha byte |
| 0x405fa8 / 0x406070 | fade in / fade out of a full-screen picture |
| 0x406140 .. 0x406270 | the task class (constructors, destructors, vtables 0x453014 base / 0x453024 derived) and the list destructor 0x406210 |
| 0x4011d0 .. 0x401271 | the small routines (last section) |

Shared code it calls (described by what goes in and out; the core and raster scopes own them): the PNG loader 0x416114 (`new beBITMAP(name)`), the bitmap converter 0x41704c, the engine's vtable 0x4531f4 (+0x10 the frame buffer, +0x64 the sprite renderer 0x40cb68 → 0x425738 and its fillers 0x436a39, 0x436d6c, 0x436ecc, 0x436ff8), the full-screen blits 0x418db5 (fill), 0x418e0b (masked average), 0x418e4c (alpha blend), 0x418ebf (blend with a colour), the bitmap blur 0x4191c4 (→ 0x42cac0), `rand` 0x40b182, `new` 0x40c049, `delete` 0x40ebec, the error routines 0x409ae0 (a picture that did not load) and 0x409bb4 (fatal error with a message).

**Floating point.** While the demo runs, the FPU control word is 0x1c7f (read from the snapshots; main sets it at 0x400118): precision 24 bits, rounding toward zero. Every arithmetic result is a float32 chopped toward zero and every `fistp` truncates. The model reproduces the integer results only with that (`f32c()` in the model).

**Where it draws.** Into the engine's current back buffer (vtable +0x10: `[e + 0x3c + 4 * [e + 0x50]]`, the same pointer as the renderer's [0x56ae00]): 320 x 240 pixels of 32 bits, 1280 bytes per line, pixel = 0x00RRGGBB (bytes B, G, R, X). The picture is lines 0 .. 199 of the buffer (the end of frame copies 64,000 pixels to the screen page at line 20, LFB + 0x6400); the sprite renderer clips to x in [-0.5, 319.5], y in [-0.5, 199.5] ([0x498978..0x498984]). The full-screen blends and fills work on [0x4989a8] x [0x4989ac] = 320 x 240 = 76,800 pixels, so they also touch the 40 invisible lines 200 .. 239 (and read the pictures 12,800 pixels past their end there); the noise blend works on 64,000 pixels. The top byte of a pixel is not used for anything visible (the checks below ignore it).

## The sprite table 0x454dec

43 entries of 36 bytes from 0x454dec (the BRIEF's 0x454dfc is field +0x10 of entry 0) in the data object; entry 43 is other data. The table is the remake's source for every parameter below; read it at run time. Fields:

| offset | type | meaning |
|---|---|---|
| +0x00 | char * | file name in Hyper.dat (or on disk) |
| +0x04 | char * | layer-mask file name, or 0 (0 for all 43) |
| +0x08 | float | x of the sprite's centre in the 320 x 200 picture; -1 = `w / 2` (left edge at 0), -2 = `320 - w / 2` (right edge at 320); `w / 2` is an integer division, toward zero; the program overwrites this field at load time, and every frame for a moving sprite |
| +0x0c | float | y of the centre; -1 = `h / 2`, -2 = `200 - h / 2` |
| +0x10 | int | type: 0x10001 full-screen picture (alpha blended, no position), 0x10000 full-screen picture with layer mask (unused), 1 sprite drawn opaque with colour key 0 (a true-colour picture), 2 sprite drawn additively or subtractively with alpha (a palette picture); the value is also passed to the sprite renderer as its "flags" |
| +0x14 | float | alpha |
| +0x18 | int | blend mode of a type-2 sprite: 0 add the palette colour, 4 add the index as a grey level, 12 subtract the index as a grey level (bit 2 = use the index, bit 3 = subtract) |
| +0x1c | byte (+3 bytes 0) | 1 = free the picture when the sprite is removed; 0 for the noise frames, which stay loaded |
| +0x20 | int | jitter n: if not 0, the sprite moves by a random `[-n/2, n/2 - 1]` pixels in x and y every frame, its alpha flickers, and the glitch blur applies to it (4 for the lyric cards and titles, 0 otherwise) |

The 43 entries (x, y after load; "alpha byte" = `trunc(alpha * 255.5)` as the loader computes it; size and format from the PNG):

| # | file | kind | size, format | type | centre x, y | alpha (byte) | mode | jitter | free |
|---|---|---|---|---|---|---|---|---|---|
| 0 | lasit.png | photograph (ABBA, close-up of the four) | 320x200 RGB | 0x10001 | - | 0.45 (114) | - | 0 | 1 |
| 1 | abba.png | photograph (ABBA on stage) | 320x200 RGB | 0x10001 | - | 0.45 (114) | - | 0 | 1 |
| 2 | folio.png | photograph (ABBA in foil, orange background) | 320x200 RGB | 0x10001 | - | 0.45 (114) | - | 0 | 1 |
| 3 .. 6 | lavalla1 .. 4.png | photographs (ABBA on stage; 1 and 3 have large black areas) | 320x200 RGB | 0x10001 | - | 0.45 (114) | - | 0 | 1 |
| 7 .. 13 | roskaa1 .. 7.png | noise frames (scanned video noise: streaks on dark or white; 7 is green) | 320x200 palette (197 .. 256 colours), converted to 32 bits at load | 0x10001 | - | 0.4 (102, unused) | - | 0 | 0 |
| 14 | beauty.png | lyric card | 220x57 palette | 2 | 210, 28 | 0.95 | 4 | 4 | 1 |
| 15 | love.png | lyric card | 212x96 palette | 2 | 106, 48 | 0.95 | 4 | 4 | 1 |
| 16 | skenenp2.png | photograph (two figures at the edges, black middle) | 320x200 RGB | 1 | 160, 100 | 1.0 | 0 | 0 | 1 |
| 17 | abba41-2.png | photograph (ABBA, the four in white before a floral background) | 320x200 RGB | 0x10001 | - | 0.55 (140) | - | 0 | 1 |
| 18 | abba45.png | photograph (ABBA in white on black) | 320x200 RGB | 0x10001 | - | 0.55 (140) | - | 0 | 1 |
| 19 | whathap.png | lyric card | 320x90 palette | 2 | 160, 155 | 0.95 | 12 | 4 | 1 |
| 20 | iwish.png | lyric card | 320x72 palette | 2 | 160, 164 | 0.95 | 12 | 4 | 1 |
| 21 | itused.png | lyric card | 320x77 palette | 2 | 160, 38 | 0.95 | 4 | 4 | 1 |
| 22 | when.png | lyric card | 320x108 palette | 2 | 160, 54 | 0.95 | 4 | 4 | 1 |
| 23 | sos.png | lyric card | 320x200 palette | 2 | 160, 100 | 0.95 | 4 | 4 | 1 |
| 24 | thelove.png | lyric card | 320x130 palette | 2 | 160, 65 | 0.95 | 4 | 4 | 1 |
| 25 | sos2.png | lyric card | 320x200 palette | 2 | 160, 100 | 0.95 | 4 | 4 | 1 |
| 26 | gone.png | lyric card | 320x99 palette | 2 | 160, 49 | 1.0 | 12 | 4 | 1 |
| 27 | gone2.png | lyric card | 320x122 palette | 2 | 160, 61 | 1.0 | 12 | 4 | 1 |
| 28 | code.png | credit card shown with the code credits (two cyan label strips) | 320x135 palette | 2 | 160, 67 | 0.95 | 0 | 0 | 1 |
| 29 | mrsex.png | credit name "Mr.Sex" (white letters) | 134x24 palette | 2 | 160, 80 | 0.95 | 4 | 0 | 1 |
| 30 | gurdan.png | credit name "Gurdan" | 134x27 palette | 2 | 160, 120 | 0.95 | 4 | 0 | 1 |
| 31 | gfx.png | credit card shown with the graphics credits (two orange label strips) | 259x82 palette | 2 | 129, 41 | 0.95 | 0 | 0 | 1 |
| 32 | mistral.png | credit name "Mistral" | 157x27 palette | 2 | 160, 70 | 0.95 | 4 | 0 | 1 |
| 33 | mike.png | credit name "Mike" | 88x25 palette | 2 | 160, 100 | 0.95 | 4 | 0 | 1 |
| 34 | jate.png | credit name "Jate" | 85x24 palette | 2 | 160, 130 | 0.95 | 4 | 0 | 1 |
| 35 | musa.png | credit card shown with the music credits (yellow label strips on a diagonal) | 231x157 palette | 2 | 205, 78 | 0.95 | 0 | 0 | 1 |
| 36 | yolque.png | credit name "Yolque" | 134x26 palette | 2 | 120, 70 | 0.95 | 4 | 0 | 1 |
| 37 | and.png | the sign between the two music names | 21x24 palette | 2 | 120, 100 | 0.95 | 4 | 0 | 1 |
| 38 | lebeau.png | credit name "Lebeau" | 132x25 palette | 2 | 120, 130 | 0.95 | 4 | 0 | 1 |
| 39 | purple.png | drawn (a painted face over a burning landscape) | 320x200 RGB | 0x10001 | - | 1.0 (255) | - | 0 | 1 |
| 40 | hyperven.png | title "Hyperventilation" (white label strip on a noisy dark band, no index-0 pixels) | 320x79 palette | 2 | 160, 90 | 0.9 | 4 | 4 | 1 |
| 41 | bytelogo.png | title "Byterapers" (white label strips) | 320x86 palette | 2 | 160, 100 | 0.9 | 4 | 4 | 1 |
| 42 | youjust.png | lyric card, true colour (dark labels on white) | 320x200 RGB | 0x10001 | - | 1.0 (255) | - | 0 | 1 |

The palette pictures (types 2) all have index 0 = black = transparent, and grey-ramp palettes in which the colour of index i is about (i, i, i) (the lyric cards, names and titles: (i+1, i, i) or (i, i, i)) or a ramp from black to one colour (code.png to cyan, gfx.png to orange, musa.png to yellow). So the index is the picture's brightness, and modes 4 and 12 draw it as a grey level. The lyric cards are white cut-out letter strips on black with faint streaks (the text is not transcribed here); sos.png and sos2.png fill 320 x 200 with mostly black; hyperven.png has no transparent pixel, so its whole 320 x 79 band is added.

For the remake (AGENTS.md "Redrawn pictures"): the photographs (0 .. 6, 16 .. 18) are photographs; purple.png is a hand-painted picture (my reading of the image: painted, not photographed); the lyric cards, credits and titles are drawn pictures (letters cut out and scanned); the noise frames are scanned noise, which the remake should keep as grain (one cell per original pixel, see "Shortcuts"). All of them are read as pictures (colour or brightness), none through a palette lookup that an effect animates; the type-2 pictures are used through their indices as brightness, so a redraw must be a grey-level (brightness) image, or the remake keeps a colour redraw and takes its luminance for modes 4 / 12.

## Loading (0x405030 and 0x404fa0)

```
static init 0x404fa0:                      // before main
    beBITMAP tmp_blur at 0x47b098, tmp2 at 0x47b244 (empty headers)
    spr.u0 = spr.v0 = 0.0; spr.u1 = spr.v1 = 1.0; spr.scale = 1.0; spr.angle = 0;
    spr.alpha = 1.0; spr.flags = 2; spr.bitmap = 0; spr.mode = 0          // the parameter block 0x47b26c
    head [0x47b35c] = tail [0x47b360] = 0

writer_init 0x405030:                      // main's initialiser 2
for (i = 0; i < 43; i++) {
    e = &table[i];
    pic = new beBITMAP(e->file)            // 0x416114: PNG → format 2 (8-bit indices + 256 x BGRX palette) or 8 (32-bit 0x00RRGGBB)
    if (!pic) error()                      // 0x409ae0
    if (pic->format != 2) convert(pic, pic->w, pic->h, 8)        // 0x41704c: true colour → 32 bits
    bitmaps[i] (0x47b0c0) = pic
    if (e->mask) {
        mask = new beBITMAP(e->mask)
        if (mask->format != 2) fatal("layermask must be indexed map of 256-colors")
        masks[i] (0x47b16c) = mask
        if (pic->format != 8) convert(pic, w, h, 8)
    } else masks[i] = 0
    if (e->type == 0x10001) convert(pic, w, h, 8)                // the noise frames: palette → 32 bits
    hw = pic->w / 2; hh = pic->h / 2                              // ints, C division
    if (e->x == -1.0) e->x = hw; else if (e->x == -2.0) e->x = 320 - hw
    if (e->y == -1.0) e->y = hh; else if (e->y == -2.0) e->y = 200 - hh
    alpha_byte[i] (0x47b218) = trunc(e->alpha * 255.5)            // 114, 102, 140, 229, 242, 255
}
```

So the full-screen pictures (type 0x10001) end up as 320 x 200 32-bit pixels, identical to the PNG's colours (checked); the type-2 pictures stay 8-bit indices with their palette; skenenp2.png (type 1) is 32-bit, with 33,358 pure black pixels that are transparent when drawn. A layer mask ("an indexed map of 256 colours") would select per pixel: index ≠ 0 shows the picture, 0 shows the 50/50 average of picture and frame (0x418e0b: `((pic & 0xfefefe) + (frame & 0xfefefe)) >> 1`); no entry has one.

## The task list and the commands (0x4052c4)

Each sprite on screen is a task, an object of 0x24 bytes: `+0 next (towards the tail), +4 prev (towards the head), +8 vtable (0x453024), +0xc sprite index, +0x10 int count, +0x14 float duration, +0x18 float vx, +0x1c float vy, +0x20 draw routine`. The list has head [0x47b35c] and tail [0x47b360]; [0x47b2b0 + 4 i] points at sprite i's task (it is not cleared when the task is removed). New tasks go to the head. The per-frame draw walks from the tail to the head, so **the sprite added (or brought to the front) last is drawn last, on top**.

`writer(cmd = arg1, a = arg2, b = arg3)` (type-3 script entries; out-of-range commands and sprite numbers are fatal errors "illegal writer command in script." / "illegal sprite number in script."):

| cmd | name | effect |
|---|---|---|
| 1 | add a | new task for sprite a at the head: count 0, vx = vy = 0, draw routine by type: < 0x10000 → 0x405bf8, 0x10000 → 0x405f18, 0x10001 → 0x405f64, larger → 0x405bf8 |
| 2 | remove a | unlink the first task of sprite a from the list and delete it (if there is none, nothing); then, if the table's free byte is 1, delete the picture and set bitmaps[a] = 0 |
| 3 | front a | move sprite a's task to the head (drawn last) |
| 4 | fade in a over b | task.count = 0, task.duration = (float) b, alpha_byte[a] = 0, draw routine = 0x405fa8; fatal error "command for nonexisting task encountered in script" if sprite a has no task |
| 5 | fade out a over b | the same with draw routine 0x406070 |
| 6 | flash to colour a over b | flash colour [0x47b064] = a, duration [0x454de4] = b, count [0x47b060] = 0, mode [0x47b068] = 6 |
| 7 | flash from colour a over b | the same with mode 7 |
| 8 | flash off | mode [0x47b068] = 0 |
| 9 | noise for a at level b | noise remaining [0x47b06c] = a, level [0x454de8] = (b + 1) * 0.125 |
| 10 | glitch | glitch remaining [0x47b074] = b and modulus [0x47b07c] = b (a is not used) |
| 11 | shake x | shake-x remaining [0x47b080] = a, amplitude [0x47b088] = b |
| 12 | shake y | shake-y remaining [0x47b08c] = a, amplitude [0x47b094] = b |
| 13 | velocity a | task of sprite a: vx = (float) b, in pixels per 70 refreshes |

The script uses only 1 .. 8 and 13 (the flashes are commands 6 .. 8; 0x4056d0 is not a flash routine); commands 9 .. 12 come from the music through `writer_param(cmd, a, b, c)` 0x4056d0, which sets three values: 9: noise remaining [0x47b06c] = a, total [0x47b070] = b (not read), level [0x454de8] = (c + 1) * 0.125; 10: glitch remaining [0x47b074] = a, total [0x47b078] = b, modulus [0x47b07c] = c; 11: shake-x remaining [0x47b080] = a, total [0x47b084] = b, amplitude [0x47b088] = c; 12: shake-y [0x47b08c] = a, [0x47b090] = b, [0x47b094] = c. Initial values: all 0 except flash duration [0x454de4] = 1 and noise level [0x454de8] = 1.0 (data).

## The per-frame draw (0x405a48)

```
void writer_frame()                           // after the part has drawn, before the engine's end of frame
{
    dt = [0x498948];                          // refreshes since the previous frame
    for (t = tail; t; t = t->prev) {
        t->count += dt;
        if (t->draw) t->draw(t->sprite, t);
    }
    flash_count += dt;  shx_rem -= dt;  shy_rem -= dt;  glitch_rem -= dt;  noise_rem -= dt;
    f = flash_count > flash_dur ? 1.0 : (float)flash_count / flash_dur;
    A = trunc(f * 255.5);                     // 0 .. 255
    n = 320 * 240;
    if (flash_mode == 6) {                    // towards the colour
        a = 255 - A;
        if (a == 0) fill(fb, colour, n);                      // 0x418db5
        else if (0 < a && a < 255) blend_colour(fb, a, colour, n);
    } else if (flash_mode == 7) {             // from the colour
        if (A == 0) fill(fb, colour, n);
        else if (A < 255) blend_colour(fb, A, colour, n);
    }
    if (noise_rem > 0) {
        r = rand() % 7;                       // one call per frame
        A = trunc(noise_level * 255.5);       // level (k+1)/8 → 31, 63, 95, 127, 159, 191, 223, 255
        blend(fb, bitmaps[7 + r], A, 64000);  // roskaa1 .. 7 over lines 0 .. 199
    }
}
// blend (0x418e4c), per channel c of R, G, B:    fb.c = (A * src.c >> 8) + ((255 - A) * fb.c >> 8)
// blend_colour (0x418ebf):                         fb.c = (a * fb.c >> 8) + ((255 - a) * colour.c >> 8)
// fill (0x418db5): every pixel = colour (the 32-bit value, e.g. 0x00ff0000)
```

The 256 x 256 table these blends use (0x4a9218, built at start-up 0x40ea54) is `T[a][v] = a * v >> 8` (checked for all 65,536 entries), so a sum of two weights a + (255 - a) = 255 never overflows and a blend with a = 255 darkens by one level (`255 v >> 8`).

So: the flash of mode 7 starts with the solid colour and fades linearly to the picture over `duration` refreshes: `out = lerp(colour, frame, f)` with f = count / duration (8-bit steps of A); after that it draws nothing (until stopped). Mode 6 fades from the picture to the colour, `out = lerp(frame, colour, f)`, and from then on fills the frame with the colour every frame until another flash command replaces it. The noise is a constant-level blend `out = lerp(frame, noise[r], (k + 1) / 8)` with a new random noise frame each drawn frame.

### Full-screen pictures (type 0x10001: 0x405f64, 0x405fa8, 0x406070)

```
draw_full(i):          blend(fb, bitmaps[i]->data, alpha_byte[i], 320 * 240)          // 0x405f64

fade_in(i, t):         // 0x405fa8
    A = t->count > t->duration ? trunc(alpha * 255.5) : trunc(alpha * 255.5 * t->count / t->duration);
    alpha_byte[i] = A;
    if (A == 0) nothing; else if (A < 255) draw_full(i); else copy 320 * 240 pixels of the picture into fb;

fade_out(i, t):        // 0x406070
    s = t->count > t->duration ? 255.0 : t->count * 255.5 / t->duration;
    A = trunc(alpha * (255.5 - s));
    alpha_byte[i] = A;
    if (A <= 0) nothing; else if (A < 255) draw_full(i); else copy;
```

(alpha is the table's float; the products are float32 chopped, in this order.) A picture stays at its full alpha after its fade in (the fade routine keeps running with count > duration). For the remake: `out = lerp(frame, picture, a)` with `a = alpha * min(1, count / duration)` (fade in) or `alpha * max(0, 1 - count / duration)` (fade out), evaluated continuously instead of in 8-bit steps of A. At A = 255 (purple.png at full) the picture replaces the frame; youjust.png, added without a fade, is blended with A = 255 (`255 v >> 8`, one level darker than the picture: the remake can ignore that).

### Sprites (types 1 and 2: 0x405bf8)

```
void draw_sprite(int i, task *t)               // 0x405bf8
{
    e = &table[i];  v = 0;  dx = 0;  dy = 0;
    if (shx_rem > 0 && shx_tot > 0) {          // shake x (sync 48 .. 63)
        r = rand() % (2 * shx_amp) - shx_amp;  // -amp .. amp - 1
        dx = r * (shx_rem / shx_tot);
        v = shx_rem * 0.25 / shx_tot;
    }
    if (shy_rem > 0 && shy_tot > 0) {          // shake y (sync 64 .. 79)
        r = rand() % (2 * shy_amp) - shy_amp;
        dy = r * (shy_rem / shy_tot);
        v += shy_rem * 0.25 / shy_tot;
    }
    // (rem > 0 with tot <= 0 would leave dx / dy uninitialised; it never happens)
    alpha = e->alpha * (1 - v);
    if (e->jitter) {                           // n = 4
        n = e->jitter;
        dx += rand() % n - n * 0.5;            // -2 .. 1
        dy += rand() % n - n * 0.5;
        alpha *= (rand() % 256) / 256.0 * 0.2 + 0.9;   // 0.9 .. 1.0992
    }
    e->x += t->vx * [0x498944];                // [0x498944] = dt / 70 (float), so vx is pixels per 70 refreshes
    e->y += t->vy * [0x498944];                // (vy is never set)
    pic = bitmaps[i];
    if (glitch_rem > 0 && e->jitter) {         // glitch blur (sync 32 .. 47)
        r = rand() % glitch_mod;
        k = trunc(r * glitch_rem / (glitch_tot + 1));
        pic = horizontal box blur of pic's index rows with radius min(k, pic->w / 2 - 1)   // 0x4191c4 into the scratch [0x4981c8]
    }
    sprite(pic, centre = (e->x + dx, e->y + dy), size = (pic->w, pic->h), scale 1, alpha, flags = e->type, mode = e->mode);
}
```

`rand()` calls per sprite per frame: 1 per active shake, 3 for a jitter sprite, 1 more for the glitch; then 1 per frame for the noise. All floats are chopped float32 in the order written (`rand() % n - n * 0.5` is `r + (-n * 0.5)`).

**The sprite renderer** (engine vtable +0x64 = 0x40cb68 with the parameter block 0x47b26c: `+0 bitmap, +8 x, +0xc y, +0x18 scale, +0x1c angle, +0x20 w, +0x24 h, +0x28 alpha, +0x2c flags, +0x30 mode, +0x34 u0, +0x38 v0, +0x3c u1, +0x40 v1`; flags ≠ 0 goes to 0x425738, an axis-aligned scaled blit; the rotated path for flags 0 is not used by the writer):

```
x0 = x - w * scale * 0.5;  x1 = x + w * scale * 0.5;   (y0, y1 the same with h)
tu = (bitmap->w - 0.5) * 65536;  tv = (bitmap->h - 0.5) * 65536;          // texture extent, 16.16
u0 = tu * 0, u1 = tu * 1, v0 = tv * 0, v1 = tv * 1
reject if x0 >= 319.5 || x1 <= -0.5 || y0 >= 199.5 || y1 <= -0.5
clip x0 < -0.5: u0 += (-0.5 - x0) / (x1 - x0) * (u1 - u0); x0 = -0.5     (x1 > 319.5, y0, y1 the same way)
reject if x1 - x0 < 1e-6 || y1 - y0 < 1e-6
U = trunc(u0); V = trunc(v0); du = (u1 - u0) / (x1 - x0); dv = (v1 - v0) / (y1 - y0); DU = trunc(du); DV = trunc(dv)
X0 = trunc(x0 * 65536) ... Y1;   xs = (X0 + 0xffff) >> 16;  ys = (Y0 + 0xffff) >> 16      // first pixel column / row
U += trunc(((xs << 16) - X0) / 65536.0 * du);  V += trunc(((ys << 16) - Y0) / 65536.0 * dv)  // sub-pixel prestep
width = ((X1 + 0xffff) >> 16) - xs;  rows = ((Y1 + 0xffff) >> 16) - ys
for (r = 0; r < rows; r++) for (c = 0; c < width; c++) {
    texel = bitmap[(V + r * DV) >> 16][(U + c * DU) >> 16];           // nearest neighbour, 16.16 steps
    pixel = &fb[ys + r][xs + c];
    ... by flags / format / mode, below
}
```

The per-pixel operation (A = trunc(alpha * 64), no clamp; M[A][v] = the byte at 0x498a18 + 256 A + v):

| case | filler | pixel |
|---|---|---|
| type 1, 32-bit picture (skenenp2) | 0x436a39 | texel ≠ 0 (all 32 bits): pixel = texel; 0 (black) is transparent |
| type 2, palette picture, mode 4 | 0x436ecc | index ≠ 0: each of R, G, B += M[A][index], saturating at 255 |
| type 2, mode 12 | 0x436ff8 | index ≠ 0: each of R, G, B -= M[A][index], saturating at 0 |
| type 2, mode 0 | 0x436d6c | index ≠ 0: R += M[A][pal[index].R], G += M[A][pal.G], B += M[A][pal.B], each saturating at 255 |

The table 0x498a18 holds `M[A][v] = A * v >> 6` for A = 0 .. 63 (checked against the snapshot), so an alpha of 1.0 would add the full index. But A is not clamped to 63, and the rows from 64 on belong to the next table (0x49ca18, `(k v) >> 5` for k = A - 64): **A = 64 adds nothing, 65 adds v / 32, 66 adds v / 16, ... 70 adds 6 v / 32**: a card whose alpha reaches 1.0 nearly vanishes for that frame. A = trunc(64 · alpha · F · (1 - v)) with the flicker F = 0.9 .. 1.0992 and the shake factor 1 - v (v = 0 .. 0.5):

| alpha | A over the 256 flicker values without a shake | frames with A ≥ 64 without a shake |
|---|---|---|
| 0.95 (most lyric cards) | 54 .. 63 normal; 64 (21 values): invisible; 65 (21): v / 32; 66 (18): v / 16 | 60 of 256 = 23 % |
| 1.0 (gone.png, gone2.png) | 57 .. 63 normal; 64 .. 70 (129 values): 0 .. 6 v / 32 | 129 of 256 = 50 % |
| 0.9 (hyperven.png, bytelogo.png) | 51 .. 63 | never |
| 0.95 without jitter (credits) | 60 (0.95 · 64 = 60.8) | never |

The shakes lower the alpha by up to 25 % each (`1 - 0.25 rem / tot`, highest right after the sync), and under the lyric cards (orders 33 .. 42) the music sets a shake x or y about every second row (each lasts 50 refreshes), so v stays above the 0.04 (0.09 for gone / gone2) that A ≥ 64 needs: in the checked frames from 33:00 on (1,733 card draws) the effective alpha `alpha · F · (1 - v)` was 0.44 .. 0.91, median 0.53, and no card dropped out. beauty.png and love.png (orders 5 .. 8, fewer shakes) are drawn at 0.44 .. 1.04 (median 0.75) and drop out: 32 of their 726 draws reached A ≥ 64 (14 with A = 64, invisible; 11 with 65, 7 with 66), for example capture frames 1500, 1504 and 1507, where beauty.png is missing from the picture. All of it follows from the replayed `rand()` and the sync times; the remake should draw `(A - 64) / 32` of the brightness when the continuous `64 · alpha · F · (1 - v)` is 64 or more, so that the drop-outs stay where the original has them.

The jitter moves the card by whole original pixels, -2 .. +1 in x and y, every frame.

**Sampling.** The texel step is `(w - 0.5) / w` per pixel, not 1, and pixel column c samples at its left edge: for an integer x0 texel 0 covers columns x0 and x0 + 1 and texel k column x0 + k + 1 (the last texel column is dropped); the same in y. The original's picture is therefore the texture stretched over `[x0 + 0.5, x0 + w + 1) x [y0 + 0.5, y0 + h + 1)` in pixel-centre terms: half a pixel to the right and down of the nominal rectangle, 0.5 pixel larger. The remake should draw the picture over that rectangle with filtered sampling (in original pixels, then scaled), or over the nominal rectangle if half a pixel does not matter.

**Glitch blur** (0x4191c4 → 0x42cac0, per row of the index picture, radius r = min(k, w / 2 - 1); r ≤ 0 copies the picture): out[j] = trunc(S / n) where S is the sum of the indices in the window [j - r, j + r] clipped to the row and n is the number of pixels in the clipped window (1 / n from the float table 0x4b9218, 1 / (2r + 1) in the middle); the results go to the scratch buffer [0x4981c8], and a temporary header at 0x47b098 (the picture's size, format and palette with the blurred data) is drawn instead of the picture. It blurs the brightness horizontally by a random radius each frame that shrinks linearly as the glitch runs out.

### Sync values (0x4007af, table 0x400010)

The music's sync command (XM effect W, 784 of them in Hypermmx.xm; the music callback 0x400d2c keeps only the last value per main-loop iteration, so of two W in one row the higher channel's wins) reaches the writer through the sync handling. With `late` = refreshes since the sync arrived ([0x45dba0] - [0x45dbc0]):

| value s | effect | parameters |
|---|---|---|
| 0 .. 15 | noise (writer 9) | k = s & 7: level (k + 1) / 8; remaining = d - late with d = 45 if s & 8 else 20 |
| 16 .. 31 | blur and zoom (0x401210) | n = (2 s - 30) * 4 for s < 26 (8, 16 .. 80), else ((s - 26) * 25 + 20) * 4 (80, 180, 280, 380, 480, 580); 0x401210(n - late) if n - late > 0 (and once more engine +0x8c(n - late) if zoom is on: the same value) |
| 32 .. 47 | glitch (writer 10) | s < 42: remaining = 15 - late, total 15, modulus s - 31 (1 .. 10; 1 always gives radius 0); s ≥ 42: remaining = 70 - late, total 70, modulus (s - 42) * 25 + 20 (20 .. 145) |
| 48 .. 63 | shake x (writer 11) | remaining = 50 - late, total 50, amplitude s - 47 (1 .. 16 pixels) |
| 64 .. 79 | shake y (writer 12) | remaining = 50 - late, total 50, amplitude s - 63 |
| 80 .. | nothing here | (before this table, the routine in [0x45dbbc], if a part has set one, is called with every value) |

The glitch and shakes act only on the type-1/2 sprites (the shake also on skenenp2.png; the glitch only on jitter sprites), the noise on the whole frame in every part. Where the syncs are (from the XM, `xmsync.py`): 0:00 blur 28 (n = 280); orders 2 .. 4 three blurs each (17 .. 19: n = 16 .. 32); orders 5 .. 8 shakes x (23) and y (27), glitches (6) and noise (1 .. 7, 25 times) over beauty.png and love.png; orders 9 .. 16 and 20 .. 28 a few blurs (16 .. 26) and noises (0 .. 9); order 17 five shakes with no sprite on screen (no effect); orders 33 .. 42 a shake x or y on almost every second row (about 28 of each per order), glitches 34 .. 47 (2 .. 19 per order), noise 4 and 5 in order 34 and blurs in order 37, under the lyric cards; orders 43 .. 49 blurs 16 .. 25 and noise 0 / 1. No value is 80 or more.

## The script: every writer command

Frames from the capture (`full.script`); "flash-from" = command 7, "flash-to" = 6. Lyric cards are named by file name only.

| # | order:row | capture frame | command |
|---|---|---|---|
| 1 | 0:00 | 432 | flash-from colour 000000 over 200 |
| 2 | 1:00 | 543 | flash-stop (0, 0) |
| 3 | 2:00 | 754 | add 0 (lasit.png) |
| 4 | 2:00 | 754 | fadein 0 (lasit.png) over 50 |
| 5 | 2:32 | 860 | fadeout 0 (lasit.png) over 60 |
| 6 | 3:00 | 966 | remove 0 (lasit.png) |
| 7 | 3:00 | 966 | add 3 (lavalla1.png) |
| 8 | 3:00 | 966 | fadein 3 (lavalla1.png) over 50 |
| 9 | 3:32 | 1072 | fadeout 3 (lavalla1.png) over 60 |
| 10 | 4:00 | 1177 | remove 3 (lavalla1.png) |
| 11 | 4:00 | 1177 | add 5 (lavalla3.png) |
| 12 | 4:00 | 1177 | fadein 5 (lavalla3.png) over 50 |
| 13 | 4:32 | 1283 | fadeout 5 (lavalla3.png) over 60 |
| 14 | 5:00 | 1389 | remove 5 (lavalla3.png) |
| 15 | 5:00 | 1389 | add 4 (lavalla2.png) |
| 16 | 5:00 | 1389 | add 14 (beauty.png) |
| 17 | 5:00 | 1389 | vx 14 (beauty.png) -20 |
| 18 | 5:00 | 1389 | fadein 4 (lavalla2.png) over 50 |
| 19 | 5:32 | 1496 | fadeout 4 (lavalla2.png) over 60 |
| 20 | 6:00 | 1600 | remove 4 (lavalla2.png) |
| 21 | 6:00 | 1600 | add 6 (lavalla4.png) |
| 22 | 6:00 | 1600 | front 14 (beauty.png) |
| 23 | 6:00 | 1600 | fadein 6 (lavalla4.png) over 50 |
| 24 | 6:32 | 1707 | fadeout 6 (lavalla4.png) over 60 |
| 25 | 7:00 | 1812 | remove 4 (lavalla2.png) |
| 26 | 7:00 | 1812 | remove 14 (beauty.png) |
| 27 | 7:00 | 1812 | add 2 (folio.png) |
| 28 | 7:00 | 1812 | add 15 (love.png) |
| 29 | 7:00 | 1812 | fadein 2 (folio.png) over 50 |
| 30 | 7:32 | 1919 | fadeout 2 (folio.png) over 60 |
| 31 | 8:00 | 2024 | remove 2 (folio.png) |
| 32 | 8:00 | 2024 | add 1 (abba.png) |
| 33 | 8:00 | 2024 | front 15 (love.png) |
| 34 | 8:00 | 2024 | fadein 1 (abba.png) over 50 |
| 35 | 8:32 | 2130 | fadeout 1 (abba.png) over 60 |
| 36 | 8:56 | 2210 | flash-from colour ff0000 over 15 |
| 37 | 9:00 | 2236 | remove 1 (abba.png) |
| 38 | 9:00 | 2236 | remove 15 (love.png) |
| 39 | 9:00 | 2236 | flash-from colour ff0000 over 20 |
| 42 | 10:00 | 2448 | flash-stop (0, 0) |
| 43 | 10:00 | 2448 | add 16 (skenenp2.png) |
| 44 | 13:00 | 3083 | remove 16 (skenenp2.png) |
| 46 | 13:00 | 3083 | 0x4011d0: white flash, x0.96 per refresh |
| 48 | 15:00 | 3506 | add 39 (purple.png) |
| 49 | 15:00 | 3506 | fadein 39 (purple.png) over 100 |
| 50 | 16:10 | 3751 | fadeout 39 (purple.png) over 100 |
| 51 | 16:60 | 3917 | remove 39 (purple.png) |
| 52 | 16:60 | 3917 | 0x401248: zoom on |
| 53 | 16:60 | 3917 | flash-from colour ffffff over 70 |
| 56 | 17:16 | 3982 | 0x401210(64): blur 64, zoom 64 if enabled |
| 57 | 17:48 | 4088 | 0x401210(64): blur 64, zoom 64 if enabled |
| 58 | 18:16 | 4194 | 0x401210(64): blur 64, zoom 64 if enabled |
| 59 | 18:48 | 4300 | 0x401210(64): blur 64, zoom 64 if enabled |
| 60 | 19:16 | 4405 | 0x401210(64): blur 64, zoom 64 if enabled |
| 61 | 19:48 | 4511 | 0x401210(64): blur 64, zoom 64 if enabled |
| 62 | 20:16 | 4617 | 0x401210(64): blur 64, zoom 64 if enabled |
| 63 | 20:48 | 4723 | 0x401210(64): blur 64, zoom 64 if enabled |
| 65 | 21:00 | 4776 | 0x401254: zoom off |
| 66 | 21:00 | 4776 | 0x4011e4: white flash, x0.8 per refresh |
| 67 | 21:00 | 4776 | 0x401260(64): line wobble 64 |
| 76 | 29:00 | 6469 | 0x401248: zoom on |
| 78 | 29:00 | 6469 | flash-from colour ff0032 over 30 |
| 79 | 29:32 | 6575 | flash-stop (0, 0) |
| 80 | 29:48 | 6628 | 0x401210(64): blur 64, zoom 64 if enabled |
| 81 | 30:16 | 6734 | 0x401210(64): blur 64, zoom 64 if enabled |
| 82 | 30:48 | 6840 | 0x401210(64): blur 64, zoom 64 if enabled |
| 83 | 31:16 | 6946 | 0x401210(64): blur 64, zoom 64 if enabled |
| 84 | 31:48 | 7052 | 0x401210(64): blur 64, zoom 64 if enabled |
| 85 | 32:16 | 7157 | 0x401210(64): blur 64, zoom 64 if enabled |
| 86 | 32:48 | 7263 | 0x401210(128): blur 128, zoom 128 if enabled |
| 87 | 32:58 | 7298 | flash-to colour ffffff over 20 |
| 90 | 33:00 | 7317 | add 17 (abba41-2.png) |
| 91 | 33:00 | 7317 | flash-from colour ffffff over 30 |
| 92 | 33:00 | 7317 | add 19 (whathap.png) |
| 93 | 33:32 | 7538 | remove 19 (whathap.png) |
| 94 | 33:32 | 7538 | add 20 (iwish.png) |
| 95 | 34:00 | 7762 | add 18 (abba45.png) |
| 96 | 34:00 | 7762 | fadeout 17 (abba41-2.png) over 150 |
| 97 | 34:00 | 7762 | fadein 18 (abba45.png) over 150 |
| 98 | 34:00 | 7762 | front 20 (iwish.png) |
| 99 | 34:00 | 7762 | remove 20 (iwish.png) |
| 100 | 34:00 | 7762 | add 21 (itused.png) |
| 101 | 34:32 | 7984 | remove 17 (abba41-2.png) |
| 104 | 34:56 | 8143 | fadeout 18 (abba45.png) over 70 |
| 105 | 34:56 | 8143 | 0x4011d0: white flash, x0.96 per refresh |
| 106 | 35:02 | 8213 | remove 21 (itused.png) |
| 107 | 35:02 | 8213 | add 22 (when.png) |
| 108 | 35:58 | 8398 | remove 22 (when.png) |
| 109 | 35:58 | 8398 | add 23 (sos.png) |
| 112 | 37:02 | 8636 | remove 23 (sos.png) |
| 113 | 37:02 | 8636 | add 24 (thelove.png) |
| 116 | 37:58 | 8822 | remove 24 (thelove.png) |
| 117 | 37:58 | 8822 | add 25 (sos2.png) |
| 119 | 38:50 | 9007 | remove 25 (sos2.png) |
| 120 | 38:50 | 9007 | add 26 (gone.png) |
| 124 | 40:00 | 9265 | remove 26 (gone.png) |
| 127 | 40:50 | 9430 | add 27 (gone2.png) |
| 128 | 43:00 | 9901 | remove 27 (gone2.png) |
| 130 | 43:00 | 9901 | 0x401254: zoom off |
| 132 | 44:00 | 10111 | add 28 (code.png) |
| 133 | 44:16 | 10165 | add 29 (mrsex.png) |
| 134 | 44:16 | 10165 | add 30 (gurdan.png) |
| 135 | 45:00 | 10324 | remove 28 (code.png) |
| 136 | 45:00 | 10324 | remove 29 (mrsex.png) |
| 137 | 45:00 | 10324 | remove 30 (gurdan.png) |
| 138 | 45:00 | 10324 | add 31 (gfx.png) |
| 139 | 45:16 | 10376 | add 32 (mistral.png) |
| 140 | 45:16 | 10376 | add 33 (mike.png) |
| 141 | 45:16 | 10376 | add 34 (jate.png) |
| 142 | 46:00 | 10536 | remove 31 (gfx.png) |
| 143 | 46:00 | 10536 | remove 32 (mistral.png) |
| 144 | 46:00 | 10536 | remove 33 (mike.png) |
| 145 | 46:00 | 10536 | remove 34 (jate.png) |
| 146 | 46:00 | 10536 | add 35 (musa.png) |
| 147 | 46:16 | 10588 | add 36 (yolque.png) |
| 148 | 46:16 | 10588 | add 37 (and.png) |
| 149 | 46:16 | 10588 | add 38 (lebeau.png) |
| 150 | 47:00 | 10748 | remove 35 (musa.png) |
| 151 | 47:00 | 10748 | remove 36 (yolque.png) |
| 152 | 47:00 | 10748 | remove 37 (and.png) |
| 153 | 47:00 | 10748 | remove 38 (lebeau.png) |
| 154 | 47:00 | 10748 | flash-from colour ff0000 over 40 |
| 157 | 47:00 | 10748 | 0x401248: zoom on |
| 158 | 47:00 | 10748 | add 40 (hyperven.png) |
| 159 | 47:32 | 10853 | flash-stop (0, 0) |
| 160 | 49:00 | 11171 | remove 40 (hyperven.png) |
| 161 | 49:00 | 11171 | add 41 (bytelogo.png) |
| 162 | 49:48 | 11330 | flash-to colour ffffff over 60 |
| 163 | 50:00 | 11384 | remove 41 (bytelogo.png) |
| 164 | 50:00 | 11384 | add 42 (youjust.png) |
| 165 | 50:00 | 11384 | flash-from colour ffffff over 50 |

Notes on the script as written:
- At 1:00 the flash-from-black (0:00, 200 refreshes) is switched off after about 110 refreshes (A about 140): the picture jumps from 55 % to full brightness (visible in the capture between frames 543 and 545).
- At 7:00 the script removes sprite 4 (lavalla2, already removed at 6:00) instead of 6: lavalla4's task stays in the list to the end, at the tail, with its fade-out routine, which draws nothing after its fade out (A = trunc(0.45 * 0.5) = 0). abba45.png (18) is faded out at 34:56 and never removed either. Neither is visible.
- At 34:00 iwish.png is brought to the front and removed in the same row (no effect).
- At 34:32 abba41-2.png is removed 106 refreshes into its 150-refresh fade out, at about 16 % opacity (A = 41): it disappears with a small jump.
- At 32:58 a flash to white (20 refreshes) runs for about 7 refreshes (a third of the way to white) before 33:00 restarts with a flash from white (30 refreshes); at 49:48 the flash to white (60) runs 16 rows (about 53 refreshes) before 50:00's flash from white (50).
- youjust.png (42), added at 50:00 at full alpha, stays to the end (50:60, where 0x4012bc removes the frame routine and nothing calls the writer any more).

## The small routines

| routine | called by | sets | read by |
|---|---|---|---|
| 0x4011d0 | script 13:00 (room3 start), 34:56 (fil start) | engine vtable +0x7c(0.96): engine +0x0c (decay) = 0.96, +0x10 (flash level) = 255.0 | the end of frame 0x40c6fc |
| 0x4011e4 | script 21:00 (hallu start) | +0x7c(0.8): decay 0.8, level 255.0 | 0x40c6fc |
| 0x401210(n) | script 17:16 .. 20:48 and 29:48 .. 32:16 every 32 rows (n = 64), 32:48 (n = 128); syncs 16 .. 31 | engine +0x1c (blur) = n (vtable +0x90); if [0x45db74]: engine +0x18 (zoom) = n (vtable +0x8c) | 0x40c6fc; the zoom also the camera set-up 0x4151e9 / 0x4153ab |
| 0x401248 | script 16:60, 29:00, 47:00 | [0x45db74] = 1 (zoom on) | 0x401210, the sync handling |
| 0x401254 | script 21:00, 43:00 | [0x45db74] = 0 (zoom off) | |
| 0x401260(n) | script 21:00 (n = 64) | engine +0x20 (wobble) = n (vtable +0x74) | 0x40c6fc |

(0x4011a0 and 0x4011b8, flashes to black with vtable +0x80 (level -255), and 0x4011f8 have no callers. 0x401210 is not a shake: the shakes are the writer's sync commands 11 / 12 and move only the sprites.) What the engine's end of frame (0x40c6fc, core scope) does with them, per drawn frame, after the writer:

```
if (blur > 4) {                                     // +0x1c
    box_blur_rows(fb, rand() % (blur / 4), 320, 200);   // 0x426d00: horizontal box blur, radius 0 .. blur/4 - 1
    blur -= dt;
}
if (dt > 0) level *= pow(decay, dt);                // +0x10, +0x0c: per refresh decay 0.96 or 0.8
clamp level to [-255, 255]
zoom -= dt; wobble -= dt;                           // +0x18, +0x20
fov_factor [0x455a88] = (0 < zoom && zoom < 140) ? 1 - (0.1 zoom)^2 * 0.005 * 0.8 : 1.0   // 1 - 0.00004 zoom^2
s = base (+0x14, set by the scene renderer through vtable +0x78) + level
b = |s| > 2 ? trunc(|s|) : 0                        // added to (s > 0) or subtracted from (s < 0) R, G, B, saturating
if (wobble > 0)                                     // copy to the screen line by line
    for (y = 0; y < 200; y++) screen line y = fb line clamp(y - (wobble >> 1) + rand() % wobble, 0, 199)
else { wobble = 0; copy the 200 lines }
```

- **White flash** (0x4011d0 / 0x4011e4): every channel + trunc(255 · decay^t) where t = refreshes since the call (the level is multiplied once per frame by decay^dt, so it is exactly exponential in refreshes); it stops when the level reaches 2 (about 119 refreshes for 0.96, 22 for 0.8). In the remake: add `255 · decay^t / 255` to every channel, saturating.
- **Blur** (0x401210): a horizontal box blur of the whole frame with a radius chosen at random each frame (`rand() % (n / 4)`) while n, counting down by refreshes, is above 4: a smear that shrinks to nothing over n refreshes (64 → 60 refreshes, 128 → 124). Frame-rate dependent (one random radius per drawn frame).
- **Zoom** (with 0x401248 on): the 3D camera's field of view × (1 - 0.00004 zoom²) while 0 < zoom < 140, zoom counting down by refreshes from n: a zoom in that eases back (n = 64: × 0.836, n = 128: × 0.345 at the start). The factor computed at the end of a frame is used by the next frame's camera. With n ≥ 140 (syncs 27 .. 31) the factor would stay 1 until the count drops below 140 and then jump to 0.23; no such sync comes while the zoom is on.
- **Wobble** (0x401260(64)): for 64 refreshes after hallu starts, every screen line shows a random line from a window of `wobble` lines around it (the window shrinks with the count): a vertical tearing that settles. 200 `rand()` calls per frame.

## Time bases

| variable | base | formula |
|---|---|---|
| fade count of a picture (commands 4 / 5) | refreshes, stepped per drawn frame by dt | count = R(frame) - R(command), where R is [0x45dba0] at the main loop's wait and R(command) is the value for the frame drawn in the iteration that ran the command (script entries run after the frame routine). Linear: port exactly from the script position |
| flash count (6 / 7) | the same | count = R(frame) - R(command) |
| noise, glitch, shake remaining (syncs) | refreshes since the sync | the wait loop handles a sync before the next frame and sets rem = d - late; the writer reads rem while drawing and subtracts dt after it. While frame j is drawn, rem = d - (H - S) - (R_{j-1} - R_{k-1}), where S is the refresh at which the sync arrived, H the refresh at which it was handled, k the first frame drawn after it and R_j the counter when frame j starts; as R_{k-1} ≤ H ≤ R_k, rem = d - (R_{j-1} - S) to within one frame |
| sprite position (command 13) | refreshes / 70 | x = x(at command) + vx · (R(frame) - R(command)) / 70 (beauty.png: -20 px per 70 refreshes from 5:00: 210 → about 89 at 7:00); float32 rounding per frame |
| jitter, flicker, shake offsets, glitch radius, noise frame choice | per drawn frame | `rand()` per drawn frame: frame-rate dependent. Frames drawn per refresh in the capture (`full.ticks`, column draws): 0.84 in 0:00 .. 9:00, 1.0 in 9:00 .. 13:00, 0.63 in 13:00 .. 15:00, 0.77 in 15:00 .. 16:60, 0.87 in 16:60 .. 21:00 and 29:00 .. 33:00, 0.95 in 21:00 .. 29:00, 0.94 in 33:00 .. 34:56, 0.97 .. 1.0 in 34:56 .. 43:00 (the lyric cards), 0.85 in 43:00 .. 44:00 |
| flash level (0x4011d0 / e4) | refreshes | 255 · decay^t |
| blur, zoom, wobble counts | refreshes, per frame | n - t; the blur radius and wobble lines random per frame |

## Replaying it on the capture's schedule (the remake)

The remake steps the writer pass by pass on the capture's main-loop schedule (`remake/src/hyper/frame_steps.h`, from `full.clock`: per pass the counter c, dt, the instant of the position read and the record that first shows its picture). Per pass, as the original:

- **The sync value.** The value the music callback left since the previous pass's read (the last one, if several came), handled at this pass's read (0x4007af tests the flag a few instructions after `MIDASgetPlayStatus`), with late = [0x45dba0] at the read minus [0x45dbc0] at the arrival. The read's instant comes from the capture, so no read point has to be fitted. `full.clock` has the read to a tenth of a line; one sync (52 at record 8389.563) arrives 0.02 lines after the read and was handled in that pass, so a sync up to half a tenth of a line after the read counts as before it.
- **The frame.** When a part's frame routine runs in the pass: the part's own `rand()` calls, then the per-frame draw 0x405a48 with dt (counts + dt, remaining counts - dt, motion vx · [0x498944] with [0x498944] = (float) (dt · 0.0142857143)), then the end of frame 0x40c6fc with dt (blur - dt after its random radius, level · decay^dt, zoom and wobble - dt, 200 random lines). A pass without a frame routine runs the end of frame alone.
- **The script entries** the pass's read has reached, after the frame (metamap's start-up calls `rand()` 20 times there).

**The seed.** `rand()` (0x40b182, Watcom's LCG: seed = seed · 0x41c64e6d + 0x3039, result (seed >> 16) & 0x7fff) is one sequence for the whole program: per pass the part's frame routine (hallu 24 calls per refresh of dt, piikit2 20 per refresh while its system fills, tvfin 16 per refresh, metamap 2 per wrapping ball and 49 per refresh), the writer (1 per shaken sprite, 3 per jitter sprite, 1 per glitch, 1 for the noise), the end of frame (1 for the blur radius, 200 for the line jitter) and metamap's start-up (20). The remake starts from the capture's seed (time(0) of 13 June 1998, 12:00:01, then one call for the loading message) and replays the whole sequence: the parts register their calls (`remake/src/hyper/rand_stream.h`), the writer's model calls them in the original's order and keeps the seed each pass's frame routine started with, from which the parts step their state. Checked against `full.clock` (`remake/tools/check_writer.py`): the seed at the frame-routine call is the capture's in all 9,732 passes, and so are the sync value handled, how late it was and the script entries of every pass; no seed is set again anywhere (the 18 seeds of the snapshots at the part starts are among those passes). The writer scope's runs (`models/writer/runs`) agree with the model in every call that is one of the capture's frames (3,077 of 3,157 sprite calls; 73 of the other 80 are the model's previous or next pass, where those runs drew a frame a period off the capture's timing; 212 of 218 noise frames).

## Colours, for the remake

- Full-screen pictures: `lerp(frame, picture, a)`, a from the table alpha and the fade fraction (continuous).
- Type-2 sprites, mode 4: `frame + a · I` per channel, saturating, I = the index / 255 as brightness (the palette is a grey ramp); mode 12: `frame - a · I`, clamped at 0; mode 0: `frame + a · colour` (the palette colour). a = alpha · flicker · shake factor, with the A ≥ 64 rule above. The table's `A v >> 6` (6-bit alpha, truncation) becomes `a · v` continuous.
- skenenp2.png: opaque where the picture is not pure black (colour key 0); the remake needs the same mask (from the original's pixels, also for a redraw).
- Flashes: `lerp(colour, frame, f)` (7) and `lerp(frame, colour, f)` (6), solid colour at f = 0 (7) or 1 (6).
- Noise: `lerp(frame, noise, (k + 1) / 8)`.
- The end of frame's flash adds a grey level, saturating.

## Shortcuts to evaluate exactly, and the grain that stays

- 8-bit alpha (A in 255ths) and 6-bit sprite alpha (A in 64ths) with truncating tables: evaluate continuously. Keep the A ≥ 64 rule (it changes what is seen), evaluated as `(alpha · 64 - 64) / 32` above 64.
- Nearest-neighbour sprite sampling with 16.16 steps and the (w - 0.5) / w squeeze: draw the picture over the rectangle given above with filtered sampling; the jitter stays in whole original pixels (scaled).
- The glitch blur radius is in original pixels with an integer box: evaluate as a box (or Gaussian of the same variance) of radius k original pixels on the redrawn brightness.
- The blur of 0x401210 likewise in original pixels.
- The wobble picks whole original lines: keep it per original line (200 bands).
- Grain that stays: the noise frames roskaa1 .. 7 are drawn one cell per original pixel; the wobble's line bands.

## Does it overwrite the whole frame?

No; it draws over the part's frame. It replaces every pixel only when a flash fills (mode 7 at its start, mode 6 at its end) and when a full-screen picture is at A = 255 (purple.png between about 15:00 + 100 refreshes and 16:10). Otherwise each pixel is the part's pixel blended with or added to the overlays; where no overlay is active the part's frame is untouched.

## How it ends

Each overlay ends by its script entry (remove, flash off, the next flash command) or by its count (fades, flash mode 7, syncs). Nothing is cleared at part changes: a flash, the noise or a sprite carries over into the next part (the red flash at 9:00 runs over the start of the part that begins at 9:00; abba45.png fades out over the holemap / fil change at 34:56). The last overlay is youjust.png from 50:00 with the flash from white; at 50:60 0x4012bc removes the frame routine.

## Not determined / guesses

- Which sync values arrive and when is the music and core scopes' business; the table above uses the XM's positions. When a row has two W commands on different channels, the higher channel's value is the one handled (5:26: channel 4 has 34, channel 5 has 4; the check run shows noise level 5/8 from 5:26 and no glitch).
- purple.png "painted" is my reading of the picture.
- Why the A ≥ 64 rows are not clamped: an oversight (the renderer clamps only in its untextured path, 0x425b8a); the effect is in the capture (see Verification).

## Verification

`models/writer/run_hyper.py --load --snap snaps/f<frame>.snap --check-writer FROM:TO` runs the program from a snapshot and, at every call of 0x405a48, hands the frame buffer, the sprite table, the alpha bytes, the task list, the writer's globals and the `rand()` seed to `writer_model.py`; at the return it compares the model's frame (320 x 200, low 24 bits), every byte the model wrote and the seed with the program's. Results (log `models/writer/runs/<run>.writer`, git-ignored):

| run | snapshot, frames | what it covers | calls | pixels or bytes wrong |
|---|---|---|---|---|
| a, b | f432: 434 .. 2239 (0:00 .. 9:00) | flash from black and its stop, the photo fades of lasit, lavalla1 .. 4, folio, abba, beauty.png (moving, front) and love.png with the music's shakes, glitches and noise, the red flash at 8:56 | 1,524 | 0 |
| d | f2236: 2238 .. 2699 (9:00 .. 11:12) | the second red flash, noise 9, skenenp2.png (colour key) | 463 | 0 |
| e | f3083: 3085 .. 3915 (13:00 .. 16:59) | purple.png fade in to A = 255 (copy) and fade out | 581 | 0 |
| c | f7317: 7320 .. 7719 (33:00 .. 33:58) | flash from white, abba41-2.png, whathap.png, iwish.png with shakes and glitch blur | 377 | 0 |
| f | f8143: 8144 .. 8699 (34:56 .. 37:21) | abba45.png fade out, itused, when, sos, thelove | 545 | 0 |
| g | f8822: 8823 .. 9264 (37:58 .. 40:00) | sos2, gone | 442 | 0 |
| h | f9430: 9431 .. 9799 (40:50 .. 42:33) | gone2 | 369 | 0 |
| i | f9901: 9902 .. 10619 (43:00 .. 46:25) | the credits: code.png, gfx.png, musa.png (mode 0, palette colour) and the eight names (mode 4), noise level 1/8 | 592 | 0 |
| j | f10748: 10749 .. 11582 (47:00 .. 50:60, the end) | red flash and its stop, hyperven.png, bytelogo.png, the flash to white at 49:48, youjust.png and the flash from white at 50:00 | 465 | 0 |

Over these runs (5,358 calls; run a is the start of run b) the model made 14,638 `rand()` calls, all in step with the program. The capture agrees with what the model predicts where it can be seen: the jump at 1:00 (frames 543 .. 545) and beauty.png missing in frames 1500, 1504 and 1507 (A ≥ 64).

`tables.py` checked the two blend tables against snapshot f432: 0x4a9218 is `a v >> 8` for all 65,536 entries; 0x498a18 is `a v >> 6` for rows 0 .. 63, row 64 is 0 and rows 65 .. 73 are `(row - 64) v >> 5`. The loaded pictures were compared with the PNG files (skenenp2.png, roskaa1.png through its palette): equal.

Not run in a model: the per-frame work of the small routines (end of frame 0x40c6fc: white flash level, blur, zoom factor, wobble), read from the code only; the core scope owns that routine. The writer commands 9 .. 12 from the script (never used) and the layer-mask path 0x405f18 (no sprite has a mask) are read from the code only.

Not covered by a run: 11:12 .. 13:00, 16:60 .. 33:00 (no sprites; two flashes and the noise syncs, whose paths ran elsewhere), 33:58 .. 34:56 (abba41-2.png fading out, abba45.png fading in: the fade routines checked with the photos of 2:00 .. 9:00), 37:21 .. 37:58, 40:00 .. 40:50, 42:33 .. 43:00 and 46:25 .. 47:00. Every one of the 43 pictures that the script shows was drawn in at least one run (the noise frames through the syncs).

Models (`models/writer/`, README.md there): `table.py` (the sprite table), `script.py` (the script with decoded writer commands), `timeline.py` (the table above), `tables.py` (the blend tables against a snapshot), `pics.py` (contact sheet and formats of the 43 pictures), `xmsync.py` (the sync commands in the XM), `writer_model.py` (the per-frame draw), `run_hyper.py` (a copy of the runner with `--check-writer FROM:TO`).
