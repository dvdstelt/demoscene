# Scope "scenes-a": the 3D parts of the first half (space2, room3, dmoykk2, hallu, piikit2, meta1 and the metaballs beISO)

Addresses are linear addresses (NOTES.md). "Refreshes" are screen refreshes (59.94 Hz in the capture). `t` is [0x45db9c], the refreshes since the part's routines were set (0x40128c / 0x40129c reset it; NOTES.md, "Clock"), `T` is [0x45dba0], the refreshes since the music start (capture frame 432 = 0:00), `dt` is [0x498948] (refreshes since the last drawn frame, an integer) and `dtf` is [0x498944] = dt / 70 (a float). Positions are `order:row`. Capture frames are the emulator's refresh numbers (`full.frames`, `full.script`). The engine calls are described by what goes in and out; `notes-engine.md` (3DS loader, keyframes, camera, polygon lists, flares, particles) and `notes-raster.md` (fillers, sprite blits) have their insides, and `notes-scenes-b.md` sections 2 and 3 describe the start-up and per-frame pattern these parts share. Models, hooks and runs are in `models/scenes-a/` (README there).

## Summary

- Six 3D parts, all built on the engine's 3DS player: `space2` (0:00 .. 9:00), `room3` (13:00 .. 16:60), `dmoykk2` (16:60 .. 20:63), `hallu` (21:00 .. 24:00 and 25:00 .. 27:00), `piikit2` (24:00 .. 25:00 and 27:00 .. 29:00), `meta1` (29:00 .. 33:00). Every one draws a whole frame.
- The keyframe each part plays: space2 `t`, room3 and hallu `trunc(t * 1.2)`, dmoykk2 `t + 100`, piikit2 `t`, meta1 `10 * (rows since 29:00)` (a step per music row). The FPU runs with truncation and 24-bit precision in all six (control word 0x1c7f, checked in every frame routine).
- hallu and piikit2 alternate; each keeps its own clock from its first start (`t` counts on while the other part runs), and their particles stand still while the part is not drawn.
- hallu: three particle streams that follow animated lights; piikit2: one stream of falling particles and a feedback copy of the previous frame, scaled to the top-left quarter and added at half strength. Both particle models and the feedback blit reproduce the emulator exactly (seed and every particle; every pixel of the blit).
- meta1: five soft balls (Wyvill field, 17^3 grid, cell 45, iso level 0.12) polygonised by marching cubes with Paul Bourke's tables, normals from forward differences, spherical texture coordinates; the Python model reproduces the field, the vertices, the normals, the texture coordinates and the face list of the emulator.
- Dead code in these ranges: a field-warp part that would load `sumu.png` and `biteme.png` (neither is in Hyper.dat), and next-camera routines.

---------------------------------------------------------------------------------------------------------------

## 1. Overview

| part | routines | script entries (capture frame) | keyframe | draws per refresh in the capture |
|---|---|---|---|---|
| space2 | init 0x403dd0, start-up 0x403dec, frame 0x403f68, end 0x404020 | entry 0 at 0:00 (432), end entry 40 at 9:00 (2236) | `t` (0 .. 1803) | 0.843 (50.5 fps): 1205 single, 299 double refreshes |
| room3 | init 0x401ea0, start-up 0x401ebc, frame 0x402040, end 0x4020c0 | entries 45..47 at 13:00 (3083), end entry 54 at 16:60 (3917) | `trunc(t * 1.2)` (0 .. 999) | 0.697 (41.8 fps): 334 x 1, 240 x 2, 6 x 3 |
| dmoykk2 | init 0x4079d0, start-up 0x407a28, frame 0x407bac, end 0x407c60 | entries 52, 53, 55 at 16:60 (3917), end entry 64 at 20:63 (4773) | `t + 100` (100 .. 955) | 0.878 (52.6 fps): 606 x 1, 122 x 2, 1 x 3 |
| hallu | init 0x401390, start-up 0x4013ac, set-up 0x401634, frame 0x4017d8, emitter 0x4018e8, step 0x401c24, end 0x401878 | 65..68 at 21:00 (4776); set-up again entry 70 at 25:00 (5623); end entry 74 at 29:00 (6469) | `trunc(t * 1.2)`, `t` from 21:00 | 0.923 (55.3 fps) 21:00 .. 24:00, 0.919 (55.1 fps) 25:00 .. 27:00 |
| piikit2 | init 0x40213c, start-up 0x402178, set-up 0x4022ac, next camera 0x402424, frame 0x40245c, emitter 0x402544, step 0x402858, end 0x4024fc | 69 at 24:00 (5412); 71..73 at 27:00 (6047); end entry 75 at 29:00 (6469) | `t`, `t` from 24:00 | 1.000 (59.94 fps) 24:00 .. 25:00, 0.993 (59.5 fps) 27:00 .. 29:00 |
| meta1 | init 0x40727c, start-up 0x407318, set-up 0x407440, frame 0x407578, field 0x407698, end 0x407640 | 74..77 at 29:00 (6469), end entry 88 at 33:00 (7317) | `10 * ((order * 64 + row) - 0x740)` (0 .. 2550) | 0.99 (150 frames in 151 refreshes of a hooked run; 8.7) |

Draws per refresh come from `models/scenes-a/rate.py` over `full.ticks`; "1205 single, 299 double" counts the intervals between drawn frames.

What is on screen (the writer's pictures, lyric cards, and the end of frame's flashes, blurs and line jitter over these parts belong to the writer and core scopes):

- **space2**: a flight over a dark green landscape of curved ribs and arches (`kaari*`, `sarvi*`, `taso`, `putki`) under a blue nebula sky (the sky object `lock` with `Orionmos.PNG`), with light flares.
- **room3**: a flight through a tall room with wooden walls, floor and pillars and purple fog.
- **dmoykk2**: a lumpy environment-mapped object turning in front of a photograph of a person in a green coat on a yellow ground (`keltanai.png`).
- **hallu**: a flight through grass blades around a green dome, with three orange streams of glowing particles and light flares.
- **piikit2**: a dark plant of long leaves, with a quarter-size copy of the previous frame added in the top-left corner; at 27:00 a slow close flight along one leaf.
- **meta1**: a blue environment-mapped blob of five metaballs that floats in from the right, next to a photograph of a person in an orange sweater (`metanain.png`).

## 2. The shared pattern

All six start like the parts of notes-scenes-b.md section 2: reset the scene's two transforms (0x4131d4 on scene+8 and scene+0x38, scene[+0x48] = 1.0, scene[+0x5c..+0x64] = 0), camera = scene[+0xa0] (the first camera in the file, `Camera01` in every scene here), set the per-refresh routine (0 except meta1's empty 0x40763c) and the frame routine (0x40128c, 0x40129c: `t = 0`), `scene_environment` 0x4148cc, `camera_activate` 0x41502c, the polygon-list settings (the same values as scenes-b: [0x498a00] = 0, [0x498950] = 0, [0x498a04] = 1, [0x49894c] = 0, [0x455a98] = 1, [0x498a0c] = [0x498a10] = 0, [0x498a08] = 0, list[+0x38] = 1, list[+0x3c] = 7), engine flag 8 on and flag 0x10 off (`engine->vtable[+0x58]`, in all six).

Differences:

| part | clear colour (`+0x44`) | scene_environment result | other |
|---|---|---|---|
| space2 | black | no fog; then flag 2 cleared again explicitly | FOV 76 (overwritten, below); camera[+0x30] = 4000.0 (camera position y, overwritten by the first camera update) |
| room3 | not set: stays the fog colour | fog on (flag 2), colour 0x612b44 = (97, 43, 68), `+0x48(colour, 0.1, 1.0)`, and `+0x44(fog colour)` | scene[+0xd8] = 0 (no particle systems) |
| dmoykk2 | not set | no fog, no distance cue | |
| hallu | black | distance cue on (flag 0x20, `+0x54(1.0, 0.0)`) | particle globals (6.4) |
| piikit2 | black | distance cue on (flag 0x20, `+0x54(0.9, 0.0)`) | FOV 66 (overwritten); camera position zeroed (overwritten); particle globals (7.4) |
| meta1 | not set | no fog, no distance cue | scene[+0x2c..+0x34] also zeroed |

`scene_environment` 0x4148cc: `if scene[+0xc0] (use fog): flag 2 on; engine->vtable[+0x48](colour scene[+0xb4], scene[+0xb8], scene[+0xbc]); engine->vtable[+0x44](same colour) else flag 2 off; if scene[+0xc1] (use distance cue): flag 0x20 on; engine->vtable[+0x54](scene[+0xc4], scene[+0xc8]) else flag 0x20 off`. The colour bytes at scene+0xb4 are B, G, R: room3's 3DS fog colour (0.380, 0.169, 0.267) gives 0x612b44. What the fog and distance cue do to the pixels is in notes-engine.md / notes-raster.md. Values from the snapshots: room3 c0 = 1 (b8, bc) = (0.1, 1.0); hallu c1 = 1 (c4, c8) = (1.0, 0.0); piikit2 c1 = 1 (0.9, 0.0); space2, dmoykk2, meta1 none.

The FOV given with 0x4153a4 (space2 76 degrees, piikit2 66) has no effect: the camera update 0x415128 sets the projection from the camera's FOV track every frame (checked with `hooks_camera.py`: in space2 the camera's cot(fov / 2) at +0xbc is 1.2799 (76 degrees) before the first update and 1.0649 after it).

The per-frame calls are those of notes-scenes-b.md section 3, in this order (space2, room3, dmoykk2):

```
camera->vtable[+8](camera, frame)      // 0x415128: tracks at 'frame', FOV * [0x455a88] (the zoom pulse of the core scope)
scene_update(scene, camera, frame)     // 0x414148: nodes at 'frame', meshes into the polygon lists
engine->vtable[+0x34]()                // clear the z buffer
flush_lists(lists, frame)              // 0x40de88: draw the polygon lists
scene_particles(scene, camera)         // 0x414168: the scene's particle systems (hallu, piikit2)
scene_flares(scene)                    // 0x414180: the lights' glows and flares
writer_draw()                          // 0x405a48
engine->vtable[+0x2c]()                // end of frame: blur, flash, line jitter, zoom pulse, copy to the screen (notes-core.md)
```

hallu swaps the first two calls (z clear before `scene_update`, no difference), hallu and piikit2 first clear the picture with `engine->vtable[+0x30]` (fill with the clear colour, black), dmoykk2 and meta1 first copy a 320 x 200 photograph into the back buffer, piikit2 adds its feedback blit after `scene_flares`, and meta1 replaces `scene_update` by the metaballs (section 8). space2 and room3 clear nothing: their scenes cover the whole screen (space2's sky object `lock` is a box of +-5000 around the flight; room3 is inside the room; no stale pixels show in the capture). In every part the frame is overwritten completely.

The ends (0x404020, 0x4020c0, 0x407c60, 0x401878, 0x4024fc, 0x407640) clear the routines (0x4012bc) and delete the scene (vtable[0](scene, 2)) and the part's own objects (hallu's three particle systems, piikit2's system, meta1's beISO and material). Nothing is left on screen except the last frame, which the next part overwrites (the end-of-frame effects of the core scope act on the next part's frames).

Keyframe tracks: as in notes-scenes-b.md, a track that does not loop holds its last key; the loop rule is in notes-engine.md. All keyframes here are integers (the frame argument of 0x415128 and 0x414148 is an int), so the scenes move in steps of one keyframe per drawn frame; the remake evaluates the tracks at the exact (fractional) keyframe.

## 3. space2 (0:00 .. 9:00)

### 3.1 Routines

```
init 0x403dd0:   space2 = load_3ds(lists [0x45db64], "space2.3ds", 1.0)        -> [0x475c74]
start-up 0x403dec (script, 0:00, frame 432):
    set_routines(per refresh 0, frame 0x403f68)                             // t = 0
    shared pattern; camera [0x475c78] = Camera01
    camera[+0x30] = 4000.0          // no effect (position y, overwritten by the camera update)
    0x4153a4(camera, 76.0)          // no effect (FOV, overwritten)
    engine->vtable[+0x44]({0,0,0,0}); flag 8 on; flag 0x10 off; flag 2 off
frame 0x403f68:
    f = t                                   // [0x475c70]
    if key 'C' ([0x498846], scan code 0x2e): camera = camera[+0x80] or scene[+0xa0]; camera_activate(camera)   // debug key
    camera->vtable[+8](camera, f); scene_update(scene, camera, f); clear z; flush_lists(f); scene_particles; scene_flares; writer; end frame
end 0x404020 (entry 40, 9:00, frame 2236): clear routines; delete scene
```

The scene has only one camera, so the debug key 'C' would select Camera01 again.

### 3.2 The scene (`SPACE2.3DS`, keyframes 0 .. 3000)

Materials: `1` (texture `LAATTA.GIF`), `3` (texture `ORIONMOS.BMP`), `4` (reflection map `ORIONMOS.BMP`), `5` (texture `DOOM.GIF`); objects `putki` (5), `kaari01` .. `kaari08` and `taso` (1), `keskus`, `sarvi`, `sarvi01` .. `sarvi04` (4, environment mapped), `lock` (3, the sky box); lights `Light01`, `valo*` and the flare lights `flash01`, `flash10`, `flash20`, `flash30`, `flash60`. Camera01: 8 position keys (0, 400, 800, 1200, 1600, 2400, 2800, 3000), roll keys (0, 1200, 1600, 2400, 2800), one FOV key. The file has fog and layered fog chunks but no "use fog", so space2 has no fog. Only keyframes 0 .. 1803 are reached. Full dump: `models/scenes-a/dump/SPACE2.3ds.txt` (`dump3ds.py SPACE2.3DS --keys`).

The 3DS names its maps `.GIF` / `.BMP`; Hyper.dat holds them as `.PNG` with the same base name (`laatta.PNG` 64 x 64 indexed, `Orionmos.PNG` 256 x 256 true colour, `Doom.PNG` 64 x 64 indexed; notes-engine.md has the loader).

### 3.3 Time bases

- keyframe = `t` = refreshes since 0:00 (one keyframe per refresh), integer: the remake uses the fractional refresh time.
- No `rand()` calls of its own, no per-frame state.
- The first frames are faded in from black by the writer (command 7 at 0:00, writer scope).

### 3.4 Shortcuts, end, unknowns

Integer keyframes (above); the rest is the engine's renderer (notes-engine.md, notes-raster.md). It ends at 9:00 (entry 40) with the last scene frame on screen; the writer scope covers what comes until 13:00.

## 4. room3 (13:00 .. 16:60)

### 4.1 Routines

```
init 0x401ea0:   room3 = load_3ds(lists, "0room3.3ds", 1.0)                    -> [0x45dc10]
script 45..47 at 13:00 (frame 3083): 0x4062f4 (writer scope), 0x4011d0 (white flash, decay 0.96 per refresh), start-up 0x401ebc
start-up 0x401ebc:
    saved [0x45dc18] = T
    shared pattern; camera [0x45dc14] = Camera01 (of Camera01, Camera02, Camera03)
    set_routines(0, frame 0x402040); flag 8 on; flag 0x10 off      // no clear colour call: it stays room3's fog colour
    scene[+0xd8] = 0
    t = T - saved                                                  // = 0
frame 0x402040:
    f = trunc(t * 1.2)              // fild t; fmul 1.2f; fistp with truncation
    camera->vtable[+8](camera, f); scene_update(scene, camera, f); clear z; flush_lists(f); scene_particles; scene_flares; writer; end frame
end 0x4020c0 (entry 54, 16:60, frame 3917): clear routines; delete scene
0x402008 (camera = next camera, wrapping): no caller (dead)
```

The keyframe formula was checked with `hooks_frames.py` from snapshot f3083: t = 4 gives keyframe 4 (4.8 truncated), t = 6 gives 7, t = 12 gives 14. 1.2f is 1.20000005, so no multiple of 5 falls one short.

### 4.2 The scene (`0ROOM3.3DS`)

Materials with maps `SEINA.BMP`, `PLATE.GIF`, `LATTIA.BMP`, `0FLOOR.BMP`, `0REUNA.BMP`, `PYLVAS.BMP`, `SEINA2.BMP`, `RAKO.BMP`, `6.BMP`, `HISSI.BMP` (in Hyper.dat as `.PNG`, 16 x 16 .. 128 x 128, indexed except `RAKO.PNG`, true colour). "use fog" with near 0, far 1000, colour (0.380, 0.169, 0.267). The keyframer header says length 400, but Camera01's tracks go on to keyframe 3200 (21 position keys); keyframes 0 .. 999 are played. Full dump: `dump/0ROOM3.3ds.txt`.

### 4.3 Time bases, shortcuts, end

- keyframe = `trunc(1.2 * t)`, `t` = refreshes since 13:00: the remake uses `1.2 * t` without truncation.
- No `rand()`, no per-frame state.
- The part starts under the writer's white flash (0x4011d0: `engine->vtable[+0x7c](0.96)`, flash value 255 decaying by 0.96 per refresh) and ends at 16:60 with entry 54; the next part (dmoykk2) starts in the same script step, under the writer's command 7 with white (entry 53).

## 5. dmoykk2 (16:60 .. 20:63)

### 5.1 Routines

```
init 0x4079d0:
    dmoykk2 = load_3ds(lists, "dmoykk2.3ds", 1.0)                         -> [0x4809a4]
    photo = new bitmap (0x28 bytes); bitmap_load(photo, "keltanai.png", 0)   // 0x416114
    bitmap_convert(photo, 320, 200, 8)                                     // 0x41704c: 320 x 200, 32-bit pixels   -> [0x4809ac]
script 52..55 at 16:60 (frame 3917): 0x401248 ([0x45db74] = 1: the script's blurs also pulse the zoom), the writer's command 7 with white, end of room3, start-up 0x407a28
start-up 0x407a28: shared pattern; camera [0x4809a8] = Camera01; flag 8 on; flag 0x10 off; t restored to 0 (saved T)
frame 0x407bac:
    f = t + 100
    memcpy(back buffer, photo pixels, 320 * 200 * 4)     // the photograph is the background: rep movsd of 0x3e800 bytes
    camera->vtable[+8](camera, f); scene_update(scene, camera, f); clear z; flush_lists(f); scene_particles; scene_flares; writer; end frame
end 0x407c60 (entry 64, 20:63, frame 4773): clear routines; delete scene (the photo bitmap is not freed)
```

### 5.2 The scene (`DMOYKK2.3DS`, keyframes 100 .. 1000)

One object `Default` (1473 vertices, 2942 faces) with material `MATE`: texture `MOYKYMAP.PNG` (256 x 256 indexed: blue with green-edged rings) and reflection map `MOYKYENV.PNG` (256 x 256 indexed: a yellow-brown sphere picture). Its rotation track has 9 keys; Camera01 has 2 position keys (0, 264) and holds. Full dump: `dump/DMOYKK2.3ds.txt`.

### 5.3 Pictures

`keltanai.png`: 320 x 200 true colour, a photograph of a seated person in a light green coat on a flat yellow ground, filling the screen; copied unchanged every frame (no fade of its own; the writer's and core's flashes act on the finished frame).

### 5.4 Time bases, end

- keyframe = `t + 100`, `t` = refreshes since 16:60.
- The script's 0x401210(64) every 32 rows from 17:16 to 20:48 blurs the frame horizontally (random radius, notes-core.md) and, with [0x45db74] = 1, pulse the camera's FOV through [0x455a88] (core scope); the camera update reads [0x455a88] every frame.
- Ends at 20:63 (entry 64) with the photo and the object on screen; hallu starts at 21:00 with a white flash.

## 6. hallu (21:00 .. 24:00 and 25:00 .. 27:00)

### 6.1 Routines

```
init 0x401390:   hallu = load_3ds(lists, "hallu.3ds", 1.0)                     -> [0x45dbe4]
script 65..68 at 21:00 (frame 4776): 0x401254 ([0x45db74] = 0), 0x4011e4 (white flash, 0.8 per refresh), 0x401260(64) (core scope), start-up 0x4013ac
start-up 0x4013ac:
    reset transforms; camera [0x45dbe8] = Camera01 (of Camera01..03)
    for i in 0..2:
        sys[i] = new particle system (0x110 bytes, ctor 0x4138c0)          -> [0x45dbec], [0x45dbf0], [0x45dbf4]
        sys[i][+0xa0] = 1000 (most particles); reset_transform(sys[i] + 8)
        light[i] = scene->vtable[+0x14](scene, "particle0i")                 -> [0x45dbf8], [0x45dbfc], [0x45dc00]
        sys[i][+0x88] = light[i]
        light[i][+0xe0] *= 5.0; light[i][+0xe8] |= 4                        // flare size x5; flare light without glow (6.3)
        set_emitter(sys[i], 0x4018e8)   (0x41399c: sys[+0x108]); set_step(sys[i], 0x401c24)   (0x4139a4: sys[+0x10c])
    scene[+0xd8] = sys0; sys0[+0x80] = sys1; sys1[+0x80] = sys2             // the scene's particle-system list
    saved [0x45dc0c] = T
    set-up 0x401634
set-up 0x401634 (also script entry 70 at 25:00, frame 5623):
    set_routines(0, frame 0x4017d8); scene_environment; camera_activate; polygon-list settings
    engine->vtable[+0x44]({0,0,0,0}); flag 8 on; flag 0x10 off
    particle_wind(lists, target (0, 0, 0), k 0.01)      // 0x40e348: [0x4988f8..0x498900] = target, [0x4988f4] = k
    particle_gravity(lists, (0, -1.0, 0))               // 0x40e328: [0x498904..0x49890c]
    t = T - saved                                       // refreshes since 21:00, also at 25:00
frame 0x4017d8:
    f = trunc(t * 1.2)
    engine->vtable[+0x30]()                             // fill the picture with the clear colour: black
    camera->vtable[+8](camera, f); clear z; scene_update(scene, camera, f); flush_lists(f)
    scene_particles(scene, camera)                      // the three systems: emit, step, draw (6.3)
    scene_flares(scene); writer; end frame
end 0x401878 (entry 74, 29:00): clear routines; delete scene and the three systems
0x401860 ([0x45dc04] = 1, [0x45dc08] = t) and 0x4017a0 (next camera): no caller
```

Checked with `hooks_frames.py`: at 21:00 t = 2 gives keyframe 2, t = 6 gives 7, t = 11 gives 13; at 25:00 (snapshot f5623) the first frames have t = 849, 850 and keyframes 1018, 1019: hallu's clock ran on during piikit2 (21:00 to 25:00 is 847 refreshes).

### 6.2 The scene (`HALLU.3DS`, keyframes 0 .. 1300 in the header)

Materials `1` (`RUOHO.BMP`, two sided), `GREEN` (`0IKKUNA.BMP`), `2` (`MARMORI2.GIF`), `KUPOLI` (reflection map `ENVGREEN.BMP`); about 37 grass-blade objects `hallu*`, `kupoli` (the dome), `putki01`, `putki02`, `obu`, `door*`, `pohja`, `antenni`; lights `flash*`, `glow*` and `particle00`, `particle01`, `particle02` (position keys 0 .. 1900); cameras Camera01..03 (Camera01: position keys 0, 270, 550, 700, 950, 1200, 1450, 1900). The file has "use distance cue" (distance cue 0 .. 1000). Keyframes 0 .. 1524 are played (21:00 .. 24:00: 0 .. 762; 25:00 .. 27:00: 1016 .. 1524). Full dump: `dump/HALLU.3ds.txt`.

### 6.3 The particles

A particle is 0x44 bytes from the engine's pool ([0x4988bc], 8192 particles; 0x40e22c allocates, 0x40e1ec frees):

```
+0 next, +4 previous, +8 pos[3], +0x14 vel[3], +0x20 acc[3] (always 0 here), +0x2c B, +0x2d G, +0x2e R (bytes),
+0x30 life (int), +0x34 left (int), +0x38 mass s, +0x3c 1/s, +0x40 size
```

Each drawn frame `scene_particles` runs, for sys0, sys1, sys2 in turn, the emitter and then the step (so new particles take their first step in the frame they are born).

```
emitter 0x4018e8(sys):
    once: base = (R 100.0, G 40.0, B 25.0)  ([0x45dbd0], [0x45dbd4], [0x45dbd8]; flag [0x45dbe0] |= 1)
    sys.pos (+0x2c) = sys.light.pos (+0x2c)              // the light's position at this keyframe
    n = trunc(dt * 1.0)
    repeat n times while sys.count (+0x9c) < sys.max (+0xa0):
        p = pool_alloc(); link p at the head of sys.list (+0x98); sys.count++
        r_c = (rand() % 1000) * 0.4 * 0.002 - 0.4        for c = R, G, B in that order (3 calls)
        colour_c = clamp(trunc(r_c * 128 + base_c), 0, 255)
        p.pos = sys.pos; p.acc = 0
        p.vel = ((rand() % 1000) * 0.01 - 5) for x, y, z   (3 calls)
        s = (rand() & 0xffff) / 65536 + 4.1; p.s = s; p.inv = 1 / s
        p.life = p.left = 200
        p.size = (rand() % 1000) * 0.005 + 3.0
step 0x401c24(sys):
    grow = 1.02 ^ dtf
    for p in sys.list:
        p.left -= dt
        if p.left <= 0: unlink, pool_free(p), sys.count--; continue
        a = gravity [0x498904] + p.acc
        p.vel += a * dtf
        p.vel += (wind [0x4988f8] - p.vel) * k [0x4988f4] * p.inv     // once per drawn frame, not scaled by dt
        p.pos += p.vel * dtf
        p.pos += a * dtf * dtf * 0.5
        p.size *= grow
        draw_particle(p)                                             // 0x415f10
```

The three lights themselves: their names do not start with "glow", "flare" or "flash", so the loader left them without a flare type (+0xe8 = 0, +0xe0 = 1.0; notes-engine.md 4.2). The start-up makes them flare lights (+0xe8 = 4) without the glow sprite (0x414180 tests only bit 1 for the glow, at 0x4144c9), and with engine flag 8 on 0x414180 draws the lens elements of every flare light whose size on screen (0x4144db: a projected size x +0xe0 x the fog factor) is above 10 (0x414573 .. 0x41458e; no test of the type there), so each particle stream carries a lens flare of 5 times the usual size, in the light's colour: particle00 (255, 180, 79), particle01 (92, 243, 180), particle02 (180, 180, 180) (snapshot f5412). These are the coloured hexagons that follow the streams in the capture.

Eight `rand()` calls per particle. Colours: R 48 .. 151, G 0 .. 91, B 0 .. 76 (orange to red). Speeds +-5 units per second (dtf is seconds of 70 refreshes), gravity 1 unit/s^2 downwards (-y), size 3 .. 8 growing by 2 % per 70 refreshes, life 200 refreshes, so each system holds about 200 particles at a time (the cap of 1000 is never reached).

`draw_particle` 0x415f10 (engine): view transform, near / far test, projection, z test of the centre against the z buffer (`engine->vtable[+0x68]`), then a sprite of the particle material [0x498910] (texture `Particle.png`, 16 x 16, 8 bits per texel, the value is the grey level), centred on the projected point, width = height = `2 * size * projection / z`, drawn with blit mode 3: per channel `dest = min(255, dest + min(255, ((c >> 2) * texel) >> 5))` where `c` = colour * left / life (truncated) and texel 0 is skipped (raster 0x436563; the table at 0x49ca18 is `T[r][v] = min(255, (r * v) >> 5)`, checked in snapshot f5412). So a particle adds `texel * colour / 128` (saturating) and fades out linearly over its life. The remake evaluates this with float colour: `dest += texel * colour * (left / life) / 128`, clamped.

### 6.4 Time bases

- keyframe = `trunc(1.2 * t)`, `t` = refreshes since 21:00 (also during 25:00 .. 27:00).
- Particles: stepped per drawn frame with `dt` and `dtf`; the drag term is applied once per frame without `dt`, so their paths depend on the frame rate (0.923 draws per refresh at 21:00 .. 24:00, 0.919 at 25:00 .. 27:00). The emission count, life and colours are exact in refreshes. While piikit2 runs (24:00 .. 25:00) the systems are not stepped: the particles stand still and continue at 25:00; the first `dt` at 25:00 is 1 or 2 refreshes (refreshes since the last drawn frame of piikit2), not the length of the break. The emitter positions follow the lights, which jump with the scene clock.
- `rand()`: 8 calls per emitted particle, about 1 particle per refresh per system. Other routines call `rand()` 201 or 202 times between two hallu frames in its first refreshes (measured from the seeds): the end of frame's line jitter, 200 calls per frame while it runs (started by 0x401260(64) at 21:00), and its blur (notes-core.md). So the particle sequence depends on the frames drawn; the remake replays the whole program's sequence from the capture's seed (models/core/seed.py) to get the same particles, at the capture's frame times.
- Particle globals (wind target 0, k 0.01, gravity (0, -1, 0)) are set by hallu's set-up; piikit2 sets other values, and the last set-up decides what later parts see (7.4).

### 6.5 Shortcuts

The particle sprite is a nearest-neighbour blit of an 8-bit bitmap at integer positions; the colour is reduced to 6 bits (`c >> 2`) and the product truncated. The remake draws a filtered, sub-pixel sprite with the continuous colour. The z test is done for the particle's centre only (the whole sprite is drawn or not): a visible quirk worth keeping (particles pop when their centre passes behind geometry).

### 6.6 End

At 24:00 (entry 69) piikit2's start-up replaces the routines; at 25:00 entry 70 runs hallu's set-up again; at 27:00 entry 71 runs piikit2's set-up. hallu's end 0x401878 runs at 29:00 (entry 74), when meta1 starts.

## 7. piikit2 (24:00 .. 25:00 and 27:00 .. 29:00)

### 7.1 Routines

```
init 0x40213c:  piikit2 = load_3ds(lists, "piikit2.3ds", 1.0)  -> [0x45dc30]; prev = new bitmap (0x416110)  -> [0x45dc3c]
static ctor 0x4020f0: blit struct B at 0x45dc40: +0 bitmap 0, +0x18 scale 1.0, +0x28 alpha 1.0, +0x2c mode 2, +0x34, +0x38 (u0, v0) = 0, +0x3c, +0x40 (u1, v1) = 1.0
start-up 0x402178 (script 69 at 24:00, frame 5412):
    reset transforms; camera [0x45dc34] = Camera01; camera position = (0, 0, 0)   // overwritten by the camera update
    B.bitmap = prev; prev.width = 320, prev.height = 200, prev.type (+0xc) = 8 (32-bit), prev[+0x18] = 0
    B.x (+8) = 80.0; B.y (+0xc) = 50.0; B.w (+0x20) = 160.0; B.h (+0x24) = 100.0; B.mode = 2; B.alpha = 0.5
    saved [0x45dc84] = T
    sys = new particle system, max 1000 -> [0x45dc38]; scene[+0xd8] = sys; emitter 0x402544, step 0x402858
    set-up 0x4022ac
set-up 0x4022ac (also script 71 at 27:00):
    set_routines(0, frame 0x40245c); scene_environment; camera_activate; polygon-list settings
    0x4153a4(camera, 66.0)                               // no effect (FOV track)
    engine->vtable[+0x44]({0,0,0,0}); flag 8 on; flag 0x10 off
    particle_wind((0, 0, 0), 0.01); particle_gravity((0, 40.1, 0))
    t = T - saved                                        // refreshes since 24:00, also at 27:00
script 72, 73 at 27:00: 0x402424 twice: camera = camera[+0x80] (next), camera_activate   -> Camera03
frame 0x40245c:
    f = t
    engine->vtable[+0x30]()                              // clear to black
    camera->vtable[+8](camera, f); scene_update(scene, camera, f); clear z; flush_lists(f)
    scene_particles(scene, camera); scene_flares(scene)
    prev.pixels = engine->vtable[+0x14]()                // the other buffer: the frame shown last
    engine->vtable[+0x64](&B)                            // the feedback blit (7.3)
    writer; end frame
end 0x4024fc (entry 75, 29:00): clear routines; delete scene and the system
```

Checked: at 24:00 keyframe = t (t = 2 .. 7 give 2 .. 7); at 27:00 (snapshot f6047) t = 636, 637 give keyframes 636, 637: piikit2's clock ran on during hallu.

### 7.2 The scene (`PIIKIT2.3DS`, keyframes 0 .. 1400)

Materials `1` (`KUVIO.GIF`, 256 x 256: a grey-brown cellular pattern), `RUOHO` (`RUOHO.BMP`, two sided), and `ENVGREEN` as reflection map; the plant's leaves; Camera01 (position keys every 100 keyframes to 1300), Camera02, Camera03 (keys 0 .. 1400, roll keys 0, 400, 1000, 1200). Played: Camera01 keyframes 0 .. 210 (24:00 .. 25:00), Camera03 keyframes 635 .. 1056 (27:00 .. 29:00). "use distance cue". Full dump: `dump/PIIKIT2.3ds.txt`.

### 7.3 The feedback blit

`engine->vtable[+0x64]` is 0x40cb68, which for a struct with a bitmap goes to 0x425738 (raster scope). With B's values:

```
x0 = B.x - B.w * B.scale * 0.5 = 0,   x1 = B.x + B.w * B.scale * 0.5 = 160
y0 = B.y - B.h * B.scale * 0.5 = 0,   y1 = 100
texture rectangle (u0, v0) .. (u1, v1) = (0, 0) .. (1, 1) of prev; the bitmap's extent is (width - 0.5, height - 0.5) = (319.5, 199.5)
du = trunc(319.5 * 65536 / 160) = 130867, dv = trunc(199.5 * 65536 / 100) = 130744      // 16.16 texel steps per pixel
mode 2 with a 32-bit bitmap -> span 0x436c15: a = trunc(B.alpha * 64) = 32
for each pixel (x, y) in [0, 160) x [0, 100):
    sy = (y * dv) >> 16;  sx = (x * du) >> 16;  sx' = ((x + 1) * du) >> 16       // nearest neighbour
    if prev[sy][sx] != 0:                  // the zero test reads the texel at u ...
        s = prev[sy][sx']                  // ... but the colour is read after the step: the next texel
        dest_c = min(255, dest_c + ((s_c * a) >> 6))   for c = R, G, B   (table 0x498a18: T[a][v] = (a * v) >> 6)
```

Checked: `hooks_feedback.py` dumps the back buffer before and after the blit and the source frame; `feedback.py` reproduces all 16000 pixels of each of three frames (snapshot f6047) exactly. Without the next-texel read about 14000 of them differ.

So every frame adds half of the previous finished frame (including its writer overlays and its own top-left copy), shrunk to the top-left quarter: a recursive tunnel of quarter-size copies, each half as bright, in the top-left corner. It is drawn after the particles and flares and before the writer. The first piikit2 frame at 24:00 shows a shrunk copy of hallu's last frame; at 27:00 the copy shows hallu's last frame for one frame too.

The remake keeps the previous output frame and adds it at half strength with filtered minification (the original takes nearest texels about every second pixel and row, shifted by one source pixel to the right by the next-texel read: half a pixel of the copy, which the remake can drop). Per drawn frame and frame-rate dependent: at 59.94 draws per second (piikit2 draws at almost every refresh) the copy lags one refresh.

### 7.4 The particles

```
emitter 0x402544(sys):
    once: base = (R 25.0, G 45.0, B 28.0)  ([0x45dc1c], [0x45dc20], [0x45dc24]; flag [0x45dc2c] |= 1)
    n = trunc(dt * 2.0)
    repeat n times while sys.count < 1000:
        allocate and link as hallu
        r_c = (rand() % 1000) * 0.01 * 0.002 - 0.01      for R, G, B (3 calls)
        colour_c = clamp(trunc(r_c * 128 + base_c), 0, 255)          // (23..26, 43..46, 26..29): dark green
        p.pos = ((rand() % 1000) - 500, -1000.0, (rand() % 1000) - 500)   (2 calls: x, then z)
        p.acc = 0
        p.vel = ((rand() % 1000) * 0.01 - 5) for x, y, z  (3 calls)
        s = (rand() & 0xffff) / 65536 + 1.1; p.s = s; p.inv = 1 / s
        p.life = p.left = 900
        p.size = (rand() % 1000) * 0.005 + 8.0
step 0x402858: as hallu's with grow = 1.14 ^ dtf
```

Ten `rand()` calls per particle. The particles start on a 1000 x 1000 square at y = -1000 (scene units, not attached to anything) and fall towards +y under gravity 40.1 units/s^2 with drag towards rest. Two are born per refresh until the cap of 1000 (after 500 refreshes of piikit2's drawn time); then new ones are born only as the oldest die (life 900). Their colour is so dark (about 25 / 128 of the sprite) that they are faint. Drawn like hallu's (6.3).

Particle globals: piikit2's set-up at 27:00 (entry 71) is the last call of 0x40e348 / 0x40e328 before tvfin, so tvfin's particles (notes-scenes-b.md section 6.4) run with wind target (0, 0, 0), k = 0.01 and gravity (0, 40.1, 0), unless a part in between sets them again (the only other callers are 0x4067b6 / 0x4067da, outside this scope, and the engine's defaults 0x40dcb2 / 0x40dcd5).

### 7.5 Time bases

- keyframe = `t`, `t` = refreshes since 24:00 (also during 27:00 .. 29:00).
- Feedback: per drawn frame (1.000 draws per refresh at 24:00, 0.993 at 27:00).
- Particles: as hallu; 10 `rand()` per particle.

### 7.6 End

At 25:00 hallu's set-up takes over (particles frozen); at 29:00 entries 74, 75 end hallu and piikit2 and meta1 starts (with a red flash of the writer, command 7 with colour 0xff0032).

## 8. meta1 (29:00 .. 33:00) and the metaballs (beISO)

### 8.1 Routines

```
init 0x40727c:
    meta1 = load_3ds(lists, "meta1.3ds", 1.0)                              -> [0x480880]
    mat = new material (0x30 bytes, ctor 0x419470)                         -> [0x48088c]
    material_texture(mat, "isomap.png")   (0x4194e0: mat[+0x24])
    material_reflection(mat, "envi2.png") (0x419500: mat[+0x2c])
    mat[+0x1c] = 8; mat[+0x20] = 0x45; mat[+0x21] = 0          // face type and second type byte copied to every face
    photo = bitmap "metanain.png" converted to 320 x 200, 32-bit    -> [0x480894]
script 74..77 at 29:00 (frame 6469): end hallu, end piikit2, 0x401248 ([0x45db74] = 1), start-up 0x407318
start-up 0x407318:
    camera [0x480884] = scene[+0xa0]
    iso = new beISO (0x1d8 bytes): ctor 0x419550(iso, N = 16, cell = 45.0, 0)      -> [0x480888]
    meta = scene->vtable[+0x14](scene, "meta")                                    -> [0x480890]  ("no object found" otherwise)
    reset_transform(iso + 8); iso.pos (+0x2c) = 0; iso[+0x8c] = scene
    iso->vtable[+0x1c](iso, mat)                                 // 0x429a08: set the material
    iso.field_callback (+0x188) = 0x407698                       // 0x419914
    reset transforms of the scene, scene[+0x5c..+0x64] = 0, scene[+0x2c..+0x34] = 0
    saved [0x480898] = T; set-up 0x407440
set-up 0x407440: scene_environment; camera_activate; polygon-list settings; set_routines(0x40763c (ret), frame 0x407578); flag 8 on; flag 0x10 off; t = 0
frame 0x407578:
    f = ((order [0x45db78]) * 64 + row [0x45db80] - 0x740) * 10      // 0x740 = 29 * 64: ten keyframes per row since 29:00
    memcpy(back buffer, photo, 320 * 200 * 4)                         // background
    camera->vtable[+8](camera, f)
    track_eval(meta.position_track (+0x90), f, &iso.pos)              // 0x41bfc0: the blob's centre
    iso->vtable[+0xc](iso, camera)                                    // 0x42d8e4: mesh render; it first calls iso->vtable[+8]
                                                                      //   (0x41aa6c: field, then polygonise) as [0x455a98] = 1
    clear z; flush_lists(f); writer; end frame
end 0x407640 (entry 88, 33:00, frame 7317): clear routines; delete scene, iso, material
0x407540 (next camera): no caller
```

The scene is not updated (no `scene_update`): the object `meta` (a box of about 400 units, 8 vertices, material `META` without maps) is never drawn; only its position track is used. Checked with `hooks_meta.py`: the keyframe passed is 0 at 29:00, 10 at 29:01, 20 at 29:02 (music position read in the frame routine).

### 8.2 The scene (`META1.3DS`)

`meta` position keys (3DS coordinates, the engine swaps y and z): 0 (670, -530, 76.6), 240 (156.2, -491.9, 23.4), 480 (-154.7, -327.0, 68.4), 2400 (-154.7, -288.9, 68.4; ease out 0.5), 2560 (48.3, -796.4, 68.4; tension 0.32, continuity 0.04, ease out 1.0). Camera01 fixed at (30, -930, 0) looking at (-20, 170, 0), FOV 78 degrees, no lights. Keyframes 0 .. 2550 are played (29:00 .. 32:63): the blob enters from the right (29:00 .. 29:48), floats left of the photograph and at 32:48 .. 33:00 comes towards the camera. Full dump: `dump/META1.3ds.txt`.

### 8.3 beISO (0x419470 .. 0x41aa6c, vtable 0x453514)

A beMESH (base ctor 0x428f20) with: vtable +0 destructor 0x41991c, +8 update 0x41aa6c, +0xc render 0x42d8e4 (the generic mesh render), +0x1c set material 0x429a08.

```
ctor 0x419550(iso, N, cell, flag):
    N = clamp(N, 1, 64) = 16           -> +0x178          (points per axis: N + 1 = 17)
    cell = 45.0                        -> +0x170
    half = cell * 0.5 * N = 360        -> +0x17c;  1 / half -> +0x1d4
    +0x1bc = 0.9, +0x1c0 = 0.1 (not used by meta1's callback), +0x1d0 = 1 / (2 * cell) = 1 / 90 (gradient scale)
    [0x56a460] = flag ^ 1 = 1          // which built-in field 0x41aa6c would use without a callback (0x41aae0; 0x41ada4)
    field (+0x180) = (N + 1)^3 = 4913 floats, zeroed;  +0x1c4 = 4913
    mesh (+0x164) = new mesh of 8024 vertices (stride 0x4c) and 8024 faces (stride 0x38)  (0x415630)
    field index of point (x, y, z) = x + 17 y + 289 z
    corner offsets (+0x18c .. +0x1a8) = 289, 290, 1, 0, 306, 307, 18, 17, i.e. corners
        0 (x, y, z+1), 1 (x+1, y, z+1), 2 (x+1, y, z), 3 (x, y, z), 4 (x, y+1, z+1), 5 (x+1, y+1, z+1), 6 (x+1, y+1, z), 7 (x, y+1, z)
    iso level (+0x174) = 0.12
    bounding box +-half; bounding radius (+0x158) = sqrt(3) * half, squared (+0x160) = 3 half^2
    mapping mode (+0x184) = 0; callback (+0x188) = 0
update 0x41aa6c: callback(iso) if set (meta1: 0x407698) else the built-in field; then polygonise 0x41997c
```

Grid point (x, y, z), 0 <= x, y, z <= 16, is at `(-half + cell * x, -half + cell * y, -half + cell * z)` in the object's space (-360 .. 360).

### 8.4 The field (meta1's callback 0x407698)

```
static int A[5], B[5], C[5]                         // 0x48092c, 0x480954, 0x48097c: 0 at start (BSS)
speed tables (ints): SA = 0x455568 {1, 4, -2, 3, 5}, SB = 0x455590 {1, -4, -3, 4, -2}, SC = 0x4555b8 {1, -4, -3, 4, -2}
for i in 0..4:
    A[i] = (A[i] + SA[i] * dt) & 1023;  B[i] = (B[i] + SB[i] * dt) & 1023;  C[i] = (C[i] + SC[i] * dt) & 1023
    a1 = (A + B + C) & 1023;  a2 = (A + C) & 1023;  a3 = (B - C / 2) & 1023        // C / 2 truncated (C >= 0)
    ball[i] = 0.4 * half * (sin(a1 * pi / 512), cos(a2 * pi / 512), sin(a3 * pi / 512))   // 144 * ...; stored at 0x4808f0
R2 = (0.55 * half)^2 = 39204
thr = 0.999 * R2;  a = 4 / (9 R2^3);  b = 17 / (9 R2^2);  c = 22 / (9 R2)     // 0x4808a0, 0x4808b4, 0x4808c8, 0x4808dc (per ball, all equal)
for every grid point p (z outer, then y, then x):
    F[p] = sum over balls with d2 = |p - ball|^2 < thr of (1 - a d2^3 + b d2^2 - c d2)    // Wyvill's soft-object kernel
          (d2 is set to 1e-5 when |d2| < 1e-5)
```

The kernel is 1 at the centre and 0 at distance 0.55 * half = 198. The tables SB and SC are equal and B, C both start at 0, so B = C at all times: `a1 = A + 2B`, `a2 = A + B` (mod 1024) and `a3 = B - trunc(B / 2) = ceil(B / 2)`, which runs from 0 to 512 and drops back to 0 when B wraps. So every ball's third coordinate is `144 * sin(pi * ceil(B / 2) / 512)`, never negative: it rises and falls like `144 * |sin(pi * B / 1024)|`, with a kink (not a jump) when B wraps. The angles are stepped with `dt` and are linear: at the frame drawn at part time `t` (refreshes since 29:00), `A[i] = SA[i] * t mod 1024` (and the same for B, C), as the first frame's `dt` equals its `t` (checked: angles before the update at t = 2 are 1 * speed, after it 2 * speed). The remake uses `A = SA * t`, `B = SB * t` with fractional `t`, taken mod 1024 (the wrap matters for a3, which halves B after wrapping), and `a3 = B / 2` without the rounding up (it moves a3 by at most half a step, 1 / 2048 of a turn).

### 8.5 Polygonisation 0x41997c and vertices 0x41a7fc (marching cubes)

```
scratch: one flag byte per grid point [0x56a374] (bit 1: x-edge vertex made, 2: y-edge, 4: z-edge) and three arrays of
         vertex pointers per point for the x, y and z edges ([0x56a368], [0x56a36c], [0x56a370]); all cleared first
vertices = faces = 0
for z in 0 .. N-2, y in 0 .. N-2, x in 0 .. N-2:          // 15 cells per axis: the last row of cells is never polygonised
    cube = sum of (1 << i) for corners i with F[corner i] < iso (0.12)      // inside = below the level
    edges = EDGE[cube]                                     // 0x457d20: 256 dwords (Paul Bourke's edgeTable)
    for e in 0 .. 11 with edges bit e: vertex on edge e, made once per grid edge (the flags), in edge order
    for each triangle (t0, t1, t2) of TRI[cube] (0x458120: 256 x 16 bytes, 0xff ends; Bourke's triTable):
        face = (vertex[t2], vertex[t1], vertex[t0])        // order reversed
        0x415b30(face); face[+1] = mat[+0x20] (0x45); face[+3] = mat[+0x21] (0)
        face texture coordinates (+0x10 .. +0x24) = the three vertices' (u, v)
mesh.faces (+4) = faces; vertex count +0x1c8, face count +0x1cc
edges: 0 (c0,c1), 1 (c1,c2), 2 (c2,c3), 3 (c3,c0), 4 (c4,c5), 5 (c5,c6), 6 (c6,c7), 7 (c7,c4), 8 (c0,c4), 9 (c1,c5), 10 (c2,c6), 11 (c3,c7)
vertex on the edge from point P1 (value v1) to P2 (v2):
    mu = (iso - v1) / (v2 - v1)
    pos = P1 + mu (P2 - P1)
    g(P) = (F[P + 1] - F[P], F[P + 17] - F[P], F[P + 289] - F[P]) * (1 / 90)       // forward differences
    normal (+0x40) = normalise(g(P1) + mu (g(P2) - g(P1)))     // the length by a table-based 1 / sqrt (table 0x494140)
    u (+0x28) = 4 + 4 * atan2(z, x) / pi
    v (+0x2c) = 4 + 4 * atan2(z, y) / pi        (mapping mode bit 0 set: 4 + 4 * y / half; not used here)
```

The two tables are Paul Bourke's (edge table 0x000, 0x109, 0x203, 0x30a, ...; triangles {}, {0, 8, 3}, {0, 1, 9}, {1, 8, 3, 9, 8, 1}, ...; the edge table is the edge set of the triangle table for all 256 cubes, checked). The cube index is Bourke's too (bit i set when corner i is below the level, that is outside the blob), and the corner numbering is Bourke's turned by 90 degrees about x (Bourke's corner (X, Y, Z) is (x, y, z) = (X, Z, 1 - Y) here, a rotation); the faces take each triangle's vertices in reverse order. The stored normal is the field gradient, which points into the blob (towards the centres, where the field is higher); the engine's lighting and environment mapping use it as stored (notes-engine.md), so the remake has to use the same direction to get the same reflection.

The material gives every face type 0x45 with texture `isomap.png` (128 x 128 indexed: blue nebula-like noise) and reflection map `envi2.png` (128 x 128 indexed: a blue chrome sphere picture); 0x45 = 1 (texture map) | 0x44 (environment mapping), the bits the 3DS loader sets for a texture map plus a reflection map (notes-engine.md 4.3); the captured blob shows both. The second byte (face+3, material+0x21) is 0: none of the shading bits that the loader's 3DS shading values give (1 or 3), so the blob is not lit (the fill mode is material+0x21 | the fog bits, notes-engine.md 8.2; fog is off in meta1). The fillers for these modes are in notes-raster.md. The texture coordinates run from 0 to 8, so the texture repeats 8 times around the blob in each direction, and faces that cross the atan2 seam (z = 0 on the side of negative x, or of negative y for v) interpolate across 8 repeats: a visible streak of compressed texture along the seam in the original.

### 8.6 Shortcuts

- The 17^3 grid (cell 45 in the blob's 720-unit box; kernel radius 198, a single ball's surface at radius 153) gives a faceted surface of 277 .. 672 vertices and 540 .. 1340 triangles (model, every 10th refresh of the part); the remake evaluates the same field (exact formula above) on a finer grid or per pixel, with the gradient computed analytically (the forward differences are a one-sided approximation). Only the region [-360, 315]^3 is polygonised (15 cells per axis). With the model over the whole part (t = 0 .. 849), the surface reaches that limit only in the first 9 refreshes (t = 0 .. 8: the five balls start together at (0, 144, 0) and the field at y = 315 is up to 0.216 > 0.12), so the blob is cut flat on its +y side then; it is off screen to the right under the writer's red flash at that moment. The remake can ignore the limit.
- 1 / sqrt by a 12-bit table (differences up to 2.3e-4 in the normals).
- The blob's position steps once per music row (ten keyframes, about 3.3 refreshes at this tempo); the remake can keep the steps or interpolate between rows (the keyframe is a function of the music position, so `f = 10 * (rows since 29:00 + fraction of the row)` gives the smooth version). The ball motion inside the blob is per refresh.

### 8.7 Time bases, end

- Blob position: music rows since 29:00 (ten keyframes per row).
- Ball angles: refreshes since 29:00 (linear, closed form above).
- No `rand()`.
- Draws per refresh: 1.000 in the part of `full.ticks` written so far (29:00 .. 29:12); in a hooked run from snapshot f6469 (`runs/cam_meta1.camera.txt`) 150 frames in the 151 refreshes 6470 .. 6621 (0.99).
- The script's 0x401210 every 32 rows (29:48 .. 32:16 with 64, 32:48 with 128) blurs the frame horizontally and, with [0x45db74] = 1, pulse the FOV through [0x455a88] (the camera update reads it), so the blob briefly zooms (checked with `hooks_camera.py`: [0x455a88] is 0.8412 in the first frame after the blur at 29:48 (`1 - 0.004 (0.1 z)^2` with the counter z = 63, notes-core.md), 0.8462, 0.8560 in the next ones, and the camera's cot(fov / 2) goes from 1.2349 to 1.5512); the strong one at 32:48 (the frame is a smeared close-up) and the writer's command 6 with colour white at 32:58 (white frames up to 33:00) end the part. It ends at 33:00 (entry 88); the next part starts in the same script step (entry 89, 0x402e50).

## 9. Pictures and textures

All are read from Hyper.dat by name. The 3DS files name their maps `.GIF` / `.BMP`; Hyper.dat has them as `.PNG` with the same base name (the loader's mapping is in notes-engine.md). None is read through palette indices by an effect of this scope: the indexed ones are textures whose colours the renderer looks up (notes-raster.md for how a texel is shaded). So by AGENTS.md every texture gets the 4x upscale, and the two photographs are shown unchanged as full-screen backgrounds.

| file | size, format | kind | use |
|---|---|---|---|
| `keltanai.png` | 320 x 200, true colour | photograph: a seated person in a light green coat, cut out on flat yellow | dmoykk2's background, copied to the whole 320 x 200 picture every frame (5.1) |
| `metanain.png` | 320 x 200, true colour | photograph: a person in an orange sweater and white trousers, cut out on black, on the right half | meta1's background, the same way (8.1) |
| `isomap.PNG` | 128 x 128, indexed | rendered: blue nebula-like speckles | metaballs texture, spherical coordinates 0 .. 8 (8.5) |
| `ENVI2.PNG` | 128 x 128, indexed | rendered: a chrome sphere | metaballs reflection (environment) map |
| `MOYKYMAP.PNG` | 256 x 256, indexed | rendered: blue with green-edged rings | dmoykk2 object texture (UV from the 3DS) |
| `MOYKYENV.PNG` | 256 x 256, indexed | rendered: a yellow-green sphere | dmoykk2 object reflection map |
| `Orionmos.PNG` | 256 x 256, true colour | a nebula picture (blue on black), probably photographic | space2: the sky object's texture and the `sarvi` objects' reflection map |
| `laatta.PNG`, `Doom.PNG` | 64 x 64, indexed | dark green mossy textures | space2 ground, arches, pipe |
| `RUOHO.PNG` | 64 x 64, true colour | rendered: a glowing green net | hallu grass blades, piikit2 leaves (two sided) |
| `ENVGREEN.PNG` | 256 x 256, indexed | rendered: a sphere reflecting a green landscape | hallu dome and piikit2 reflection map |
| `MARMORI2.PNG` | 128 x 128, indexed | stone (photographic) | hallu |
| `0IKKUNA.PNG` | 64 x 64, indexed | a lit window grid | hallu material `GREEN` |
| `KUVIO.PNG` | 256 x 256, indexed | rendered: a grey-brown cellular pattern | piikit2 |
| `SEINA.PNG`, `SEINA2.PNG`, `PLATE.PNG`, `LATTIA.PNG`, `0FLOOR.PNG`, `0REUNA.PNG`, `PYLVAS.PNG`, `HISSI.PNG`, `6.PNG` | 64 x 64 .. 128 x 128, indexed | wood, stone and metal panels; `6.PNG` a hexagonal tile on black; `HISSI.PNG` a grooved panel | room3 walls, floor, pillars, lift |
| `RAKO.PNG` | 16 x 16, true colour | a small grey sphere | room3 |
| `Particle.png` | 16 x 16, indexed with a grey palette (index = level) | rendered: a soft round spot | the particle sprite of hallu and piikit2 (6.3): main loads it at start-up into the material [0x498910] (0x40e2dc, texture via 0x4194e0); the blit reads the byte, which equals the grey level |

Generated in this scope: nothing (the metaball mesh is generated every frame from the formulas in 8.4 and 8.5).

## 10. Dead code in these ranges

- **The "sumu" part** (0x402adc .. 0x402dce, in piikit2's range): init 0x402adc would load `sumu.png` (loader argument 1) into [0x45dc90] and `biteme.png` into a 320 x 200 32-bit bitmap [0x4708d4], and fill a blit struct at 0x470890 (+8 = 160.0, +0xc = 100.0, +0x20 = 320.0, +0x24 = 200.0, mode 1; static ctor 0x402a90); start-up 0x402b88 (per-refresh 0x402bc4 = `ret`, frame 0x402d94, then 0x4179e0 on the sumu bitmap); end 0x402bac. The frame 0x402d94 would warp `sumu.png` into the back buffer with 0x402bdc and draw the biteme bitmap over the whole screen with blit mode 1. 0x402bdc fills a grid of 41 x 26 points (x = -20 .. 20, y = -13 .. 12: one point per 8 x 8 block of 320 x 200, relative to the centre): `q = 15 * sin(0.001 * t * sin(0.01 * t)) + 5`, per point `r = sqrt(x^2 + y^2)`, `phi = atan2(y, x)` (0x417d81), `d = (r + q) * 0.9 * (sin(0.2 r + 0.02 t) + 3)`, `s = (sin(2 phi + 0.03 t) + 3) * d * 0.2`, texture position `(trunc(x * s * 65536) << 8, trunc(y * s * 65536) << 8)` into 0x46d698 and shade `(trunc(5 s), 0 if negative, 127 if above 123) << 24` into 0x46f7e8, drawn with the grid mapper 0x417db4 / 0x417d0c (the mapper of fil / blob, notes-scenes-b.md section 4.5). Neither file is in Hyper.dat, and nothing calls 0x402adc, 0x402b88 or 0x402bac: the part was cut.
- Next-camera routines 0x402008 (room3), 0x4017a0 (hallu), 0x407540 (meta1) and hallu's 0x401860: no callers. piikit2's 0x402424 is used (script 72, 73).
- space2's debug key 'C' cycles cameras (only one camera in the scene).

## 11. What was verified, and how

| check | how | result |
|---|---|---|
| keyframe formulas, clocks, FPU mode | `hooks_frames.py` (frame routine entry: t, T, dt, music position, FPU control word; camera update argument) from snapshots f432, f3083, f3917, f4776, f5412, f5623, f6047 | all as written; control word 0x1c7f (truncation, 24-bit precision) in every frame routine |
| meta1 keyframe and ball angles | `hooks_meta.py` from f6469 | keyframe = 10 * rows; angles = speed * t |
| hallu particles | `hooks_particles.py` + `particles.py` from f4776: for each emission / step pair the model starts from the dumped list, seed and dt and must give the dumped list after the step | 153 pairs: seeds equal, particle counts, colours and lives equal, positions, velocities and sizes within 5.6e-7 relative |
| piikit2 particles | the same from f5412 | 27 pairs, within 5.0e-7 relative |
| metaballs | `hooks_meta.py` + `metaballs.py` from f6469: ball centres and field from the dumped angles; marching cubes on the dumped field | 29 frames: field within 1.9e-6, vertex positions within 6.3e-5, normals within 2.3e-4 (table 1 / sqrt), texture coordinates within 8.2e-7; vertex order, vertex count and face list identical |
| marching cubes tables | `metaballs.py` reads them from the program | edge table = edge sets of the triangle table for all 256 cubes |
| blend tables | snapshot f5412 | 0x498a18: `(a * v) >> 6`; 0x49ca18: `min(255, (r * v) >> 5)`, all entries |
| camera FOV and position set-ups; zoom pulse | `hooks_camera.py` from f432 and f6469 | overwritten by the first camera update; meta1's FOV follows [0x455a88] after 0x401210 |
| piikit2 feedback blit | `hooks_feedback.py` + `feedback.py` from f6047: back buffer before and after the blit and the source frame | 3 frames, all 16000 pixels exact |

Not verified: the particle sprite's size and position on screen (engine), the renderers (engine and raster scopes).

## 12. Open questions

- mat[+0x1c] = 8 in meta1's material: not read by the routines of this scope; the loader's flags there are 0x20 two-sided, 0x40 face map, 0x88 "feedback" materials, and the engine's sprite materials have 0x18 (notes-engine.md 4.3, 9), so 8 is probably part of the additive or feedback handling (a guess).
- room3 leaves the clear colour at its fog colour; no part of this scope clears with it afterwards, but a later part that calls `engine->vtable[+0x30]` without setting a colour would get it (dmoykk2 and meta1 copy photographs; hallu and piikit2 set black).
