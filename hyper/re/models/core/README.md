# models/core

Tools of the core scope (notes-core.md, PARTS.md). Run them inside the toolbox from `hyper/re`: `toolbox run -c acme303 python3 models/core/<tool>.py ...`. Generated files go to `models/core/runs/` (not in git).

| tool | what it does |
|---|---|
| `vcalls.py` | lists the call sites of every entry of the engine object's vtable (calls through `[reg + disp]` after a load of `[x + 0x64]`) |
| `snapinfo.py SNAP` | prints the FPU control word, the engine object's fields, the projection globals, the pages and the counters of a snapshot |
| `seed.py SNAP` | steps `rand()`'s generator back from a snapshot to the `srand(time(0))` seed near 13 June 1998 and counts the calls since |
| `imgformats.py` | lists the pictures in `Hyper.dat` with their format (PNG colour type, depth, size, chunks; BMP) |
| `bitmaps.py SNAP` | compares the writer's loaded bitmaps in a snapshot with the files decoded by PIL (how beBITMAP stores pictures) |
| `codemap.py [lo hi]` | every call target and code pointer of the program with its callers and the strings it uses (`runs/codemap.txt`), the raw material of the code map |
| `events.py --events FILE [run_hyper.py arguments]` | run_hyper.py with a log of the clock events (timer callbacks, player ticks, sync callback, main loop wake-up, frame routine calls, end of frame, page flips, script entries) by refresh period and line; it writes `runs/run_hyper_events.py` and runs it |
| `hooks_clock.py` | hooks for `run_hyper.py --hooks`: the main loop's clock pass by pass (position read, sync handled, frame-routine call with dt, writer, end of frame, page flip, script entries, each with the period, line, counters and `rand()`'s seed) in `<out>.clock`; `full.clock`, made from it, is what `remake/tools/frame_steps.py` and `remake/tools/check_writer.py` read (the file says how to make it) |
| `parts.py [--sheets] [--events [--no-writer]] [--syncs] [--k0 K]` | the part timeline of the capture (`full.ticks`, `full.script`, `full.frames`; t = 0 at the display start of record K, default 431): per frame routine its records, times, music positions, script entries, frame-routine calls and new pictures; `--sheets` writes a contact sheet per part to `runs/partNN.jpg`, `--events` lists the script entries (`--no-writer` without the writer's), `--syncs` counts the song's W values per part by handler (reads `../../../original/Hypermmx.xm`) |

Runs used for the notes: `events.py --out models/core/runs/ev0 --frames 445 --no-frames --events models/core/runs/ev0.events` (the start), and the same with `--load --snap snaps/f432.snap --frames 600` and `--load --snap snaps/f2236.snap --frames 2400`. The tables in PARTS.md: `parts.py --sheets --events --no-writer --syncs > models/core/runs/parts.txt`, on the complete capture (records 0 .. 11,587).
