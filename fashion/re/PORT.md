# Fashion remake: guide for everyone writing a scene in `fashion/remake`

Read `BRIEF.md`, `NOTES.md` and `notes-engine.md` first. `remake/src/scenes/p03.cpp` with `notes-p03.md` is the worked example: a small scene that uses the engine, the pictures, the music and the clock.

## Fidelity rules

- Keep: timing, motion paths, camera, composition, colours, random sequences, and the visible quirks that are part of the look.
- Evaluate exactly instead of copying low-resolution shortcuts: 8x8 or 4x4 grids become per-pixel evaluation; tables that follow a formula become the formula; fixed-point coordinates become floats; nearest-texel reads become filtered reads; repeated blurs become Gaussians of the same variance; polygon edges are anti-aliased; integer palette fades become continuous.
- Keep the original's grain: dither, noise and halftone patterns that a viewer sees as texture are drawn with one cell per original pixel, not finer. Smooth what is smooth in the original.
- Drop what only exists because of 320 x 200 and 8 bits (stale rows, truncation steps, aliasing), but never change what a viewer would describe as the content.
- Effects that work on palette indices (feedback, blurs, additions of a frame buffer) do their maths on the index as a number in a float target, and the palette comes last (linear between neighbouring colours where the palette is a smooth ramp).
- Nothing from the original in the source: read tables, pictures, palettes, meshes, paths and strings at run time from `c.exe->part(N)` / `c.exe->file(N)` / `*c.exe` (main) by address. Code constants, addresses and values measured from the capture may be in the source.

## Time

`render(c, r)`: `r` = program time in seconds x 70.0863 (`fashion::kRefreshHz`), fractional. The timer interrupt that the parts' `dt` counts is a little slower (count 0x4295: 70.002 Hz), so the sum of the `dt`s since r0 is `(r - r0) x 0.99880` plus a phase below 1, which a long animation needs fitted to `dump/full.clock`; state that is stepped once per drawn frame steps with r. Record k of the capture is on screen from r = (its time in `dump/full.ticks`) x 70.0863; that is r = k until part 05, whose 320x256 mode has another refresh rate. At the start of a record the remake shows what the capture shows in it; between two pictures it moves evenly from one to the next.

- `c.part->start` / `->end`: main's call of the part and of the next one (`fashion/timeline.cpp`; the numbers of the parts the capture has not reached yet are estimates and will be corrected, so write everything relative to `c.part->start` or to `c.musicAt`). A scene draws from start to end: what the part leaves on the screen while the next one is loaded is its last picture.
- `c.musicAt(order, row)`: r from which the position is at or past (order, row), as the parts compare it. A part that polls it acts at its next frame: usually the picture changes at floor(musicAt) + 1.
- Almost every part draws one frame per refresh in the capture (the exceptions are in part 14). State that is stepped per drawn frame without `dt` steps at that rate.
- **Seeking**: `render(c, r)` must depend only on r. Prefer closed forms. State that must be stepped goes through `TickStepper` (src/demo.h) with a replay from the part's start; interpolate it by the fraction. Feedback on the GPU (a picture made from the previous picture) needs a replay too: bound it to the frames that still matter (a decay of 3/4 per frame is gone after about 30), so a seek costs at most a few tens of small passes. The frame at an instant must be the same after seeking forwards, after seeking backwards and while playing.
- To start on the picture of the part before: `c.renderScene("p05", r, target)`.

## Screen and colour

- `c.out` is a 4:3 target of any size, bound and cleared to black. Picture coordinates: x 0..320, y 0..200 with the origin at the top left; pixel (x, y) of the original covers [x, x+1] x [y, y+1]. In the 320x256 mode the 256 lines cover the same height (`Painter::Options::rows = 256`). The borders beyond the picture that the capture shows as a border colour are not drawn.
- Colours are display-space floats: a 6-bit palette value v is v / 63.
- `Ctx` has `drawTexture`, `drawTarget`, `rect`, `clear`, `temp(depth, scale, format)`, `tempSized(w, h, depth, format)`, `shared<T>()`; `setBlend`; render.h has `Shader`, `Texture`, `Target`, `Vec3`, `Mat4`, `drawFullscreen` with `kFullscreenVS` (uv 0..1, y up). A target's texture has row 0 at the bottom; textures made from the original's bytes have row 0 = the first line.

## The engine: `fashion/engine.h`

`readObject`, `readEnvAxes`, `transform` (rotate, project, envMap), `visibleFaces` (culling and the painter's order), `addFace`, and `Painter` (draws triangles in order with 4 samples per pixel; `draw` over a target, `layer` into a texture; `Options`: tint, window, rows, format, your own shader). Look up your part's addresses in NOTES.md's table: the object header is the first address rotate reads after the angles (`cmp`/`mov cx, [header]`), the axes are at envSetup - 0x24, the pre-offset at rotate - 0x10, the post-offset at rotate - 0xa, the centre at rotate - 4. A variant of a routine in your part gets its own code in your scene file.

## Pictures

- Register every picture, texture and map your part reads in `fashion/re/pictures.py`, in your part's section only (others edit the file at the same time: use small exact replacements, never rewrite it). Its header explains the fields. Names start with the part: `p09_background`.
- `use='redraw'` for hand-drawn pictures shown as they are, `'colour'` for textures the engine maps in colour, `'level'` when the indices are the quantity. `python3 -B pictures.py NAME` writes `dump/pictures/NAME.png`: look at it to check the address, size and palette.
- In the scene: `c.pictures->redraw(name)` (nullptr when there is none: draw the original's pixels then, linear); `c.pictures->colours(name, pixels, w, h, palette, repeat)` (the upscale, or the original's pixels); `c.pictures->upscale(name)` / `upscaleTex(name, repeat)` (levels in the original's units, R32F, or nullptr). An upscale has 4 x 4 pixels per texel and the colours of the original (within a few levels per texel), so a shader reads both at the same place (texel / size). The scene must work without any art file: the redraws and upscales are made later, from your entries.

## Building and checking

```
cd fashion/remake
toolbox run -c acme303 cmake -S . -B build-<you> -G Ninja -DFASHION_PARTS="p07;p08"
toolbox run -c acme303 cmake --build build-<you>
./build-<you>/fashion-remake --cues                                    # the parts and their r
./build-<you>/fashion-remake --bench 45.3,54 --shotsize 2560x1920      # seconds of music time; ms per frame
toolbox run -c acme303 python3 -B tools/compare.py OUT.jpg --remake build-<you>/fashion-remake --score 3300 3500 3700
toolbox run -c acme303 python3 -B tools/compare.py OUT.jpg --remake build-<you>/fashion-remake --part 09 --frames ../re/dump/p/p09.frames 60 200 400
```

The first form of compare.py takes r of the whole program and the full capture; `--part NN` takes r since the part's start, in the remake and in the capture alike, which also works with a preview. Then look at OUT.jpg with the Read tool: left the capture, right the remake; `--crop` zooms. Compare many instants over the whole part, its start and its end included. Put sheets in your scratch folder or in `re/dump/`.

Do not edit `src/*.cpp`, `src/*.h`, `src/fashion/*`, `tools/*` or `CMakeLists.txt` unless your task says so: work around a problem in your own files and report it. Your helpers go in your scene's file or in `src/scenes/<scene>_*.h|cpp`. Delete your build folder when you are done.

## Quality

- 60+ fps at 2560x1920 on a mid-range GPU (on this machine keep a frame well under 8 ms); a scene's `init` under 100 ms.
- Portable C++20 (g++, MinGW, MSVC), no warnings, no new dependencies. Every file starts with a comment that says what it draws and which routines (by address) it ports. Small, readable functions; comments say why.
- Straight quotes, no em-dashes or double hyphens as punctuation. No mention of any AI tool.
