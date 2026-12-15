# models/core: scripts of the core scope (notes-core.md)

Run from `robot/re` inside the toolbox (`toolbox run -c acme303 python3 models/core/<script>`). They read `unpacked/religion.bin`, `full.*` and `snaps/` (read only).

| script | what it does / checks |
|---|---|
| `lin.py` | linear capstone listing of code32 (`lin.py START END`, hex); `main.lst`, `setup.lst` (0x3a0e7..0x3a304) and `p1.lst` .. `p7.lst` (the parts' code) were made with it |
| `outs.py` | main's VGA register writes in order (from `main.lst`): the mode A and mode B tables of notes-core.md section 1 |
| `find_timers.py` | compares the seven retrace-timer copies (0x3fd60, 0x5bc60, 0x5ed70, 0x61b00, 0x63350, 0x68100, 0x6ad20) with okean's 0x14be0 copy (read from `okean/re/unpacked/korso2.bin` in the main checkout): no difference except relocated addresses and the callback pointer |
| `tables.py` | regenerates main's start-up tables (0x3a51a: the ramp 0x39a0a, the spot map `[0xbbc8]` / `[0xbbf0]`, the cosine table 0xbc00, the tunnel table `[0xbbc4]` in plane order, the mirrored texture `[0xbbdc]`, the font shift) and compares them with `snaps/part_5b359.snap`: all equal; writes `tex64.png`, `tex64_pal3970a.png`, `tex256.png`, `radial.png`, `tunnel_u.png`, `tunnel_v.png`, `tables_view.png` |
| `font_sheet.py` | der piipo's font 0x23fa and the glyph table 0xbb3a: prints the table, glyph statistics and level counts; writes `font_sheet_indexed.png`, `font_sheet_x4.png`, `font_glyphs.png`, `font_levels.png` |
| `capture.py` | readers for `full.frames`, `full.ticks` and the event logs |
| `printer.py` | model of the printer 0x3a304; lists the strings of every part (widths, x positions) and checks the text layer of every record of the five parts that print (`printer.txt` per record, `printer_summary.txt` the lists and the record ranges): every caption equal, no mismatch |
| `run_core.py` | copy of `run_robot.py` with an event log (`--events FILE`, `--no-frames`, `--evparts` to hook only some parts, which keeps the run fast): callbacks, IRQ 0 handler entries, loop tops, retrace-wait ends, copies, start address writes, DAC writes, CRTC timing writes, player ticks, printer calls, list advances, timer routines, part calls, records (the event kinds are listed at its top) |
| `run_all.sh` | the eight runs `p0` (program start to record 280) and `p1` .. `p7` (each part from its snapshot to about 60 records into the next part, `p7` to the exit), in parallel; outputs in `runs/` |
| `check_runs.py` | the runs against the capture: every `.ticks` record equal to `full.ticks` (all columns but the EIP; `p0` differs in 3 records because its GUS grid is 0.4 ms earlier), GUS timer interrupt times equal to `full.gus` for `p1` .. `p7` |
| `clock.py` | per part: entry, timer install and load, first callback F, callbacks per refresh and their lines, the exit test and the exit row, which frame each record shows and its DAC, missed retraces with their cause (`clock.txt` is its output); `--table` writes `record_clock.txt` (every record of `full.frames`: part, n of the image, n of the DAC, F, d, notes) |
| `rows.py` | `rows.txt`: every music row played (4,266) with its tick, time (`full.gus`), length in ticks, refresh and line; checks the positions of all 14,645 records with music in `full.ticks` (0 differences) |
| `grid.py` | the refresh grid: all record start times of `full.ticks` from the per-mode refresh lengths (largest difference below 1 µs); lists the mode switches |
| `fades.py` | replays part 1's caption fade `[0x3fec4]` from the callbacks of `runs/p1.ev` |

Images, listings (`*.lst`), `runs/` and the per-record `printer.txt` (335 KB; `printer.py` writes it again) are git-ignored (made from the original); the scripts, the README and the other text outputs (`rows.txt`, `record_clock.txt`, `clock.txt`, `printer_summary.txt`) are not.
