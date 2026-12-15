# You Am I You Am The Robot by Orange (The Gathering '96): high resolution remake

A C++/OpenGL re-implementation of *You Am I You Am The Robot*, the 64k intro by Orange (code and music dune, graphics der piipo, project management lemming) that won the PC 64k intro competition at The Gathering 1996. It runs on Linux and Windows at any resolution in true colour, instead of 320×200 and 320×240 in 256 colours, with the original's motion, timing and music, with high-resolution redraws of der piipo's font and logo and an upscale of his rock texture (or the original pixels, `--original-art`).

The remake reads everything from the original program, in the original release in [`robot/original/`](../original/).

| what | where | how it is used |
|------|-------|----------------|
| the program image | `RELIGION.EXE`: Tran's PMODE and one 32-bit program, packed with Rob Northen's ProPack | unpacked at start-up by `src/rnc.cpp` (the packer's method 1) and checked against the known release |
| the music | the 8-channel ProTracker module inside the program (code32 0xdc03) | played by a port of the intro's own player and GUS driver (`src/modplay.cpp`) on a model of the GUS GF1 (`src/gf1.cpp`) |
| the clock | the two video modes, the parts' retrace timers and exit tests, the player's GUS timer | `src/schedule.cpp`: the refresh grid, when every music tick is served and when every part starts and ends |
| the parts' data | palettes, the sine table, the texture, the logo, the font and its glyph table, the strings, generator seeds and coefficients | read by address in the program image (code32 offsets, as in the notes) |

All addresses are code32 offsets of the unpacked program (file offset 0xec0 + address); the notes in [`../re/`](../re/) explain every one of them.

## Running

The program looks for `RELIGION.EXE` next to itself, in its parent folders, in the current folder and its parents, and in an `original` folder in any of those, so `robot/original/` is found from the build folder. Or pass `--data DIR`. The redraws are found the same way in an `art` folder (`robot/remake/art`); or pass `--art DIR`.

```
robot-remake [--window] [--size 1280x960] [--start SECONDS] [--ss 2] [--loop] [--info] [--original-art]
```

Keys: `Esc` quit, `Space` pause, `←/→` seek ±5 s, `↓/↑` seek ±30 s, `F`/`F11` toggle fullscreen. `--ss 2` renders at twice the resolution and downsamples. `--info` shows the time, music position and part in the title bar. `--original-art` shows the original pixels of the font, the logo and the rock texture instead of the redraws and the upscale.

Offline: `--wav out.wav` writes the soundtrack; `--shots 10,62.5 --shotdir DIR --shotsize WxH` writes the frames at those times (seconds from the start of the music) to PNG; `--video out.mp4 --from T0 --to T1 [--fps 60] [--shotsize WxH]` renders a range with sound through `ffmpeg` (by default the whole intro); `--bench T0,T1 --shotsize WxH` reports the GPU time per frame.

For checks: `--capshots R1,R2` writes the frames that records of the original's capture show (see below), `--refshots R1,R2` the remake's own records, `--start` takes `--refresh R` instead of seconds, `--cues` prints the running order, `--picshots all` draws every picture.

## Building

Requirements: a C++20 compiler, CMake ≥ 3.20 and SDL3. If SDL3 is not installed, CMake downloads and builds it (3.2.24); `-DROBOT_FETCH_DEPS=ON` always does that. No other libraries are used.

**Linux (Fedora)**

```
sudo dnf install gcc-c++ cmake ninja-build SDL3-devel
cmake -S . -B build -G Ninja && cmake --build build
./build/robot-remake --window
```

On Fedora Atomic or without root, the same works inside a toolbox.

**Windows from Linux (MinGW cross-compile, Fedora)**

```
sudo dnf install mingw64-gcc-c++ mingw64-SDL3 mingw64-winpthreads-static
mingw64-cmake -S . -B build-win -G Ninja && cmake --build build-win
```

This gives `build-win/robot-remake.exe` and `SDL3.dll`. Copy both anywhere, with `RELIGION.EXE` next to them or in an `original` folder next to them, and the `art` folder next to them.

**Windows (Visual Studio 2022)**: `cmake -S . -B build` then `cmake --build build --config Release` (SDL3 is built from source). Only the MinGW build has been tried.

`-DROBOT_PARTS="particles;voxel"` builds only some parts (the others show a placeholder); `cmake --build build --target test_music` builds the music checker.

## How it is put together

- `src/main.cpp` options, playback loop, shots / video / bench; `src/demo.*` the framework (parts, the clock in records, render targets); `src/schedule.*` the clocks (the refresh grid of the two modes, music ticks, part changes, the end); `src/timeline.cpp` the running order; `src/player.*` audio output
- `src/exe.*`, `src/rnc.cpp` reading `RELIGION.EXE`; `src/pictures.*` the pictures, the redraws and the upscale
- `src/music.*` the soundtrack; `src/modplay.*` the intro's player and GUS driver; `src/gf1.*` the card and the GF1 model. The soundtrack is rendered at load time (under 0.1 s)
- `src/robot/` the core library: `core.*` (main's sine table, palettes, the generators), `text.*` (der piipo's font laid out as the shared printer 0x3a304 does)
- `src/scenes/` one port per part: `particles`, `tunnel`, `voxel`, `greetings`, `spotlight`, `credits`, `relief`; `tunnels_common.h` and `pages.h` what the two tunnels and the two text parts share
- `art/` the redrawn pictures, the upscaled texture and how they were made (`art/README.md`); `tools/align_art.py` makes the pictures to upload, fits a redraw onto the original and writes the comparison sheet; `tools/upscale_art.py` makes the texture's upscale
- `tools/compare.py` puts remake frames next to the original's capture; `tools/test_music.cpp` checks the GUS register stream, the GUS memory, the music positions and the schedule against the capture
- [`../re/PORT.md`](../re/PORT.md) the conventions every part follows; `../re/` the decompiled notes (pseudo-C with every constant), the emulator harness and the scripts that make the reference capture

## Fidelity

Every routine was decompiled, modelled in Python and checked against the original running in an emulator (the models reproduce every captured frame of every part byte for byte), then ported and compared with that capture (see [`../re/README.md`](../re/README.md) to make it yourself). The capture holds one record per screen refresh, 14,857 of them; `--capshots` renders the frames they show.

- **Two screen modes.** The intro sets two video modes of its own: 320×200 at 59.46 Hz (808 × 524 dots at 25.175 MHz) for the particles, the greetings, the credits and the relief, and a 320×240 mode X at 59.71 Hz (800 × 527 dots) for the two tunnels and the landscape. Every part moves once per refresh of its mode. The remake's clock is the record as a fraction, on that grid of unequal refreshes: state the original steps once per refresh is evaluated in closed form or replayed from the part's start, and blended within a refresh, so motion is smooth at any frame rate and seeking is exact. Both screens are shown at 4:3.
- **Timing.** Program time 0 is the start of the music (the capture's 3.003 s; the prompts and set-ups before it depend on the CPU). `src/schedule.cpp` serves the player's ticks on GUS timer 2 (19.84 ms per tick, 19.2 ms from row 1:00), holds the tick that falls into each part's timer calibration and runs the parts' exit tests (a music position, or the last part's fade reaching zero) at their places in each refresh. It also skips the exit test of a refresh whose retrace the main loop misses because the player's interrupt handler, which waits for the card's volume ramps of new notes, runs across it (the handler's time comes from the music port). Record F + n shows the frame drawn after n callbacks of the part (F its first callback); the part changes come in the capture's refreshes, except where the capture lost music ticks (see below).
- **Music.** The intro's player and GUS driver are ported routine by routine: The Sea Robot of Love's player with a retrigger effect (E9x) added. Their GUS register writes (135,349 lines), the GUS memory and the music positions match the capture exactly (`test_music`). The first part fades the music in and the last part fades it out with the picture, as the original does through the player's master volume. The voices are mixed at the output rate with the card's pitch, ramps and timing; the mix goes through the line output's high-pass and is normalised to −1 dBFS.
- **Text.** The captions, the greetings and the credits come from the original's strings and layout, set in der piipo's font as the shared printer lays it out; a pixel shows white over the picture with the font's coverage times the part's text fade, as the original's blend towards white.
- **The voxel landscape.** The height map is generated as the set-up does (midpoint displacement from the part's seed, the clamp, two smoothings and the power curve; equal to the original in every byte) and drawn as a smooth mesh, interpolated through the cells, with the column caster's projection, its far cut and its window. The camera, its lag and the fade are stepped in the original's integer maths per callback and blended within a refresh. The colour is the rock texture through the shade table the set-up builds (the palette entry nearest to the texel's colour times the slope's light), read at the continuous light between its rows and filtered over the texels, so the rock keeps the original's grey-green, pink and red-brown patches and its black spots, without the cells' blocks; the texture's 4× upscale adds its detail at the table's gain.
- **The greetings and the credits.** The brown texture is made as the original makes it (random 2×2 dots from the set-up's generator, blurred twice by the in-place four-neighbour average) and boils as the original does: every refresh each 4-pixel block jumps by one pixel at random (the warp's generator, seeded from the callback's) and the result is averaged in time. It runs on the original's 320-pixel grid in floating point, without the 8-bit truncation (its average loss is subtracted, so the brightness stays the original's), and is shown with bicubic interpolation through the brown ramp, interpolated between entries. The blur is the original's recursive average, not a Gaussian: its response is far from Gaussian, and a Gaussian of the same variance looked flatter. The pages, their fades and the page change are the original's.
- **The particles.** The set-up's target points (sampled from the logo with the part's generator) and the chaos game are the original's: 5600 particles through the iterated function system in wrapping 32-bit integers, its maps driven by the sine table, morphing to the logo's points and rotated, so every dot, stray ones included, sits where the original puts it. Each dot is a round anti-aliased spot with the areas of the original's three levels; dots that overlap combine as the original's OR does (the brightest wins). The trails are the original's filter (a quarter of the new frame, three quarters of the old), evaluated as a sum over the last 20 frames, each drawn at its own time with the positions interpolated, so a frame depends only on its time. The background is the logo picture (the redraw by default) blurred by a Gaussian of the original's three cross blurs' variance, wrapping at the edges as the original's blur does. The fades and the two captions are the original's.
- **The two tunnels.** Main's tunnel table (an ellipse twice as wide as tall per ring, depth and angle bytes) is evaluated per output pixel from its formula, including the angle offset of the ring plotter's x index that closes the turn without a seam, the drift of the rings and the inner disc where the depth wraps. The parts' sums of cosines are stepped in the original's integer arithmetic per callback and blended within a refresh; the second part's contour bands are box-filtered over the pixel, so they stay sharp lines, and cosines finer than a pixel fade to their mean. The fifth part's spot map is main's formula, sampled filtered. The palettes and the colour cycle are computed in floating point and interpolated between entries; the word flashes, the captions and their whitening are the original's.
- **The relief.** The plasma under the logo is a sum of recurrences the original runs per pixel through an integer cosine table; the remake evaluates them as integrals per output pixel (one through a Bessel expansion), with the table replaced by its fitted cosine, mean included, so the clouds keep their shapes. The logo's height is its picture (the redraw by default) blurred by a Gaussian of the original's variance; the light map is main's formula blurred by a Gaussian, brought to the original's brightness. The window, the logo's place, the white core, the colour gains and the fades are the original's.

## Known differences

- **Music ticks.** At the start of the greetings the emulator that made the capture delivered a held GUS interrupt only at the next timer overflow, and the card lost that overflow; a PC keeps it. So from 127 s the remake's song runs one tick (19.2 ms) ahead of the capture's, and the last three parts start one or two refreshes earlier than in the capture. (At the start of the credits both lose an overflow: the capture through the same emulator delay, the remake because on a PC's timing two overflows fall into that part's timer calibration.) Each part's frames are the same for the same callback count; `--capshots` pairs them.
- **Dropped frames.** The capture's emulated PC missed a retrace now and then (a music row with new notes just before the retrace keeps the CPU in the GUS interrupt), and the last part draws only every second refresh, so half of its records show a frame half drawn. The remake draws every refresh. The greetings' texture boils once per drawn frame in the original, once per refresh in the remake, so its pattern differs from the capture's while its look stays.
- **The palette's lead.** The original writes each frame's palette one refresh before the frame is on screen (two in the last part), so the capture pairs every picture with the next frame's palette. The remake shows each frame with its own palette; fades lead by one record in the capture.
- **Fades** are continuous. The original truncates `palette × fade` to whole 6-bit steps, which makes its fades a little darker and its last steps black where the remake still shows a faint picture or text.
- **The particles' trails and background.** The original's trail buffer is integer feedback that never passes 60 and keeps the background up to 3 levels darker in the first 20 seconds, and its blur leaves a 6-pixel lattice and banding; the remake's trails and background are smooth, so its first seconds are a little brighter. Its dots move continuously between frames instead of jumping from pixel to pixel.
- **The landscape's blocks.** The original draws the terrain one map cell per screen block, with the ray fan's streaks and each cell's colour quantised to a palette entry; the remake's terrain is smooth, so the cell-to-cell colour noise is gone (the colour variation over patches of a few cells is the original's within about 10 %). Its black spots have smooth edges and cover about three quarters of the original's black area, as a lone black cell becomes a smaller contour.
- **Brightness of the tunnels.** The original's floors (bytes of depth and angle, the 64-step ramp, the palette) make its tunnels half a 6-bit step darker on average than the formulas; the remake keeps that mean by lowering its palettes and ramps by half a step, instead of the steps.
- **Faint captions.** The tunnels' captions come in with a whitening that the original shifts right by 6 bits, which hides them at its first steps; the remake shows them at 3 % there.
- **The relief's streaks.** The capture's relief has fine diagonal streaks, the steps of the integer cosine table integrated along the rows; the remake's plasma is smooth.
- **The texture's edges.** The greetings' warp reads past its second frame into memory the parts never write, which in the original holds what the first part left there; the remake fills it with the set-up texture, which gives the same brightness in the top and bottom rows within a level.

## Performance

On an Intel Iris Xe laptop GPU at 2560×1920, every part but the first draws a frame in 1.4 to 4.3 ms (median, 95th percentile under 5 ms); the particles take 10 ms (95th percentile 19 ms), with up to 110,000 dots per frame over their 20 trail frames. Start-up (unpacking, the soundtrack, every part's set-up) takes about 0.25 s.

## The redrawn pictures

The intro draws two hand-made pictures as they are: der piipo's font, 55 characters 20 pixels high with four levels of anti-aliasing, and the Orange logo, which the first part's particles form and the last part turns into a relief. The remake shows faithful AI redraws of both, made with ChatGPT from the originals and fitted glyph by glyph and letter by letter; the voxel part's rock texture, which the part reads through its shade table, is upscaled 4× with Real-ESRGAN instead, and the part adds the upscale's detail to the colours it computes from the original's indices. [`art/README.md`](art/README.md) says how.
