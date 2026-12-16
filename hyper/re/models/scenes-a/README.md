# scenes-a models and tools

The tools behind `../../notes-scenes-a.md` (space2, room3, dmoykk2, hallu, piikit2, meta1 and the metaballs). Run them inside the toolbox from `hyper/re` or from this folder, as shown. Generated files go to `dump/` and `runs/` (ignored by Git).

The `hooks_*.py` files are for `run_hyper.py --hooks FILE`, which calls their `install(mu, st, args)` before the run. Run them only from snapshots: `python3 run_hyper.py --load --snap snaps/f4776.snap --out models/scenes-a/runs/hallu1 --frames 4830 --hooks models/scenes-a/hooks_particles.py --no-frames` (from `hyper/re`).

| file | what it does |
|---|---|
| `dumpall.py` | linear listings of the scope's address ranges into `dump/<part>.lst` (and beISO into `dump/beiso.lst`) |
| `dump3ds.py` | dumps a 3DS file from Hyper.dat (materials, objects, lights, cameras, fog, keyframer tracks with `--keys`): `python3 dump3ds.py SPACE2.3DS --keys > dump/SPACE2.3ds.txt` |
| `rate.py` | frames drawn per refresh in a range of `full.ticks`, per frame routine: `python3 rate.py 4776 5411` |
| `snapinfo.py` | what a part's start-up left in a snapshot: scene, camera names, the chosen camera, particle systems |
| `grepcode.py` | regex search over a linear sweep of the whole code object that skips undecodable bytes: `python3 grepcode.py 'call +0x40e348'` |
| `hooks_frames.py` | logs, at each frame routine of the scope, `t`, `T`, `dt`, the music position and the FPU control word, and the keyframe passed to the camera update (`<out>.frames.txt`) |
| `hooks_camera.py` | logs the camera's position and projection values before and after each camera update (`<out>.camera.txt`) |
| `hooks_particles.py` | dumps hallu's and piikit2's particle systems (all particles, rand seed, dt, globals) before each emission and after each step (`<out>.particles.pkl`) |
| `particles.py` | Python model of the emitters and steps of hallu and piikit2, checked against a `hooks_particles.py` dump: `python3 particles.py runs/hallu1.particles.pkl` |
| `hooks_meta.py` | dumps meta1's ball angles before the field callback and the iso object, field, vertices and faces after polygonisation (`<out>.meta.pkl`) |
| `metaballs.py` | Python model of meta1's field and beISO's marching cubes (tables read from the program), checked against a `hooks_meta.py` dump: `python3 metaballs.py runs/meta1.meta.pkl` |
| `hooks_feedback.py` | dumps piikit2's back buffer just before and after the feedback blit, and the source frame (`<out>.feedback.pkl`) |
| `feedback.py` | Python model of the feedback blit, checked against a `hooks_feedback.py` dump: `python3 feedback.py runs/piikit_fb.feedback.pkl` |

Results (notes section 11): hallu 153 and piikit2 27 emission / step pairs reproduced (same seeds, within 6e-7 relative); metaballs 29 frames reproduced (field 1.9e-6, positions 6.3e-5, normals 2.3e-4, identical vertex and face lists); feedback blit 3 frames, every pixel exact.
