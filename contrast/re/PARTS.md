# Contrast: part timeline

From the capture `full.*` (`run_contrast.py`, 100 million instructions per second) and the core notes (notes-core.md). Record k of `full.frames` is the screen at program time (k + 1) / 70.086 s: the frame the main line copied to VGA memory, with the palette it wrote, at the retrace (line 412) of refresh period k. **t** below is the remake's time: seconds since the module start, t = (k - 19) / 70.086 for record k (the retrace of period 19, program time 0.284188 s, is t = 0). Music positions are order:row in decimal. The numbers come from `models/core/parts.py` and `models/core/timer_model.py`.

**State of this file**: parts 1 to 4 are measured, part 5 up to record 18690. The capture was still running when this was written; for parts 5 to 9 the sync times come from the timer model, which puts all 2,522 row changes of the first 13,500 records in the same record as the capture, and the ends from the parts' end conditions (notes-core.md section 8 and the part notes). They are marked "predicted"; replace them with the capture's numbers when it is complete (`parts.py`, `parts.py --events`).

## Time

- **t = 0** is the retrace at which `tmrSyncScr` returns and `midasPlayModule` starts the song (record 19, program time 0.284188 s). Before it: the MIDAS set-up menus, loading CONTRAST.XM, the tables, mode 13h (record 15) and the refresh measurement; the screen is black. The remake starts there.
- **Refreshes**: the free-running count [0x44e2c] = n at t_n = n / 70.086 s, record 19 + n. Every refresh is counted (notes-core.md section 9).
- **Part counters**: each part counts refreshes in [0x44e20] from its own origin. The `frames` column of `full.ticks` is this counter. A reset in a wait loop happens at the player tick of the sync row; the count at line 389.54 makes it 1, and the first frame starts at the next retrace (the record of the sync tick shows counter 1 when the tick comes before line 389.54, as for every sync a part waits for in the capture). A reset inside a frame loop happens in the frame that sees the new sync value (the record shows 0 or 1, the part notes say which).
- **Music**: the player ticks on the same timer from t = 0, P = 0x71ca5f0 / (40 BPM) PIT clocks apart, a tick that falls between line 389.54 and the retrace being taken just after the retrace. The BPM is 130 for orders 0..19 (an order takes 345.6 refreshes), 160 for 20..41 (281.6), 145 for 42..48, 160 for 49..78, 125 from 79; the speed is 4 until 47:00 and changes often after (3 to 28). Over the song the late ticks add 1.14 s (notes-core.md section 9).
- **How parts start**: part 1 starts with the module; parts 2 to 8 load and then wait in a tight loop for their sync value (the XM effect W), so their origin is the player tick of that row and does not depend on load time, as long as loading ends before the row; part 9 starts when part 8 ends and runs its 3D scene until sync 9. Load times only show as the time the previous part's last picture (here always black) stays on screen, plus part 1's first section and part 4's last section, which start after loading (100 MIPS in the capture).

## Parts

| part (routine) | records | t (s) | music | waits for | counter origin (record) | ends when | records with a new picture | on screen |
|---|---|---|---|---|---|---|---|---|
| (start) | 0..18 | before 0 | | | | | | black; text mode, mode 13h from record 15 |
| 1 intro (0x11720) | 19..3397 | 0.000..48.198 | 0:00..9:48 | nothing: loads (records 19..45), then counts from record 46 | 46 (after loading, t 0.385); then the 1-to-0 sync edges at row 25 of orders 1..9: 506, 851, 1197, 1542, 1888, 2234, 2579, 2925, 3270 | section 9 (the last edge) and counter >= 127: last record 3397 (counter 127) | 3350 (69.5 per s); first picture 48 | a textured swirl turning around a centre, each section fading in from black into a new palette; the letters of OXYGENE added one per section, "contrast" under them in the last ones; the last section fades to black |
| 2 bump and credits (0x127f0) | 3398..6633 | 48.212..94.369 | 9:48..19:07 | sync 15 (9:56, tick t 48.772) | 3438; then the 2-to-0 edges at row 25 of orders 10, 12, 14, 16, 18: 3617, 4308, 4999, 5690, 6381 | the fifth edge and counter >= 253: last record 6633 (counter 253) | 3195 (69.2 per s); first picture 3439 | bump-mapped water: concentric ripples lit from the side; a palette per section (blue for the first two, then lilac, green, and pink for the last two) and the names OXBAB, SPIRAL, MON, CLAWZ bottom right, one per section from 3617; the last section (from 6381) fades to black |
| 3 3D scene (0x15bd0) | 6634..12888 | 94.384..183.616 | 19:08..41:08 | sync 3 (20:00, tick t 98.699) | 6937 | counter >= 5950 (fade out from 5881): last record 12888 (counter 5952; its frames take about two refreshes) | 2778 (31.1 per s); first picture 6938 | flight through a brown cloudy space past blue-grey textured cog rings, later chrome rings around a chrome sphere; fades in and out |
| 4 greetings and picture (0x184a0) | 12889..16056 | 183.631..228.818 | 41:08..48:49 | sync 4 (42:00, tick t 187.092) | 13132; 14883 (section B); 15252 (section C, after loading) | section C counter >= 806: last record 16056 (counter 805) | 2228; first picture 13133 | A (13132..14882, 1750 refreshes or Esc): the greetings (EKO, HALCYON, IMPACT, MELON, NOOON, ORANGE, PULSE, SYNDROME, VALHALLA, "we love you") over glowing moving blobs; B (14883..15138, 256 refreshes): a picture of a biomechanical face with red lips appears through a moving mask; loading (15139..15251, 113 refreshes in the capture): the picture stays; C (15252..16056): the picture, and from counter 550 (record 15802) it goes to black through another mask |
| 5 3D tunnel (0x16130) | 16057.. | 228.832.. | 48:49.. | sync 5 (49:00, tick t 231.861, record 16270, line 75.7) | 16270 (the capture's counter: 2421 at record 18690) | counter >= 6370 (fade in, fade out from 6020): last record about 22640 (78:47; predicted) | | black until the sync; then a flight through an organic tunnel of red-brown fleshy arches with dark purple crystalline stretches, fading in (captured up to record 18690 when this was written) |
| 6 (0x18ba0) | about 22641.. (predicted) | about 322.76.. | 78:47.. | sync 6 (79:00, tick t 324.774, record 22782: predicted) | 22782 (predicted) | three sections (debut, fleur*.3dm, final.3dm); the first two end when [0x696bc] reaches 0x100, the last at counter >= 1750 | | not captured yet |
| 7 (0x16644) | ..to about 28932 (predicted) | ..412.5 | ..93:00 | sync 7 (86:61, tick t 388.999, record 27283: predicted) | 27283 (predicted) | counter >= 1650: last record about 28932 (predicted) | | not captured yet |
| 8 (0x16a7c) | ..to about 32333 (predicted) | ..461.07 | ..105:30 | sync 8 (93:00, tick t 413.129, record 28974: predicted; part 7 ends about 41 refreshes before) | 28974 (predicted) | counter >= 3360: last record about 32333 (predicted) | | not captured yet |
| 9 (0x16cf0) | about 32334..37949 (predicted) | ..541.19 | 105:30..118:32 | nothing (starts when part 8 ends) | its start | sync 13 (118:32) or Esc | | not captured yet: a 3D scene until sync 9; then the pictures `contr.gif` (rows 84..115), `oxyge.gif` (sync 10), `tank.gif` (sync 11); sync 12 starts a 128-refresh fade to black; sync 13 ends the demo |
| (end) | after 37949 (predicted) | | | | | | | main stops the module, text mode, the end text (`contrast.txt`) |

Parts 2 to 4 show black between their start and their first picture (the previous part ended black, and the parts clear the screen before they draw).

## Sync rows (XM effect W) and when they come

Records and t from the capture for 0:00 .. 20:00 and 42:00, from the timer model for the rest (the model agrees with every row of the capture so far). "line" is the line of the refresh period at which the player tick plays the row; a tick after line 412 is seen by a part at the next refresh.

| order:row | value | tick t (s) | record | line | used by |
|---|---|---|---|---|---|
| 1:24, 1:25 .. 9:24, 9:25 | 1, 0 | 1:25 at 6.935 .. 9:25 at 46.383 | 1:25 at 505, 9:25 at 3270 | 431.8 (1:25), 334.1 (9:25) | part 1: next section at each 1-to-0 edge (counter reset at 506, ..., 3270) |
| 9:56 | 15 | 48.772 | 3438 | 60.7 | part 2 starts counting |
| 10:25, 12:25, 14:25, 16:25, 18:25 | 0 (after 2 at row 24) | 51.314 .. 90.763 | 3616 .. 6381 | 158.4 (10:25), 60.7 (18:25) | part 2: next section (counter reset at 3617, 4308, 4999, 5690, 6381) |
| 12:20, 14:20, 16:20, 18:20 | 3 (0 at row 21) | | 4280, 4971, 5662, 6354 | | ignored |
| 20:00 | 3 | 98.699 | 6937 | 158.4 | part 3 starts counting |
| 42:00 | 4 | 187.092 | 13132 | 219.5 | part 4 starts counting |
| 49:00 | 5 | 231.861 | 16270 | 75.7 | part 5 starts counting (confirmed by the capture's counter) |
| 51:00 | 5 | 237.886 | 16692 | 219.5 | (the value does not change) |
| 79:00 | 6 | 324.774 | 22782 | 48.7 | part 6 (predicted) |
| 86:61 | 7 | 388.999 | 27283 | 201.8 | part 7 (predicted) |
| 93:00 | 8 | 413.129 | 28974 | 282.3 | part 8 (predicted) |
| 113:00 | 8 | 489.961 | 34359 | 201.8 | (the value does not change) |
| 115:00 | 9 | 497.644 | 34897 | 431.6 | part 9: end of the 3D scene, `contr.gif` (predicted) |
| 116:00 | 10 | 501.486 | 35167 | 86.4 | part 9: `oxyge.gif` (predicted) |
| 117:00 | 11 | 505.327 | 35436 | 190.2 | part 9: `tank.gif` (predicted) |
| 118:00 | 12 | 523.255 | 36692 | 412.3 (a late tick, just after the retrace) | part 9: fade to black, 128 refreshes (predicted) |
| 118:32 | 13 | 541.182 | 37949 | 163.0 | part 9 returns: the demo ends (predicted) |

The order starts, from the capture (`parts.py --events`): 0:19 1:370 2:716 3:1062 4:1407 5:1753 6:2098 7:2444 8:2790 9:3135 10:3481 11:3826 12:4172 13:4518 14:4863 15:5209 16:5554 17:5900 18:6246 19:6591 20:6937 21:7218 22:7500 23:7782 24:8063 25:8345 26:8626 27:8908 28:9190 29:9471 30:9753 31:10034 32:10316 33:10598 34:10879 35:11161 36:11442 37:11724 38:12006 39:12287 (order:record).

## Notes for the remake

- Take t = 0 at the module start, and schedule the player's ticks with the timer rule (or the model's tick times): with exact multiples of P the end of the song comes 1.14 s early, and the sync rows with it.
- Parts 2 to 8: part time starts at the player tick of the sync row; the frame shown at refresh n (t_n = n / 70.086) has the counter value "refreshes counted since the tick".
- Part 1's first section starts 27 refreshes (0.385 s) after t = 0 in the capture, when its loading ends: an emulator figure (100 MIPS), but the remake has to choose one; the capture's is the natural choice. The same holds for part 4's section C (113 refreshes of loading after section B) and for part 9's start after part 8.
- Between parts the screen keeps the previous part's last picture and palette; in the measured parts that is black.

## Snapshots

`snaps/f<record>.snap` are written at the first record of each part: f19 (part 1), f3398 (part 2), f6634 (part 3), f12889 (part 4), f16057 (part 5), and more as the capture reaches the later parts. `run_contrast.py --load --snap snaps/f<k>.snap` resumes from one (`models/core/run_core.py` does the same with an event log).
