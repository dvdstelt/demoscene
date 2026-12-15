# Scope "scenes": the 3D parts' own code (parts 3, 5, 7, 8, 9)

Routines: part 3 0x15bd0, part 5 0x16130, part 7 0x16644 with its wireframe 0x1421c, line drawer 0x145f4 and screen feedback 0x169b0, part 8 0x16a7c, part 9 0x16cf0 (with its ending 0x16fbb .. 0x1716e), and the screen distortion 0x100b5 as parts 3 and 5 use it. The 3D engine (`notes-engine.md`) is used by its entry points: 0x133b0 load a `.3dm`, 0x147d0 camera of a frame, 0x15bc0 set the light point, 0x14aa0 object keys of a frame, 0x154d0 hierarchy, 0x14de0 transform and project one object, 0x13c40 add its faces to the face list, 0x13210 sort the face list, 0x14164 draw the faces, 0x132dc next face of the sorted list. Shared helpers by what goes in and out (`NOTES.md`): 0x10490 arena allocation, 0x104c4 + 0x1a52e read an archive file, 0x11340 GIF loader, 0x10ee0 set all 256 DAC entries from 8-bit components (>> 2; NULL = black), 0x10f30 set one DAC entry, 0x10f64 make a 64-step fade table, 0x10254 clear the back buffer [0x44e38], 0x10450 / 0x101ef copy it to VGA memory, 0x10208 copy it and clear it, 0x102cb wait until the refresh counter [0x44e20] changes, 0x1de08 the music info block, 0x1f3d0 (sets the FPU rounding control to chop for one `frndint`: **truncates toward zero**).

Names: **refresh** = one screen refresh (70.086 Hz) = one record of `full.frames`. **Counter** c = [0x44e20] (+1 per refresh in the timer interrupt, routine 0x10790, just before the retrace; each part sets it to 0 when its frame loop starts). [0x44e2c] is a second copy that is never reset. **Anim** F = [0x62a58], the frame number the part passes to the engine. **Sync** = the value of MIDAS's sync command: CONTRAST.XM's effect `Wxx` (XM effect 0x20; GMP command 0x16, 0x24474: [player handle + 0x50] = xx; 0x1de08 copies it to info + 0x14). The parts wait for sync values; the song has W03 at order 20 row 0, W05 at 49:0, W07 at 86:61, W08 at 93:0, W09 at 115:0, W0A at 116:0, W0B at 117:0, W0C at 118:0, W0D at 118:32 (and others: `models/scenes/xmsync.py` lists all 50).

**Verified** (scripts in `models/scenes/`, README there):
- the tables the parts build, against snapshots inside the loops of parts 3 and 5 (`check_tables.py`): the sine table [0x6291c] (1,024 entries), the envelope tables [0x62a5c] and [0x62908], and the 64-step palette fade table [0x4c7b0] (64 × 768 bytes): all identical to the formulas below; part 7's block table [0x6290c] and fade table [0x628e8] likewise. The animation lengths read from the `.3dm` files (`scenes3dm.py`) equal what the loader left in memory in the snapshots of parts 3, 5 and 7.
- the frame loop's time base, from logs of runs resumed from snapshots with hooks at every loop iteration (`scene_hooks.py`, `looplog.py`): part 3 over the whole part (2,784 loop tops): counter at every top = record − 6936, anim F = c − 1 at every top, the distortion's amp, p0, p1 as in section 4; part 5 the same over the whole part (3,373 tops: counter = record − 16269); parts 7, 8 and 9 in synthetic runs (`--call`: the part started from a snapshot of part 5's loop, with the sync value set by hand): 1,650, 1,972 and 454 tops, F = c − 1 at all of them. The synthetic runs behave like the capture: part 7's 1,650 records are identical to the capture's, and part 8's loop tops fall on the same counters as the capture's picture changes (all 1,922 of c 2..3311; from c 3312 every picture is black, so the capture shows no changes).
- the three routines of this scope that draw, called in unicorn on test data from a snapshot (`call_post.py`) against the Python models (`post.py`): the distortion 0x100b5 (100 random pictures, amp 0..63, random phases), the line drawer 0x145f4 (100 sets of 30 lines: on screen, far outside (clipping), short, at the edges; random colours) and the feedback 0x169b0 (100 random pictures with indices below 128): **0 pixels different** in all; and the same models against buffers the program produced in the demo itself (dumps from the runs, `check_post.py`): part 3's distortion at four iterations (amp 2, 22, 63, 63) and part 5's at three (amp 8, 48, 63): tables and output identical; part 7's wireframe and feedback at two iterations of the synthetic run (162 and 197 lines): lines, tables and feedback identical; part 7's block and fade tables in a snapshot of its loop: identical.
- the palette of every record of part 3 in the capture against the fade formula with the loop tops of the log (`capture_check.py`): all 5,951 records of part 3's loop (fade in, steady, fade out) as the formula says, and all 6,371 of part 5's; the picture changes exactly at the loop tops (`show_check.py`: part 3 2,778 changes, part 5 3,368, all at tops; the tops without a change show black frames). Part 9's ending (synthetic run, `capture_check.py --names`): black for one refresh, then contr, oxyge, tank with the names palette, the fade fade[k] from the (2k + 1)th refresh after sync 12, black (fade[63]) 126 refreshes after it; the capture shows the same (section 8). The synthetic runs of parts 7 and 9 give the same records as the capture (all 1,650 of part 7, the 623 of part 9 the synthetic run reached), and part 8's synthetic loop tops are the capture's picture changes.

---------------------------------------------------------------------------------------------------------------

## 1. What is drawn, and when

All five are flights through a `.3dm` scene drawn by the 3D engine into a 320 × 200 back buffer that is copied whole to VGA memory at the top of the next iteration (every pixel is rewritten each frame: parts 3, 5, 8, 9 clear the back buffer after copying it, and part 7's feedback writes every pixel). Records are the capture's (`full.frames`, `timeline.py`); c is the part's counter, c = record − (R0 − 1) with R0 the record of c = 1.

| part | scene, palette | called | origin (c = 1) | loop ends | frames drawn in the capture | on screen |
|---|---|---|---|---|---|---|
| 3 (0x15bd0) | `scenebis.3dm`, `scene2.gif` / `.cpl`, sort mode 2 | record 6634 (19:08) | W03 (20:00), record 6937 | top with c ≥ 5950 (record 12887); part 4 at 12889 | 2,778 in 5,950 refreshes (1 to 3 refreshes per frame) | fade in, flight through a brown cloudy space past blue-grey textured cog rings, later chrome rings around a chrome sphere; distortion from c 5741, fade out from c 5881 |
| 5 (0x16130) | `cirk4.3dm`, `ref01.gif` / `.cpl`, sort mode 0 | 16057 (48:49) | W05 (49:00), 16270 | top with c ≥ 6370 (22640); part 6 at 22641 | 3,368 in 6,370 (1 to 3) | fade in, flight through an organic tunnel of red-brown fleshy arches, dark purple stretches, twisting green and blue shapes; distortion from c 6021, fade out from c 6161 |
| 7 (0x16644) | `line3.3dm` as wireframe, `bump9.gif`, sort mode 0 | 27151 (86:55) | W07 (86:61), 27283 | counter ≥ 1650 at the end of an iteration (record 28932 is the last); part 8 at 28933 | 1,650 in 1,650 (one per refresh) | light-blue wireframe edges with trails streaming outward (feedback), on black |
| 8 (0x16a7c) | `poto4.3dm`, `centre.gif` / `.cpl`, sort mode 2 | 28933 (92:54) | W08 (93:00), 28974 | top with c ≥ 3360 (32333); part 9 at 32334 (105:30) | 1,972 in 3,360 (1 or 2) | fade in, a chamber of brown rocky walls around a grey metal floor; a glossy red twisted object (environment-mapped) appears in the middle and turns; the view empties: black from c 3312; no fade out |
| 9 (0x16cf0) | `meduse2.3dm`, `meduse.gif` / `.cpl`, sort mode 0; then `contr.gif`, `oxyge.gif`, `tank.gif` | 32334 (105:30) | after its set-up: 32343 | sync 9 (115:00): last 3D picture 34897; then the names until sync 13 (118:32): the demo ends at record 37949 | 1,651 pictures in the 2,483 refreshes up to c 2483 (1 or 2 refreshes per frame); then the scene stands still (its keys end) until c 2555 | fade in, lilac stony shapes around a red and white star-shaped body; then the names (section 8) |

Sections 2 to 4 give the loop and its time base, 5 the palettes, 6 the distortion, 7 part 7, 8 part 9's ending, 9 the starts and ends.

## 2. The frame loop (parts 3 and 5; 8 and 9 are the same without the distortion)

Part 3 (0x15bd0); part 5 (0x16130) is the same code with the numbers in brackets.

```c
// set-up
[0x30198] = 0; [0x62a68] = 0;                      // [0x30198]: the engine's root object, the loader sets it again
set_palette(NULL);                                 // 0x10ee0(0): all 256 entries black
bufA = alloc(64000); bufB = alloc(64000);          // [0x62a64], [0x628e4]
back = bufB;                                       // [0x44e38]
memset(bufA, 0, 64000); memset(bufB, 0, 64000);
clear(back); show(back);                           // 0x10254, 0x10450: the screen is black
pal  = alloc(768); cpl = alloc(16384); fade = alloc(64 * 768);   // [0x4c7e8], [0x4c7f4], [0x4c7b0]
gif_load("scene2.gif" ["ref01.gif"], pixels NULL, palette pal);  // only the palette: NULL skips the pixels
set_palette(NULL);
make_fade(NULL, pal, fade);                        // 0x10f64: fade[i] = black -> pal, i = 0..63 (section 5)
read_file("scene2.cpl" ["ref01.cpl"], cpl, 16384); // the engine's 64 x 256 shade table
objs = load_3dm("scenebis.3dm" ["cirk4.3dm"], &cam /* 0x6292c */, 0);   // [0x62a54]; [0x62924] = object count
tabY = alloc(200); for (i = -100; i < 100; i++) *tabY++ = 100 - |i|;      // [0x62a5c]
tabX = alloc(320); for (i = -160; i < 160; i++) *tabX++ = 160 - |i|;      // [0x62908]
sine = alloc(2048); for (b = 0; b < 2048; b += 2)                          // [0x6291c], 1,024 int16
    sine[b / 2] = trunc(sin(b * 3.141592654 * 0.00390625) * 256);        // = trunc(256 sin(k * pi / 128)), k = b / 2
do music_info(&info); while (info->sync != 3 [5]);                         // busy wait for W03 [W05]

// the frame loop
p0 = p1 = amp = 0;                                 // [0x62900], [0x62904], [0x628f4]: the distortion
c = 0 /* [0x44e20] */; F = 0;                       // F = [0x62a58]
do {
    wait_refresh();                                // 0x102cb: until the counter changes
    t0 = [0x44e2c];                                // [0x44e14]
    set_dac(0, 0x000000);                          // 0x10f30: entry 0 black (undoes the space-key colour below)
    c_top = c;                                     // [esp + 8]: the counter at the loop top
    if (c_top < 63) set_palette(fade[c_top]);
    if (c_top > 5740 [6020]) {                     // the distortion phase
        if (c_top - 5881 [6161] in 0..62) set_palette(fade[63 - (c_top - 5881 [6161])]);   // fade out
        back = bufB; show(back);                   // 0x101ef: the distorted picture of the previous iteration
        back = bufA; clear(back);                  // 0x10254
    } else
        show_and_clear(back);                      // 0x10208: back = bufB
    draw_3d(F, sortmode = 2 [0]);                  // section 3
    if (c_top > 5740 [6020]) { back = bufB; distort(bufA -> bufB, amp, p0, p1); }   // 0x100b5, section 6
    n = [0x44e2c] - t0 + 1;                        // refreshes since the loop top, + 1
    F = max(F + n, 0);
    for (k = 0; k < n; k++) {                      // per refresh
        if (c /* live */ > 5740 [6020]) amp = min(amp + 1, 63);
        p0 = (p0 + 2) & 255; p1 = (p1 + 1) & 255;
    }
    if (last_scancode == 0x39) set_dac(0, 0x00003f);   // space held: entry 0 dark blue (15 of 63) until the next top
} while (c_top < 5950 [6370]);
```

Part 8 (0x16a7c) and part 9 (0x16cf0) have no distortion and no fade out: one back buffer (alloc(64000)), `show_and_clear` every iteration, the fade in while c_top < 63, `draw_3d(F, sortmode 2 (part 8) / 0 (part 9))`. Part 8 loads `centre.gif` (palette), `centre.cpl`, `poto4.3dm`, waits for W08 and ends when c_top ≥ 3360 (0xd20). Part 9 loads `meduse.gif` (palette), `meduse.cpl`, `meduse2.3dm` and the three name pictures (section 8), does not wait for a sync before its loop, calls `music_info` at the start of every iteration (after `show_and_clear`) and ends after the iteration in which that read gave sync 9.

Part 7 (0x16644) is in section 7.

## 3. The engine calls of one frame

`draw_3d(F, sortmode)` is the same sequence in all five parts (part 3 0x15f61 .. 0x16031, part 5 0x1649a .. 0x1655e, part 7 0x1689a .. 0x16951, part 8 0x16be0 .. 0x16c9c, part 9 0x16ea7 .. 0x16f6e):

```c
cam_frame(&cam /* 0x6292c */, (int16_t)F);        // 0x147d0: camera of frame min(F, cam.frames - 1) -> matrix 0x5a838
set_light(0x628bc, cam.pos + cam.target);          // 0x15bc0: {int16 0; x; y; z} = the two vectors added
for (i = 0; i < nobj; i++) obj_frame(objs[i], (int16_t)F);   // 0x14aa0: position key min(F, obj[+4]),
                                                   //   rotation key min(F, obj[+6]) (int16 fields of the object)
hierarchy([0x30198], 0x5a838);                     // 0x154d0: the loader set [0x30198] to the root object
for (i = 0; i < nobj; i++) { transform(objs[i]); add_faces(objs[i], sortmode); }   // 0x14de0, 0x13c40
sort_faces();                                      // 0x13210
draw_faces(objs);                                  // 0x14164 (parts 3, 5, 8, 9); part 7: wireframe(objs) 0x1421c
```

- **Frame numbers are whole refreshes**: the camera and every object read the key of frame F, clamped at the track's last key (no interpolation between keys, no looping: a track that is shorter than the part holds its last key). `(int16_t)F` is the low word of [0x62a58] (`mov edx, [0x62a56]; sar edx, 16`).
- **The light point** (0x628bc + 2: x, y, z; the engine reads it in 0x14de0, `notes-engine.md`) is set every frame to the sum of the camera's position and target of that frame, in all five parts; the light point the loader takes from the `.3dm` header (0x13447) is overwritten before the first frame.
- **sortmode** (EDX of 0x13c40) chooses the depth key of each face for the painter's sort: 1 the nearest vertex, 2 the farthest vertex, anything else the sum of the three depths (`notes-engine.md`). Part 3: 2, part 5: 0, part 7: 0, part 8: 2, part 9: 0. (Part 3 loads ECX = 2 before 0x154d0 only to pass it on; 0x154d0 does not use ECX.)
- [0x62a68] (word) is set to 0 by every 3D part and read nowhere.

The scenes (`scenes3dm.py` reads the counts from the `.3dm` files; for parts 3 and 5 they equal what the loader left in memory in snapshots taken inside the loops: camera word [0x6292c] = keys, object [+4] / [+6] = position / rotation keys − 1). A track with n keys holds its last key from F = n − 1 on:

| part | `.3dm` | camera keys | objects: position / rotation keys | loop ends at the top with c ≥ | what holds still before the end |
|---|---|---|---|---|---|
| 3 | `scenebis.3dm` (514,568 bytes) | 5,776 | 11: obj 0: 1 / 1 (static), 1..6: 946 / 946, 7, 8: 5,776 / 5,146, 9: 5,776 / 5,251, 10: 5,776 / 4,726 | 5950 | objects 1..6 from F 945 (c 946, 13.5 s into the part); camera and all positions from F 5775 (c 5776; the last 175 refreshes, inside the fade out from c 5881 and the distortion from c 5741) |
| 5 | `cirk4.3dm` (425,374 bytes) | 6,201 | 36: 0..25, 28..33 static, 26: 3,401 / 3,301, 27: 3,601 / 3,301, 34, 35: 5,801 / 6,001 | 6370 | objects 26, 27 from F 3300..3600; objects 34, 35 from F 5800 / 6000; the camera from F 6200 (the last 170 refreshes: fade out from 6161) |
| 7 | `line3.3dm` (83,540 bytes) | 1,625 | 4: 0: 1,161 / 1,277, 1: 1,219 / 1 (no rotation), 2: 1,219 / 1,161, 3 static | 1650 | the objects from F 1160..1276, the camera from F 1624 (the last 26 refreshes) |
| 8 | `poto4.3dm` (126,688 bytes) | 3,361 | 8: 0..5 static, 6: 1,401 / 1,261, 7: 1,401 / 3,361 | 3360 | object 6 from F 1400, object 7's position from F 1400 (it keeps turning to the end); the camera runs to the end |
| 9 | `meduse2.3dm` (618,118 bytes) | 2,481 | 24: 0..3, 5..7 static, 4 and 8..23: 2,357 / 2,357 | sync 9 (115:00) | everything from F 2356, the camera from F 2480; how many refreshes part 9 runs depends on its load time (section 9; 2,555 in the capture) |

Materials named in the files (name, texture): part 3 SOLMARR `scene2.gif`, TORBLEU `scene3.gif`, METAL `sc14b.gif`; part 5 FLATNOIR, REF01 `ref01.gif`, REF02 `ref02.gif`, REF3 `ref03.gif`, REF05 `ref05.gif`, DALLES; part 7 TOTO (drawn as wireframe, the material is not used); part 8 DECOR `decor.gif`, CENTRE `centre.gif`, FOND `fond.gif`, TORTI `torti.gif`, ENVCENTRE `centref.gif`; part 9 MEDUSE `meduse.gif`, RELECT `reflec.gif`.

The textures are the `.3dm`'s own business (the engine loads them by these names). The parts' own GIFs (`scene2.gif`, `ref01.gif`, `bump9.gif`, `centre.gif`, `meduse.gif`) are read only for their palettes (the GIF loader gets a NULL pixel pointer); every texture of a scene uses that one palette and the scene's `.cpl` shade table (read into [0x4c7f4], 16,384 bytes, used by the engine's rasterizers).

## 4. Time bases

**Origin.** Each part sets the counter to 0 right after its sync wait (part 9: right after its set-up) and waits for the next refresh: the first loop top sees c = 1. The sync value is set by the player when it plays the row with the W command (in MIDAS's timer interrupt, which plays music ticks and refreshes at their own times), so the first refresh interrupt after that row makes c = 1. In the capture the record in which c is 1 is the first record whose music position is the sync row (part 3: record 6937, position 20:0, the row with W03; full.ticks: counter 1 at 6937). Then **record R shows counter c = R − R0 + 1** for the whole part (R0 the record with c = 1; part 3: c = R − 6936 at every one of its loop tops).

**Animation frame = refresh counter.** At the top of every iteration F = c_top − 1: F starts at 0 and each iteration adds the refreshes since its top plus 1, which is exactly the counter's advance to the next top (the next top waits for the change after the read). This holds at every loop top of the logged runs (`looplog.py`: parts 3 and 5 over the whole part, 2,784 and 3,373 tops; parts 7, 8, 9 in synthetic runs, 1,650, 1,972 and 454 tops; no slip). It could only slip if a refresh came between the read of [0x44e2c] at the end of an iteration and the read of [0x44e20] in 0x102cb (a few instructions); then F would stay one behind for the rest of the part. So the camera and objects follow the refresh clock, not the drawing rate: the frame drawn in an iteration with top counter c shows the scene at F = c − 1.

**What the screen shows.** The picture drawn in an iteration is copied to the screen at the top of the next iteration, right after the refresh interrupt (in the vertical blank: the capture shows the new picture in the record of that top, and the picture changes only at loop tops). With 1 refresh per iteration the screen shows F = c − 2 at counter c; with 2 refreshes per iteration it shows F = c − 3 at the top and keeps it for the next refresh (c − 4 relative to that one). The remake: draw the scene at animation time t_anim = t_refresh − 2 refreshes (t_refresh = c as a continuous count of refreshes since the part's origin; the original's extra lag of 0..1 refresh when it misses a refresh is a frame-rate effect), interpolating between keys by the fraction of a refresh.

**Frame rate in the capture** (100 M instructions per second; refreshes between loop tops, from the picture changes of `full.frames`, `changes.py` / `timeline.py`, which are exactly the loop tops: `show_check.py`): part 3: 2,778 pictures in 5,950 refreshes (32.7 per second): 1 refresh per frame only in the first 300 refreshes (black and nearly black frames: the scene starts dark) and around c 2,500, 2 refreshes for most of the part (35.0 frames per second), 3 refreshes from about c 3,500 to 5,300 (23.4 per second), 2 again in the distortion phase. Part 5: 3,368 pictures in 6,370 refreshes (37.1 per second; mostly 2 refreshes, 3 around c 500..1000 and 3000, 1 around c 2000..2900 and 5000..6000). Part 7: one per refresh (70.086 per second) all through. Part 8 (synthetic run, the same tops as the capture): 1,972 in 3,360 (41.1 per second; 1 or 2 refreshes). Part 9: 1 or 2 refreshes per frame, 1,651 pictures up to c 2483 (47 per second); from there the camera and the objects hold their last keys and the pictures no longer change. None of this matters for the 3D animation (it follows the counter); only part 7's feedback depends on it.

**Per refresh, independent of the drawing rate** (parts 3, 5): the distortion's phases and amplitude. At the end of each iteration the part loops once per refresh elapsed (n = refreshes since the top + 1, the same n as F's step): p0 += 2, p1 += 1 (both & 255), and if the live counter is > 5740 [6020], amp = min(amp + 1, 63). So at an iteration whose top has counter c: p0 = 2 (c − 1) & 255 = 2F & 255, p1 = (c − 1) & 255 = F & 255, and amp = the number of per-refresh steps so far taken with the live counter above 5740 [6020] (all steps of one iteration see the same live counter, the one before the next top, c_next − 1), clamped at 63: amp = clamp(c − 5741 [6021], 0, 63) give or take 1 (depending on whether the tops fall on odd or even counters). Measured in part 3 (`p3.log`): tops at c 5739 and 5741 amp 0, 5743 amp 2, 5745 amp 4, ..., 63 from c 5804 on. The first distorted iteration has amp 0 (a plain copy). The distortion phase itself begins at the first top with c > 5740 [6020].

**Per drawn frame (frame-rate dependent):** only part 7's feedback (section 7): zoom, blur and fade are applied once per iteration. The wireframe it is fed with is drawn at F = c − 1 like the other parts.

**Music.** Parts 3, 5, 7, 8 wait for a sync value before their loop (busy loops calling 0x1de08). Part 9 reads the music every frame and ends on a sync value; its ending waits for four more. Nothing else in these parts reads the music position. No random numbers.

## 5. Palettes and fades

All five parts start with `set_palette(NULL)` (all black) and draw only into back buffers until their loop runs, so the screen is black from the moment a part is called (the previous part's last picture disappears at once).

**The fade table 0x10f64(from, to, table)** (from / to: 768-byte palettes with 8-bit components, NULL = black): 64 palettes of 768 bytes, entry i = (from · 256 + i · (to − from) · 4) >> 8 (arithmetic shift: floor), i = 0..63, so entry i = from + floor((to − from) · i / 64). It never reaches `to`: entry 63 is 63/64 of the way. `set_palette` writes each component >> 2 to the DAC.

- Parts 3, 5, 8, 9 make fade = black → the scene palette and set fade[c_top] at the top of each iteration while c_top < 63. The last one set is fade[62] (or fade[61] if no iteration's top falls on counter 62), and **the palette stays there for the rest of the part**: every colour is floor(v · 62 / 64) >> 2 instead of v >> 2 (up to 2 of 63 steps darker than the GIF's palette; the capture shows exactly this). The fade in is stepped per drawn frame but its value is a function of the counter (the remake: fade level min(c, 62) / 64 of the palette, as a function of time).
- Parts 3 and 5 fade out with the same table: fade[63 − (c_top − 5881)] [part 5: 6161] for 0 ≤ c_top − 5881 ≤ 62, i.e. from fade[63] (one step brighter than during the part) down to fade[1] (= floor(v / 64), black after >> 2) at c_top = 5943 [6223]; then nothing more until the part ends at 5950 [6370]: about 0.1 s [2.1 s] of black.
- Part 7 sets `bump9.gif`'s palette whole (v >> 2) at its start and never changes it.
- Part 9's ending sets `oxyge.gif`'s palette whole and fades it out with a table oxyge → black (section 8).
- Entry 0 is set to black at every loop top (0x10f30). If the last key scan code is 0x39 (space) after a frame, entry 0 becomes (0, 0, 15) until the next top (a debugging aid: the background shows dark blue for the time between the frame's end and the next refresh). The remake ignores it.

In all palettes entry 0 is black (the background of every scene).

## 6. The distortion (0x100b5; parts 3 and 5)

Hand-written assembler. In: [0x44e38] = destination (bufB, [0x628e4]), [0x62a64] = source (bufA, the 3D picture just drawn), [0x628f4] = amp (0..63), [0x62900] = p0, [0x62904] = p1 (bytes), the tables [0x6291c] (sine), [0x62a5c] (tabY), [0x62908] (tabX). It moves 2 × 2 blocks: every block of the destination is copied from the source block at the same place plus an offset.

```c
// S = sine table (int16, S[k] = trunc(256 sin(k pi / 128)), period 256, 1,024 entries)
// TY[i] = 100 - |i - 100| (i = 0..199), TX[i] = 160 - |i - 160| (i = 0..319)
uint8_t q1 = p1;                                        // byte at 0x30039, wraps
for (y2 = 0; y2 < 100; y2++) {                          // row pairs
    int16_t A = (int16_t)(TY[2 * y2] * amp);            // 16-bit imul, low word
    int16_t B = (int16_t)(S[q1] * amp);
    for (x2 = 0; x2 < 160; x2++) {                      // column pairs
        int16_t dy = (S[p0 + x2] * A) >> 16;            // imul word: high word = floor(product / 65536)
        int16_t dx = (TX[2 * x2] * B) >> 16;
        int16_t off = (int16_t)(dy * 320 + dx);         // only the low 16 bits are kept (never overflows)
        int o = 2 * y2 * 320 + 2 * x2;
        dst16[o] = src16[o + off];  dst16[o + 320] = src16[o + off + 320];   // 2 pixels of each row
    }
    q1 += 2;
}
```

`S[p0 + x2]` does not wrap (p0 ≤ 255, + 159 stays inside the 1,024 entries, which repeat every 256). So, with x, y the top-left pixel of a block (both even):

- vertical shift dy = floor(0.390625 · amp · (1 - |y - 100| / 100) · sin(π (p0 + x / 2) / 128)), at most ±24.6 pixels (amp 63, y = 100);
- horizontal shift dx = floor(0.625 · amp · (1 - |x - 160| / 160) · sin(π (p1 + y) / 128)), at most ±39.4 pixels;
- the picture is read at (x + dx, y + dy). The two envelopes are 0 at the screen's edges (rows 0 and 200, columns 0 and 320), so the reads stay inside the buffer and the frame's border stays in place; the waves are strongest in the middle.

dy is a wave across the columns (one period per 256 columns of blocks = 512 pixels, so a bit more than half a period across the screen), dx a wave down the rows (one period per 256 rows: 200 rows show 0.78 of it). Per refresh p0 grows by 2 and p1 by 1 (section 4), so the vertical wave moves left by 4 pixels per refresh and the horizontal wave moves up by 1 row per refresh. amp grows by 1 per refresh from the start of the distortion phase to 63 (0.9 s).

Every pixel of the destination is written. The 3D picture under it is drawn into a cleared buffer, so where it has no geometry the distortion moves black.

## 7. Part 7: wireframe with feedback

Part 7 (0x16644) draws the edges of `line3.3dm` in one colour into a picture that is zoomed, smeared and faded by itself every frame: glowing light-blue lines that leave trails streaming out from the screen's centre.

```c
// set-up
[0x30198] = 0; [0x62a68] = 0; set_palette(NULL);
bufP = alloc(0x14000) + 0x280; bufQ = alloc(0x14000) + 0x280;    // [0x628f0], [0x628ec]: 320 x 200 with 2 rows of
back = bufP; clear(back); show(back);                             // margin before and 54 after; bufQ is not cleared
pal = alloc(768); table = alloc(0x20000); blocks = alloc(0x500);  // [0x4c7e8], [0x628e8], [0x6290c]
gif_load("bump9.gif", pixels NULL, palette pal);                  // only the palette
set_palette(pal);                                                 // the whole palette at once, no fade
objs = load_3dm("line3.3dm", &cam, 0);
for (j = -5; j < 5; j++) for (i = -7; i < 9; i++)                 // 16 x 10 blocks of 20 x 20 pixels, row by row
    *blocks++ = (j + 5) * 6400 + (i + 7) * 20,                    // A: the block's offset in the picture
    *blocks++ = -320 * j - i;                                     // B: where it reads from, relative to A
for (v = -5; v <= 122; v++) for (u = 0; u < 256; u++)             // 32,768 words
    *table++ = max(v, 0) << 8 | max(u - 5, 0);                    // = both bytes of the index word - 5, clamped at 0
do music_info(&info); while (info->sync != 7);                    // W07, order 86 row 61
// the frame loop
c = 0; F = 0;
do {
    wait_refresh(); t0 = [0x44e2c];
    set_dac(0, 0);
    show(back);                                                   // 0x10450: copy, no clear
    draw_3d without the faces (sortmode 0), then wireframe(objs); // 0x1421c, into back
    feedback();                                                   // 0x169b0: back = the other buffer
    F = max(F + [0x44e2c] - t0 + 1, 0);
    if (last_scancode == 0x39) set_dac(0, 0x00003f);
} while (c /* live */ < 1650);                                    // 0x672
```

**Wireframe 0x1421c(objs).** For every face of the sorted face list (0x132dc returns them one after the other, 0 at the end; the order does not matter here): the face record has the vertex indices a, b, c (int16 at +0, +2, +4), edge flags (byte +6) and the object index (int16 at +0xa); a vertex record (0x2e bytes, in [object + 8]) has the screen x, y at +0x10, +0x14 (int32). It draws `line(a, b)` if flags & 4, `line(c, b)` if flags & 2, `line(a, c)` if flags & 1, all in colour 0x7f. Only the faces the engine put in the list are drawn: front-facing, inside the screen's bounding box test, at least one vertex in front of the camera (0x13c40, `notes-engine.md`). An edge shared by two listed faces is drawn twice.

**Line 0x145f4(x0, y0, x1, y1, colour)** (EAX, EDX, EBX, ECX, colour on the stack; `ret 4`), into [0x44e38]:

```c
if (y0 > y1) swap((x0, y0), (x1, y1));                   // ya <= yb
if (yb < 0 || ya > 199) return;
dy = yb - ya; dx = xb - xa;
if (ya < 0)   { xa -= idiv(ya * dx, dy); ya = 0; }       // idiv truncates toward zero
if (yb > 199) { xb -= idiv((yb - 199) * dx, dy); yb = 199; }
order the ends by x: (xl, yl) left, (xr, yr) right;
if (xr < 0 || xl > 318) return;                          // note 318, not 319
dx = xr - xl; dy = yr - yl;                              // before the x clipping
if (xl < 0)   { yl -= idiv(xl * dy, dx); xl = 0; }
if (xr > 318) { yr -= idiv((xr - 318) * dy, dx); xr = 318; }
step = 320; ady = yl - yr; if (ady < 0) { step = -320; ady = -ady; }
adx = xr - xl; p = &back[yr * 320 + xr];                 // it starts at the RIGHT end and walks left
if (adx > ady) {                                          // x-major
    err = adx >> 1;
    for (n = adx; n > 0; n--) {
        p--; plus(p + 1);                                 // writes p, p+1, p+2, p+1-320, p+1+320
        err -= ady; if (err <= 0) { p += step; err += adx; }
    }
} else {                                                  // y-major
    err = ady >> 1;
    for (n = ady; n > 0; n--) {
        plus(p);                                          // writes p-1, p, p+1, p-320, p+320
        p += step; err -= adx; if (err <= 0) { p--; err += ady; }
    }
}
```

The pen is a plus of 5 pixels around each step's centre, so lines are about 3 pixels wide. The x-major loop puts the centres on columns xr, xr - 1, ..., xl + 1 (adx steps), the y-major loop on the ady rows from yr towards yl (not yl itself): the end at the left (x-major) or at yl (y-major) is not a centre (in the x-major case the arm of the last centre covers it). A line of length 0 draws nothing. The arms can reach row -1 and row 200 and column -1 / 320 (the previous / next row): the margins of the buffers take them, and the feedback never reads them (below).

**Feedback 0x169b0.** It swaps the buffers ([0x628ec] ↔ [0x628f0], [0x44e38] = the new one) and builds the new picture block by block from the one just drawn:

```c
for (i = 0; i < 160; i++) {                    // block (bx, by) = (i % 16, i / 16), 20 x 20 pixels
    d = A[i]; s = A[i] + B[i];                 // s = d + (7 - bx) + 320 * (5 - by)
    for (r = 0; r < 20; r++, d += 300, s += 300)
        for (k = 0; k < 10; k++, d += 2, s += 2) {         // 2 pixels (one little-endian word) at a time
            w = (uint16_t)(old16(s) + old16(s - 319)) >> 1; // the pair, and the pair one row up, one pixel right
            new16(d) = table[w & 0x7f7f];
        }
}
```

With indices below 128 (the line colour is 127 and nothing larger ever gets in: the start buffer is cleared, and the uncleared bufQ is completely overwritten before it is read) the 16-bit add has no carry between the two bytes, so per pixel:

new(x, y) = max(floor((old(x + 7 - bx, y + 5 - by) + old(x + 8 - bx, y + 4 - by)) / 2) - 5, 0), bx = floor(x / 20), by = floor(y / 20).

Every pixel of the 320 × 200 picture is written; the reads stay inside rows 4..195 and columns 7..312, so nothing outside the picture (margins, stale data) ever comes in, and since the screen only ever shows feedback results, what the wireframe draws in rows 0..3 and 196..199 or columns 0..6 and 313..319 is never shown. Per frame, then: the picture is magnified about the screen's centre, in steps of whole pixels per 20-pixel block (block bx moves by 7 - bx pixels, block by by 5 - by rows: 1 pixel per 20, a zoom of 20/19 = 1.053), blurred by averaging with the neighbour up and to the right (which also shifts it by half a pixel left and half a row down: together with the zoom, the fixed point is exactly the screen's centre, between pixels 159/160 and rows 99/100), and darkened by 5 palette steps. The palette (`bump9.gif`, entries 0..127; 128..255 are not used) is a ramp from black through dark blue to light blue-white (entry 127 = 187, 203, 239), with a small brown-purple bump around entries 20..26, so a fresh line shows as 122 or 61 (127 averaged with itself or with black, minus 5), and its trail fades through the blues to black in at most 25 frames.

The screen always shows a feedback result: the newest edges are never shown sharp. **Everything in this effect is per drawn frame**: the zoom, the blur and the fade run once per iteration of the loop, whatever the number of refreshes it took. At the capture's speed (100 M instructions per second) part 7 draws **one frame per refresh** for the whole part (a synthetic run of part 7 started from a snapshot of part 5, `s7.log`: all 1,650 loop tops 1 refresh apart; its 1,650 records are identical to the capture's, pixels and palette, `same_frames.py`), so the feedback runs at 70.086 Hz and the remake can step it once per refresh. What it shows: black for the first half second, then the wireframe of `line3.3dm` (a star-shaped object, a sphere of rings, beams, a ring tunnel) flying past, each edge trailing light-blue streaks outward from the centre; from about c 1,585 the scene leaves the view and the trails fade out, so the screen is black (all indices 0) from c 1,618 to the end at c 1,650.

## 8. Part 9's ending: the names

Part 9's set-up also loads three 320 × 32 pictures: `oxyge.gif` into [0x62914] with its palette into [0x4c7e8] (this overwrites `meduse.gif`'s palette there, after the fade table was made from it), `tank.gif` into [0x628fc] and `contr.gif` into [0x628f8] (pixels only). They are drawn text: "contrast" (lower case), "OXYGENE" (capitals) and "thank you." in a plain sans-serif, white anti-aliased on black. Extents of the non-black pixels in the strip (x, y within 320 × 32): contr x 107..212, y 5..26; oxyge x 91..236, y 5..27; tank x 98..233, y 2..29 (ascenders and the descender of y), so about centred on x 160 to 165 and on the strip's middle row. Their pixels use only indices 239 (black, the background) to 255 (white), a 17-step grey ramp (0, 16, 32, ..., 239, 255 in the GIF's 8-bit palette); the three GIFs have identical palettes, and only oxyge's is loaded. They are copied whole (no transparency) into rows 84..115 of an otherwise black screen.

**Pictures for the remake.** The three are drawn pictures (text set in a Helvetica-like sans-serif, white with anti-aliased edges, on black), not read through tables: they are shown through their palette, a grey ramp, and faded by the palette only, so a high-resolution redraw (or the same words set at high resolution in a matching face) in true colour works, faded by multiplying with the fade level. Placement: a 320 × 32 strip at rows 84..115, centred vertically on the 200-row screen. The other GIFs the parts load themselves (`scene2.gif`, `ref01.gif`, `bump9.gif`, `centre.gif`, `meduse.gif`) are read for their palettes only; where their pixels appear, it is as textures of the scenes, loaded by the engine (`notes-engine.md`).

```c
// after the iteration whose music_info read gave sync 9 (W09, order 115 row 0)
set_palette(NULL);                                   // black at once: the last 3D frame drawn is never shown
memset(back, 0, 64000);
memcpy(back + 84 * 320, contr, 320 * 32);            // 0x6900 = row 84
wait_refresh(); show(back);
set_palette(names_pal);                              // [0x4c7e8], oxyge.gif's palette
do music_info(&info); while (info->sync != 10);      // W0A, order 116 row 0
memcpy(back + 84 * 320, oxyge, 320 * 32); wait_refresh(); show(back);
do music_info(&info); while (info->sync != 11);      // W0B, order 117 row 0
memcpy(back + 84 * 320, tank, 320 * 32);  wait_refresh(); show(back);
make_fade(names_pal, NULL, fade);                    // fade[i] = names_pal -> black (section 5)
do music_info(&info); while (last_scancode != 1 /* Esc */ && info->sync != 12);   // W0C, order 118 row 0
if (last_scancode != 1)
    for (i = 0; i < 128; i++) {                      // 128 refreshes
        wait_refresh();
        set_palette(fade[min(i >> 1, 63)]);          // one step every 2 refreshes
        if (last_scancode == 1) break;
    }
do music_info(&info); while (last_scancode != 1 && info->sync != 13);              // W0D, order 118 row 32
return;                                               // main stops the music and ends the demo
```

So: "contrast" appears on the beat of order 115 (two refreshes late: the 3D frame in progress is finished first, and one refresh is black), is replaced by "OXYGENE" at order 116 and by "thank you." at order 117, which fades to black from order 118 over 128 refreshes (1.83 s; fade[i] = floor(v · (64 − i) / 64) is set at the (2i + 1)th and (2i + 2)th refresh after the sync's tick, so fade[0] (the names' palette unchanged) for the first two and fade[63] = floor(v / 64), black after `>> 2`, from the 127th); the program returns at order 118 row 32. In the synthetic run (`s9`, syncs set by hand at refreshes 16950, 17050, 17150, 17250, 17450) the records show exactly this: 16951 the last 3D picture, 16952 the same picture with the palette black, contr from 16953, oxyge from 17051, tank from 17151, fade[1] from 17253, ..., fade[63] from 17377, the return at 17451. In the capture (`capture_check.py full.frames 9 x x --names-from=34890`): 115:00 first shows in record 34897 (the tick came before that refresh's loop top read the music), which is also the last 3D picture; record 34898 is black (the iteration finished its frame first, then `set_palette(NULL)`); contr from 34899; oxyge from 35167 and tank from 35436, the first records showing 116:00 and 117:00 (the wait loops leave at the tick, the picture is shown at the next retrace, inside the same record); 118:00 first shows in record 36692 (a tick just after that refresh's retrace), fade[0] in 36693 and 36694, fade[1] from 36695, ..., fade[62] from 36817, black from 36819; the last record is 37948 (118:31), the program returns at 118:32 (the capture ends at frame 37949).

## 9. How each part starts and ends

Every part starts with `set_palette(NULL)`: the previous part's last picture goes black the moment the part is called (main calls the parts one after the other with nothing between them but the arena reset), and the screen stays black through the loading and the sync wait. Every part's loop shows the frame drawn in the iteration before at its top, so the last frame drawn (in the iteration that meets the end test) is never shown.

- **Part 3** (records from the capture): called at 6634 (19:08); loads; waits for W03 (20:00); c = 1 at record 6937. Fade in over c 1..62 (fade[c]), the first visible picture at record 6938 (c 2). Steady at fade[62] until c 5880. Distortion from the top with c 5741 (amp 0 at its first iteration, + 1 per refresh, 63 from c 5804); fade out from c 5881: fade[63], fade[62], ... fade[1] (black) at c 5943; black until the loop ends after the top with c 5951 (record 12887; the test is c_top ≥ 5950); part 4 is called at record 12889 (41:08) and keeps the screen black. The camera stops at c 5776 (its last key), inside the distortion phase.
- **Part 5**: the same with its own numbers: called at 16057 (48:49), W05 (49:00), c = 1 at record 16270; distortion from c 6021 (record 22290), fade out from c 6161 (22430) to black at c 6223 (22492), then 147 refreshes of black (the loop still draws and distorts, unseen) until the top with c ≥ 6370; part 6 is called at record 22641 (78:48).
- **Part 7**: palette `bump9.gif` set whole at the start (no fade in); called at 27151 (86:55), W07 (86:61), c = 1 at record 27283. The first frames are black (nothing of the scene in view, and the feedback only shows what the wireframe drew in an earlier frame); the scene flies through and leaves the view around c 1,585..1,615 and its trails fade out by themselves, so the screen is black (indices 0) from c 1,618; the loop ends when the counter at the end of an iteration is ≥ 1650 (record 28932 shows c 1650; part 8 is called at record 28933). So part 7 ends black without a palette fade: the blackness is in the pictures.
- **Part 8**: called right after part 7, at record 28933 (92:54); W08 (93:00); c = 1 at record 28974. Fade in like part 3 with `centre.gif`'s palette; no palette fade out: from c 3312 (record 32285) the camera looks into empty space and every picture is black (indices 0) while the palette stays at fade[62]; the loop ends after the top with c 3360 (record 32333) and part 9 (called at 32334, 105:30) sets the palette to black.
- **Part 9**: called right after part 8, at record 32334 (105:30); no sync wait: c = 1 at the first refresh after its set-up, record 32343 (9 refreshes of loading at the capture's speed; the synthetic run took 9 as well, and its pictures are identical to the capture's), so its animation's origin is not tied to the music: it depends on the loading time. The remake takes the capture's: c = record − 32342. Fade in like part 3 with `meduse.gif`'s palette; the loop ends after the iteration whose `music_info` read gave sync 9 (W09, 115:00): the picture shown at that top stays one refresh, then the screen is black for one refresh (`set_palette(NULL)`), then "contrast" (section 8). In the capture the loop runs c 1..2555 (records 32343..34897); the objects stop at F 2356 and the camera at F 2480, so from c 2483 (record 34825) the picture stands still for 72 refreshes before the cut to black and "contrast".

## 10. For the remake: shortcuts to evaluate exactly, and what to keep

- **Animation time.** Keys are read at whole refreshes (F = c − 1, no interpolation) and the screen lags by 1..2 refreshes behind the counter, more when a frame takes longer. Evaluate the camera and objects at the continuous time t_anim = t − 2 refreshes after the part's origin (section 4), interpolating between keys; clamp at each track's last key as the original does (several tracks end before their part: the scene then holds still, see section 3).
- **Fades.** The fade table is an integer approximation of from + (to − from) · i / 64 with 64 steps, applied at drawn frames only. Use the continuous level as a function of time: during the fade in, level = min(c, 62) / 64 (the original's palette stays at 62/64 of the GIF's palette for the whole part: keep that factor, it is what the original shows); during the fade out of parts 3 and 5, level = (63 − (c − 5881 [6161])) / 64 down to 1/64, then black; part 9's ending (names_pal → black): level = (64 − min(i / 2, 63)) / 64 over the 128 refreshes. Each component is level · v, shown as (level · v) / 255 rather than through `>> 2`.
- **Distortion (parts 3, 5).** The original moves 2 × 2 blocks by integer offsets from a 256-entry sine table truncated to integers and envelopes with integer steps. Evaluate per output pixel with float maths: dy = 0.390625 · amp · (1 − |y − 100| / 100) · sin(π (p0 + x / 2) / 128), dx = 0.625 · amp · (1 − |x − 160| / 160) · sin(π (p1 + y) / 128) (x, y in original pixels, continuous), with p0 = 2F, p1 = F, amp = clamp(F − 5740 [6020], 0, 63) as continuous functions of the animation time, and read the undistorted picture at (x + dx, y + dy) with a filtered read. The floor of the original's offsets shifts the picture by up to one pixel left / up on average: keep or drop (it is a quantisation artefact). Rendering: draw the 3D frame to an off-screen target, then distort it in a second pass.
- **Part 7.** The feedback runs once per drawn frame in the original, which is once per refresh at the capture's speed: run it at a fixed 70.086 Hz in the remake (one step per refresh), on a high-resolution value buffer (the palette index as a float, 0..127): new(p) = max((old(r(p)) + old(r(p) + (1, −1))) / 2 − 5, 0), with the read position r(p) = p + (7 − floor(x / 20), 5 − floor(y / 20)) in the original (whole pixels, constant per 20 × 20 block). The block structure is a 320 × 200 shortcut for a zoom: the per-pixel equivalent is r(p) = p + ((149.5 − x) / 20, (109.5 − y) / 20) (a magnification of 20/19 per step about (149.5, 109.5); with the half-pixel shift of the 2-tap average the picture stays centred on the screen's centre (159.5, 99.5)). Scale all of these offsets (and the 1-pixel average distance) by the output's pixels per original pixel. The lines: the 5-pixel plus pen makes strokes about 3 original pixels wide; draw anti-aliased strokes of that width (value 127) into the value buffer. Show the value buffer through `bump9.gif`'s ramp (entries 0..127) with interpolation between entries.
- **What must stay:** the 2-refresh-and-slower frame rate is not content (draw every refresh); the fade-in factor of 62/64; the order of events relative to the music (section 9); part 7's trails (their length is the fade's 5 steps per frame, i.e. 25 frames, a part of the look: keep it per refresh).
- **No grain** in these parts' own effects: no noise or dither. (Texture and shading grain belongs to the engine's notes.)

## 11. Not determined

- The exact moment within a refresh at which each sync row is played (it decides whether the counter's origin falls on one refresh or the next): the capture gives the record; the music scope gives the tick times.
- Part 7's look on the machines of 1996: its feedback is stepped per drawn frame, and the capture (100 M instructions per second) draws one frame per refresh. A slower PC that needs two refreshes per frame would zoom and fade the trails half as fast per second (the trails' length in frames stays the same). The remake follows the capture (one step per refresh).
- Part 9's loading time on a real PC (it sets where part 9's animation is when the music reaches 115:00): the remake takes the capture's 9 refreshes.
- Race of the animation frame (section 4): not observed in the logged runs; a real machine could lose a refresh now and then, which shifts all later frames of that part by one refresh. Not reproducible, not needed.
