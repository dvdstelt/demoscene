# models/music: checks for robot/re/notes-music.md

Python model of the music of You Am I You Am The Robot: the ProTracker player with its GUS driver in RELIGION.EXE's code32 (0x3b1a0..0x3fa49), The Sea Robot of Love's player with an E9x retrigger added (`okean/re/models/music/okeanplay.py`, moved to the new addresses). Run inside the toolbox from this folder (`toolbox run -c acme303 python3 robotplay.py ...`). It reads `../../unpacked/religion.bin` (the module is part of the program image, at code32 0xdc03) and the capture `../../full.gus`, `full.dram`, `full.ticks` and `full.log` (all generated from the original, not in Git). Nothing it writes belongs in Git: `runs/` and `*.wav` are ignored.

| file | what it does |
|---|---|
| `robotplay.py` | port of the player routine by routine: main's music start 0x3a6dc (master volume 0, GUS init 0x3f7a5 with the DRAM probe and timer 2, MOD load 0x3ed97 with the pan table 0x3f77c and the PIO upload 0x3f5f8, start 0x3ed20 / 0x3f584) and position reset 0x3a84f, the GUS IRQ 0x3f2ac (timer path 0x3f401: tick 0x3e24c with every effect and the E9x retrigger 0x3eb09, tempo -> count, the voice loop that ramps each new note down and waits for the nested ramp IRQ, voice update 0x3f4d3; ramp path 0x3f322), stop 0x3ed87 / 0x3f5cb and shutdown 0x3f73a; the master volume of main and of the parts' callbacks (first part fade in, last part fade out) at the capture's refreshes; a model of run_robot.py's fake GUS (registers, log format, continuous-time volume ramps, IRQ queue, timer 2 with lost overflows); a GF1 model (16 voices, 38,587.5 Hz) for the render |
| `run_irq0.py` | a copy of `../../run_robot.py` that logs IRQ 0 (PIT out, handler entry) and IRQ 7 (GUS) with refresh and line, and prints `--trace` hits with time and line: how the capture's held ticks come about (notes section 8.3, 8.4) |

```
python3 robotplay.py                          # DRAM identical, GUS log 135,349 lines identical, music position of
                                              #   14,646 + 211 records identical: "ALL MATCH" (about 1 s)
python3 robotplay.py --out X                  # also writes X.gus (byte-identical to full.gus) and X.dram
python3 robotplay.py --ideal                  # interrupts at their hardware times (the capture's 8 held timer
                                              #   interrupts kept): the same writes, only the irq times differ
python3 robotplay.py --hw                     # a PC's timing: interrupts at their events, the part starts' windows
                                              #   (HOLDS_HW), none lost: only 6 volume writes in the fade out differ
python3 robotplay.py --times X.txt            # per timer interrupt: overflow time, service time, order, row, countdown
python3 robotplay.py --info                   # module, instruments, DRAM layout, cells used, F commands, speed/tempo
python3 robotplay.py --wav robot_music.wav    # GF1 render on the --hw schedule from the first player tick (245.9 s)
```

Verified (December 2026):

- `robotplay.py`: DRAM 0 of 1,048,576 bytes differ; GUS log 135,349 lines identical; 12,807 timer and 6,749 ramp interrupts, 2 overflows lost, 6,730 note starts, 19 retriggers; master volume 0 -> 63 in 63 steps (3.1761..11.5178 s) and 63 -> 0 in 63 steps (232.2711..248.9545 s); positions of 14,646 records after a timer interrupt and 211 before the first identical.
- `--ideal`: the same, but for the irq times. `--hw`: 0 lost, 6 held ticks (max 17.5 ms), 6 volume writes in the fade out differ (the fade out starts at 232.2374 s, 2 refreshes earlier).
- `run_irq0.py` from `part_5b4bc.snap` to refresh 3042 (`runs/irq0.log`): the IRQ 0 of refresh 3038 was delivered at line 448.23, after the retrace, so the retrace handler waited until refresh 3039 and held GUS interrupt 2477 for 11.43 ms (an emulator artifact).
- `run_irq0.py --trace` from each part's snapshot (`runs/start_<part>.log`): the calibration's `cli` and `sti` times of the table in notes section 8.4 (HOLDS_HW).
- `robot/remake` `test_music` checks the C++ port against the same capture and against `robot_music.wav` (all music checks OK; the WAV identical within 1 LSB).

The check replays the capture's interrupt service times (the `irq` lines of full.gus) and the refreshes of full.ticks (for the parts' callbacks); everything written is computed. `--other-read` sets what a read of register select 0x09 returns (the emulator: 0; okean's notes section 11), `--no-fade` renders with the master volume at 63 throughout.
