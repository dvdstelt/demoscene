# Models of the intro scope (parts 1 and 2)

The scripts that checked `../../notes-intro.md`. Run them inside the toolbox from `contrast/re` (`toolbox run -c acme303 python3 models/intro/<script> ...`). Generated files go to `runs/` and `dump/` (ignored by Git).

| file | what |
|---|---|
| `run_contrast.py` | a copy of `contrast/re/run_contrast.py` with `--intro DIR`: installs `intro_hooks.py` after loading a snapshot |
| `intro_hooks.py` | the hooks: dumps of both inits (`init1.npz` at 0x11ae5, `init2.npz` at 0x12c4e), the state before every draw (`state1.txt` at 0x11d95, `state2.txt` at 0x12d55), the back buffer after every draw and overlay (`back1.bin` at 0x11ee5, `back2.bin` at 0x12e8c), and every write of the music's sync value (`sync.txt`) |
| `common.py` | the trigonometric tables (C at 0x3ae0c = trunc(32768 cos), S at 0x40e0c = trunc(32768 sin)), the archive's GIFs and palettes, the fade table of 0x10f64 |
| `twirl.py` | part 1: the twirl table, the four drawers, the logo, the stepping and the palettes. `tables`: the init's buffers; `frames`: every logged draw; `capture`: the whole main loop from the refresh count against `full.frames` |
| `bump.py` | part 2: the luminance and bump tables, the drawer, the names, the stepping and the palettes; the same three checks |

The runs that made `runs/p1hooks` and `runs/p2hooks` (about 10 minutes each; they reproduce `full.frames` exactly):

```
python3 models/intro/run_contrast.py --load --snap snaps/f19.snap --out models/intro/runs/p1 --frames 3400 --intro models/intro/runs/p1hooks > models/intro/runs/p1.log
python3 models/intro/run_contrast.py --load --snap snaps/f3398.snap --out models/intro/runs/p2 --frames 6640 --intro models/intro/runs/p2hooks > models/intro/runs/p2.log
```

Results:

| check | result |
|---|---|
| `twirl.py tables` | the twirl table (65,536 words), logo, mask, texture, 7 palettes, 7 fade tables: identical |
| `twirl.py frames` | 3,351 of 3,351 back buffers bit-exact (draw parameters from A, U, V: all exact) |
| `twirl.py capture` | records 48..3397: pixels and DAC exact in 3,350 of 3,350 |
| `bump.py tables` | luminance table, bump table (65,536 words), pictures, names, cpalcred, palettes, 5 fade tables: identical |
| `bump.py frames` | 3,195 of 3,195 back buffers bit-exact |
| `bump.py capture` | records 3438..6633: pixels and DAC exact in 3,196 of 3,196 |
