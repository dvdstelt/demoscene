# Hyperventilation by Byterapers Inc (Remedy 1998): high resolution remake

A C++/OpenGL re-implementation of *Hyperventilation*, the PC demo by Byterapers Inc (code Mr.Sex and Gurdan, graphics Mistral, Mike and Jate, music Yolk and Legend of CNCD) that placed 2nd in the PC demo competition at Remedy 1998. It runs on Linux and Windows at any resolution in true colour, instead of 320×200 in a 320×240 VESA mode, with the original's motion, timing and music, and with high-resolution redraws of its pictures and 4× upscales of its textures (or the original pixels, `--original-art`).

The remake reads everything from the original files, in the original release in [`hyper/original/`](../original/).

| what | where | how it is used |
|------|-------|----------------|
| the program image | `HYPER.exe`: a Watcom C++ program packed by PMODE/W 1.33 | unpacked at start-up by `src/exe.cpp` as PMODE/W does (the objects and fixups decompressed, code at 0x400000, data at 0x450000) and checked against the known release |
| the data | `Hyper.dat`: an archive of 104 files (PNG pictures, a BMP, 3D Studio scenes) | read by name (`src/exe.cpp`), without regard to case, as the program looks them up |
| the running order | the script of 168 entries at 0x453aa0: song positions, the routines they call and the writer's commands | `src/hyper/timeline.*` works out every part's records from the script and the song's positions |
| the music | `Hypermmx.xm` | played by ports of MIDAS Sound System 0.7 beta 1's XM player (`src/xmplay.cpp`) and GUS device (`src/gusdev.cpp`) on a model of the GUS GF1 (`src/gf1.cpp`), timed by MIDAS's screen-synchronised timer (`src/music.cpp`) |
| the rest | tables, constants, file names, the writer's sprite table | read by address in the program image where the parts need them |

All addresses are linear addresses of the running program; the notes in [`../re/`](../re/) explain every one of them.

## Running

The program looks for `HYPER.exe`, `Hyper.dat` and `Hypermmx.xm` next to itself, in its parents, in the current folder and its parents, and in an `original` folder in any of those, so `hyper/original/` is found from the build folder. Or pass `--data DIR`. The redraws are found the same way in an `art` folder (`hyper/remake/art`); or pass `--art DIR`.

```
hyper-remake [--window] [--size 1280x960] [--start SECONDS] [--ss 2] [--loop] [--info] [--original-art]
```

Keys: `Esc` quit, `Space` pause, `←/→` seek ±5 s, `↓/↑` seek ±30 s, `F`/`F11` toggle fullscreen. `--ss 2` renders at twice the resolution and downsamples. `--info` shows the time, music position and part in the title bar. `--original-art` shows the original pixels instead of the redraws and the upscales.

Offline: `--wav out.wav` writes the soundtrack; `--shots 10,62.5 --shotdir DIR --shotsize WxH` writes the frames at those music times (seconds) to PNG; `--video out.mp4 [--from T0 --to T1] [--fps 60] [--shotsize WxH]` renders the whole demo (or a range) with sound through `ffmpeg`; `--bench T0,T1 --shotsize WxH` reports the GPU time per frame.

For checks: `--refshots R1,R2` writes the frames at records of the original's capture (see below), `--start` takes `--refresh R` instead of seconds, `--cues` prints the parts with the records at which they start and end, and `--no-overlay` draws the parts without the layer of pictures and effects over them.

## Building

Requirements: a C++20 compiler, CMake ≥ 3.20 and SDL3. If SDL3 is not installed, CMake downloads and builds it (3.2.24); `-DHYPER_FETCH_DEPS=ON` always does that. No other libraries are used.

**Linux (Fedora)**

```
sudo dnf install gcc-c++ cmake ninja-build SDL3-devel
cmake -S . -B build -G Ninja && cmake --build build
./build/hyper-remake --window
```

On Fedora Atomic or without root, the same works inside a toolbox.

**Windows from Linux (MinGW cross-compile, Fedora)**

```
sudo dnf install mingw64-gcc-c++ mingw64-SDL3 mingw64-winpthreads-static
mingw64-cmake -S . -B build-win -G Ninja && cmake --build build-win
```

This gives `build-win/hyper-remake.exe` and `SDL3.dll`. Copy both anywhere, with the original files next to them or in an `original` folder next to them, and the `art` folder next to them.

**Windows (Visual Studio 2022)**: `cmake -S . -B build` then `cmake --build build --config Release` (SDL3 is built from source). Only the MinGW build has been tried.

## How it is put together

- `src/main.cpp` options, playback loop, shots / video / bench; `src/demo.*` the framework (scenes, the clock in screen refreshes, render targets, the overlay hook); `src/player.*` audio output
- `src/exe.*` unpacking `HYPER.exe` and reading `Hyper.dat`; `src/pictures.*` the pictures, the redraws and the upscales
- `src/music.*` the soundtrack, MIDAS's timer and the song's positions; `src/xmplay.*` the XM loader and player; `src/gusdev.*` the GUS sound device; `src/gf1.*` the GF1 model. The soundtrack is rendered at load time (about 0.1 s)
- `src/hyper/` the core library: `timeline.*` (the script and the parts' runs), `writer*` and `overlay.cpp` (the layer of photographs, cards, credits and effects over the parts, and the end of frame), `engine*` (the 3D engine: the 3D Studio loader, the keyframer, the camera, the lights, particles and flares, and the drawing), `frame_steps.h` (the capture's 9,734 main-loop passes, measured from the capture by `tools/frame_steps.py`) and `rand_stream.h` (the one rand() sequence of the parts and the writer)
- `src/scenes/` one port per part: `space2`, `forcemap`, `room3`, `dmoykk2`, `hallu`, `piikit2`, `meta1`, `holemap`, `fil`, `mulju`, `mefis`, `blob`, `ball2`, `tvfin`, `metamap`, with the code that parts share in `fx2d_common.h`, `scenes_a_common.h`, `meta_common.h` and `field_common.h`
- `art/` the redrawn pictures and the upscaled textures, and how they were made (`art/README.md`); `tools/align_art.py` makes the picture to upload, fits a redraw onto the original and writes the comparison sheet; `tools/upscale_art.py` makes the upscales
- `tools/compare.py` puts remake frames next to the original's capture; `tools/check_writer.py` checks the writer's replay against the emulator's logs; `tools/test_music.cpp` checks the GUS register stream, the GUS memory and the music positions against the capture
- [`../re/PORT.md`](../re/PORT.md) the conventions every part follows; `../re/` the decompiled notes (pseudo-C with every constant), the emulator harness and the scripts that make the reference capture

## Fidelity

Every routine was decompiled, modelled in Python and checked against the original running in an emulator, then ported and compared with a capture of the original made in that emulator (see [`../re/README.md`](../re/README.md) to make it yourself). The capture holds one record per screen refresh, 11,588 of them; `--refshots` renders the same records.

- **Music.** MIDAS's XM player and GUS device are ported routine by routine. Their 124,540 GUS register writes over the whole demo, the GUS memory and the music positions match the capture exactly (`test_music`). The voices are mixed at 48 kHz in stereo with the card's pitch, volume ramps and timing; the mix goes through the line output's high-pass and is normalised to −1 dBFS.
- **Timing.** The remake draws the pictures the original drew on the machine of the capture, which drew a new picture every one to three refreshes: its 9,734 main-loop passes (`src/hyper/frame_steps.h`, measured from the capture) give each picture's refresh counter, the refreshes since the previous picture and the record from which it was on screen. Every part starts on the capture's record with the capture's counters, the script runs in the capture's passes, and what the original steps once per picture (particles, cameras, the writer, rand()) is stepped at the same passes with the same steps and blended between them, so motion is smooth at any frame rate. rand() is one sequence for the whole demo, replayed from the capture's seed; it matches the capture's at every picture.
- **Colours.** The original draws in true colour; its blends are 8-bit (`a * v >> 8`, saturating adds) and are evaluated as float maths. Colours are display-space floats (v / 255).
- **Pictures.** The photographs, the painting, the titles and the credits are redrawn at high resolution (`art/README.md`), drawn where and as the writer draws the originals, with their fades, flashes, shakes and glitches. The cards with lines of songs are not redrawn: they are drawn smooth from their own pixels (their levels resampled with a smooth filter), at any size.
- **Textures.** The textures, maps and sprites that the parts read have 4× upscales that keep every texel where it is (`art/README.md`). The parts still compute every colour from the original's texels and tables and add only the upscale's detail.
- **The writer's layer and the end of frame.** The script's writer commands, the music's sync values and the per-frame routines are replayed at start-up, so each frame depends only on its time. The box blur is a Gaussian of the same variance, the line jitter moves whole source lines as the original does.
- **The 2D parts** (forcemap, holemap, mulju, mefis, and the fields of fil and blob) are evaluated at every output pixel instead of on the original's 8 × 8 grids, with filtered texture reads and continuous shades instead of 64-level tables. Holemap's funnel is the exact first root of its quartic per pixel, with anti-aliased silhouettes. Mefis keeps one halftone dot per original 8 × 8 cell, the original's grain.
- **3D.** The 3D Studio scenes are drawn with the original's camera and object tracks, evaluated at fractional keyframes, its lights (per vertex, with the original's reach test), fog and flares, as perspective-correct, multisampled triangles with filtered, upscaled textures and environment maps per pixel. The metaballs of meta1 and metamap are surfaces on a grid four times finer than the original's, at the exact level, with normals from the field's gradient. tvfin's screens show the previous frame, rendered at the screen's size, five levels deep.

Speed: the whole demo at 2560 × 1920 takes a median of 6.3 to 7.3 ms per frame on an integrated Intel Iris Xe (95 % of the frames under 22.3 ms); the slowest parts are metamap (a median of 17 to 24 ms) and meta1 (about 12 ms), where the metaballs' surface is built on the CPU every frame and drawn with bump and environment maps. Start-up, with the soundtrack, the writer's replay, every part's set-up and the redraws and upscales, takes 0.5 to 0.8 s.

### Known differences

- **The capture's machine.** The original draws a new picture whenever the previous one is done, so on another PC its particles, cameras and random picks run differently. The remake always plays the capture's 9,734 pictures. Between two of them its clock runs evenly, so where the capture held a picture for two or three refreshes the remake moves smoothly. The feedback of piikit2 and tvfin's screens show the previous picture at the same fraction of the way.
- **Redrawn pictures.** The redraws add detail that the 320 × 200 photographs do not have. The cards with lines of songs and the noise frames are not redrawn: the cards are drawn smooth from their own pixels, and the noise keeps its grain.
- **Upscaled textures.** The upscales add detail the textures do not have; the parts still compute every colour from the original's texels. The particle sprite is interpolated instead of upscaled by the model, which made it a flat disc (`art/README.md`).
- **The writer's layer.** The box blur is a Gaussian of the same variance, evaluated on copies halved in width. The brightness offset is always 0 and is ignored. Of the 3,157 sprite draws logged in the writer scope's emulator runs, 3,077 match the remake's; 73 of the others are one picture apart, and 7 are not explained.
- **2D parts.** Evaluated per pixel with continuous shades, so near the poles of fil's and blob's fields the remake shows the texture's mean colour where the original shows noise. Holemap's rays that hit nothing within 600 units take holemap0's mean colour (they are at the darkest level, so nothing changes visibly). Mefis gives each dot the area of the original's masks; nearly full cells leave small concave stars where the cells meet. The original's frames in which a counter changes halfway through drawing are not reproduced.
- **3D.** Textures are mapped perspective-correct and filtered, where the original divides every 16 pixels (small polygons are affine) and reads the nearest texel; visibility comes from the GPU's depth buffer instead of a 16-bit one. Shades and fog are continuous instead of 64 steps. Keyframes are not truncated: ball2 moves smoothly instead of in steps of a music row, so it can be up to one row ahead, and meta1 moves smoothly between rows instead of in steps of ten. The original's one-frame lag of lights that come after the meshes they light is gone. The original loses fil's ball in one picture (record 8343), from a NaN in a morph's ease; the remake draws it. Kept as in the original: the lights' reach test with its wrong distance (room3's pillars stay unlit), the polygons dropped at F / 4999 and flares that geometry beyond half the far range does not hide.
- **Metaballs.** meta1's and metamap's blobs are smooth surfaces on a grid four times finer than the original's, with normals from the field's gradient, so they lose the original's facets and speckles and show the environment map clearly, with darker rims. Their texture coordinates are the ones the original's coarse triangles give, so the textures sit where the original puts them; where u turns around the y axis, the remake shows a small patch of compressed texture and the original shows speckles. metamap has no zoom pulse, as in the original, which sets its field of view once.
- **Screens and feedback.** piikit2's copy of the previous frame is read with a filter and leaves out the original's colour read one texel to the right. tvfin's screens nest five levels deep; the deepest screens are black.
