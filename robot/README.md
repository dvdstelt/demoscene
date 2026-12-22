# You Am I You Am The Robot by Orange

![You Am I You Am The Robot remake](docs/images/robot-strip.jpg)

*You Am I You Am The Robot* is a 64k intro by the Finnish group Orange that won the PC 64k intro competition at The Gathering 1996 in the Vikingskipet hall in Hamar, Norway, at Easter 1996, with 297 points, ahead of Cartoon by Mist (186) and Super Max by Complex (141). Its info file says that dune codes and makes the music, der piipo draws the graphics and lemming does the project management; the end of the intro calls the three of them "the super jazz quartet". It needs a 386 with about 500 KB of conventional and 2.65 MB of extended memory, and plays its music on a Gravis UltraSound (or runs without sound). It is the fourth of Orange's robot intros, after *Robot* (The Party 1994), *Who Else Can Upgrade A Robot* (Abduction 1995) and [*The Sea Robot of Love*](../okean/) (The Party 1995).

The release on scene.org is called `korso100.zip` and its program `RELIGION.EXE`. Orange's own index files its robot intros as `korso.zip`, `okean.zip` and `korso100.zip`; no source we found explains the names.

`RELIGION.EXE` is 63,822 bytes: Tran's PMODE and one 32-bit assembly program packed with Rob Northen's ProPack, with dune's 8-channel music module inside it. Much of it is the code of *The Sea Robot of Love*: the same PMODE build, the same module player and GUS driver, the same timer. It runs in two screen modes of its own, a 59.5 Hz version of mode 13h and a 320x240 mode X at 59.7 Hz. A cloud of white particles over a dark blue background streams into lines and a galaxy, then forms the Orange logo, with the captions "You am I" and "See the Robot inside"; a swirling tunnel of light carries the phrases "neurologicity", "beneathe the waves", "australian aboriginals" and "injection engine"; the camera flies low over a brown landscape; the greetings fade in and out over a brown wavy texture; the tunnel comes back with "float Robot float", "duplication process", "human robots" and "you am the Robot"; the credits name dune, der piipo and lemming; and the Orange logo ends the intro as a relief lit by a moving coloured light. It lasts 4 minutes 6 seconds.

Links: [pouet.net](https://www.pouet.net/prod.php?which=554) · [demozoo](https://demozoo.org/productions/17996/) · [scene.org download](https://files.scene.org/view/parties/1996/gathering96/in64/korso100.zip)

## Watch

A 4K video of the remake is coming to YouTube.

## In this folder

| folder | what it is |
|---|---|
| [`remake/`](remake/) | The remake: every routine ported from the decompiled executable, checked against the original running in an emulator. [`remake/art/`](remake/art/) holds the redrawn pictures. |
| [`re/`](re/) | The reverse-engineering notes for every routine, the unpacker, the emulator harness and the scripts that check the models. |
| [`original/`](original/) | The original release, as it is in `korso100.zip`. |
| [`docs/making-of.md`](docs/making-of.md) | How the remake was made, and the decisions taken on the way. |
| [`docs/techniques.md`](docs/techniques.md) | What Orange achieved in 64 KB in 1996 and how: the fractal particle cloud, the tunnels without a texture, the voxel landscape, the embossed logo. |

## Run it

Download the "You Am I You Am The Robot remake" for Windows or Linux from [Releases](https://github.com/dvdstelt/demoscene/releases), unpack it and start `robot-remake`: the download includes the original release. Or build it yourself; the original release is in [`original/`](original/):

1. Build: `cmake -S robot/remake -B robot/remake/build -G Ninja && cmake --build robot/remake/build`. It needs SDL3, and CMake downloads it if it is missing.
2. Run: `robot/remake/build/robot-remake`. It starts fullscreen; add `--window` for a window.

The remake reads everything from the original file: it unpacks `RELIGION.EXE` as the packer's stub does, reads the tables, palettes, pictures, the font and the texts by address, and plays the module inside it with a port of the intro's own player on a model of the GUS. Nothing from the intro is copied into the source. [`remake/README.md`](remake/README.md) lists the options and the build details per platform.

## How close is it?

![The original (left, from the emulator capture) and the remake (right) at the same moments](docs/images/original-vs-remake.jpg)

*The original (left, captured in the emulator) and the remake (right), at the same moments.*
