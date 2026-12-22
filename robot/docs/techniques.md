# You Am I You Am The Robot: what its makers achieved

*You Am I You Am The Robot* by the Finnish group Orange won the PC 64k intro competition at The Gathering 1996, held in the Vikingskipet hall in Hamar, Norway, at Easter. It took 297 points, ahead of *Cartoon* by Mist (186) and *Super Max* by Complex (141) in a field of twelve; *Inside* by CNCD won the PC demo competition of the same party with 173 ([results][res]). The info file says that dune does the code and the music, der piipo the graphics and lemming the project management, and the intro's own credits call the three "the super jazz quartet". It is one 63,822-byte program, `RELIGION.EXE`, that runs for just over four minutes.

This page draws on our reverse engineering of the executable ([`../re/`](../re/)) and on what the scene wrote about the intro.

## The fourth robot

The intro closes a series that began with *Robot* at The Party 1994 and went on with *Who Else Can Upgrade A Robot* and [*The Sea Robot of Love*](../../okean/docs/techniques.md). The last of these was little more than three months old, and dune took its foundation over as it was: the same build of Tran's PMODE, byte for byte, the same timer that every part copies, and the same player for the Gravis UltraSound, with one new effect for repeating notes ([NOTES.md](../re/NOTES.md), [notes-music.md](../re/notes-music.md)). The seven parts on top of it are new work.

Packed with Rob Northen's ProPack, the program unpacks to 451,582 bytes. Dune's 8-channel module is inside it, with 91,848 bytes of samples. Only three pictures were made by hand: der piipo's font, the word "orange" as a black-and-white picture, and a rock texture of 64×64 pixels. The cloud, the tunnels, the landscape, the moving backgrounds and most of the colours are calculated.

## Sixty frames per second, twice

*The Sea Robot of Love* slowed the screen down to 50 Hz. This one settles near 60 Hz with two screen modes of its own, because its parts need different things. Four parts use a version of mode 13h, 320×200 with one byte per pixel in a row, stretched to 524 lines: 59.46 frames per second. The tunnels and the landscape use 320×240 in mode X at 59.71, where several pages fit in video memory, and they draw into three pages in turn ([notes-core.md](../re/notes-core.md)).

As in the earlier intro, every part locks its own timer to the retrace and moves everything by one step per refresh. The drawing may take longer without the motion slowing down. The last part needs it: on our emulated PC its picture is only ready every second refresh.

## A cloud that spells its maker

The intro opens on a galaxy of soft white dots that streams, folds into fans and bars, and after three quarters of a minute gathers into the word "orange". It looks like a cloud in space, but nothing in it is 3D. The 5,600 dots are a fractal, the kind made with a "chaos game": take a point, apply one of four simple transformations chosen at random, draw the result, and repeat. The shape depends on 24 numbers, and here all 24 swing on slow sines of their own.

Played with fresh random numbers in every frame, such a cloud would only flicker. Dune restarts the random generator from zero for each frame. Dot number 1,000 is then always reached by the same thousand choices, so when the 24 numbers change a little, it moves a little, and the fractal flows as if it were made of particles. The logo works the same way. At the start 5,600 random points are picked from the letters, one for every dot, and the word appears by mixing the two positions.

The 24 numbers are written straight into the instructions that use them, once per frame. In three stretches the transformations blow up and throw nearly every dot off the screen, and the intro simply plays on through that. The trails are averaged four pixels at a time in one 32-bit register, and the blurred shapes in the background are a small piece of the same logo, magnified four times ([notes-particles.md](../re/notes-particles.md)).

## Tunnels with no texture

DemoNews yawned at the tunnel, and the tunnel was indeed a familiar effect. The way this one is made is less so. For every pixel the program needs a depth and an angle, which normally come from a square root and an arctangent. Dune's code has neither. It plots 625 rings of 2,048 points each, from the smallest to the largest, and writes the ring's depth and the point's angle into every pixel that is still empty. The cosine needed for the rings is made from two starting numbers by repeated addition and multiplication. Rounding errors pile up in it, so the tunnel is slightly lopsided, by up to four pixels in the corners of the screen.

There is no picture on the walls. The pattern is a sum of waves: some run along depth plus angle, others along depth minus angle, which gives two families of spirals that cross and slide through each other. The second part folds the sum into contour bands. The fifth part reuses the table and the waves differently, and takes two sums as coordinates in a map of one round light, which turns the same tunnel into a bent, glossy surface. The colours are a grey ramp multiplied by three slowly changing amounts of red, green and blue. In the first tunnel words flash up at the bottom, each for a single row of the music, which at this tempo is a seventeenth of a second ([notes-tunnels.md](../re/notes-tunnels.md)).

## A landscape from a fixed seed

The landscape is a voxel flight over a map of 256×256 heights. The map is not stored. It grows from a fixed random seed by midpoint displacement, always pushing in the same direction, then the extremes are cut off at one level, smoothed twice and bent through a power curve. What was cut off becomes the plains, and what was not becomes the mountains. The light is baked in once, from the difference between neighbouring heights, by picking the nearest palette colour for each shade of der piipo's rock texture.

Each frame casts 160 rays, two pixels wide, with 199 steps along each ray, from near to far, and draws a piece of column only where the ground rises above what is already there. The division for the perspective is looked up in a table made in advance. The camera has a quirk: it turns its view only three quarters as far as its course, so it slides partly sideways through the curves, and its eye rises twice as fast as it sinks ([notes-voxel.md](../re/notes-voxel.md)).

## A texture that boils

The brown clouds behind the greetings and the credits come from random dots, blurred. After that, nobody animates them. In every frame each group of four pixels is fetched from a randomly chosen spot at most one pixel away, and the result is averaged with the picture before it. The dots scramble and the blur keeps repairing them, so the surface seethes forever without going anywhere. The credits are the greetings' code a second time, at another address, with one page of names instead of two ([notes-texts.md](../re/notes-texts.md)).

## The logo in relief

The finale presses the logo into a moving surface and lights it. The logo and four waves that bend each other are added into a field of heights. The differences between neighbouring heights are calculated four pixels at a time by subtracting whole 32-bit words, and they shift the position at which each pixel looks into a picture of a soft light. That is bump mapping by environment map. The strength of the relief breathes over 37 seconds and starts at nothing, so the word "orange" rises out of a flat surface ([notes-texts.md](../re/notes-texts.md)).

Then the intro ends as one gesture. The number that fades the picture also sets the master volume of the music, and the program stops when the volume reaches zero. The song has more to give: the intro leaves it at position 67 of 83 ([notes-music.md](../re/notes-music.md)).

## Hidden and left over

- The start menu offers a GUS, "sb/nosound", and Escape "for weenies". Without a GUS the parts run on an imitation of the music's clock, about 4 % too slow, and random notes go to the AdLib chip ([notes-core.md](../re/notes-core.md)).
- The second question offers to loop. In the second round the intro falls apart, according to the code: the font is shifted out of existence, so there is no text, and the tunnels lose their pattern because their two starting numbers were overwritten by the first round ([notes-core.md](../re/notes-core.md), [notes-tunnels.md](../re/notes-tunnels.md)).
- One more caption, "auralworks", is drawn into the last picture of the second tunnel, which is never shown.
- Before it returns to DOS, the program wipes the music from memory.
- The archive is called `korso100.zip` and the program `RELIGION.EXE`; no source we found explains either name.

## How it was received

Phoenix reviewed the intro in DemoNews three weeks after the party and gave it 9 for effects, 7 for design, 8 for music and 8 overall. The review found it less well organised than *The Sea Robot of Love*, but with "some brilliant effects in 64k", and singled out the fast landscape and the light-sourced logo at the end ([DemoNews 122][dn122]). The archive's own listing gave it four stars, more than any other 64k intro from that party ([DemoNews 124][dn124]).

On pouët it has 89 thumbs up and two down, and dune's soundtrack gets most of the praise. Opinions on the rest have moved with the years. In 2000 Shifter thought it was the first intro in which they had seen the embossed look, by then a cliché. d3pth picked out the landscape in 2005, while slux called it the weakest part a year later. To noby, in 2012, the pacing did not work and the effects were a bit ugly. Neoman asked in 2017 how this had been possible in 1996 ([pouët][pouet]).

## Sources

- The reverse-engineering notes in [`../re/`](../re/), starting with [NOTES.md](../re/NOTES.md) and [PARTS.md](../re/PARTS.md), and the info file in the release ([`../original/`](../original/)).
- [res]: The Gathering 1996 results file, <https://files.scene.org/view/parties/1996/gathering96/results.txt>
- [pouet]: pouët, you am i you am the robot, <https://www.pouet.net/prod.php?which=554>
- [dn122]: Hornet DemoNews 122, <https://resources.openmpt.org/resources/demonews122.txt>
- [dn124]: Hornet DemoNews 124, <https://resources.openmpt.org/resources/demonews124.txt>
- Demozoo, You Am I You Am The Robot, <https://demozoo.org/productions/17996/>

[res]: https://files.scene.org/view/parties/1996/gathering96/results.txt
[pouet]: https://www.pouet.net/prod.php?which=554
[dn122]: https://resources.openmpt.org/resources/demonews122.txt
[dn124]: https://resources.openmpt.org/resources/demonews124.txt
