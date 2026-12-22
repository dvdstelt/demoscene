# How Fashion was done: the techniques of 1996

*Fashion* won the PC demo competition at X'96 in the Netherlands (6 to 9 April 1996, [results][x96], [pouët][pouetx]). On the same weekend a beta came second at Symposium '96 near Hamburg, with 270 votes against 361 for Blank's *Latex* ([results][sym96]). Logic Design's documentation calls it an old production that was planned for The Party 5 and was not finished in time. It asks for a 386, and suggests a 486DX, a VESA local-bus graphics card and a Gravis Ultrasound. DemoNews reviewed the demo three weeks after the party ([issue 122][dn122]) and gave it an 8 twice.

How it works comes from the reverse engineering in this repository ([`../re/`](../re/)). The addresses are near pointers: of the main program, or of the part that is named. What we could not check is listed at the end.

## A file full of programs

`FASHION.EXE` is a chain. A small program, packed with WWPACK, opens its own file, takes over DOS's exit call and runs the programs that follow it one after the other: when one ends, the next one starts. The second program does nothing for the demo. It hides behind a decryptor that uses the debugger's interrupts (`int 1` and `int 3`), and the beta does not have that part. The third is the demo: Tran's PMODE and a 32-bit program of 165 KB ([`../re/NOTES.md`](../re/NOTES.md)).

Behind it come 16 files: every byte XORed with `0xab`, then LZW. One holds the music, two the same painting in two resolutions, one the pictures of the end. The other twelve are the parts, and each part is a complete 32-bit program with its own entry point, stack and data. Main loads several of them ahead, calls each one far, and hands it five things: an interrupt service, a memory service, the address of the timer count, the address of the music position, and one bit about the screen. That is the whole interface, so two coders could work on parts without sharing more than a library.

They did share the library. Eleven of the twelve parts carry the same routines, linked in at other addresses, and small variants show where a part needed something special: the table in the notes marks them. In a remake the library is written once. In 1996 it was in memory once per part.

## Two clocks and a question

At the start the demo asks "Do you want [B]igscreen mode or [M]onitor mode?". The parts use the answer to choose their screen mode.

A part waits for the vertical retrace once per frame and moves by the timer. The timer chip is set to 70.002 Hz and mode 13h shows 70.086 pictures per second, so about every 830 frames a part finds that no time has passed. Everything larger follows the music: the parts wait in a loop for a pattern and a row, and ask again in every frame. On a slower machine the demo skips pictures, but it stays with its music.

## The group's own module player

The module begins with the words "Een Vaag Roulerende Mod". It is a FastTracker 2 song written out in the group's own format: 12 channels, 300 tracks, 450 different events, 44 samples, delta-coded and just under 512 KB, the memory of a well-equipped Ultrasound ([`../re/notes-music.md`](../re/notes-music.md)). The player runs on the card's own timer, a tick every 17.6 ms, and writes to the card at once. By default the samples go over byte by byte, each one read back to check it; the switch `/D` uses DMA.

It has its slips, and they are part of the sound. A panning envelope with a loop runs once and then stops, because the code stores the low byte of an address where the loop's start should go. For a sound in the middle the 8-bit arithmetic turns the envelope's movement to the other side.

The end part uses the player as an instrument. When the boy starts to sink into his sweater, main stops the music and the last chord hangs while he falls. Then it sets the position to the song's last note and lets the player go on.

## One engine, all mirrors

Almost every object in *Fashion* is environment-mapped: the emblem, the head, the rock, the wasp, the wheel ([`../re/notes-engine.md`](../re/notes-engine.md)). The usual method takes the rotated normal's x and y as a texture coordinate. Logic Design's engine leaves the normals alone. It turns two fixed axes the other way, once per object, and takes for each vertex the squared distance between the normal and the axis. For vectors of a fixed length that distance is the same as an angle, and with a table of squares it costs three lookups and two additions per coordinate, without a multiplication.

The rest saves work in the same way. The rotation of a point uses Winograd's trick to save multiplications, and the perspective comes from a table. The faces are sorted by depth with a radix sort in two passes and drawn from back to front. The filler steps the texture coordinates once per face, along its widest row, writes the resulting offsets into its own unrolled loop, and then draws every row with it.

That loop is why every texture is in memory twice, one copy right after the other: an offset may point beyond the end. In part 13 the second copy was made with 195 rows, but its texture has 240. Five of the splinters are therefore black at the bottom, in every showing of the demo.

The sort has a slip too. To add three depths the code shifts the second one, adds it, and then adds the third one to the same register without clearing it. The key counts the second corner a quarter too much. It took a comparison of our model with the original, pixel by pixel, to see it.

## The past as a brush

Five parts never draw a clean picture. They mix the new one with the one before, and each part gets something else out of that:

- **Part 04** blurs the drawn buffer along its rows, never clears it, and shows a slow average of it. The object that wanders there is only seen as a dark smear.
- **Part 06** enlarges the old picture by 8/7 in every frame, around a centre that moves. Every shard becomes a row of growing copies of itself.
- **Part 07** adds one quarter of the new picture to three quarters of the old. The object's texture is plain noise. As the object turns, the mix draws the noise out along the movement, and the lump grows hair ([`../re/notes-p07-p08.md`](../re/notes-p07-p08.md)).
- **Part 08** does the same with one eighth and an enlargement: streams of light from three spiky objects.
- **Part 11** is seen from inside an object, with the trail of part 07. The texture is a picture of light on water, so the walls shimmer as the object turns, and the trail makes them soft ([`../re/notes-p11-p12.md`](../re/notes-p11-p12.md)).

All of it is done on palette indices, four pixels in one 32-bit addition. That works because the palettes of these parts are ramps, where the mean of two numbers is the mean of two colours.

## True colour in 256 colours

Part 08 has a red, a green and a blue light, with 64 levels each, and they mix. In mode 13h that needs a palette of 262,144 colours. The part switches to 320×400, makes every cell four pixels wide and three lines high, and gives each light one of the three lines. The eye adds them up. To hide the pattern, the order of the lines changes at every refresh, in a sequence of 24 in which every line shows every light eight times, and every second column moves by a line. A screenshot shows coloured bricks. A viewer sees soft light.

The other screen modes are of the same kind. Parts 07 and 11 make each row three lines high, which leaves 133 rows and a third less to draw. Parts 05, 13 and 14 and the end show their pictures in 320×256, which no VGA mode offers: seven values for the graphics chip make one that runs at 57.6 Hz. The painting between parts 10 and 11 is in 640×480 with VESA, and a second copy of 360×480 is there for cards without it.

## 23,807 faces

While the wasp flies, a counter in the corner says "23807 faces" ([`../re/notes-p13.md`](../re/notes-p13.md)). It does not count. The number is in the code, and the wasp has 1,974 faces. The year before, NoooN's *STARS* had shown a bee with the caption "23806 faces" ([how STARS was done](../../stars/docs/techniques.md)): Logic Design's insect has one more. Optimus saw the reference on [pouët][pouet] in 2001.

The joke goes on. The wasp flies into a turning fan, the counter runs down to zero, and 68 splinters come out. They fly to their places, and together they are the next picture. The wasp itself is two shapes: its body and its wings move between them at two speeds, so the wings beat ten times per second while the legs swing slowly. The shaft behind it is a loop of eight rendered pictures, a new one at every refresh.

## Slips that became the look

- **The shards of part 06** have normals with an odd component, so the lookup in the table of squares reads half of one number and half of the next. The result is a constant that is wrong for every shard, and it decides their colour.
- **The still pictures of the room** in part 14 have angles that add up from one to the next, and to the camera's place. The code says "add" where "mov" was meant, by all signs. The pictures look chosen, and perhaps they were, after the fact.
- **The tube of part 12** adds two textures, a glow and clouds. The object has no texture coordinates of its own, so the clouds give one single texel, and all that they do is to make the glow one level brighter.
- **Left over from the making:** in part 07 some keys still print the object's angles, and part 13 adds a wobble whose three angles are all zero.

## Not verified

- **The Party 1995.** pouët lists the demo as disqualified there, and fractalgp wrote in 2001 that there was no real reason for it. The documentation only says that it was not finished in time.
- **What came after.** A Jace and a Nix made [JIZZ](../../jizz/docs/techniques.md) for The Black Lotus in 1997, and Logic Design's member list has both names. fractalgp wrote on pouët that the group was about to join The Black Lotus's PC team. Neither release says that they are the same people.
- **Who wrote what.** Nothing in the code says which of the two coders wrote which part. A message in the player names Balance.
- **Which pictures were painted, rendered or scanned.** Two are signed by Danny. On pouët Optimus wrote in 2007 that Danny often copied his motifs. We did not look for the sources.
- **Speed on a real machine.** Our emulator draws a frame per refresh nearly all the time, and only the room of part 14 needs two at times. A 486 of 1996 will have been slower, above all in that room.
- **The Sound Blaster.** The release has a player for it. We only followed the Gravis Ultrasound.

## Sources

Reverse engineering in this repository: [`../re/NOTES.md`](../re/NOTES.md), [`../re/PARTS.md`](../re/PARTS.md), [`../re/notes-engine.md`](../re/notes-engine.md), [`../re/notes-music.md`](../re/notes-music.md), the notes of the parts in [`../re/`](../re/), [making-of.md](making-of.md), [`../remake/README.md`](../remake/README.md), and `FASHION.DOC` and `FILE_ID.DIZ` from the release.

The scene record:

- [pouët: Fashion][pouet] (comments 2001 to 2021)
- [pouët: X 1996][pouetx], and [the preliminary results of X'96][x96]
- [The official results of Symposium '96][sym96]
- [DemoNews #122][dn122] (26 April 1996), a review

[pouet]: https://www.pouet.net/prod.php?which=73
[pouetx]: https://www.pouet.net/party.php?which=50&when=1996
[x96]: https://files.scene.org/view/parties/1996/x96/results.txt
[sym96]: https://files.scene.org/view/parties/1996/symposium96/results.txt
[dn122]: https://resources.openmpt.org/resources/demonews122.txt
