# engine models

Scripts for `notes-engine.md` (3DS loader, keyframes, camera, lighting, flares). Run them inside the toolbox from `hyper/re` (`toolbox run -c acme303 python3 models/engine/<script> ...`). They read the .3DS files from the archive and the snapshots of the reference capture (`snaps/f*.snap`); nothing here starts a run of the demo.

| file | what |
|---|---|
| `dump3ds.py` | every .3DS file (or one) the way the loader 0x40ef23 reads it: objects, materials, lights, cameras, node tree and tracks; `-v` lists the keys. Output can go to `dump/dump3ds.txt` (git-ignored) |
| `snapmem.py` | read a snapshot's memory: `globals` prints the projection, camera and queue globals, `f` / `d` dump floats / dwords; `scene_of()` finds the scene loaded from a given .3DS file |
| `tracks.py` | model of the keyframe tracks: loader (axis swap, quaternions), finaliser (tangents with the scalar tracks' position-count rule, absolute quaternions, control quaternions), evaluation (ease with its NaN case, Hermite, Bezier of slerps, morph blend) |
| `emu.py` | calls HYPER.EXE's own routines on a snapshot's memory with unicorn (Watcom register convention) |
| `check_keys.py` | keys and tangents the original stored for a file's cameras and targets, against `tracks.py` |
| `check_camera.py` | the original camera update 0x415128 over each camera's track, against the look-at / roll / FOV model |
| `check_rotation.py` | the original finaliser 0x41b0c8 and rotation evaluator 0x41c880 on a file's rotation keys, against `tracks.py` |
| `check_mesh.py` | the original mesh animation 0x4299bc (rotation, morph), against `tracks.py` and the morph blend |
| `check_light.py` | the original scene update at a keyframe, then the vertex colours of every queued polygon against the light model |

Examples:

```
python3 models/engine/dump3ds.py SPACE2.3DS -v
python3 models/engine/snapmem.py snaps/f2236.snap globals
python3 models/engine/check_keys.py snaps/f432.snap 0ROOM3.3DS
python3 models/engine/check_camera.py snaps/f8822.snap TVFIN.3DS 3
python3 models/engine/check_rotation.py snaps/f2236.snap MORPH.3DS ball 3
python3 models/engine/check_mesh.py snaps/f8143.snap MORPH.3DS ball 5
python3 models/engine/check_light.py snaps/f5412.snap 300
```

`check_camera.py`, `check_keys.py` and `check_mesh.py` need a snapshot in which the file's scene is in memory (a part loads its scene at its start and frees it at its end); `check_light.py` uses the scene of the active camera.
