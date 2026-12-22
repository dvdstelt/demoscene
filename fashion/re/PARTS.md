# Fashion: part timeline

From the complete capture `dump/full.*` (`run_fashion.py --out dump/full --snap-parts`, 100 million instructions per second) and the notes of the parts. Main (0xc41) calls the parts one after the other; the order is fixed and there is no loop.

## Time

- **Program time** is the emulated time since the program started, in seconds; the capture's logs use it. **r** is the program time × 70.0863, refreshes of mode 13h from the start; the remake's clock. A **record** is one picture of the capture, one per refresh of the mode that is on.
- **Music time 0** is program time 0.438075 s, when the player's timer starts (`Soundtrack::kProgramStart`). Row 0 of order 0 plays at music time 0.6512 s.
- Records and r run apart, because two modes have another rate: 320x256 (part 05, the picture of part 13, the stills of part 14, the end) 57.6 Hz and 640x480 ("sys") 59.94 Hz. Mode 13h, the 133-row mode of parts 07 and 11 and the 320x400 mode of part 08 have 70.0863 Hz.
- A part starts when the one before it has returned and main has unpacked its file. Main unpacks several files ahead: 05, 04, 03 at the start, 10 to 06 at the end of part 05, 12 and 11 during "sys", 13 after part 12, 14 after part 13. The time that takes is the emulator's; a slower machine shows it as a longer black pause.
- Inside a part, everything waits for the music (`waitMusic`, `musicReached`), so its phases start at the same row on every machine.

## Parts

| part | starts: program time (s) | record | music | frames drawn | on the screen |
|---|---|---|---|---|---|
| (start) | 0 | 0 | | | the question for a monitor or a big screen, the sound card, 44 dots for the samples; mode 13h at 0.4195 |
| 03 | 0.5659 | 39 | 00:00 | 431 | the emblem and its plate fly in, the name, the fade |
| 04 | 9.8153 | 687 | 03:38 | 1,598 | the smear and the six names of the credits |
| 05 | 32.6348 | 2287 | 0e:01 | (a still) | the girl, 320x256; main loads five files behind it |
| 06 | 34.2397 | 2379 | 0e:2e | 602 | the bars over the girl, then the shards |
| 07 | 45.7197 | 3155 | 13:34 | 627 | the hairy lump |
| 08 | 54.8362 | 3794 | 17:37 | 362 | the three lights |
| 09 | 60.3170 | 4178 | 1a:13 | 1,193 | the curls, the squares, the head, its spikes, the white |
| 10 | 80.0466 | 5560 | 23:04 | 535 | the rock |
| "sys" | 89.8203 | 6245 | 27:19 | (a still) | the painting, 640x480, until part 11 takes the screen (mode 13h at 108.9082) |
| 11 | 90.0296 | 6259 | 27:1f | 1,267 | under the painting it waits; the inside view; the boots |
| 12 | 133.2188 | 9094 | 3a:2a | 624 | the tube |
| 13 | 142.3641 | 9735 | 3e:2e | 1,286 | the wasp in the dark, in the shaft, the counter, the splinters, the picture |
| 14 | 161.7069 | 11075 | 47:14 | 2,036 | the picture stays; the stills of the room from 4b:00; the flight from 50:03 |
| the end | 219.6318 | 14989 | 61:01 | (stills) | the boy in his sweater: he blinks twice, sinks and falls; the title is written; the fade to black |
| (exit) | 231.4302 | 15669 | 61:28 | | text mode; the program ends |

The frames drawn are the lines of `full.clock` (a part looks for a key once per frame). Part 13 needs one refresh per frame nearly always, part 14's flight one or two.

## Music positions the parts wait for

Order and row in hexadecimal; the program time is that of the row's tick.

| part | position | what starts there |
|---|---|---|
| 03 | 02:38, 03:2a | the name; the fade to black |
| 04 | 04:00, 06:00, 08:00, 0a:00, 0c:00, 0d:00 | Jace, Balance, Danny, Lowlife, Jenkins, Rogue; each name goes 0x20 rows after an odd order starts, Jenkins at 0d:00, Rogue at 0e:00 |
| 06 | 0f:1c | the bars |
| 06 | 10:00 | the shards; at 12:28, 13:00 and 13:28 the parts of its ending |
| 07 | 13:3a, 17:28 | the first picture; the object leaves |
| 08 | 18:00, 19:2d | the first picture; the fade of the lights |
| 09 | none | it runs by the timer from its call (notes-p09-p10.md) |
| 10 | 24:00, 26:30 | the first picture; the object leaves |
| 11 | 28:00, 2e:02 | the painting fades in; it fades out |
| 11 | 37:20, 3a:08 | the inside view fades to black, and then the boots come; the zoom into them |
| 12 | 3e:28 | the end of the part |
| 13 | 3f:00, 46:30 | the first picture; the white flash |
| 14 | 4b:00, 4d:03, 4e:03, 4f:03, 50:03, 60:00, 61:00 | the picture fades to black; three stills of the room; the flight; it ends in white; the boy's first picture has faded in |
| the end | 61:20 (set by main) | the last note, after the pause |
