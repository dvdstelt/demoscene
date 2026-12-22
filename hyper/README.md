# Hyperventilation by Byterapers Inc

![Hyperventilation remake](docs/images/hyper-strip.jpg)

*Hyperventilation* is a PC demo by the Finnish group Byterapers Inc that placed 2nd in the PC demo competition at Remedy 1998 in Sweden, in June 1998. Its credits name Mr.Sex and Gurdan for the code, Mistral, Mike and Jate for the visuals and Yolk and Legend of CNCD for the music, which it plays through the MIDAS Sound System 0.7 by Sahara Surfers. It draws in true colour at 320×240 (a VESA mode; the picture is 320×200 in the middle of it) and runs under the PMODE/W extender.

`HYPER.exe` is a Watcom C++ program, packed by PMODE/W. Its pictures, textures and 3D scenes (3D Studio files) are in `Hyper.dat`, an archive of 104 files that the program calls "(B)ZIP", stored without compression, and its music is `Hypermmx.xm`. A script of 168 entries in the program, keyed to the song's positions, starts and ends the parts and drives a layer drawn over them: photographs, cards with lines of songs, the credits, colour flashes, noise, blur and shaking lines.

It flies low over dark green hills under a cloudy sky, while photographs of ABBA and cards with lines of their songs come and go. Golden-brown glows are pulled into swirls; the camera flies through a dark wooden room with small lights; a morphing, environment-mapped blob turns in front of a photograph of a sitting woman. A flaming comet with lens flares races through a green rocky cave and strands of grass, taking turns with dark spiky plants. Blue metaballs float beside a photograph of a woman in an orange sweater, the camera falls down a funnel while the band's photographs flash past, and a crumpled, foil-like ball morphs over a green swirling field. Warped plasma, orange glows seen through halftone dots, a pink spiky bump-mapped object, three dimpled chrome balls over a blurred photograph, and a rolling camera among TV sets that show the previous frame lead to the credits. Pink metaballs with a burst of orange sparks end the demo with its title and the group's name, fading to white. It lasts 3 minutes 6 seconds.

Links: [pouet.net](https://www.pouet.net/prod.php?which=309) · [demozoo](https://demozoo.org/productions/40674/) · [Remedy 1998 on pouet.net](https://www.pouet.net/party.php?which=32&when=1998) · [scene.org download](https://files.scene.org/view/demos/groups/byterapers/pc/b-hyper.zip)

## In this folder

| folder | what it is |
|---|---|
| [`remake/`](remake/) | The remake: every part ported from the decompiled executable, checked against the original running in an emulator. |
| [`re/`](re/) | The reverse-engineering notes for every routine, the unpacker, the emulator harness and the scripts the agents used to check their models. |
| [`original/`](original/) | The original release, as it is in its scene.org zip. |
| [`docs/making-of.md`](docs/making-of.md) | How the remake was made, and the decisions taken on the way. |
| [`docs/techniques.md`](docs/techniques.md) | What Byterapers achieved in 1998 and how: the script on the song, the layer over the parts, the true-colour 3D engine, the TV sets that show the demo itself. |

## Run it

Download the "Hyperventilation remake" for Windows or Linux from [Releases](https://github.com/dvdstelt/demoscene/releases), unpack it and start `hyper-remake`: the download includes the original release. Or build it yourself; the original release is in [`original/`](original/):

1. Build: `cmake -S hyper/remake -B hyper/remake/build -G Ninja && cmake --build hyper/remake/build`. It needs SDL3, and CMake downloads it if it is missing.
2. Run: `hyper/remake/build/hyper-remake`. It starts fullscreen; add `--window` for a window.

The remake reads everything from the original files: it unpacks `HYPER.exe` as PMODE/W does and reads the script, the tables and the parameters from it by address, reads the pictures, textures and 3D scenes from `Hyper.dat` by name, and plays `Hypermmx.xm` with a port of MIDAS's XM player on a model of the Gravis Ultrasound. Nothing from the demo is copied into the source. The photographs, the painting, the titles and the credits are shown as high-resolution redraws made from the original pictures, and the textures as 4× upscales ([`remake/art/`](remake/art/)); `--original-art` shows the original pixels. The cards with lines of songs are drawn smooth from their own pixels. [`remake/README.md`](remake/README.md) lists the options and the build details per platform.

## How close is it?

![The original (left, from the emulator capture) and the remake (right) at the same moments](docs/images/original-vs-remake.jpg)

*The original (left, captured in the emulator) and the remake (right), at the same moments.*

The remake runs the original's routines, ported one by one from the decompiled executable and compared with a capture of the original running in an emulator, one frame per screen refresh. The music player reproduces all 124,540 of the original's sound-card register writes exactly, and the song's position is the original's at every refresh.

Hyperventilation counts its time in screen refreshes and draws a new picture whenever the previous one is done, so its particles, cameras and random picks depend on the speed of the PC. The remake plays the 9,734 pictures of the capture's run: every part starts on the capture's refresh, and what the original changes once per picture changes at the same moments, blended between them so that it moves smoothly at any frame rate. [`remake/README.md`](remake/README.md) lists the known differences.
