# Fashion by Logic Design (X'96): high resolution remake

A C++/OpenGL re-implementation of *Fashion*, the PC demo by Logic Design (code Jace and Balance, graphics Danny and Lowlife, music Jenkins and Rogue) that won the PC demo competition at X'96. It runs on Linux and Windows at any resolution in true colour, instead of 320×200 in 256 colours, with the original's motion, timing and music, and with high-resolution redraws of its pictures and 4× upscales of its textures (or the original pixels, `--original-art`).

The remake reads everything from the original file, `FASHION.EXE`, in the original release in [`fashion/original/`](../original/).

| what | where | how it is used |
|------|-------|----------------|
| the main program | the third MZ program in the file, packed with WWPACK; its 32-bit part is 164,720 bytes | unpacked at start-up by `src/exe.cpp` and checked against the known release |
| the parts | overlay files 03 to 14: a 32-bit program each, XORed and LZW-packed | unpacked on several threads; the scenes read their objects, paths, palettes, textures and pictures by address |
| the pictures | overlay file 02 (640×512) and 15 (41 PCX files), and pictures inside the parts | decoded through their palettes (`src/pictures.*`) |
| the running order | main calls the parts one after the other, and they wait for music positions | `src/fashion/timeline.*` has the start of every part, measured in the capture; everything after a wait follows the music |
| the music | overlay file 00, in the group's own VRF format | played by a port of the group's player (`src/vrfplay.*`) on a model of the GUS GF1 (`src/gf1.*`) |

A part's addresses are near pointers in that part, main's are near pointers in main; the notes in [`../re/`](../re/) explain every one of them.

## Running

The program looks for `FASHION.EXE` next to itself, in its parent folders, in the current folder and its parents, and in an `original` folder in any of those, so `fashion/original/` is found from the build folder. Or pass `--exe FILE`. The redraws are found the same way in an `art` folder (`fashion/remake/art`); or pass `--art DIR`.

```
fashion-remake [--window] [--size 1280x960] [--start SECONDS] [--ss 2] [--loop] [--info] [--original-art] [--censor]
```

Keys: `Esc` quit, `Space` pause, `←/→` seek ±5 s, `↓/↑` seek ±30 s, `F`/`F11` toggle fullscreen. `--ss 2` renders at twice the resolution and downsamples. `--info` shows the time, music position and part in the title bar. `--original-art` shows the original pixels instead of the redraws and the upscales. `--censor` shows the two pictures with nude figures as a coarse mosaic, for a video that is to be published (`scripts/render-videos.sh` uses it).

Offline: `--wav out.wav` writes the soundtrack; `--shots 10,62.5 --shotdir DIR --shotsize WxH` writes the frames at those music times (seconds) to PNG; `--video out.mp4 [--from T0 --to T1] [--fps 60] [--shotsize WxH]` renders the whole demo (or a range) with sound through `ffmpeg`; `--bench T0,T1 --shotsize WxH` reports the time per frame.

For checks: `--refshots R1,R2` writes the frames at refreshes of the original (see below), `--start` takes `--refresh R` instead of seconds, `--cues` prints the parts with their starts and ends.

## Building

Requirements: a C++20 compiler, CMake ≥ 3.20 and SDL3. If SDL3 is not installed, CMake downloads and builds it (3.2.24); `-DFASHION_FETCH_DEPS=ON` always does that. No other libraries are used.

**Linux (Fedora)**

```
sudo dnf install gcc-c++ cmake ninja-build SDL3-devel
cmake -S . -B build -G Ninja && cmake --build build
./build/fashion-remake --window
```

On Fedora Atomic or without root, the same works inside a toolbox.

**Windows from Linux (MinGW cross-compile, Fedora)**

```
sudo dnf install mingw64-gcc-c++ mingw64-SDL3 mingw64-winpthreads-static
mingw64-cmake -S . -B build-win -G Ninja && cmake --build build-win
```

This gives `build-win/fashion-remake.exe` and `SDL3.dll`. Copy both anywhere, with `FASHION.EXE` next to them or in an `original` folder next to them, and the `art` folder next to them.

**Windows (Visual Studio 2022)**: `cmake -S . -B build` then `cmake --build build --config Release` (SDL3 is built from source). Only the MinGW build has been tried.

## How it is put together

- `src/main.cpp` options, playback loop, shots / video / bench; `src/demo.*` the framework (scenes, the clock in screen refreshes, render targets, picture drawing); `src/player.*` audio output
- `src/exe.*` unpacking `FASHION.EXE` and reading it by address; `src/pictures.*` the pictures, the redraws and the upscales
- `src/music.*` the soundtrack and the times of the music positions; `src/vrfplay.*` the module loader and player; `src/gf1.*` the sound card. The soundtrack is rendered at load time
- `src/fashion/` the core library: `timeline.*` (the running order) and `engine.*` (the 3D engine all parts share: rotation, projection, environment mapping, face culling and order, drawing)
- `src/scenes/` one port per part, named after the original's overlay files: `p03` (the logo), `p04` (the credits), `p05` (the girl), `p06` (the shards), `p07` (the hairy lump), `p08` (the lights), `p09` (the head), `p10` (the rock), `sys` (the black screen while the painting is loaded), `p11` (the painting's fades, the inside view, the boots), `p12` (the tube), `p13` (the wasp), `p14` (the room) and `end` (the boy)
- `art/` the redrawn pictures and the upscaled textures, and how they were made (`art/README.md`); `tools/align_art.py` makes the picture to upload, fits a redraw onto the original and writes the comparison sheet; `tools/upscale_art.py` makes the upscales
- `tools/compare.py` puts remake frames next to the original's capture; `tools/test_music.cpp` checks the sound card's register stream, its memory and the music positions against the capture
- [`../re/PORT.md`](../re/PORT.md) the conventions every part follows; `../re/` the notes (pseudo-C with every constant), the emulator harness and the scripts that make the reference capture

## Fidelity

Every routine was decompiled, modelled in Python and checked against the original running in an emulator, then ported and compared with a capture of the original made in that emulator (see [`../re/README.md`](../re/README.md) to make it yourself). The capture holds one picture per screen refresh; `--refshots` renders the same refreshes.

- **Timing.** The remake's clock is the program's time in refreshes of mode 13h (70.086 Hz), as a fraction. The parts move by the timer interrupt (70.002 Hz), by drawn frames, or by both, and the remake keeps them apart. A part starts when the one before it has returned and its file is unpacked; the remake uses the times of the capture, and every wait for a music position is worked out from the soundtrack.
- **Music.** The module is played by a port of the group's player, slips included, on a model of the Gravis Ultrasound. `tools/test_music.cpp` compares it with the capture: every register write with its tick, the card's memory and the music positions are the same. The player was also tested with 490 random modules against the original's code. The voices are mixed at the output's rate with linear interpolation; the pan law is a linear model.
- **Colours.** Every part keeps its palettes and fades. A 6-bit palette value v is v / 63, and the fades are continuous instead of in steps. The program asks whether the screen is a monitor or a big screen; the remake shows the monitor's version.
- **Screen modes.** The original changes its mode from part to part: 320×200, 320×133, 320×400 in cells of four pixels, 320×256 at 57.6 Hz, and 640×480 at 59.9 Hz for the painting. All fill a 4:3 screen, and the remake draws every part at the output's resolution over the same 4:3 frame.
- **3D.** The parts share one engine: the remake evaluates its rotation, projection and environment coordinates in float, with anti-aliased edges and filtered textures. It keeps the original's order of drawing, which has no depth buffer and shows a farther face over a nearer one here and there, and its affine textures, which bend at the edges of the faces of part 14's floor.
- **Feedback (parts 04, 06, 07, 08 and 11).** Levels are mixed in float at the output's resolution or close to it, and the palette comes last. The mean loss of the original's rounding is taken off, because it makes the picture darker or moves its colour. Parts 07 and 08 take three steps per refresh, part 06 draws the last 15 pictures as shapes.
- **Pictures and textures.** The hand-drawn pictures have redraws and the textures 4× upscales (`art/README.md`). The painting before part 11 and the picture at the end of part 13 show nude figures; they always have their original pixels, filtered. With `--censor` they are a mosaic all over, 20 × 15 and 20 × 16 cells, and so are the splinters of part 13, whose texture is cut from the second picture.

Speed: start-up takes about 0.6 s, with the soundtrack and all pictures. On a laptop's integrated graphics (Intel Iris Xe) a frame of 2560×1920 takes 3 to 5 ms in most parts and 7 ms in part 06 (medians); no part comes above 11 ms in 95 % of its frames. After a seek into parts 04, 07, 08 or 11 the first frame takes 0.05 to 0.2 s, because the feedback is replayed.

### Known differences

- **Redrawn pictures and upscaled textures.** They add detail that the originals do not have. The room of part 14 and the head of part 09 are smoother than the original's texels, and the credits' letters have cleaner highlights.
- **Part 08's light.** The original shows red, green and blue in scan lines of their own, in an order that changes at every refresh, and the eye mixes them. The remake shows the mix, without the pattern and without its slight shimmer. Its cells of 4 × 3 pixels are smooth. The black borders at the top and the bottom, 2 % each, are kept.
- **Finer trails.** The hairs of part 07 and the streams of part 08 are drawn out evenly, where the original has copies a few pixels apart. The older copies of the shards in part 06 stay as sharp as the new ones, where the original's get coarser with every enlargement. The palette of part 07 is smoothed, because its rounding to 6 bits showed as contours in other hues.
- **Smooth levels in parts 11 and 12.** The inside view and the tube have few levels, 63 and 16. The original shows them as grain and as thin lines along the texels; the remake reads the light maps and the palettes smoothly.
- **The end of the zoom into the boots.** The original ends in one black pixel of the photograph. The redraw has a whole eyelet there, so its last three frames before the black are darker. With `--original-art` they are the original's.
- **Even motion.** The original's timer counts whole interrupts, so its objects stand still for a frame or jump by two now and then. The remake's clock is even, at most about half an interrupt away from the original's. In part 14 the original needs two refreshes for some frames, and the remake draws every refresh with the average delay.
- **Reveals and fades.** The squares of part 09 and the bars of part 06 grow evenly instead of in steps. The fades to white are exact, where the original's rounding is up to 2/63 darker.
- **The end's lettering** fades in evenly in grey, where the original's 256 colours give some steps a blue or brown tint. "by" is written along its strokes without steps, with faint stubs at the ends of the strokes for a few refreshes.
- **Stray pixels** are gone: single black pixels on thin faces of part 09's head, and single picture pixels at the edges of part 13's black splinters.
- **One jump of two pixels** in part 09, just before the head splits, is not reproduced: the program mixes a little of the first key of its path into the last frame.
- **After a seek** a picture of the feedback parts can differ by 1/255 in a single pixel from the one without the seek, from the rounding of the float buffers. All other parts give identical pictures.
- **The sound card** is a model, and there is no recording of a real card to compare with. The Sound Blaster version of the music is not ported.
