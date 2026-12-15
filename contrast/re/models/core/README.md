# models/core

Python models and checks for `notes-core.md` and `PARTS.md`. Run them from `contrast/re` inside the toolbox (`toolbox run -c acme303 python3 models/core/<script>`). Generated files (runs, event logs, contact sheets) go to `runs/`, which Git ignores.

| script | what it does |
|---|---|
| `gif.py` | port of the GIF loader 0x11340 (with 0x11070, 0x110fc: Bennett's LZW decoder); as a script it lists every GIF of `CONTRAST.BIN` with its header fields and compares the decode with PIL (32 / 32 identical) |
| `snapcheck.py SNAP` | checks a snapshot: the tables of 0x107ac (cos 0x3ae0c, sqrt 0x3ee0c, sin 0x40e0c: truncated formulas), pictures the program decoded against `gif.py`, the arena and counter globals, MIDAS's timer state, the music info and sync value |
| `palcheck.py [FIRST LAST]` | the fade-table builder 0x10f64 and the DAC write 0x10ee0 against part 1's first fade in `full.frames` (DAC = table[counter / 2] >> 2) |
| `clock.py` | from `full.ticks` / `full.parts`: counter steps and resets, program time per record, the first record of every order, the parts' first records |
| `run_core.py` | copy of `run_contrast.py` with `--events FILE`: logs every timer interrupt (kind), refresh count, main-line write of [0x44e20], return from 0x102cb, music row and sync change, in PIT clocks with the refresh period and line. `runs/start.events` (records 0..22, from the start), `runs/p1.events` (records 19..60, from `snaps/f19.snap`) and `runs/p2.events` (records 3398..3660, from `snaps/f3398.snap`) are the runs behind notes-core.md section 9 |
| `timer_model.py [--events N]` | MIDAS's screen-synchronised timer as the program runs it (S, Rm, P from BPM, the player's late ticks) driven by CONTRAST.XM's speed and tempo commands: the PIT time of every refresh count and every player tick with the row it plays. Compared with `full.ticks`: every row appears in the same record (2,522 of 2,522 in the first 13,500 records). Gives the sync rows' times for the parts the capture has not reached |
| `xmscan.py [EFFECT ...]` | CONTRAST.XM's order table, effect counts, and every row with the given effects (`20` = W, the sync command) |
| `parts.py [--sheets] [--events]` | PARTS.md's numbers: per part its records, times, music positions, counter resets, records with a new picture; `--sheets` writes a contact sheet per part to `runs/part<n>.jpg`; `--events` lists the first record of every order and of every sync row |
