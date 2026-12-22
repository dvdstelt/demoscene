# Hyperventilation: what its makers achieved

*Hyperventilation* by the Finnish group Byterapers Inc came 2nd in the PC demo competition at Remedy 1998, held in Stockholm in June. It got 166 points, behind *Destination Goatland* by Noice (227) and far ahead of *Oblivion* by Outbreak (60) in a field of nine ([results][res], [pouët][party]). Mr.Sex and Gurdan wrote the code, Mistral, Mike and Jate made the visuals, and the music is by Yolk and Legend of CNCD. It runs for three minutes and six seconds.

This page draws on our reverse engineering of the executable ([`../re/`](../re/)) and on what the group and the scene wrote about the demo.

## Two weeks and one computer

Byterapers go back to 1986 and the C-64. They moved to the Amiga in 1988, returned to the C-64 in 1994 with the *World of Code* series, and only then came to the PC ([history][brhist]). *Hyperventilation* was their fourth PC demo. The first two, *Drill Me, Please Me* and *Pandemic*, had won the PC demo competitions at Abduction in 1996 and 1997, and this one was meant for Abduction 1998. According to the group's own page they held it back because winning twice had brought practically no prizes, and finished it in two hectic weeks before Remedy ([PC productions][brpc]).

It nearly missed the competition. Mike was the only member at the party, and the finished demo had to reach Mike over the internet. The party had one computer with a connection, and Mike waited ten hours for a turn at it ([PC productions][brpc]).

## A script that reads the song

The parts of this demo do not follow each other by themselves. The program is a player for a script: a table of 168 entries in the program says what happens at which position and row of the song: start this part, fade in that picture, flash red, make the lines jump. The main loop asks the music player where it is and carries out every entry that is due ([notes-core.md](../re/notes-core.md)).

Under the script lies a second, finer layer. The song itself carries "sync" commands with numbers, and more than 770 of them arrive in three minutes, about four per second. The number's range decides what happens: a burst of noise, a blur of the whole picture, or a smear or a shake of the photographs and cards. Its value within the range decides how strong it is. The musicians' patterns thus play the picture as if it were another instrument ([notes-core.md](../re/notes-core.md), [notes-writer.md](../re/notes-writer.md)).

## One layer over everything

Much of what gives *Hyperventilation* its look is not in its parts. It is in the layer that the program draws over all of them: 43 pictures with photographs, cards with words, the credits and coloured tags. They fade, slide, flicker and jump on the beat, and every part calls the same routine after it has drawn its own picture ([notes-writer.md](../re/notes-writer.md)).

Then the finished frame is damaged on purpose, in the same way for every part. The picture can be smeared sideways, with a new random width in every frame, while in some parts the camera zooms in and springs back. White is added and dies away. Finally each line of the screen can be replaced by a random line close to it, which tears the picture like a bad video signal. These effects cost little, since they know nothing about what they distort, and they make very different parts look like one work. The random numbers start from the clock, so no two runs are quite the same ([notes-core.md](../re/notes-core.md)).

## True colour without tricks

Everything is calculated in 32 bits per pixel, at 320×200 in the middle of a 320×240 VESA screen. The menu at the start offers 32, 24, 16 and 15 bits, but that changes only the last step, the copy to the screen. In a palette mode, blending two pictures needs a prepared table or a clever palette. Here a photograph can simply lie half transparent over a 3D scene, with glowing particles added on top.

The price is speed: four bytes per pixel, and no help from MMX, although the music file is called `Hypermmx.xm`. Nothing in the code needs more than a 486 with a floating-point unit ([NOTES.md](../re/NOTES.md)).

## Scenes straight from 3D Studio

The 3D engine reads the artists' 3D Studio files as they are, including the cameras, lights, materials and keyframes that were set up there. The names given in the modelling program are instructions to the engine. An object whose name starts with "lock" follows the camera, which makes it a sky. A light called "glow", "flare" or "flash" gets a lens flare. A material called "feedback" shows the previous frame. An artist could set all of this up without touching the code ([notes-engine.md](../re/notes-engine.md)).

The triangles are filled by assembler routines that write the current triangle's values into their own instructions. They keep a 16-bit depth buffer. Textures are perspective-correct, with an exact division every 16 pixels, but a triangle that fits in 30×30 pixels gets the cheaper, straight kind, where the error stays small. The shiny objects average their texture with a picture of the surroundings, and the bumpy ones shift their position in that picture by the slope of a height map ([notes-raster.md](../re/notes-raster.md)).

## Television sets that show the demo

The credits play in a dark room with seven television sets, and on their screens is the demo itself. The screens have the "feedback" material: their texture is simply the picture drawn one frame earlier. That picture contains the room, the credits and the television sets, whose screens contain the room again, and so on, each level one frame older. When the part starts, the sets still show the end of the part before it.

It costs almost nothing. The program draws into two buffers in turn, so the previous frame is still in memory, and no scene has to be drawn twice ([notes-scenes-b.md](../re/notes-scenes-b.md), section 6). The part with the dark tentacles uses the same idea in another way. It adds a quarter-size copy of the previous frame to the top left corner at half strength, and the copy contains a copy ([notes-scenes-a.md](../re/notes-scenes-a.md), section 7).

## Metaballs, for real

*Hyperventilation* has true metaballs, recalculated for every picture. The program evaluates a field on a grid of 17×17×17 points and turns it into triangles with marching cubes, using the tables that Paul Bourke published. The normals come from the differences between neighbouring points, and the result goes through the same engine as any other object: five balls that reflect a blue environment, later ten with a bumpy skin and orange sparks around them ([notes-scenes-a.md](../re/notes-scenes-a.md), section 8, [notes-fx2d.md](../re/notes-fx2d.md), section 6).

## Bending pictures on a coarse grid

The flat effects share one shortcut. The exact calculation is made only at the corners of blocks of 8×8 pixels, 41×26 points for the whole screen, and the positions in between are interpolated. That leaves about a thousand points per frame, so each may be expensive ([notes-fx2d.md](../re/notes-fx2d.md)):

- In the swirls, three invisible points drift over the screen and twist a texture around themselves.
- The funnel is ray traced. For every point the program solves the equation where a ray from the camera meets a curved funnel, and a sky is added behind it.
- The colourful plasma is two textures, each warped in its own way and added. Both are stored at half brightness, so the sum can never overflow.
- The glowing dots use an idea from printing. Two textures are combined through 64 masks of round dots, each a little larger than the last, as a newspaper mixes ink and paper.

## A clock that runs slow

The program turns screen refreshes into seconds by dividing by 70, the rate of the old 320×200 mode. The 320×240 mode it uses normally refreshes 60 times per second, so every movement that is calculated in seconds runs at 86 % of the speed that was meant. The script is not affected, since it follows the song ([notes-core.md](../re/notes-core.md)).

## Hidden and left over

- The menu offers a "top secret videomode". Choosing it prints a joke, and no such mode exists.
- The text on the loading screen is picked at random from three.
- Started with `-pos` and a number, the demo begins at that position of the song: a tool for testing that stayed in ([notes-core.md](../re/notes-core.md)).
- The scene of a part with a morphing object is loaded and never shown ([notes-scenes-b.md](../re/notes-scenes-b.md), section 7). The code of another part would load `sumu.png` (Finnish for fog) and `biteme.png`, and neither picture is in the archive ([notes-scenes-a.md](../re/notes-scenes-a.md)).
- One file called `PALLO.PNG` is not a picture but a 3D Studio scene, and `lens.png` is a BMP.

## How it was received

The first reaction was the group's own. Byterapers' website called the demo the moral winner and accused Noice of voting for themselves. Noice answered that they had not voted at all, that the demo's dark colours had made its first scenes nearly black on the big screen, and that they had expected it to win. Grendel of Byterapers published the answer and apologised ([Bytenews][brnews]).

Demojournal made it demo of the week in September 1998, with praise for the code, the graphics and the way everything follows the music ([press quotes][brcrit]). It stood 9th in the Hornet Archive's demo chart that August and 6th when the archive closed its charts, and in the autumn of 1999 it led the PC demo chart at Doose ([Bytenews][brnews]).

On pouët it has 137 thumbs up and four down. Legend wrote there that the tune began as a four-channel piece for an Amiga demo that never appeared; Mistral asked for it, and Legend extended it to six channels. Noby praised how the blur is used. Marq summed the demo up as ordinary late-1990s effects combined with ABBA, done exceptionally well and with a good rhythm. Trauma Zero found the 3D poor and the 2D strong, and introspec called it "a glorious mess" ([pouët][pouet]).

## Sources

- The reverse-engineering notes in [`../re/`](../re/), starting with [NOTES.md](../re/NOTES.md) and [PARTS.md](../re/PARTS.md), and the info file in the release ([`../original/`](../original/)).
- [res]: Remedy 1998 results file, <https://files.scene.org/view/parties/1998/remedy98/results.txt>
- [party]: pouët, Remedy 1998, <https://www.pouet.net/party.php?which=32&when=1998>
- [pouet]: pouët, Hyperventilation, <https://www.pouet.net/prod.php?which=309>
- [brpc]: Byterapers, PC productions, <https://byterapers.scene.org/ware-pc.htm>
- [brhist]: Byterapers, history, <https://byterapers.scene.org/history-1sts.htm>
- [brnews]: Byterapers, Bytenews, <https://byterapers.scene.org/misc-bytenews.htm>
- [brcrit]: Byterapers, press quotes with the Demojournal review, <https://byterapers.scene.org/ware-critics.htm>
- Demozoo, Hyperventilation, <https://demozoo.org/productions/40674/>

[res]: https://files.scene.org/view/parties/1998/remedy98/results.txt
[party]: https://www.pouet.net/party.php?which=32&when=1998
[pouet]: https://www.pouet.net/prod.php?which=309
[brpc]: https://byterapers.scene.org/ware-pc.htm
[brhist]: https://byterapers.scene.org/history-1sts.htm
[brnews]: https://byterapers.scene.org/misc-bytenews.htm
[brcrit]: https://byterapers.scene.org/ware-critics.htm
