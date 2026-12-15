# Engine scope models

Models and checks behind `../../notes-engine.md`. Run them from `contrast/re` inside the toolbox (`toolbox run -c acme303 python3 models/engine/<script> ...`). The trig tables come from a snapshot (`snaps/f3398.snap` by default), so unpickling needs unicorn.

| file | what it is |
|---|---|
| `engine3d.py` | Integer-exact Python port of the engine: `.3dm` loader (0x133b0 with 0x15580, 0x15760, 0x15a10, 0x10e40), camera 0x147d0, object keys 0x14aa0, hierarchy 0x154d0 / 0x15520, transform 0x14de0 (sphere cull 0x15690, environment map, shade), face list 0x13c40, sort 0x13210 / 0x132dc, draw 0x14164 with the rasterizers 0x1716f, 0x17855 and 0x180d0, and the screen distortion 0x100b5. `render_frame(scene, F, buf, cpl, sort_mode)` draws one frame as parts 3, 5, 8 and 9 do. |
| `run_engine.py` | Copy of `run_contrast.py` with `--dump-at`, `--dump-mem`, `--dump-arena-at`: dumps the back buffer (and memory ranges) whenever given addresses run (see its docstring). |
| `check_frames.py` | `check_frames.py <dump> <3dm> <gif> <cpl> <mode>`: model against the before / after back buffers of a `run_engine.py` dump. `runs/p3a.dump` (part 3, F 0..11): 0 pixels differ. |
| `oracle.py` | Runs a part's own block of engine calls (in unicorn, from a snapshot inside the part's frame loop) for any animation frame into a cleared buffer. |
| `check_oracle.py` | `check_oracle.py <part> <snap> <3dm> <gif> <cpl or - or mem> <mode> [--frames a:b:step] [--save DIR]`: model against the oracle. Part 3, `runs/f6945.snap`, frames 0..5700 every 300: 0 pixels differ. |
| `check_capture.py` | `check_capture.py <3dm> <gif> <cpl or -> <mode> <first record> <last record> <first F> [--step N] [--win W] [--distort]`: model against the reference capture `full.frames`, finding the animation frame (and with `--distort` the distortion amplitude) each record shows. Part 3 (records 6938..6951, 7000..12600 every 400) part 5 (16272..16281, 16300..16740 every 40, and distorted 22280..22440 every 10) and part 8 (28976..28983, 29000..30400 every 40 to 50, with `mem:snaps/f28933.snap` as the table so that stray shade reads past it match) and part 9 (32371..32380, 32400..33270 every 30): every record equals a model frame. |
| `check_distort.py` | `check_distort.py <snapshot in part 3 or 5>`: the distortion model against 0x100b5 in unicorn, 12 random parameter sets: 0 pixels differ. |
| `cpl_fit.py` | Fits the `.cpl` tables: nearest palette entry to the palette colour times clamp(s - 14, 2, 33) / 34. |
| `scene_stats.py` | Per scene: materials and their objects, frames with faces crossing z = 64 (no near clipping), sort keys that wrap, objects culled for size. |
| `dump/` | Linear disassembly listings of 0x13210.. and 0x15bd0.. (generated; not in Git). |
| `runs/` | Outputs (not in Git): `p3a.*` the dump run, `f6945.snap` a snapshot inside part 3's loop, `p3o/` oracle comparison images, `near_*.png` frames with and without the faces that cross the camera plane. |

Example:

```
toolbox run -c acme303 python3 models/engine/check_oracle.py 3 models/engine/runs/f6945.snap scenebis.3dm scene2.gif mem 2 --frames 0:5700:300
toolbox run -c acme303 python3 models/engine/check_capture.py cirk4.3dm ref01.gif - 0 16272 16282 0 --win 4
```
