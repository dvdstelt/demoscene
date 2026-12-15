# Contrast remake: shared brief for everyone writing code in `contrast/remake`

*Contrast* by Oxygene (Saturne Party 1996, winner of the PC demo competition; code Oxbab, 3D graphics Spiral and Mon, music Clawz of Impact; MIDAS Sound System 0.50a) is remade in C++20 / SDL3 / OpenGL 3.3 core. The goal: **the same as the original, but much sharper**. Same motion, timing, composition, colours and music as the original, rendered at any resolution in true colour.

The original has been reverse engineered. Read the notes before writing code:

- `contrast/re/NOTES.md` (the program, CONTRAST.BIN, the routine map), `PARTS.md` (the nine parts with their records, music positions and sync rows), `notes-core.md` (main, the GIF loader, the palette and its fades, the clock);
- `contrast/re/notes-*.md` for the parts: `intro` (parts 1 and 2), `engine` (the 3D engine the 3D parts share), `scenes` (the 3D parts), `2d` (the 2D parts), `music`. Every routine is pseudo-C with exact constants, checked against the emulator; the Python models in `contrast/re/models/<scope>/` give exact reference values;
- `AGENTS.md` in the repository root (the rules).

## Fidelity rules

- Keep: timing, motion paths, camera, composition, colours, and the visible quirks that are part of the look (each notes file lists them and says which ones a remake may drop or evaluate exactly).
- Evaluate exactly instead of copying low-resolution shortcuts: per-pixel tables that follow a formula become the formula; one sample per two pixels or rows becomes one per pixel; integer and 8.8 coordinates become floats; nearest-neighbour texel reads become filtered reads **in colour** (look each tap's index up in the palette, then blend the colours: never filter indices); stepped palette fades become continuous; polygon edges are anti-aliased.
- **Keep the original's grain.** Noise, dither and texture patterns are drawn with one cell per original texel or pixel, not finer. Smooth what is smooth in the original (gradients, light, motion); keep what is grainy.
- Drop artefacts that only exist because of 320 × 200 / 8 bit (truncation steps, 6-bit palette steps, aliasing, 16-bit carries between packed coordinates), but never change what a viewer would describe as the content.
- Nothing from the originals may be copied into the source: read every table, picture, palette, mesh and parameter at run time: `c.exe->u8/u16/s16/u32/s32/f32/f64/cstr/bytes/span(addr)` (`src/exe.h`, linear addresses as in the notes) and `c.exe->file(name)` for CONTRAST.BIN's files. **Read the file names from the exe** (the strings the routines pass, by address: `c.exe->cstr(addr)`), so the source holds addresses rather than the demo's strings. Code constants (multipliers, loop counts, addresses, offsets, format constants) may appear in the source, and so may values measured from the capture.

## Time

**The clock is the screen refresh of the original.** `render(c, r)` gets `r` = a fractional refresh number counted as in the capture: refresh k is record k of `contrast/re/full.frames` (70.086 per second). The module starts at record 19 (music time 0); playback, `--start`, `--shots` and `--video` work in seconds of music time and convert (`c.music->refreshOf(t)`); `--refshots R1,R2` renders records directly, for comparing with the capture.

The original counts refreshes in [0x44e20] (+1 per refresh in MIDAS's timer interrupt; each part sets it to 0 when its main loop starts or a section begins) and polls the module's sync value (XM effect W). Each main-loop iteration starts at a retrace, copies the frame the previous iteration drew to the screen with the palette for this record, then draws the next frame. So **record k shows the frame drawn in iteration k − 1 with the palette set in iteration k**; each part's notes give the exact relation. The running order (`src/contrast/timeline.*`) works out every part's records from the music:

| what | in the remake |
|---|---|
| the segment being drawn | `c.seg`: `scene`, `part` (1..9), `routine`, `start`, `first`, `end` (records) |
| the part's counter | `c.counter(r)` = r − `c.seg->first` + 1: the value [0x44e20] has in the iteration of record r |
| the module's rows and sync values | `c.music->rows` (`order`, `row`, `sync`, `at`: the tick's instant on the record scale, `refresh`), `c.music->syncAt(r)`, `c.music->positionAt(r)`, `c.music->syncRow(v, from)` |
| the iteration that sees a sync change | `contrast::seenBy(row, delay)` (delay: when in the iteration the part polls, in refreshes after the retrace), `contrast::syncEdges(*c.music, prev, value, from)` |
| the capture | record `c.captureRecord(r)` |

A part ends when its own condition holds; the timeline knows the conditions of parts 1 and 2 exactly and those of parts 3 to 9 provisionally. If your part's end differs from `--cues`, say so in your final message with the condition and its address (do not edit the timeline).

**Stepped state.** Where the original steps state once per refresh, replay it from its start with a closed form or `TickStepper` (src/demo.h), and blend continuous quantities between step n and n + 1 by the fraction, so motion is smooth at any refresh rate. Sudden changes stay on their step. Load-time randomness, if any, replays the original's generator from its seed.

**Seeking.** `render(c, r)` must depend only on `r`: players seek, and shots and videos render refreshes in any order. Check: the frame at a refresh must be the same after seeking forwards, after seeking backwards and while playing.

## Screen and colour

- The original's 320 × 200 8-bit screen (mode 13h) is shown at 4:3. `c.out` is a 4:3 target of any size (bound, cleared to black). "VGA coordinates": x 0..320, y 0..200, top-left origin; the original pixel (x, y) covers [x, x+1] × [y, y+1], its centre is (x + 0.5, y + 0.5); one original pixel is 1.2 times as tall as wide on screen. `c.vgaProj()`, `c.drawTexture(...)`, `c.rect(...)` work in them.
- **Colour = the palette entry of the pixel's index**, as a display-space float: the files hold 8-bit components and the program writes v >> 2 to the DAC, so v8 shows as (v8 >> 2) / 63 (`contrast::dac`, `toColours`; no sRGB conversion). Each part sets its own palettes and fades (notes-core.md: fade step s of 64 is floor(src + s (dst − src) / 64)); compute the palette of the record you draw yourself (continuous fades), and draw your indices through it: `c.setPalette(p)` writes the shared 256 × 1 texture `c.paletteTex()`, or keep palette textures of your own (`contrast::uploadPalette`, `updatePalette`).
- `src/contrast/images.h`: `contrast::loadPicture(exe, name)` (the GIFs as the original decodes them, with their own palettes), `loadPal` (the 768-byte `.bin` palettes), `uploadIndices` (GL_R8UI, read with `texelFetch` from a `usampler2D`), GLSL `contrast::kIndexedGLSL` (`palColor(pal, index)`, `idxAt(tex, texel)` with wrapping, `idxClamp`). Filter in colour: fetch the four texels around the sample point (texel n covers [n, n+1), so sample at uv − 0.5), look each up, blend.

## Pictures

`contrast/remake/art/<name>.png` will hold the redraws of the pictures drawn as they are (a separate job; the notes say which pictures qualify; anything read through palette indices or tables keeps the original's indices). `c.pictures->indexed(file)` / `indices(file)` give the original; `c.pictures->redraw(file)` the redraw or nullptr. A scene that draws a picture as it is must work with both: with a redraw, apply what the palette does to the picture's colours (a fade is a scale of its grey ramp, for example).

## Layout

- `src/main.cpp` program and options; `src/demo.*` framework (`Scene`, `REGISTER_SCENE`, `Ctx`, `TickStepper`, the target pool, the placeholder); `src/render.*`, `src/gl.*` GL helpers (`Shader`, `Texture`, `Target`, `Mat4`, `Vec3`; `kCommonGLSL` is prepended to every fragment shader); `src/exe.*` CONTRAST.EXE's image (DOS/4GW LE, relocated at 0x10000), CONTRAST.BIN and CONTRAST.XM; `src/pictures.*` the pictures and the art switch; `src/player.*` playback; `src/music.*` (and the MIDAS port `xmplay.*`, `gusdev.*`, `gf1.*`) the soundtrack.
- `src/contrast/` the core library: `timeline.*` (the running order), `images.*`, and what several parts share (the 3D engine goes here).
- `src/scenes/<scene>.cpp` one file per part, `REGISTER_SCENE(MyScene, "<scene>")` with the scene name `--cues` lists for the part.
- `tools/compare.py` side-by-side check against the capture.

Scene agents do not edit core files (`src/*.cpp`, `src/*.h`, `src/contrast/*`, `CMakeLists.txt`; others build on them at the same time) unless their brief says so: work around a problem in your own files and report it. Your own helpers go in your scene file or in `src/scenes/<scene>_*.cpp|h`.

## Building and checking (inside the toolbox container "acme303")

Use your own build directory, and build only your own scene files:

```
cd contrast/remake
toolbox run -c acme303 cmake -S . -B build-<you> -G Ninja -DCONTRAST_PARTS="twirl"
toolbox run -c acme303 cmake --build build-<you>
toolbox run -c acme303 ./build-<you>/contrast-remake --cues                 # the parts and their records
toolbox run -c acme303 ./build-<you>/contrast-remake --refshots 1000,1000.5 --shotdir <scratch> --shotsize 960x720
toolbox run -c acme303 python3 tools/compare.py <scratch>/cmp.jpg --shots <scratch> 1000 1000.5 [--crop x,y,w,h] [--score]
```

Then look at `cmp.jpg` with the Read tool: left the capture's record, right the remake at that refresh. Look at zoomed crops too (`--crop`). `CONTRAST_PARTS` lists basenames in `src/scenes`; parts that are not built show a placeholder. `--video out.mp4 --from T0 --to T1` renders a range in seconds of music time at 60 fps; `--bench T0,T1 --shotsize 2560x1920` reports the GPU time per frame; `--window --start T --info` plays from T with the position, part and record in the title. Delete your build directory when you are done.

The capture (`contrast/re/full.frames`, `full.ticks`) shows the original at 100 M instructions per second; the snapshots in `contrast/re/snaps/f<record>.snap` are taken at the first record of each part. Compare composition, motion, colours and timing, not single pixels, except where the notes say the part was modelled bit-exact (then the model in `models/<scope>/` gives exact values to check against).

## Quality

- Smooth at 60+ fps at 2560 × 1920 on a mid-range GPU; all initialisation of all scenes together under 2 s.
- Anti-aliased edges (MSAA for geometry, or analytic coverage in shaders).
- Portable C++20 (g++, MinGW, MSVC), no new dependencies, no warnings. Every file starts with a comment saying what it draws or provides and which original routines (by address) it ports. Small readable functions.
- Write down in your final message what cannot be exact (it goes into `contrast/remake/README.md`, "Known differences"), and in the scene file what was evaluated exactly instead of the original's shortcut.

## Your final message

Under 300 words: what you built (files, public API), how you verified it (compare sheets, numbers), what differs from the original and why, and what is left.
