# Contrast by Oxygene

![Contrast remake](docs/images/contrast-strip.jpg)

*Contrast* is a PC demo by the French group Oxygene that won the PC demo competition at Saturne Party 1996 with 510 points, ahead of Impact Studios' *Bomb* (391) and Aegis Corp.'s *Chapi Chapo*. Its credits name Oxbab for the code, Spiral and Mon for the 3D graphics (Mon also drew the pictures) and Clawz of Impact for the music, which it plays through the MIDAS Sound System by Sahara Surfers. It draws at 320×200 in 256 colours (VGA mode 13h). This is its final version of May 1996, which fixed problems with memory managers and the Sound Blaster.

`CONTRAST.EXE` is a Watcom C program bound to DOS/4GW. Its pictures, palettes, tables and 3D scenes are in `CONTRAST.BIN`, a simple archive of 59 files, and its music is `CONTRAST.XM`. Nine parts run one after the other, and each waits for a sync command in the module before it starts, so the whole demo follows the music.

It opens on a turning tunnel of painted streaks that changes its colours and its distortion every four bars while the OXYGENE logo appears letter by letter, then flies over bump-mapped water with the credits' names. Three textured 3D flights follow: through a cloudy space past cog rings and a chrome sphere, through an organic tunnel of fleshy arches, and through a chamber of rocky walls around a glossy red object. Between them come glowing metaballs under the greetings, a painted picture of a biomechanical head and a woman's face that dissolves in and out, three objects made of shaded balls that morph and tumble, and a wireframe whose edges stream outwards. A last 3D scene of lilac stony shapes ends on the words "contrast", "OXYGENE" and "thank you.". It lasts 9 minutes 1 second.

Links: [pouet.net](https://www.pouet.net/prod.php?which=72) · [demozoo](https://demozoo.org/productions/32542/) · [Saturne Party 1996 on pouet.net](https://www.pouet.net/party.php?which=1116&when=1996) · [scene.org download](https://files.scene.org/view/mirrors/hornet/demos/1996/o/oxg_cont.zip)

## In this folder

| folder | what it is |
|---|---|
| [`remake/`](remake/) | The remake: every part ported from the decompiled executable, checked against the original running in an emulator. |
| [`re/`](re/) | The reverse-engineering notes for every routine, the unpacker, the emulator harness and the scripts the agents used to check their models. |
| [`original/`](original/) | The original release, as it is in its scene.org zip. |
| [`docs/making-of.md`](docs/making-of.md) | How the remake was made, and the decisions taken on the way. |
| [`docs/techniques.md`](docs/techniques.md) | What Oxygene achieved in 1996 and how: the sync cues in the module, the tunnel from one table, the added blobs, the ball objects with a depth buffer. |

## Run it

Download the "Contrast remake" for Windows or Linux from [Releases](https://github.com/dvdstelt/demoscene/releases), unpack it and start `contrast-remake`: the download includes the original release. Or build it yourself; the original release is in [`original/`](original/):

1. Build: `cmake -S contrast/remake -B contrast/remake/build -G Ninja && cmake --build contrast/remake/build`. It needs SDL3, and CMake downloads it if it is missing.
2. Run: `contrast/remake/build/contrast-remake`. It starts fullscreen; add `--window` for a window.

The remake reads everything from the original files: it loads `CONTRAST.EXE` as DOS/4GW does, reads the pictures, palettes, tables and 3D scenes from `CONTRAST.BIN` by name and the rest by address, and plays `CONTRAST.XM` with a port of MIDAS's XM player on a model of the Gravis Ultrasound. Nothing from the demo is copied into the source. The logo, the names, the greetings, the painting and part 6's background are shown as high-resolution redraws made from the original pictures, and the textures as 4× upscales ([`remake/art/`](remake/art/)); `--original-art` shows the original pixels. [`remake/README.md`](remake/README.md) lists the options and the build details per platform.

## How close is it?

![The original (left, from the emulator capture) and the remake (right) at the same moments](docs/images/original-vs-remake.jpg)

*The original (left, captured in the emulator) and the remake (right), at the same moments.*

The remake runs the original's routines, ported one by one from the decompiled executable and compared with a capture of the original running in an emulator, one frame per screen refresh. The music player reproduces all 163,462 of the original's sound-card register writes exactly, and every part starts on the refresh on which the original sees its sync command.

Contrast counts everything in screen refreshes, and the remake follows that clock at any frame rate. Where the original's set-up time decides when a part's motion starts (the first part's 28 refreshes of loading, the last part's 9), the remake keeps the capture's figures. [`remake/README.md`](remake/README.md) lists the remaining known differences.
