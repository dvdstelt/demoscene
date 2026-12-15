# models/scenes: the 3D parts' own code (notes-scenes.md)

Run everything inside the toolbox from `contrast/re`: `toolbox run -c acme303 python3 models/scenes/<script> ...`.

| file | what |
|---|---|
| `run_contrast.py` | copy of `../../run_contrast.py` that loads `scene_hooks.py` (options `--scene-log`, `--scene-parts`, `--scene-all`, `--dump`, `--dumpdir`), and can start a part at once from another part's snapshot (`--call` the part's routine with the arena reset as main does, `--sync V` or `V@frame,...` to set MIDAS's sync value): a synthetic run, for the parts the capture had not reached yet |
| `scene_hooks.py` | hooks in the parts' frame loops: logs every loop top (refresh, counter, animation frame, distortion state, music position, sync) and dumps the buffers around 0x100b5 (distortion) and 0x1421c / 0x169b0 (part 7's wireframe and feedback). Few hooks on purpose: every code hook slows unicorn down for all code |
| `looplog.py` | summary of a `--scene-log`: sync wait, first / last loop top, refreshes per drawn frame, animation frame against the counter |
| `post.py` | models: the distortion 0x100b5 with its tables, the line drawer 0x145f4, part 7's feedback 0x169b0 with its tables |
| `check_post.py` | checks `post.py` against the dumps |
| `check_tables.py` | checks the tables a part builds (sine, envelopes, palette fade, feedback blocks and fade) against a snapshot taken in its loop |
| `snapinfo.py` | prints a part's scene set-up from a snapshot in its loop (camera track length, objects and their key counts, buffers) |
| `changes.py` | which refreshes of a `.frames` capture show a new picture (frames drawn per refresh) |
| `xmsync.py` | lists CONTRAST.XM's sync commands (effect W, 0x20) with order / row |
| `capture_check.py` | checks the capture against the time base: palette of every record against the fade formula, the name pictures of part 9's ending (`--frame0=N` for a resumed run's `.frames`) |
| `show_check.py` | checks that the capture's picture changes exactly at the loop tops of a scene log |
| `call_post.py` | calls the program's own 0x100b5, 0x145f4 and 0x169b0 in unicorn on random test data from a snapshot and compares them with `post.py` |
| `timeline.py` | the 3D parts in the capture: call, counter origin, music positions, first / last picture, frame rate |
| `scenes3dm.py` | camera and object key counts of the five `.3dm` files (the clamps of the animation), compared with a snapshot (`--snap --part`) |
| `same_frames.py` | compares two `.frames` files record by record by counter value (a synthetic run against the capture) |

Outputs (not in Git) go to `runs/`: `runs/<name>.log` scene logs, `runs/dump/*.npz` buffer dumps, `runs/snaps/` snapshots taken inside the frame loops (after the set-up), `runs/pics/` the GIFs as PNG (converted by hand with PIL, for looking at them), `runs/*.jpg` contact sheets (`../../sheet.py`).

Runs used for the notes (resumed from the part snapshots of the reference capture, or synthetic: `--call`):

```
# part 3 (snapshot inside the loop first: runs/snaps/f6955.snap)
python3 models/scenes/run_contrast.py --load --snap snaps/f6634.snap --out models/scenes/runs/p3s --frames 6960 \
    --no-frames --snap-at 6955 --snapdir models/scenes/runs/snaps --scene-log models/scenes/runs/p3s.log --scene-all
python3 models/scenes/run_contrast.py --load --snap models/scenes/runs/snaps/f6955.snap --out models/scenes/runs/p3 \
    --frames 12960 --no-frames --scene-parts 3 --scene-log models/scenes/runs/p3.log \
    --dump distort@12680,distort@12700,distort@12760,distort@12850 --dumpdir models/scenes/runs/dump
python3 models/scenes/looplog.py models/scenes/runs/p3s.log models/scenes/runs/p3.log
python3 models/scenes/check_post.py models/scenes/runs/dump/distort_*.npz

python3 models/scenes/capture_check.py full.frames 3 scene2.gif models/scenes/runs/p3s.log models/scenes/runs/p3.log
python3 models/scenes/show_check.py full.frames 3 models/scenes/runs/p3s.log models/scenes/runs/p3.log
python3 models/scenes/call_post.py models/scenes/runs/snaps/f6955.snap --n 100

# part 5 (runs/snaps/f16320.snap: inside its loop)
python3 models/scenes/run_contrast.py --load --snap snaps/f16057.snap --out models/scenes/runs/p5s --frames 16330 \
    --no-frames --snap-at 16320 --snapdir models/scenes/runs/snaps --scene-parts 5 --scene-all \
    --scene-log models/scenes/runs/p5s.log
python3 models/scenes/run_contrast.py --load --snap models/scenes/runs/snaps/f16320.snap --out models/scenes/runs/p5 \
    --frames 22700 --no-frames --scene-parts 5 --scene-log models/scenes/runs/p5.log \
    --dump distort@22300,distort@22340,distort@22500 --dumpdir models/scenes/runs/dump
python3 models/scenes/looplog.py models/scenes/runs/p5s.log models/scenes/runs/p5.log
python3 models/scenes/check_post.py models/scenes/runs/dump/distort_p5*.npz
python3 models/scenes/capture_check.py full.frames 5 ref01.gif models/scenes/runs/p5s.log models/scenes/runs/p5.log
python3 models/scenes/show_check.py full.frames 5 models/scenes/runs/p5s.log models/scenes/runs/p5.log

# parts 7, 8, 9 synthetic, started from part 5's loop (f16320) before the capture reached them
python3 models/scenes/run_contrast.py --load --snap models/scenes/runs/snaps/f16320.snap --call 16644 --sync 7 \
    --out models/scenes/runs/s7 --frames 18040 --snap-at 16400 --snapdir models/scenes/runs/snaps --scene-parts 7 \
    --scene-log models/scenes/runs/s7.log --dump wire@16420,wire@16700 --dumpdir models/scenes/runs/dump
python3 models/scenes/run_contrast.py --load --snap models/scenes/runs/snaps/f16320.snap --call 16a7c --sync 8 \
    --out models/scenes/runs/s8 --frames 19740 --no-frames --snap-at 16500 --snapdir models/scenes/runs/snaps \
    --scene-parts 8 --scene-log models/scenes/runs/s8.log
python3 models/scenes/run_contrast.py --load --snap models/scenes/runs/snaps/f16320.snap --call 16cf0 \
    --sync 9@16950,10@17050,11@17150,12@17250,13@17450 --out models/scenes/runs/s9 --frames 17500 \
    --snap-at 16700 --snapdir models/scenes/runs/snaps --scene-parts 9 --scene-log models/scenes/runs/s9.log
python3 models/scenes/check_post.py models/scenes/runs/dump/wire_*.npz
python3 models/scenes/check_tables.py models/scenes/runs/snaps/f16400.snap
python3 models/scenes/capture_check.py models/scenes/runs/s9.frames 9 meduse.gif models/scenes/runs/s9.log --names --frame0=16320
python3 models/scenes/same_frames.py models/scenes/runs/s7.frames 16320 16321 full.frames 0 27282 0 1650
python3 models/scenes/scenes3dm.py --snap models/scenes/runs/snaps/f16400.snap --part 7
python3 models/scenes/same_frames.py models/scenes/runs/s9.frames 16320 16329 full.frames 0 32342 0 622
python3 models/scenes/looplog.py models/scenes/runs/s7.log    # also s8.log, s9.log

# the capture, all parts
python3 models/scenes/timeline.py
python3 models/scenes/changes.py full.frames 32343 34897 --seg 1000
python3 models/scenes/capture_check.py full.frames 9 x x --names-from=34890
```

`scene_hooks.py` logs the event at 0x1713e (after part 9's fade) only once: it is also the top of the wait loop for sync 13.
