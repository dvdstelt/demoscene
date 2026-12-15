# Hyperventilation remake: shared brief for everyone writing code in `hyper/remake`

*Hyperventilation* by Byterapers Inc (Remedy 1998, 2nd in the PC demo competition; code Mr.Sex and Gurdan, graphics Mistral, Mike and Jate, music Yolk and Legend of CNCD; MIDAS Sound System 0.7 beta 1) is remade in C++20 / SDL3 / OpenGL 3.3 core. The goal: **the same as the original, but much sharper**. Same motion, timing, composition, colours and music as the original, rendered at any resolution in true colour.

The original has been reverse engineered. Read the notes before writing code:

- `hyper/re/NOTES.md` (the program, Hyper.dat, the main loop, the script), `PARTS.md` (the parts with their records, music positions, counters and script entries), `notes-core.md` (main, the clock, the script, the frame-wide effects, the pictures, the video class and its end of frame);
- `hyper/re/notes-*.md` for the rest: `engine` (the 3DS loader, keyframer, camera, lights, scene update, polygon lists, particles, flares), `raster` (the polygon fillers and blits: how every pixel's colour is made), `writer` (the overlay: photographs, lyric cards, credits, flashes, noise), `scenes-a` (space2, room3, dmoykk2, hallu, piikit2, meta1), `scenes-b` (fil, blob, ball2, tvfin), `fx2d` (forcemap, holemap, mulju, mefis, metamap), `music`. Every routine is pseudo-C with exact constants, checked against the emulator; the Python models in `hyper/re/models/<scope>/` give exact reference values;
- `AGENTS.md` in the repository root (the rules).

## Fidelity rules

- Keep: timing, motion paths, camera, composition, colours, and the visible quirks that are part of the look (each notes file lists them and says which ones a remake may drop or evaluate exactly).
- Evaluate exactly instead of copying low-resolution shortcuts: 8x8-block grids become per-pixel evaluation; lookup tables that follow a formula become the formula; affine or 16-pixel perspective spans become perspective-correct interpolation; integer and fixed-point coordinates become floats; nearest-neighbour texel reads become filtered reads; 64-level fog and 64-step shading become continuous; repeated box blurs become Gaussians of the same variance; polygon edges are anti-aliased.
- **The FPU**: the original runs with 24-bit precision and truncation (control word 0x1c7f). Evaluate in float/double as written; do not imitate the truncation unless a part's notes say a visible result depends on it.
- **Keep the original's grain.** Noise, dither and halftone patterns (mefis's 8x8 dot cells, the writer's noise frames) are drawn with one cell per original pixel or cell, not finer. Smooth what is smooth in the original (gradients, light, motion); keep what is grainy.
- Drop artefacts that only exist because of 320 x 200 / 8 bits per channel (truncation steps, aliasing, carries between packed values, one-pixel offsets), but never change what a viewer would describe as the content.
- Nothing from the originals may be copied into the source: read every table, picture, mesh and parameter at run time: `c.exe->u8/u16/u32/f32/f64/cstr/bytes/span(addr)` (`src/exe.h`, linear addresses as in the notes) and `c.exe->file(name)` for Hyper.dat's files (names ignore case). **Read the file names from the exe** (the strings the routines pass, by address: `c.exe->cstr(addr)`), so the source holds addresses rather than the demo's strings. Code constants (multipliers, loop counts, addresses, offsets, format constants) may appear in the source, and so may values measured from the capture.
- The song-lyric pictures are drawn from their own pixels at run time; never transcribe their text anywhere (code, comments, notes, messages).

## Time

**The clock is the screen refresh of the original.** `render(c, r)` gets `r` = a fractional record number of the capture: record k of `hyper/re/full.frames` is on screen from program time (k + 1) / 59.94048 s (the 320 x 240 VESA modes refresh at 59.94 Hz). Music time t = 0 is record 431; playback, `--start`, `--shots` and `--video` work in seconds of music time and convert (`c.music->refreshOf(t)`); `--refshots R1,R2` renders records directly, for comparing with the capture.

The original's main loop draws one picture per pass: a pass reads the music position and handles the sync value that came, waits until the refresh counter [0x45dba0] differs from the previous pass's (the retrace where it becomes c, the pass's iteration), calls the part's frame routine, then the writer's per-frame draw and the end of frame (drawn by the framework over your scene, below), then runs the script entries its read has reached; the next pass starts at once. The capture's machine drew 0.56 to 1.0 frames per refresh, so c grows by 1 to 3 from pass to pass, and each picture came on screen 0 to 3 records after record c + 432. **The remake follows the capture's schedule pass by pass** (`src/hyper/frame_steps.h`, made by `tools/frame_steps.py` from `full.clock` and `full.ticks`, values measured from the capture): for each of its 9,734 passes the counter c, the refreshes since the previous pass (dt), the instant of its position read and the record from which the capture shows its picture. A whole record shows exactly the pass the capture shows there; between two pictures the clock runs evenly from the one pass's counter to the next. The running order (`src/hyper/timeline.*`) works out every run of every part from the script and the music on that schedule:

| what | in the remake |
|---|---|
| the run being drawn | `c.seg`: `scene`, `part` (the run's number in PARTS.md), `routine` (the start-up or set-up routine that began it), `frame` (the frame routine), `start`, `stop`, `end` (records), `firstPass`, `lastPass` (the passes whose frame routine is this part's), `base`, `entry` |
| the passes | `c.timeline->passes()`: per pass `c` ([0x45dba0] at its frame-routine call), `dt` ([0x498948]), `read` (record scale instant of its position read), `shown` (the first record that shows its picture) |
| the iteration of record r | `c.iteration(r)`: the counter c of the pass on screen at a whole record, linear between two pictures shown; held at the run's last pass after it |
| the part's counter [0x45db9c] | `c.counter(r)` = `c.iteration(r)` − `c.seg->base`, the base measured from the capture (a start-up that loads for a while resets the counter a refresh or two after the pass that runs it): the counter at the frame-routine call, 0 or 1 in a run's first picture; a run that resumes a part (hallu at 25:00, piikit2 at 27:00, ball2 at 40:50) keeps the base of the part's first run |
| [0x498948] / [0x498944] | per pass `dt` and dt / 70 (`kPartSeconds` per refresh) |
| per-frame state | `c.frameAt(r)`: the pass on screen, the refreshes since its counter and the fraction of the way to the next pass (0 at the run's last pass) |
| the previous frame | `c.previousFrame(r)`: the record whose picture is the previous pass's, at the same fraction of the way (piikit2's feedback, tvfin's screens) |
| the script | `c.timeline->script()`: every entry with `order`, `row`, `pos`, `type`, `routine`, `arg[3]`, the `pass` that runs it (the first whose read has reached `pos`), that pass's `iteration` and `record` (the first record that shows a picture drawn after it) |
| the music | `c.music->rows` (`order`, `row`, `sync`, `at`: the tick's instant on the record scale), `c.music->syncs` (value, at), `c.music->positionAt(at)`, `c.music->scriptPosAt(at)`; `c.readAt(r)`: the instant of main's read ([0x45db78], [0x45db80]) that the picture at r sees |
| rand() | `c.rands` (`src/hyper/rand_stream.h`): the whole program's sequence; a part that calls rand() registers its calls in `init()` and steps with the seed `c.rands->seedAt(pass)` |
| the capture | record `c.captureRecord(r)` |

**Stepped state.** Where the original steps state once per drawn frame (particles, a camera angle that moves per frame, rand() sequences), step it at the capture's passes with their dt (`c.frameAt(r)`), replay it from the run's start with `TickStepper` (src/demo.h), and blend continuous quantities between pass j and j + 1 by the fraction, so motion is smooth at any refresh rate. **Random numbers** are the original's one sequence (Watcom's LCG, `rand()` 0x40b182): per pass the part's frame routine calls it, then the writer's draw, then the end of frame (blur, line jitter), and metamap's start-up in its script entry. The writer's model replays the whole sequence from the capture's seed at start-up (`src/hyper/writer.cpp`), calling the parts' registered calls in that order, and keeps the seed each pass's frame routine started with: it reproduces the capture's seed at every one of the 9,732 passes `full.clock` logs (`tools/check_writer.py`).

**Seeking.** `render(c, r)` must depend only on `r`: players seek, and shots and videos render records in any order. Check: the frame at a record must be the same after seeking forwards, after seeking backwards and while playing.

## Screen and colour

- The original draws a 320 × 200 true-colour picture (0x00RRGGBB) in lines 20..219 of a 320 × 240 mode; the remake shows the 320 × 200 picture at 4:3. `c.out` is a 4:3 target of any size (bound, cleared to black). "Picture coordinates": x 0..320, y 0..200, top-left origin; the original pixel (x, y) covers [x, x+1] × [y, y+1], its centre is (x + 0.5, y + 0.5); one original pixel is 1.2 times as tall as wide on screen. `c.pictureProj()`, `c.drawTexture(...)`, `c.rect(...)` work in them.
- Colours are display-space floats: an 8-bit value v is v / 255 (no sRGB conversion). The original's blends are 8-bit (`a * v >> 8`, saturating adds): evaluate them as float maths.
- **Your scene draws the part's picture only.** The framework then draws the writer's overlay and applies the end of frame (box blur, white flash, line jitter) over it (`src/hyper/overlay.*`, the `Overlay` in demo.h). The zoom pulse the end of frame gives the next frame's camera is `c.overlay->zoom(c, r)`: the factor [0x455a88] the camera update multiplies the field of view by. The parts that read the previous frame (piikit2's feedback copy, tvfin's TV screens) get the whole previous picture with `c.renderFrame(c.previousFrame(r), target)` (the part, overlay and end of frame as the screen showed it; it nests, with a depth limit).

## Pictures

`src/pictures.h` (`c.pictures`): `picture(file)` (the original decoded as the loader 0x416114 does: indices and palette for palette PNGs, RGBA), `texture(file, repeat)` (its colours, RGBA8), `indexTexture(file)` (a palette picture's indices / 255), `redraw(file)` (the redraw in `hyper/remake/art/<name>.png`, or nullptr), `upscale(file)` / `upscaleTex(file, repeat)` (the 4x upscale `art/tex_<name>.jpg`, or `.png` as 16-bit levels). With `--original-art` the redraws and upscales are nullptr. A scene that draws a picture as it is must work with both. Textures the engine maps and the maps the 2D effects read by value get upscales: the remake still computes every colour from the original's texels and adds the upscale's detail (the difference between the upscale and the original's texels, filtered the same way), as the other remakes in this repository do.

## Layout

- `src/main.cpp` program and options; `src/demo.*` framework (`Scene`, `REGISTER_SCENE`, `Ctx`, `TickStepper`, the target pool, the placeholder, `Overlay`); `src/render.*`, `src/gl.*` GL helpers (`Shader`, `Texture`, `Target`, `Mat4`, `Vec3`; `kCommonGLSL` is prepended to every fragment shader); `src/exe.*` HYPER.exe's image (PMODE/W, unpacked and relocated at 0x400000), Hyper.dat and Hypermmx.xm; `src/image.*` the picture decoder; `src/pictures.*` the pictures and the art switch; `src/player.*` playback; `src/music.*` (and the MIDAS port `xmplay.*`, `gusdev.*`, `gf1.*`) the soundtrack.
- `src/hyper/` the core library: `timeline.*` (the script and the running order), `overlay.*` (the writer and the end of frame), the 3D engine (`engine*.*`), and what several parts share.
- `src/scenes/<scene>.cpp` one file per part, `REGISTER_SCENE(MyScene, "<scene>")` with the scene name `--cues` lists: space2, forcemap, room3, dmoykk2, hallu, piikit2, meta1, holemap, fil, mulju, mefis, blob, ball2, tvfin, metamap.

Scene agents do not edit core files (`src/*.cpp`, `src/*.h`, `src/hyper/*`, `CMakeLists.txt`; others build on them at the same time) unless their brief says so: work around a problem in your own files and report it. Your own helpers go in your scene file or in `src/scenes/<scene>_*.cpp|h`.

## Building and checking (inside the toolbox container "acme303")

Use your own build directory, and build only your own scene files:

```
cd hyper/remake
toolbox run -c acme303 cmake -S . -B build-<you> -G Ninja -DHYPER_PARTS="forcemap"
toolbox run -c acme303 cmake --build build-<you>
toolbox run -c acme303 ./build-<you>/hyper-remake --cues                 # the runs and their records
toolbox run -c acme303 ./build-<you>/hyper-remake --refshots 2400,2400.5 --shotdir <scratch> --shotsize 960x720
toolbox run -c acme303 python3 tools/compare.py <scratch>/cmp.jpg --shots <scratch> 2400 2400.5 [--crop x,y,w,h] [--score]
```

`--no-overlay` draws the parts without the writer's layer and the end of frame, to compare a part with its model. Then look at `cmp.jpg` with the Read tool: left the capture's record, right the remake at that record. Look at zoomed crops too (`--crop`). `HYPER_PARTS` lists basenames in `src/scenes` (and builds `<name>_*.cpp` with them); parts that are not built show a placeholder. `--video out.mp4 --from T0 --to T1` renders a range in seconds of music time at 60 fps; `--bench T0,T1 --shotsize 2560x1920` reports the GPU time per frame; `--window --start T --info` plays from T with the position, part and record in the title. Delete your build directory when you are done.

The capture (`hyper/re/full.frames`, `full.ticks`, `full.script`) shows the original at 300 M instructions per second; the snapshots in `hyper/re/snaps/f<record>.snap` are taken at each part's start-up. The writer's overlay and the end of frame are drawn over the parts in the capture: compare where they are off (PARTS.md and notes-writer.md say when), or expect them. Compare composition, motion, colours and timing, not single pixels, except where the notes say the part was modelled bit-exact (then the model in `models/<scope>/` gives exact values to check against).

## Quality

- Smooth at 60+ fps at 2560 × 1920 on a mid-range GPU; all initialisation of all scenes together under 2 s.
- Anti-aliased edges (MSAA for geometry, or analytic coverage in shaders).
- Portable C++20 (g++, MinGW, MSVC), no new dependencies, no warnings. Every file starts with a comment saying what it draws or provides and which original routines (by address) it ports. Small readable functions.
- Write down in your final message what cannot be exact (it goes into `hyper/remake/README.md`, "Known differences"), and in the scene file what was evaluated exactly instead of the original's shortcut.

## Your final message

Under 300 words: what you built (files, public API), how you verified it (compare sheets, numbers), what differs from the original and why, and what is left.
