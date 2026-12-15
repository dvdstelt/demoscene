# models/particles: checks for notes-particles.md (the first part 0x5b4bc and its set-up 0x5b359)

Run everything inside the toolbox from this folder (`toolbox run -c acme303 python3 <script>`). Generated files (`*.npy`, `*.png`, `*.jpg`, `runs/`) are not committed.

| script | what it does | result |
|---|---|---|
| `snapmem.py` | reads code32 addresses from a snapshot's memory (caches it as `<snap>.mem.npy`) | helper |
| `setup_model.py` | model of the set-up 0x5b359: the 5600 target points sampled from the logo with the generator `[0x40008]`, the 80x50 crop magnified 4x, the three in-place cross blurs, the scale by 170/256; from `snaps/part_5b359.snap`, compared with `snaps/part_5b4bc.snap` | point table 0x4000c, count `[0x3feb8]`, final `[0x40008]` and the background `[0xbbd4]` all equal |
| `run_robot.py` | copy of `robot/re/run_robot.py` with `--plog FILE`: logs every callback 0x5ba32 (with the order copy `[0x3d986]` and row word `[0x3d983]` it saw) and the main loop's stages (palette 0x5b570, projection 0x5b68e, chaos game 0x5b6e0, copy 0x5b977..0x5b9e6, exit 0x5ba2c) with the refresh and the state variables | run from robot/re: `python3 models/particles/run_robot.py --load snaps/part_5b4bc.snap --out models/particles/runs/run1 --frames 4170 --plog models/particles/runs/run1.plog`; its records 211..4167 equal `full.frames` and `full.ticks` byte for byte |
| `part_model.py` | model of the part and its callback: callback recurrence (fade, caption brightness, caption pointer, volume), the IFS chaos game in int32 (vectorised over frames), projection, 4x4 OR dots, trail filter, caption from the font, palette blends and fade. `python3 part_model.py runs/run1.plog --check ../../full.frames [--dump K,...]` | the callback state equals the log before all 3954 callbacks; **all 3955 records 213..4167 equal the capture in indices and DAC** (records 211, 212 are black, before the first frame) |
| `analyse.py` | coefficient ranges and periods, map counts, visible particles, the morph factor K1 | numbers in notes sections 4.3, 4.4 |
| `overflow.py` | where the int32 arithmetic of the chaos game wraps | records 213..504, 1701..2408, 3334..4143 |
| `blur_kernel.py` | impulse response of the in-place blur (float), and the integer background against a float version | σ 6 px per pass, 10.39 px after three, centroid 0; integer 1.24 levels darker on average |
