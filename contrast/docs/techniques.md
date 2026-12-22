# Contrast: what its makers achieved

*Contrast* by the French group Oxygene won the PC demo competition at Saturne Party 1996 with 510 points and a first prize of 6,000 francs, ahead of *Bomb* by Impact Studios (391) and *Chapi Chapo* by Aegis Corp. (270) in a field of ten ([results][res], [pouët][party]). Its text file credits the code to Oxbab, the 3D graphics to Spiral and Mon and the soundtrack to Clawz of Impact; the sound system is MIDAS by Sahara Surfers. It runs for nine minutes at 320×200 in 256 colours. The release in this repository is the final version of May 1996.

This page draws on our reverse engineering of the executable ([`../re/`](../re/)) and on what the scene wrote about the demo.

## From the Atari and the Amiga to the PC

Oxygene was known elsewhere before it came to the PC. The group moved from the Atari scene to the Amiga in 1994, made demos such as *Control* and *Vision* there, and left for the PC in early 1996; Oxbab, Spiral and Mon went along. *Vision*, coded by Oxbab with graphics by Niko, Mon and Spiral and music by Clawz, came 2nd in the Amiga demo competition at The Party in December 1995, and Oxygene's next release was *Contrast* ([Scenery][scenery]). On the PC Clawz had first joined Impact Studios, so the music of the winning demo came from a member of the group that took second place ([Scenery][sceneryb]).

DemoNews noticed the newcomers. In June 1996 Jim Leonard counted "Oxygene, with their excellent demo Contrast" among the signs that there was room for old-timers on the PC ([DemoNews 127][dn127]).

## The musician holds the clock

Almost everything in *Contrast* moves on one counter: the screen refreshes, 70.086 per second, counted in MIDAS's timer interrupt. After each picture a part steps its motion once for every refresh that has passed, so a slow PC shows fewer pictures of the same movement at the same moment. The 3D scenes are stored that way too, with one camera position per refresh ([notes-core.md](../re/notes-core.md)).

The order of events belongs to the music. MIDAS lets a module carry a "sync" command, which changes nothing in the sound and hands a number to the program. From the second part to the eighth, each part loads its data and then waits in a tight loop until its own number comes out of the song, so a PC that loads quickly and one that loads slowly start the scene on the same note. The same cues change the tunnel's colours, hide the credits' names, put up the three closing words and end the demo: the last one stands in the middle of a pattern, 18 seconds before the song would have run out. The timing of the show is written down in the tracker, between the notes ([PARTS.md](../re/PARTS.md)).

## One table, ten tunnels

The opening tunnel is one table of 256×256 entries, made once. Each entry holds a depth, which falls off with the distance from the centre, and an angle, to which half the depth is added; that addition is what twists the tunnel into a spiral. A drawing routine then walks across the table at a slant, as a rotozoomer walks across a picture, and uses what it finds as the address of a texture pixel. Turning the walk turns the tunnel, and adding a moving offset flies through it, without any trigonometry per pixel.

The part gets ten stages out of this with four drawing routines that differ in an instruction or two. One keeps the vertical step at zero, so the tunnel smears into diagonal streaks. Another keeps the horizontal step at zero and adds the position in the table to the value found there. A third also adds a count along the row, which shears the tunnel into bands. Seven palettes recolour the same texture, and each stage fades in from black on a cue in the music while one more letter of the logo appears: the logo is a single picture, copied a little wider each time. The routines are hand-written assembler that writes the step sizes into its own instructions before it starts, so the inner loop carries them as constants ([notes-intro.md](../re/notes-intro.md), section 3).

## Water whose height is its own colour

The rippling water behind the credits is a flat plane in perspective with bump mapping, which several commenters on pouët single out. No height map exists for it. The program takes the brightness of each texel of the water picture as its height, compares it with the texel four steps along and four steps down, and stores the two slopes. While drawing, it adds the slopes to the screen position and looks up a picture of a soft elliptical light there, which moves around on two circles. The level it finds selects one of 64 shades of the texel's colour from a table.

One detail is easy to miss. The slopes are weighted by a sine that changes sign every 32 texels, so the ripples look raised in one band and sunk in the next ([notes-intro.md](../re/notes-intro.md), section 4).

## Blobs that are only added up

Behind the greetings, ten soft balls melt together. The program does not evaluate ten fields for every pixel. It computes a single ball once, as a 96×96 stamp with the smooth fall-off of Wyvill's "soft objects", and adds that stamp to an empty screen ten times. The sum in each pixel is directly its colour. The palette does the rest: it climbs from black through blue, purple, red, orange and yellow to white, and then goes down through the greys, so that where balls overlap the colour turns white and then grey. The highest sum in the whole part is 174, so four pixels can be added at once in one 32-bit word without a carry spoiling a neighbour ([notes-2d.md](../re/notes-2d.md)).

Mon's painting of a biomechanical head and a woman's face follows. It dissolves in and out in the order given by the grey levels of a second picture, a swirl on the way in and streaks on the way out: 256 levels, one per frame.

## Balls that pass through each other

The sixth part, which Phoenix of Hornet took as a tribute to the old school, builds objects out of shaded balls: 773 for a sea urchin, 200 for a flower that opens, 586 for an insect-like figure. Pasted from back to front, such balls would only cover each other. Here the screen buffer has 16 bits per pixel, with the depth in the high byte and the colour in the low one, and each ball picture carries its own dome of depth. A single comparison per pixel then decides both which ball is in front and where two balls cut into each other, in any drawing order. The conversion for the screen is a copy of the low bytes ([notes-2d.md](../re/notes-2d.md)).

## A wireframe that burns

In the seventh part a wireframe turns while its edges stream outwards and glow. Nothing in it is a particle. Each frame the previous picture is rebuilt from itself in 160 blocks of 20×20 pixels, each block taken a pixel or so nearer to the centre than its neighbour, which enlarges the picture by a twentieth. Each pixel is averaged with a neighbour and loses five brightness levels. The lines are drawn with a small cross-shaped pen just before this happens, so even the newest edge is already smeared when it reaches the screen. Because the brightness stays below 128, two pixels at a time can be averaged in one addition and faded with one table lookup, and a trail reaches black after at most 25 frames. Unlike the movement in the other parts, all of this happens once per picture drawn, not once per refresh ([notes-scenes.md](../re/notes-scenes.md), section 7).

## A 3D engine for scenery

Four parts and the wireframe use one 3D engine, and its strength is the scenes that go through it: a flight of 5,776 camera positions past cog rings and a chrome sphere, an organic tunnel of 4,568 faces, a last scene with an object whose four tentacles are chains of four pieces each. It is integer arithmetic throughout. Faces are sorted with a two-pass radix sort and drawn from back to front without a depth buffer, and the texture mapping is the simple kind, straight across the screen, without perspective correction. The chrome and the glossy red object are environment maps: the direction of a corner's normal picks the texture position ([notes-engine.md](../re/notes-engine.md)).

Shading in 256 colours is the hard part, since every brightness of every colour must already be in the palette. Oxygene prepared a table of 64 brightness rows for each textured scene, holding the nearest palette colour for each, and one palette covers a whole scene. There is no clipping in front of the camera: points too near are pushed back to a fixed distance, and in a few frames a face stretches across the screen ([notes-engine.md](../re/notes-engine.md), section 7).

## Hidden and left over

- Hold the space bar and the background turns dark blue from the moment a picture is finished until the next refresh. It is the coder's meter for the time left over, still active in every part of the final release ([notes-core.md](../re/notes-core.md)). A commenter on pouët passed on the tip in 2001.
- Escape works only during the greetings and at the very end. The rest has to be watched.
- Two shade tables are loaded and never used, and one of the tunnel's drawing routines is in the program twice, byte for byte.
- The pictures are GIF files, read by a decoder that Steven A. Bennett placed in the public domain in 1987 ([notes-core.md](../re/notes-core.md), section 3).

## How it was received

DemoNews rated both the party version and the final version four and a half stars, the highest rating in that issue, which only two 4 KB intros shared ([DemoNews 124][dn124]). It was the fifth most downloaded demo on the Hornet Archive in mid-May 1996 ([DemoNews 123][dn123]) and still in the top ten in March 1997 ([DemoNews 144][dn144]). In September 1996 Unreal of Pulse used it as an example of what faster PCs had changed: many called it slow, but it was visually fantastic, and it had come only half a year after the group's Amiga demo ([DemoNews 130][dn130]).

On pouët it has 102 thumbs up and none down. Phoenix, who reviewed demos for Hornet, called it a favourite for years. Jare credited it with showing that 3D engines were good for more than polygon counts, krabob with its use of colour at a time when design was lacking on the PC, and many write about Clawz's soundtrack before anything else. A few find it too long or too dark ([pouët][pouet]).

## Sources

- The reverse-engineering notes in [`../re/`](../re/), starting with [NOTES.md](../re/NOTES.md) and [PARTS.md](../re/PARTS.md), and the text files in the release ([`../original/`](../original/)).
- [res]: Saturne Party 1996 results file, <https://files.scene.org/view/parties/1996/saturne96a/results.txt>
- [party]: pouët, Saturne 1996, <https://www.pouet.net/party.php?which=1116&when=1996>
- [pouet]: pouët, Contrast, <https://www.pouet.net/prod.php?which=72>
- [scenery]: Scenery Amiga, groups starting with O, <http://old.exotica.org.uk/info/scenery/online/o.html>
- [sceneryb]: Scenery Amiga, groups starting with B (Bomb), <http://old.exotica.org.uk/info/scenery/online/b.html>
- [dn123]: Hornet DemoNews 123, <https://resources.openmpt.org/resources/demonews123.txt>
- [dn124]: Hornet DemoNews 124, <https://resources.openmpt.org/resources/demonews124.txt>
- [dn127]: Hornet DemoNews 127, <https://resources.openmpt.org/resources/demonews127.txt>
- [dn130]: Hornet DemoNews 130, <https://resources.openmpt.org/resources/demonews130.txt>
- [dn144]: Hornet DemoNews 144, <https://resources.openmpt.org/resources/demonews144.txt>
- Demozoo, Contrast, <https://demozoo.org/productions/32542/>

[res]: https://files.scene.org/view/parties/1996/saturne96a/results.txt
[party]: https://www.pouet.net/party.php?which=1116&when=1996
[pouet]: https://www.pouet.net/prod.php?which=72
[scenery]: http://old.exotica.org.uk/info/scenery/online/o.html
[sceneryb]: http://old.exotica.org.uk/info/scenery/online/b.html
[dn123]: https://resources.openmpt.org/resources/demonews123.txt
[dn124]: https://resources.openmpt.org/resources/demonews124.txt
[dn127]: https://resources.openmpt.org/resources/demonews127.txt
[dn130]: https://resources.openmpt.org/resources/demonews130.txt
[dn144]: https://resources.openmpt.org/resources/demonews144.txt
