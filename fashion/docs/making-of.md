# Making of the Fashion remake

Fashion went straight to the executable, like the remakes before it, and followed the way of working in [../../docs/how-it-was-made.md](../../docs/how-it-was-made.md): decompile every routine, model it in Python against the original running in an emulator, then port it and compare the port with a capture of the original.

## Which version

scene.org has two archives with the same name, one in Logic Design's own folder and one in the folder of Symposium '96. Both were unpacked and run before anything else was decided. The Symposium file calls itself a beta, has fewer bytes of music and fewer checks for the sound card; the other one carries the date of X'96 and names itself the winner there. So the remake is of the latter, and the beta was only used to compare ([`re/NOTES.md`](../re/NOTES.md), "The beta").

## Unpacking

`FASHION.EXE` is three DOS programs in a row and an overlay behind them. `re/unpack.py` undoes WWPACK for the first and the third, finds Tran's PMODE and the 32-bit program in the third, and unpacks the 16 files of the overlay (each byte XORed with 0xab, then LZW). The remake's `src/exe.cpp` does the same at start-up, in C++, and its output is compared with the script's byte for byte. The second program, with its anti-debug code, does nothing for the demo and was left alone.

One look at the overlay changed the plan: twelve of the files start with "LD" and are programs. Each part of the demo is linked on its own, from one library. A script (`re/models/engine/sharedmap.py`) searched every part for the routines of the first one, and the table it made is the map for all the work that followed: which routine is where, and in which parts a routine differs. The library was decompiled once, with a Python model of its 3D engine; the parts could then be decompiled side by side, because everything they share was already known.

## Running it headless

The emulator harness is the earlier demos' with Fashion's addresses (`re/run_fashion.py`): unicorn runs the program at 100 million instructions per second of emulated time, without DOS, with the VGA, a VESA BIOS, the timer chip and a Gravis Ultrasound emulated in Python. It answers the question for a monitor or a big screen with the monitor. The capture has one record per screen refresh, with the picture and the palette, and beside them the music position, every register write to the sound card, a line for every frame a part draws, and a snapshot of the machine at the start of each part.

A run of the whole demo takes hours, so short runs that skip the parts before a given one (`--from-part`) gave every part a preview on the first day. They start a little differently from the real thing, so all times were checked again with the full capture. It moved the start of part 13 by two seconds from the estimate, and with it the first part of the wasp's flight, which the estimate had cut off.

## Decompiling and porting

The work was cut into scopes with a shared brief ([`re/BRIEF.md`](../re/BRIEF.md)) for the notes and another ([`re/PORT.md`](../re/PORT.md)) for the scenes: the engine, the music, and the parts in groups that belong together, such as 07 and 08, which are one idea in two forms. The framework is the one of Contrast and its predecessors: a clock in screen refreshes, render targets, the offline modes. The engine became `src/fashion/engine.*`.

Parts 11 and 12 came last. Both show an object from the inside, and there the perspective table's end becomes visible: everything nearer than its last entry gets the same scale. The shared engine did not need that for the other parts, where nothing that is drawn comes so close.

What the models found, more than the reading did:

- **The sort key.** The first model of the engine gave the emblem of part 03 almost to the pixel, with a few dozen pixels wrong. They were left as unexplained. Two other parts, done later, needed a depth key with a strange extra term to match at all. It is a register that the program does not clear; the engine and its notes were corrected, and the wrong pixels of one frame of part 03 went from 49 to 5.
- **The timer.** The parts count timer interrupts, and those looked like screen refreshes. They are 0.12 % slower. In a part of 25 seconds that is two frames, enough to see in a comparison.
- **The shards of part 06** do not get their colour from the engine's formula. The program reads its table of squares at an odd address there, and the remake reads the same wrong number from the file.
- **The screen of 256 rows** runs at 57.6 Hz and not at 59.9. The parts that use it count its refreshes, so their fades are longer than they first seemed.

## Decisions

- **Clock.** The remake's time is the program's time in refreshes of mode 13h, as a fraction. Everything that the original steps by the timer or per frame is evaluated at that fraction. The parts that feed a picture into the next one step at the original's rate or a multiple of it, and are replayed from far enough back after a seek.
- **Feedback in finer steps.** In parts 07 and 08 the old pictures are up to six pixels apart. In 320×200 they melt together, at a high resolution they are visible as copies. The remake takes three smaller steps per refresh, with weights that keep the average age of the picture.
- **Levels first, palette last.** Where the original mixes palette indices, the remake mixes levels in float and looks the colour up at the end. The rounding down is not dropped: it makes the picture darker or moves its colour, so its average is taken off. In part 11 that alone was wrong in the darkest places: the average pulled them down to black, where the integers stop at one. The remake has that floor too.
- **Light from three lines.** Part 08 shows red, green and blue in lines of their own, which the eye adds up. The remake shows the sum. The lines add up as light and not as numbers in the palette, so the sum is made with a gamma of 2.2. An average of the capture's pixels is darker than both.
- **Draw order.** The original has no depth buffer. It sorts faces and draws over, with errors where large faces cross. The remake sorts with the same key and has the same errors, because they are visible: at the wheel of part 14, for example.
- **Quirks that stay.** Five splinters of part 13 are partly black, and one shows the whole picture squeezed. The wasp's path bends sharply at its keys. The counter says 23807.

## The pictures

Every hand-drawn picture was redrawn at high resolution with ChatGPT, following [../../docs/redrawing-pictures.md](../../docs/redrawing-pictures.md), and fitted onto the original by `remake/tools/align_art.py`; [`remake/art/README.md`](../remake/art/README.md) has the prompts and the fits. Every one came back faithful at the first attempt. Two needed something new:

- **The blink.** The boy at the end closes his eyes for a moment, and in the original only 72 pixels change. Two redraws never agree in every hair, so the second one was asked for as an edit of the first, and only the rectangle around the eyes is taken from it (`--patch`).
- **The counter's letters** are a strip of 212 × 16 pixels, too long for an image generator. The tool cuts it into three rows for the upload, fits each row, and joins them again.

The painting before part 11 and the picture at the end of part 13 show nude figures and have no redraw and no upscale. They are shown with their original pixels.

All textures and light maps got 4× upscales (`remake/tools/upscale_art.py`). The model that makes them shifts the colours a little. Correcting every texel to its exact mean brought the original's stair steps back, so the correction is blurred by one and a half texels.
