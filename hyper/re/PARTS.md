# Hyper: part timeline

From the complete capture `full.*` (`run_hyper.py`, 300 million instructions per second, 59.94 Hz, video mode 1: 320 x 240 x 32 bits; records 0 .. 11,587; the program sets text mode and exits in refresh period 11,588, program time 193.33 s, t = 186.12 s) and notes-core.md (clock, script, frame-wide effects). Record k of `full.frames` is the screen from program time (k + 1) / 59.94048 s. `models/core/parts.py` makes the tables below (`--sheets` a contact sheet per part in `models/core/runs/partNN.jpg`, 8 records spread over the part; `--events --no-writer` the script entries; `--syncs` the sync values). The scopes' notes describe what each part draws: notes-scenes-a.md, notes-scenes-b.md, notes-fx2d.md, notes-writer.md.

## Time

- **t = 0** is the display start of record 431 (program time 432 / 59.94048 = 7.20715 s): the first record with a music position, the moment `sheet.py` and `frames2mp4.py` use. Record k is on screen from t = (k - 431) / 59.94048. Before it: the text-mode loading screen (the loading message and the progress bar), the video-mode menu (the capture presses '1' in record 267), `delay(500)`, the mode set (record 297, black from then on), `delay(2000)`, MIDAS's set-up and `hypermmx.xm`. `MIDASplayModule` runs during refresh period 431.
- **Refreshes.** [0x45dba0] counts every retrace from the first after `tmrSyncScr` (inVR at line 490 of period 432): in every record k >= 431 of `full.ticks`, refresh2 = k - 431 (no refresh is lost in the whole capture). It becomes n at t = (n - 0.0667) / 59.94048.
- **Pictures.** An iteration starts at an inVR (or at once, if the counter already moved while the previous frame was drawn), draws, and flips with VBE 4F07 without waiting; the page is latched at the next retrace. When the part keeps up, record k shows the picture of the iteration that saw [0x45dba0] = k - 432 and [0x45db9c] = refresh(k) - 1. A frame that takes longer than the rest of its refresh period (from line 490) is flipped in the next period, so its picture comes a record later, even where the part draws a frame every refresh (space2 shows most of its pictures at record c + 433): the picture of each pass comes from 0 to 3 records after c + 432, and `full.clock` (models/core/hooks_clock.py) has the flip of every pass (`remake/src/hyper/frame_steps.h` lists them). Main calls the frame routine (the `draws` column of `full.ticks` counts the calls at 0x4005b1) once in 9,585 of the 11,150 refresh periods 432 .. 11,581, twice in 72 and not at all in 1,493: 9,729 frames in all. A part that needs more than a refresh for a frame shows each picture for two or more records; the table gives each part's rate (frame-rate dependent motion is listed in the scopes' notes).
- **Part counters.** [0x45db9c] is 0 from the script entry that starts a part (the part calls 0x40128c and 0x40129c) and 1 in its first frame; the table gives it at the part's first and last record. hallu and piikit2 take turns (21:00 .. 29:00), and when one is set up again its counter counts from its first start, the other part's time included: hallu's counter at record k is k - 4775 throughout, piikit2's k - 5411. ball2's set-up at 40:50 does the same (k - 9052 in both of its parts), while mefis's second start at 40:00 starts from 0 again.
- **Music.** The player ticks about every 21,933 PIT clocks (18.382 ms, tempo 136; the exact times follow MIDAS's timer, notes-music.md section 6) from period 433 line 69.4 (t = 0.01889 s); the song's first row (order 0 row 0, with the sync value 0x1c) is played at the third tick, t = 0.05565 s, row 1 at t = 0.11080 s. Speed 3 throughout, except orders 33 and 34 (speed 6 to 9, tempo 139 at 33:60, 136 again at 34:00); order 0 is 32 rows (pattern break at row 31). The order:row in the table is what `MIDASgetPlayStatus` gives at the record.
- **Script.** Main reads the position at the start of an iteration (before waiting for the refresh) and runs every due entry after that iteration's frame, so an entry's effect is drawn from the next iteration. In the capture an entry runs 1 to 4 records after the first record whose position has reached its row (of the 72 script positions: 1 record for 29, 2 for 35, 3 for 7 (5:32, 32:58, 43:00, 46:00, 47:00, 49:48, 50:60), 4 for 50:00, in metamap, whose frames take about two refreshes; the delay depends on when the row arrives within the frame in progress) (the `.script` frame column is the refresh period it runs in; notes-core.md, "The clock"), and its effect is on screen one or two records after that.
- **The remake** takes t = 0 as above, counts [0x45dba0] = floor(t x 59.94048 + 0.0667), draws the picture of iteration c for the interval [(c + 1) / 59.94048, (c + 2) / 59.94048), starts each part's counter from its script entry, and plays the song from t = 0 with its first tick at 0.01889 s.

## Parts

Records are `full.frames` records; t runs from the start of the part's first record to the end of its last; music is the position at the first and the last record; the counter is [0x45db9c]; frames drawn counts the frame-routine calls in the part's records; the script entries are the indices in the script (0x453aa0), with the number of writer entries (type 3, 0x4052c4; notes-writer.md) in brackets.

| # | part | frame routine | records | t (s) | music | counter first..last | frames drawn | drawn per refresh | script entries (writer entries) | on screen |
|---|---|---|---|---|---|---|---|---|---|---|
| 0 | start | - | 0..431 | -7.190..0.017 | -..0:00 | 0..0 | 0 | 0.000 | - | the loading screen and the video-mode menu in text mode, then black from the mode set (record 297) |
| 1 | space2 | 0x403f68 | 432..2235 | 0.017..30.113 | 0:00..9:00 | 0..1803 | 1520 | 0.843 | 0 (36) | a 3D flight low over dark green hills under a blue cloudy sky; from about 3:00 the writer shows photographs of the two singers and lyric cards; noise and line jitter at the end |
| 2 | forcemap | 0x406528 | 2236..3082 | 30.113..44.244 | 9:00..13:00 | 1..847 | 848 | 1.001 | 40, 41 (5) | golden-brown glows and veins pulled into swirls (2D); the red flash of entry 39 fades over the first 44 records; from 10:00 a photograph of two girls at the sides |
| 3 | room3 | 0x402040 | 3083..3916 | 44.244..58.158 | 13:00..16:60 | 1..834 | 582 | 0.698 | 45, 46, 47 (4) | a 3D flight through a dark wooden room with small lights; a portrait photograph fades in at 15:00 and out from 16:10; ends dark |
| 4 | dmoykk2 | 0x407bac | 3917..4772 | 58.158..72.439 | 16:60..20:63 | 1..856 | 752 | 0.879 | 52, 54, 55, 56, 57, 58, 59, 60, 61, 62, 63 (2) | an environment-mapped morphing blob in front of a photograph of a sitting woman on yellow (keltanai.png); blur and zoom pulses every 32 rows |
| 5 | (none) | - | 4773..4775 | 72.439..72.489 | 20:63..21:00 | 1..3 | 0 | 0.000 | 64 | no frame routine: the end of frame alone; the last dmoykk2 picture with line jitter |
| 6 | hallu | 0x4017d8 | 4776..5411 | 72.489..83.099 | 21:00..24:00 | 1..636 | 587 | 0.923 | 65, 66, 67, 68 | white flash and line jitter, a green rocky cave, then a flaming comet with lens flares through strands of green grass |
| 7 | piikit2 | 0x40245c | 5412..5622 | 83.099..86.619 | 24:00..25:00 | 1..211 | 212 | 1.005 | 69 | dark spiky plant-like objects with small lights |
| 8 | hallu | 0x4017d8 | 5623..6046 | 86.619..93.693 | 25:00..27:00 | 848..1271 | 389 | 0.917 | 70 | grass strands, a textured sphere, the comet and its flares |
| 9 | piikit2 | 0x40245c | 6047..6468 | 93.693..100.733 | 27:00..29:00 | 636..1057 | 419 | 0.993 | 71, 72, 73 | close-ups of the dark tentacles with transparent overlays |
| 10 | meta1 | 0x407578 | 6469..7316 | 100.733..114.881 | 29:00..33:00 | 1..848 | 741 | 0.874 | 74, 75, 76, 77, 80, 81, 82, 83, 84, 85, 86 (3) | blue environment-mapped metaballs next to a photograph of a woman in an orange sweater (metanain.png); blur pulses; ends white |
| 11 | holemap | 0x403bc4 | 7317..8142 | 114.881..128.661 | 33:00..34:56 | 1..826 | 775 | 0.938 | 88, 89 (12) | a white flash, then photographs of the band and lyric cards over the funnel flight; white bands and blur on the sync values |
| 12 | fil | 0x4084a8 | 8143..8397 | 128.661..132.915 | 34:56..35:58 | 1..255 | 246 | 0.965 | 102, 103, 105 (3) | a crumpled, foil-like morphing ball over a green swirling field warp; lyric cards |
| 13 | mulju | 0x404f28 | 8398..8635 | 132.915..136.886 | 35:58..37:02 | 1..238 | 238 | 1.000 | 110, 111 (2) | colourful warped plasma (green bands and red and purple blobs); a lyric card; flashes |
| 14 | mefis | 0x408d80 | 8636..8821 | 136.886..139.989 | 37:02..37:58 | 1..186 | 184 | 0.989 | 114, 115 (2) | orange and yellow glow swirls combined through halftone dots; lyric cards |
| 15 | blob | 0x408ac8 | 8822..9052 | 139.989..143.843 | 37:58..39:00 | 1..231 | 231 | 1.000 | 118 (4) | a pink, bump-mapped, spiky morphing object over a dark green field warp; a lyric card behind it |
| 16 | ball2 | 0x407f08 | 9053..9264 | 143.843..147.380 | 39:00..40:00 | 1..212 | 212 | 1.000 | 121, 122 | three environment-mapped dimpled balls over a blurred pink photograph of a person in a striped top (raita.png); lyric cards |
| 17 | mefis | 0x408d80 | 9265..9429 | 147.380..150.132 | 40:00..40:50 | 1..165 | 165 | 1.000 | 123 (1) | the halftone glow swirls again (its counter from 0) |
| 18 | ball2 | 0x407f08 | 9430..9900 | 150.132..157.990 | 40:50..43:00 | 378..848 | 470 | 0.998 | 125, 126 (1) | the balls and the photograph again with lyric cards (its counter goes on); ends in horizontal blur streaks |
| 19 | tvfin | 0x4045b8 | 9901..10747 | 157.990..172.121 | 43:00..47:00 | 1..847 | 693 | 0.818 | 129, 130, 131 (19) | a rolling camera among TV sets that show the previous frame, green particles; the writer shows the credits and coloured tag cards |
| 20 | metamap | 0x4069bc | 10748..11581 | 172.121..186.035 | 47:01..50:60 | 1..834 | 465 | 0.558 | 155, 156, 157 (13) | pink, bumpy metaballs with a burst of orange particles; the title and the group name; from 50:00 a fade to white with a lyric card, complete at record 11434 (50:16), after which the screen does not change |
| 21 | shut down | - | 11582..11587 | 186.035..186.135 | -..- | 0..0 | 0 | 0.000 | 166, 167 | entries 166 and 167 end the script; the last picture stays until the text mode (period 11588) |

## Script entries other than the writer's

Every entry that is not a writer command (type 3 calling 0x4052c4). Record is the refresh period it runs in (after that iteration's frame); t = program time of the run - 432 / 59.94048 s; type 1 entries pass one argument.

| index | order:row | record | t (s) | type | routine (args) | does |
|---|---|---|---|---|---|---|
| 0 | 0:00 | 432 | 0.016 | 0 | 0x403dec | space2 starts |
| 40 | 9:00 | 2236 | 30.103 | 0 | 0x404020 | space2 ends |
| 41 | 9:00 | 2236 | 30.103 | 0 | 0x40629c | forcemap starts |
| 45 | 13:00 | 3083 | 44.236 | 0 | 0x4062f4 | forcemap ends |
| 46 | 13:00 | 3083 | 44.236 | 0 | 0x4011d0 | white flash, fading by x 0.96 per refresh |
| 47 | 13:00 | 3083 | 44.236 | 0 | 0x401ebc | room3 starts |
| 52 | 16:60 | 3917 | 58.143 | 0 | 0x401248 | the blur also pulses the zoom from now on |
| 54 | 16:60 | 3917 | 58.143 | 0 | 0x4020c0 | room3 ends |
| 55 | 16:60 | 3917 | 58.144 | 0 | 0x407a28 | dmoykk2 starts |
| 56 | 17:16 | 3982 | 59.239 | 1 | 0x401210(64) | blur (and zoom pulse) of this strength |
| 57 | 17:48 | 4088 | 61.003 | 1 | 0x401210(64) | blur (and zoom pulse) of this strength |
| 58 | 18:16 | 4194 | 62.772 | 1 | 0x401210(64) | blur (and zoom pulse) of this strength |
| 59 | 18:48 | 4300 | 64.540 | 1 | 0x401210(64) | blur (and zoom pulse) of this strength |
| 60 | 19:16 | 4405 | 66.293 | 1 | 0x401210(64) | blur (and zoom pulse) of this strength |
| 61 | 19:48 | 4511 | 68.060 | 1 | 0x401210(64) | blur (and zoom pulse) of this strength |
| 62 | 20:16 | 4617 | 69.829 | 1 | 0x401210(64) | blur (and zoom pulse) of this strength |
| 63 | 20:48 | 4723 | 71.598 | 1 | 0x401210(64) | blur (and zoom pulse) of this strength |
| 64 | 20:63 | 4773 | 72.433 | 0 | 0x407c60 | dmoykk2 ends |
| 65 | 21:00 | 4776 | 72.481 | 0 | 0x401254 | the blur no longer pulses the zoom |
| 66 | 21:00 | 4776 | 72.481 | 0 | 0x4011e4 | white flash, fading by x 0.8 per refresh |
| 67 | 21:00 | 4776 | 72.481 | 1 | 0x401260(64) | line jitter of this strength |
| 68 | 21:00 | 4776 | 72.481 | 0 | 0x4013ac | hallu starts |
| 69 | 24:00 | 5412 | 83.086 | 0 | 0x402178 | piikit2 starts |
| 70 | 25:00 | 5623 | 86.616 | 0 | 0x401634 | hallu set-up again (its counter goes on) |
| 71 | 27:00 | 6047 | 93.677 | 0 | 0x4022ac | piikit2 set-up again (its counter goes on) |
| 72 | 27:00 | 6047 | 93.677 | 0 | 0x402424 | piikit2 next camera |
| 73 | 27:00 | 6047 | 93.677 | 0 | 0x402424 | piikit2 next camera |
| 74 | 29:00 | 6469 | 100.726 | 0 | 0x401878 | hallu ends |
| 75 | 29:00 | 6469 | 100.727 | 0 | 0x4024fc | piikit2 ends |
| 76 | 29:00 | 6469 | 100.727 | 0 | 0x401248 | the blur also pulses the zoom from now on |
| 77 | 29:00 | 6469 | 100.727 | 0 | 0x407318 | meta1 starts |
| 80 | 29:48 | 6628 | 103.381 | 1 | 0x401210(64) | blur (and zoom pulse) of this strength |
| 81 | 30:16 | 6734 | 105.150 | 1 | 0x401210(64) | blur (and zoom pulse) of this strength |
| 82 | 30:48 | 6840 | 106.917 | 1 | 0x401210(64) | blur (and zoom pulse) of this strength |
| 83 | 31:16 | 6946 | 108.685 | 1 | 0x401210(64) | blur (and zoom pulse) of this strength |
| 84 | 31:48 | 7052 | 110.453 | 1 | 0x401210(64) | blur (and zoom pulse) of this strength |
| 85 | 32:16 | 7157 | 112.207 | 1 | 0x401210(64) | blur (and zoom pulse) of this strength |
| 86 | 32:48 | 7263 | 113.975 | 1 | 0x401210(128) | blur (and zoom pulse) of this strength |
| 88 | 33:00 | 7317 | 114.865 | 0 | 0x407640 | meta1 ends |
| 89 | 33:00 | 7317 | 114.865 | 0 | 0x402e50 | holemap starts |
| 102 | 34:56 | 8143 | 128.658 | 0 | 0x402f7c | holemap ends |
| 103 | 34:56 | 8143 | 128.658 | 3 | 0x408060 | fil starts |
| 105 | 34:56 | 8143 | 128.661 | 3 | 0x4011d0 | white flash, fading by x 0.96 per refresh |
| 110 | 35:58 | 8398 | 132.908 | 0 | 0x4081d4 | fil ends |
| 111 | 35:58 | 8398 | 132.908 | 0 | 0x404b44 | mulju starts |
| 114 | 37:02 | 8636 | 136.877 | 0 | 0x404bac | mulju ends |
| 115 | 37:02 | 8636 | 136.877 | 0 | 0x408c9c | mefis starts |
| 118 | 37:58 | 8822 | 139.981 | 0 | 0x408580 | blob starts (takes the frame routine from mefis) |
| 121 | 39:00 | 9053 | 143.834 | 0 | 0x4086fc | blob ends |
| 122 | 39:00 | 9053 | 143.834 | 0 | 0x407ce8 | ball2 starts |
| 123 | 40:00 | 9265 | 147.370 | 0 | 0x408d0c | mefis again (its counter from 0) |
| 125 | 40:50 | 9430 | 150.121 | 0 | 0x408d20 | mefis ends |
| 126 | 40:50 | 9430 | 150.121 | 0 | 0x407d9c | ball2 set up again |
| 129 | 43:00 | 9901 | 157.975 | 0 | 0x407fc0 | ball2 ends |
| 130 | 43:00 | 9901 | 157.975 | 0 | 0x401254 | the blur no longer pulses the zoom |
| 131 | 43:00 | 9901 | 157.975 | 0 | 0x40436c | tvfin starts |
| 155 | 47:00 | 10748 | 172.110 | 0 | 0x404628 | tvfin ends |
| 156 | 47:00 | 10748 | 172.110 | 0 | 0x406620 | metamap starts |
| 157 | 47:00 | 10748 | 172.110 | 0 | 0x401248 | the blur also pulses the zoom from now on |
| 166 | 50:60 | 11582 | 186.022 | 0 | 0x406a78 | metamap ends |
| 167 | 50:60 | 11582 | 186.022 | 0 | 0x4012bc | clears the routines; the end marker follows: shut down |

## Sync values in the song (effect W)

Up to the end at 50:60 the song plays 779 W effects (a pattern played twice counts twice; all the patterns in the file hold 784); the sync handler (notes-core.md) gives 0x00 .. 0x0f, 0x20 .. 0x4f to the writer's flashes (commands 9 .. 12) and 0x10 .. 0x1f to the blur (and the zoom pulse after 0x401248). The callback keeps only the last value and main handles one value per iteration, so of the values that arrive during one iteration only the last has an effect. Per part, the rows from the part's start to the next part's start (the music column gives the positions at the part's first and last record; the end marker at 50:60 has nothing after it):

| part | music | W values by handler: count (values) |
|---|---|---|
| 1 space2 | 0:00..9:00 | flash 9 25 (0x1, 0x2, 0x3, 0x4, 0x5, 0x6, 0x7); blur 10 (0x11, 0x12, 0x13, 0x1c); flash 10 6 (0x22, 0x26, 0x2a, 0x2f); flash 11 23 (0x31, 0x32, 0x33, 0x34, 0x35, 0x37, 0x38, 0x39, 0x3a, 0x3b, 0x3d, 0x3f); flash 12 27 (0x41, 0x42, 0x43, 0x44, 0x45, 0x47, 0x48, 0x49, 0x4a, 0x4c, 0x4e) |
| 2 forcemap | 9:00..13:00 | flash 9 1 (0x9); blur 8 (0x10, 0x11, 0x12, 0x13, 0x17, 0x1a) |
| 3 room3 | 13:00..16:60 | flash 9 1 (0x9); blur 7 (0x10, 0x11, 0x12, 0x13, 0x17) |
| 4 dmoykk2 | 16:60..20:63 | flash 9 3 (0x1, 0x2, 0x9); blur 1 (0x13); flash 11 3 (0x32, 0x37, 0x3f); flash 12 2 (0x45, 0x4f) |
| 6 hallu | 21:00..24:00 | blur 2 (0x11, 0x15) |
| 7 piikit2 | 24:00..25:00 | none |
| 8 hallu | 25:00..27:00 | blur 3 (0x12, 0x14) |
| 9 piikit2 | 27:00..29:00 | flash 9 5 (0x1, 0x2, 0x3) |
| 10 meta1 | 29:00..33:00 | none |
| 11 holemap | 33:00..34:56 | flash 10 7 (0x23, 0x2a, 0x2c); flash 11 55 (0x31, 0x32, 0x33, 0x34, 0x35, 0x36, 0x37, 0x3a, 0x3f); flash 12 59 (0x41, 0x42, 0x43, 0x44, 0x45, 0x47, 0x4a, 0x4d, 0x4f) |
| 12 fil | 34:56..35:58 | flash 9 2 (0x4, 0x5); flash 10 2 (0x2a, 0x2b); flash 11 29 (0x32, 0x33, 0x34, 0x35, 0x36, 0x38); flash 12 30 (0x41, 0x42, 0x43, 0x44, 0x45, 0x47, 0x48, 0x4a) |
| 13 mulju | 35:58..37:02 | flash 10 2 (0x2a, 0x2f); flash 11 32 (0x31, 0x32, 0x33, 0x34, 0x35, 0x36, 0x37, 0x3a, 0x3f); flash 12 34 (0x41, 0x42, 0x43, 0x44, 0x45, 0x46, 0x4a) |
| 14 mefis | 37:02..37:58 | blur 2 (0x13, 0x14); flash 10 7 (0x22, 0x24, 0x26, 0x2a); flash 11 22 (0x32, 0x33, 0x34, 0x35, 0x36, 0x37, 0x38); flash 12 20 (0x43, 0x44, 0x45, 0x46, 0x47, 0x48, 0x4a) |
| 15 blob | 37:58..39:00 | flash 10 5 (0x24, 0x2a); flash 11 32 (0x32, 0x33, 0x34, 0x35, 0x36, 0x37, 0x38, 0x3a); flash 12 29 (0x42, 0x43, 0x44, 0x45, 0x46, 0x47, 0x48, 0x4a) |
| 16 ball2 | 39:00..40:00 | flash 10 13 (0x22, 0x23, 0x24, 0x27, 0x2a, 0x2f); flash 11 25 (0x30, 0x32, 0x33, 0x34, 0x36, 0x37, 0x38, 0x39, 0x3a); flash 12 26 (0x40, 0x42, 0x43, 0x44, 0x46, 0x47, 0x49, 0x4a) |
| 17 mefis | 40:00..40:50 | flash 10 5 (0x25, 0x2a, 0x2f); flash 11 22 (0x32, 0x33, 0x34, 0x35, 0x36, 0x37, 0x38, 0x3a); flash 12 22 (0x42, 0x43, 0x44, 0x45, 0x46, 0x47, 0x48, 0x4a) |
| 18 ball2 | 40:50..43:00 | flash 10 33 (0x22, 0x23, 0x24, 0x25, 0x26, 0x27, 0x2a, 0x2f); flash 11 54 (0x31, 0x32, 0x33, 0x34, 0x35, 0x36, 0x37, 0x38, 0x39, 0x3a, 0x3f); flash 12 52 (0x41, 0x42, 0x43, 0x44, 0x45, 0x46, 0x48, 0x4a, 0x4f) |
| 19 tvfin | 43:00..47:00 | flash 9 1 (0x1); blur 8 (0x11, 0x12, 0x16, 0x19) |
| 20 metamap | 47:01..50:60 | flash 9 2 (0x1); blur 20 (0x10, 0x11, 0x12) |
