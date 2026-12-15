# Contrast by Oxygene (Saturne Party 1996): high resolution remake

A C++/OpenGL re-implementation of *Contrast*, the PC demo by Oxygene (code Oxbab, 3D graphics Spiral and Mon, music Clawz of Impact) that won the PC demo competition at Saturne Party 1996. It runs on Linux and Windows at any resolution in true colour, instead of 320×200 in 256 colours, with the original's motion, timing and music, and with high-resolution redraws of its pictures and 4× upscales of its textures (or the original pixels, `--original-art`).

The remake reads everything from the original files, in the original release in [`contrast/original/`](../original/).

| what | where | how it is used |
|------|-------|----------------|
| the program image | `CONTRAST.EXE`: a Watcom C program bound to DOS/4GW (LE format) | loaded at start-up by `src/exe.cpp` as DOS/4GW loads it (code at 0x10000, data at 0x30000, the fixups applied) and checked against the known release |
| the data | `CONTRAST.BIN`: an archive of 59 files (GIF pictures, palettes, shade tables, 3D scenes, point lists, sprites) | read by name (`src/exe.cpp`), as the program looks them up |
| the running order | the nine part routines that main calls one after the other, and the module's sync commands they wait for | `src/contrast/timeline.*` works out every part's records from the module's sync rows and the parts' end conditions |
| the music | `CONTRAST.XM` | played by ports of MIDAS Sound System 0.50a's XM player (`src/xmplay.cpp`) and GUS device (`src/gusdev.cpp`) on a model of the GUS GF1 (`src/gf1.cpp`), timed by MIDAS's screen-synchronised timer (`src/music.cpp`) |
| the rest | tables, constants, file names | read by address in the program image where the parts need them |

All addresses are linear addresses of the running program; the notes in [`../re/`](../re/) explain every one of them.

## Running

The program looks for `CONTRAST.EXE`, `CONTRAST.BIN` and `CONTRAST.XM` next to itself, in its parent folders, in the current folder and its parents, and in an `original` folder in any of those, so `contrast/original/` is found from the build folder. Or pass `--data DIR`. The redraws are found the same way in an `art` folder (`contrast/remake/art`); or pass `--art DIR`.

```
contrast-remake [--window] [--size 1280x960] [--start SECONDS] [--ss 2] [--loop] [--info] [--original-art]
```

Keys: `Esc` quit, `Space` pause, `←/→` seek ±5 s, `↓/↑` seek ±30 s, `F`/`F11` toggle fullscreen. `--ss 2` renders at twice the resolution and downsamples. `--info` shows the time, music position and part in the title bar. `--original-art` shows the original pixels instead of the redraws and the upscales.

Offline: `--wav out.wav` writes the soundtrack; `--shots 10,62.5 --shotdir DIR --shotsize WxH` writes the frames at those music times (seconds) to PNG; `--video out.mp4 [--from T0 --to T1] [--fps 60] [--shotsize WxH]` renders the whole demo (or a range) with sound through `ffmpeg`; `--bench T0,T1 --shotsize WxH` reports the GPU time per frame.

For checks: `--refshots R1,R2` writes the frames at refreshes of the original's capture (see below), `--start` takes `--refresh R` instead of seconds, `--cues` prints the parts with the records at which they start, begin counting and end.

## Building

Requirements: a C++20 compiler, CMake ≥ 3.20 and SDL3. If SDL3 is not installed, CMake downloads and builds it (3.2.24); `-DCONTRAST_FETCH_DEPS=ON` always does that. No other libraries are used.

**Linux (Fedora)**

```
sudo dnf install gcc-c++ cmake ninja-build SDL3-devel
cmake -S . -B build -G Ninja && cmake --build build
./build/contrast-remake --window
```

On Fedora Atomic or without root, the same works inside a toolbox.

**Windows from Linux (MinGW cross-compile, Fedora)**

```
sudo dnf install mingw64-gcc-c++ mingw64-SDL3 mingw64-winpthreads-static
mingw64-cmake -S . -B build-win -G Ninja && cmake --build build-win
```

This gives `build-win/contrast-remake.exe` and `SDL3.dll`. Copy both anywhere, with the original files next to them or in an `original` folder next to them, and the `art` folder next to them.

**Windows (Visual Studio 2022)**: `cmake -S . -B build` then `cmake --build build --config Release` (SDL3 is built from source). Only the MinGW build has been tried.

## How it is put together

- `src/main.cpp` options, playback loop, shots / video / bench; `src/demo.*` the framework (scenes, the clock in screen refreshes, render targets, the palette texture); `src/player.*` audio output
- `src/exe.*` loading `CONTRAST.EXE` and reading `CONTRAST.BIN`; `src/pictures.*` the pictures, the redraws and the upscales
- `src/music.*` the soundtrack, MIDAS's timer and the rows' times; `src/xmplay.*` the XM loader and player; `src/gusdev.*` the GUS sound device; `src/gf1.*` the GF1 model. The soundtrack is rendered at load time (about 0.2 s)
- `src/contrast/` the core library: `timeline.*` (the nine parts and their records), `images.*` (GIF pictures, palettes, indexed textures on the GPU), `engine.*` (the 3D engine: the `.3dm` scenes, their keys, the transform, lighting and drawing)
- `src/scenes/` one port per part: `twirl` (1), `bump` (2), `cogs` (3), `metaballs` (4), `tunnel` (5), `bobs` (6), `wireframe` (7), `chamber` (8), `meduse` (9)
- `art/` the redrawn pictures and the upscaled textures, and how they were made (`art/README.md`); `tools/align_art.py` makes the picture to upload, fits a redraw onto the original and writes the comparison sheet; `tools/upscale_art.py` makes the upscales
- `tools/compare.py` puts remake frames next to the original's capture; `tools/test_music.cpp` checks the GUS register stream, the GUS memory, the music positions and the sync rows against the capture and the Python model
- [`../re/PORT.md`](../re/PORT.md) the conventions every part follows; `../re/` the decompiled notes (pseudo-C with every constant), the emulator harness and the scripts that make the reference capture

## Fidelity

Every routine was decompiled, modelled in Python and checked against the original running in an emulator, then ported and compared with a capture of the original made in that emulator (see [`../re/README.md`](../re/README.md) to make it yourself). The capture holds one frame per screen refresh, 37,949 of them; `--refshots` renders the same refreshes.

- **Timing.** The original counts everything in screen refreshes: MIDAS's timer interrupt comes just before each retrace and adds one to the demo's frame counter, and every part animates from that counter. The remake's clock is the refresh, as a fraction. Part 1 starts with the music and part 9 when part 8 ends; parts 2 to 8 wait for a sync command of the module (XM effect W), and the remake starts each on the refresh on which the original sees that command, as it changes sections on the commands the parts poll: every part's first frame, every section change and every name of the credits and of the ending is on the capture's refresh, and the demo ends on refresh 37,949, as in the capture. The player's ticks come from a port of MIDAS's timer, which schedules them and the refresh interrupts on one timer chip; ticks that fall just before a retrace are taken after it, and over the whole demo that adds 1.14 s, which the remake keeps.
- **Music.** MIDAS's XM player and GUS device are ported routine by routine. Their 163,462 GUS register writes over the whole demo, the GUS memory and the music positions match the capture exactly (`test_music`). The voices are mixed at 48 kHz with the card's pitch, volume ramps and timing; the mix goes through the line output's high-pass and is normalised to −1 dBFS. MIDAS 0.50a always runs the card in stereo and puts every voice at its pan position 7, so the right channel is 7/8 of the left (1.16 dB quieter), as on the card.
- **Colours.** Every part keeps its palettes and fades as the original's DAC, from the files' 8-bit colours shifted to 6 bits; the fades are continuous instead of 64 steps and stop where the original's fade tables stop (step 63 of 64). Pictures, textures and maps are 8-bit indices on the GPU, looked up in the palette and filtered in colour.
- **Pictures.** The logo, the credit names, the greetings, the painting, part 6's background and the last words are redrawn at high resolution (`art/README.md`). The logo and the names are drawn as coverage of the letters' palette colour over the effects, with the thin dark outline that the original's anti-aliasing against black gives them; the greetings with their transparency; the painting and the background as they are. All of them go through the parts' fades and dissolves as the original pixels do.
- **Textures.** The textures, maps and sprites that the parts read through tables (the twirl's texture, the water's texture, height and light, the 3D textures and environment maps, the dissolves' order maps, the ball sprites) have 4× upscales that keep every texel where it is (`art/README.md`). The parts still compute every colour from the original's indices, tables and palettes: the twirl reads the upscale through the stage's palette, the 3D engine its textures under its shade, the water adds the upscale's detail through a colour gain fitted to its light table and palette, the dissolves threshold the upscaled order levels, and the balls take their colour from the upscaled sprites.
- **The twirl (part 1).** The tunnel's table is its formula (radius and angle around the centre, depth 4000 / (r + 10), the spiral twist), evaluated per output pixel at the original's scale and centre; the four drawers keep their distortions, including the per-pixel row counter of stages 1, 3 and 6. The logo is revealed one letter per stage at the original's cut positions.
- **The water (part 2).** The plane is evaluated per pixel with a continuous depth; the bump slopes come from the filtered height field with the original's 4-texel differences and sine weights; the light picture is read filtered at the continuous light position; the highlight levels are blended between the shade table's rows.
- **The metaballs (part 4).** The ten balls' falloff is summed per pixel in float, on the original's Lissajous paths; the two dissolves of the picture are thresholds of the filtered order maps with a soft edge one grey level wide.
- **The ball objects (part 6).** Every ball is a dome shaped from its sprite's height map, drawn with a depth test so that balls intersect as the original's depth buffer makes them, at the original's fixed sprite size; morphs and rotations are evaluated in float at every refresh.
- **3D (parts 3, 5, 7, 8, 9).** The `.3dm` scenes are drawn with the original's camera and object keys, interpolated between frames, its projection (the 256 and 219.92 scales: the picture is 3 % taller than a correct 4:3) and its lighting (one direction per object, the shade ramp of the `.cpl` tables as a continuous brightness), as perspective-correct, multisampled triangles with textures filtered in colour and environment maps per pixel. The screen distortion at the end of parts 3 and 5, part 7's plus-shaped pen and its feedback (the zoom, the averaging and the fade of the trails) and part 9's names follow the original's formulas.

Speed: the whole demo at 2560 × 1920 takes a median of 3.4 ms per frame on an integrated Intel Iris Xe (95 % of the frames under 6.5 ms); start-up, with the soundtrack, every part's tables and the redraws and upscales, about 0.4 s.

### Known differences

- **Redrawn pictures.** The redraws add detail that the 320 × 200 pictures do not have, in the painting and the dark background most of all. The greetings' strokes are clean white, where the original's thin strokes are grey inside from their anti-aliasing. The letters' dark outline over the twirl and the water is a little thinner than the original's one pixel.
- **Upscaled textures.** The upscales add detail the 256 × 256 textures do not have: the twirl's strands and the 3D textures are sharper and their edges no longer step at the texels; the water's ripples are crisp and lose the white specks of the original's height steps; the balls' highlights have sharp edges. The twirl's flat colour patches stay: they come from the stage palettes, which map neighbouring entries to different colours, and smoothing them flattened the strands (`art/README.md`).
- **Load times.** The remake loads every part in no time. Where a part's motion starts after its loading, the remake keeps the capture's load time (part 1: 28 refreshes, part 9: 9, part 4's last section: 113). Parts 4, 6 and 7 start one or two refreshes earlier than in the capture and wait for their sync command on black, so nothing visible changes. In the capture part 6's set-up ran 2 refreshes past its sync command; the remake starts it on the command.
- **No frame lag.** The original draws the 3D parts and part 6 at 23 to 70 frames per second on the capture's emulated PC; the remake draws every refresh at its own time. The tearing of part 6's screen copy is not reproduced.
- **Perspective-correct textures.** The original maps textures linearly in screen space; the remake maps them in perspective, so large faces near the camera show other texels than the original (part 8's floor, part 5's near walls). Faces that cross the camera plane are clipped instead of stretched (the original clamps their depth).
- **Depth buffer.** The 3D parts resolve visibility with a depth buffer instead of the original's face sort; in under 0.5 % of the pixels of the frames compared the original's sort shows a face over a nearer one, and the remake does not.
- **Smoother where the original quantises.** The twirl's table was made of integer radii and angles, which gave a speckled ring around the tunnel's centre; the remake's ring is smooth spiral arms. The water's depth bands, its pairwise light columns and the carries between packed coordinates are gone. The dissolves' edges and the metaballs' contours are smooth. The `.cpl` tables' rounding of dark shades is not reproduced.
- **Sub-pixel motion.** Positions are not rounded to whole pixels, so moving content can sit up to half an original pixel from where the original draws it; the intersections of part 6's balls follow interpolated heights and move slightly.
