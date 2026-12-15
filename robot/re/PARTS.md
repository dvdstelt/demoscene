# You Am I You Am The Robot: part timeline

From the capture `full.*` (run_robot.py at 100 M instructions per second; "1" held through both prompts: GUS, no looping). Record k of `full.frames` = refresh k; its program time is the time column of `full.ticks`. The refresh rate depends on the video mode: text mode 70.09 Hz, mode A 59.46 Hz, mode B 59.71 Hz (NOTES.md "Video modes"). Positions are order:row in hexadecimal, as `full.ticks` shows them.

## Before the first part

| records | time (s) | what |
|---|---|---|
| 0..12 | 0.00..0.19 | text mode: the two prompts (the key goes down at 0.02 s) |
| 13..69 | 0.19..1.00 | mode 13h, black: buffers, main's tables 0x3a51a |
| 70..72 | 1.00..1.04 | set-up 0x5b359 (part 1's tables) |
| 73..113 | 1.04..1.63 | set-up 0x6aff0 (part 7's surface) |
| 114..210 | 1.63..3.01 | set-up 0x62fad (part 3's maps), then 0x3a6dc starts the music (GUS init, module upload, start) |

How long these set-ups take depends on the CPU (here 100 M instructions per second); the content starts with the music.

## Parts

| entry | records | time (s) | mode | music | on screen |
|---|---|---|---|---|---|
| 0x5b4bc | 211..4167 | 3.01..69.54 | A, 320x200 | 00:01..12:3d | a dark blue background with huge blurred letters; streams of white particles fly in 3D, gather into the word "orange" (from about 0b:00) and into a bar, and scatter; captions "You am I" and "See the Robot inside" fade in and out; it fades out |
| 0x5e143 | 4168..5932 | 69.56..99.10 | B, 320x240 mode X | 12:3d..1a:3e | a twisting, folded tunnel of generated light patterns, recoloured over time (purple, grey, green, brown), captions from a word list ("neurologicity", ... "underestimation") |
| 0x63069 | 5933..7593 | 99.12..126.92 | B | 1a:3e..22:21 | a voxel landscape in browns and greys, flown over fast, with a brown band above and below |
| 0x61640 | 7594..9455 | 126.93..158.23 | A | 22:21..2b:00 | greetings in large letters fading in and out over a brown cloud texture: "Amen CNCD Complex Halcyon Hirmu NoooN Parallax Stellar", then "Coma Darkzone Jamm Karma MFX Sonic Clique Zuul Desing Xes" |
| 0x675a5 | 9456..11216 | 158.25..187.72 | B | 2b:00..33:00 | a smooth bent tunnel with soft coloured highlights, captions "float Robot float", "and the Robot floats", "let it float", "it floats back to you", "duplication process", "human robots", "you am I", "you am the Robot" |
| 0x6a942 | 11217..12073 | 187.74..202.14 | A | 33:00..36:3a | the credits "DUNE / DER PIIPO / LEMMING / the super jazz quartet" over the brown texture, fading in and out |
| 0x6b3a4 | 12074..14856 | 202.15..248.94 | A | 36:3a..43:26 | the word "orange" as a bump-mapped relief lit by a moving light over a cloudy surface, black margins left and right |

The program sets text mode and exits at record 14857 (248.96 s); main stops the music after the last part, in order 0x43 of the 83 (the song is not played to its end).

Before 0x5e143 and 0x675a5 main switches to mode B, before 0x61640 and 0x6a942 back to mode A (at records 4168, 7594, 9456, 11217): the refresh rate changes with the part.

## Snapshots

`snaps/part_<entry>.snap`, taken where main calls each routine (before its set-up): part_5b359 (record 70), part_6aff0 (73), part_62fad (114), part_5b4bc (211), part_5e143 (4168), part_63069 (5933), part_61640 (7594), part_675a5 (9456), part_6a942 (11217), part_6b3a4 (12074).
