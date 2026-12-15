# models/fx2d

Python models of the fx2d scope (notes-fx2d.md). Run them from this folder inside the toolbox: `toolbox run -c acme303 python3 <script> ...`. They read the textures from `hyper/original` and constants from the unpacked image through `rep.py`; nothing from the originals is copied into them.

| file | what it is |
|---|---|
| `fx2dlib.py` | shared pieces: texture loading, the half and full shade tables (0x417bd4, 0x4179e0), the 8x8 grid mapper (0x417db4), the combiners (0x417fb2, 0x4181ef), float32 truncation (`f32z`, the FPU's 24-bit chop mode), reading a capture record |
| `forcemap.py` | forcemap's grids and frame; `python3 forcemap.py` compares records of `full.frames` and writes `runs/forcemap_<record>.png` |
| `holemap.py` | holemap's camera recurrence, raytrace (quartic funnel, sky sphere), shade and frame; `python3 holemap.py check runs/hole.dump` compares with an emulator dump |
| `mulju.py` | mulju's grids (with the table square root) and frame; `python3 mulju.py RECORD ...` compares capture records, `python3 mulju.py check runs/mulju.dump` an emulator dump |
| `mefis.py` | mefis's halftone masks, grids, cell levels and frame; `python3 mefis.py RECORD ...` compares capture records, `python3 mefis.py check runs/mefis.dump` an emulator dump |
| `metamap.py` | metamap's ball motion, rand() replay and metaball field (0x406ac0); `python3 metamap.py check runs/meta.dump` |
| `run_fx2d.py` | a copy of `../../run_hyper.py` with `--dumpspec FILE`: memory regions to save when given addresses execute, pickled to `<out>.dump` |
| `dump_holemap.py`, `dump_2d.py` (mulju, mefis), `dump_metamap.py` | dumpspecs for `run_fx2d.py` |
| `call_raytrace.py` | runs holemap's raytrace 0x4032a4 in unicorn on a snapshot's memory with the model's camera at given n and compares the grids with `holemap.py` |
| `call_field.py` | runs metamap's field function 0x406ac0 in unicorn on a snapshot's memory and compares it with `metamap.py` |
| `runs/` | outputs (listings, dumps, compare images, the square root table saved from a snapshot); not committed |

Example: `cd hyper/re && toolbox run -c acme303 python3 models/fx2d/run_fx2d.py --load --snap snaps/f7317.snap --out models/fx2d/runs/hole --frames 7360 --dumpspec models/fx2d/dump_holemap.py`.
