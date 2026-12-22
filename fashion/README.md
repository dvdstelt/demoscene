# Fashion by Logic Design

![Fashion remake](docs/images/fashion-strip.jpg)

*Fashion* is a PC demo by the Dutch group Logic Design that won the PC demo competition at X'96 in April 1996, ahead of Spirit New Style's *Ditch* and Weird Magic's *FC Twente - The Hooligan*. On the same weekend a beta version came second at Symposium '96 in Germany, behind Blank's *Latex*. Its credits name Jace and Balance for the code, Danny and Lowlife for the graphics, and Jenkins and Rogue for the music. The group had planned it for The Party 5, four months earlier. A Jace and a Nix, two names from Logic Design's member list, made [JIZZ](../jizz/) for The Black Lotus the year after.

`FASHION.EXE` is one file of 2.1 MB: a chain of small DOS programs, a 32-bit main program on Tran's PMODE, and an overlay with the music, the pictures and the demo's twelve parts, each of which is a program of its own. It draws at 320×200 in 256 colours (VGA mode 13h) and in a few modes the group made from it, plays its music on a Gravis Ultrasound, and lasts 3 minutes 51 seconds.

It opens with the group's emblem in metal, which flies in with a pink plate and comes to rest over the name. The credits come and go in red metal letters on a slow, dark smear. A painted girl in a tall hat appears, black bars wipe her away, and teal shards rush at the viewer. Then follow a turning lump that grows hairs as it moves, three coloured lights that melt into each other, a metal head that grows spikes and breaks in two, and a lump of rock with the colour of skin. After a painting in 640×480 the demo looks around inside an object as if under water, zooms into a photograph of a pair of boots and flies through a tube that never keeps its shape. A golden wasp with "23807 faces" flies through a shaft into a turning fan, and splinters of a picture come out. The last part is a flight through a round room with a wooden wheel under its ceiling. At the end a small boy in a very large sweater blinks, sinks into it and falls over, and the title appears: "Fashion for men by Logic Design".

Two of its pictures, the painting before part 11 and the picture at the end of part 13, show painted nude figures.

Links: [pouet.net](https://www.pouet.net/prod.php?which=73) · [demozoo](https://demozoo.org/productions/91/) · [X'96 on pouet.net](https://www.pouet.net/party.php?which=50&when=1996) · [scene.org download](https://files.scene.org/view/demos/groups/logic_design/fashion.zip)

## In this folder

| folder | what it is |
|---|---|
| [`remake/`](remake/) | The remake: ported part by part from the decompiled executable and checked against the original running in an emulator. **Not finished**: see below. |
| [`re/`](re/) | The reverse-engineering notes for every routine, the unpacker, the emulator harness and the scripts that check the notes. |
| [`original/`](original/) | The original release, as it is in its scene.org zip. |
| [`docs/making-of.md`](docs/making-of.md) | How the remake was made, and the decisions taken on the way. |
| [`docs/techniques.md`](docs/techniques.md) | How the original did it: the techniques behind the demo, and what the scene said about it. |

## What is missing

Three stretches are not ported yet: the painting in 640×480 (part "sys"), the inside view with the boots (part 11) and the tube (part 12). They are the 52 seconds from 89.4 s to 141.9 s. The remake shows a plain panel with the part's name there, and the music plays on. Everything before and after is finished.

## Run it

Download the "Fashion remake" for Windows or Linux from [Releases](https://github.com/dvdstelt/demoscene/releases), unpack it and start `fashion-remake`: the download includes the original release. Or build it yourself; the original release is in [`original/`](original/):

1. Build: `cmake -S fashion/remake -B fashion/remake/build -G Ninja && cmake --build fashion/remake/build`. It needs SDL3, and CMake downloads it if it is missing.
2. Run: `fashion/remake/build/fashion-remake`. It starts fullscreen; add `--window` for a window.

The remake reads everything from `FASHION.EXE`: it unpacks the main program and the overlay as the original's own loaders do, reads the 3D objects, textures, pictures, palettes and paths by address, and plays the module with a port of the group's own player on a model of the Gravis Ultrasound. Nothing from the demo is copied into the source. The girl, the boots, the curls, the boy and the letterings are shown as high-resolution redraws made from the original pictures, and the textures as 4× upscales ([`remake/art/`](remake/art/)); `--original-art` shows the original pixels. [`remake/README.md`](remake/README.md) lists the options and the build details per platform.

## How close is it?

![The original (left, from the emulator capture) and the remake (right) at the same moments](docs/images/original-vs-remake.jpg)

*The original (left, captured in the emulator) and the remake (right), at the same moments.*

The finished parts run the original's routines, ported one by one from the decompiled executable and compared with a capture of the original running in an emulator, one frame per screen refresh. Every part starts at the time at which it starts in the capture, and follows the same music positions from there. [`remake/README.md`](remake/README.md) lists the known differences.

## Versions

Two versions exist, and both are on scene.org:

| version | where | what it is |
|---|---|---|
| **the release** (`FASHION.EXE` of 6 April 1996, documentation of 7 April) | [Logic Design's folder](https://files.scene.org/view/demos/groups/logic_design/fashion.zip), 2,071,640 bytes | the final version; its `FILE_ID.DIZ` calls it the winner of the X'96 democompo. **The remake uses this one**, and it is in [`original/`](original/). |
| the beta | [the Symposium '96 folder](https://files.scene.org/view/parties/1996/symposium96/demo/fashion.zip), 2,065,362 bytes | what was shown at Symposium '96 (5 to 8 April 1996). Its documentation announces a final version "with decent Sound Blaster support" and asks people not to spread it. |

They are the same demo, with the same parts in the same order. The release finds the Gravis Ultrasound by trying several addresses and not only the one in the `ULTRASND` variable, has some other notes in the music, a slower approach of the splinters in part 13, small changes in parts 04 and 14, and a program with anti-debugging code in front. Nine of the twelve parts are the same byte for byte, as are the pictures of the painting and of the end. [`re/NOTES.md`](re/NOTES.md) has the comparison.
