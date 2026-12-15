# Writer scope: models

Run from `hyper/re` inside the toolbox (`toolbox run -c acme303 python3 models/writer/<script>`). Generated files go to `runs/` (ignored by Git).

| file | what |
|---|---|
| `table.py` | dumps the sprite table 0x454dec (43 entries of 36 bytes) from the program image |
| `script.py` | lists the script 0x453aa0 and decodes the writer's commands (imported by `timeline.py`) |
| `timeline.py` | the writer's and the small routines' script entries with the capture's frames, as the Markdown rows in notes-writer.md |
| `snap.py` | loads a snapshot (`snaps/f<frame>.snap`) |
| `tables.py` | reads the blend tables 0x498a18 (6-bit alpha) and 0x4a9218 (8-bit alpha) from a snapshot and checks their closed forms |
| `pics.py` | formats of the 43 pictures and a contact sheet `runs/pics.jpg` |
| `xmsync.py` | lists an XM effect (default 32 = W, the music sync) by order:row in Hypermmx.xm |
| `writer_model.py` | the model of the per-frame draw 0x405a48 and everything it calls (fades, sprites through the renderer 0x425738 and its fillers, the glitch blur, flash, noise), with the FPU's float32 chopping |
| `run_hyper.py` | a copy of `hyper/re/run_hyper.py` with `--check-writer FROM:TO`: runs `writer_model.py` on every call of 0x405a48 in that frame range and compares the frame buffer, the memory writes and the `rand()` seed with the program's (log `<out>.writer`: per call the frames' changed pixels, `bad` = pixels the model gets wrong, `mem` = memory writes it gets wrong, the sprites and effects drawn); `--dump-writer F1,F2` saves before / after / model buffers as `.npz` |

Example: `toolbox run -c acme303 python3 models/writer/run_hyper.py --load --snap snaps/f7317.snap --out models/writer/runs/c --frames 7720 --no-frames --check-writer 7317:7720`
