# scenes-b models

Scripts for `notes-scenes-b.md` (fil, blob, ball2, tvfin). Run them inside the toolbox from `hyper/re` (`toolbox run -c acme303 python3 ...`).

| file | what |
|---|---|
| `dump3ds.py` | chunk tree of a 3DS file from Hyper.dat (`--keys` lists every key); `models/engine/dump3ds.py` shows what the loader keeps |
| `snap.py` | load a snapshot and read memory from it |
| `hooks_b.py` | the hooks for this scope, written to `<out>.hk.pkl` (a list of dicts): per drawn frame the poles, UV and shade grids and the field picture of fil and blob, the keyframe of ball2 and tvfin, tvfin's emitter state with every particle, the camera matrix and the physics globals, and the back buffer (and for tvfin the z buffer) before the end of the frame |
| `field.py` | model of the fil and blob field: poles, grid (with the x87's 24-bit chop arithmetic), the grid mapper 0x417db4 and the shade pass 0x417fb2; `python3 models/scenes-b/field.py fil T OUT.png` renders the picture area at t = T |
| `check_field.py` | compares `field.py` with a hooked run (poles, grids, picture): `check_field.py runs/fil.hk.pkl fil [--pixstep N]` |
| `check_capture.py` | which record of `full.frames` shows a hooked frame: `check_capture.py runs/blob.hk.pkl blob_end --every 20` |
| `check_particles.py` | model of tvfin's emitter and particle step, compared with every frame of a hooked run: `check_particles.py runs/tvfin.hk.pkl` |
| `check_parts.py` | per frame routine of these parts: refreshes, music positions, t, frames drawn, from a `.ticks` file |

Runs (git-ignored, in `runs/`), each resumed from the snapshot at the part's start:

```
python3 run_hyper.py --load --snap snaps/f8143.snap --out models/scenes-b/runs/fil    --frames 8380  --hooks models/scenes-b/hooks_b.py
python3 run_hyper.py --load --snap snaps/f8822.snap --out models/scenes-b/runs/blob   --frames 9060  --hooks models/scenes-b/hooks_b.py
python3 run_hyper.py --load --snap snaps/f9053.snap --out models/scenes-b/runs/ball2a --frames 9270  --hooks models/scenes-b/hooks_b.py
python3 run_hyper.py --load --snap snaps/f9430.snap --out models/scenes-b/runs/ball2b --frames 9905  --hooks models/scenes-b/hooks_b.py
python3 run_hyper.py --load --snap snaps/f9901.snap --out models/scenes-b/runs/tvfin  --frames 10780 --hooks models/scenes-b/hooks_b.py
python3 run_hyper.py --load --snap snaps/f9901.snap --out models/scenes-b/runs/tvz    --frames 10000 --no-frames --hooks models/scenes-b/hooks_b.py
python3 models/scenes-b/check_field.py models/scenes-b/runs/fil.hk.pkl fil --pixstep 15
python3 models/scenes-b/check_field.py models/scenes-b/runs/blob.hk.pkl blob --pixstep 10
python3 models/scenes-b/check_particles.py models/scenes-b/runs/tvfin.hk.pkl
```

Results (notes-scenes-b.md, sections 4.10, 5 and 6.9): the field model equals the emulator's grids and pictures in every frame checked; the hooked back buffers equal the capture's records; the particle model reproduces all 692 frames of tvfin. `runs/*_sheet.jpg` are contact sheets of the capture, `runs/pictures.png` and `runs/textures.png` the parts' pictures. The `.hk.pkl` files are large (up to 190 MB); delete `runs/` when done.
