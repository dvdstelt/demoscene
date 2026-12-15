# models/raster

Tools and models of the raster scope (notes-raster.md). Run them inside the toolbox: the emulator runs from `hyper/re` (`toolbox run -c acme303 python3 models/raster/run_raster.py ...`), the models from this folder (`toolbox run -c acme303 python3 raster_model.py runs/fc3083`). Captures, listings and counts go to `runs/` (not in git). Nothing from the originals is copied into these files: tables, textures and constants are read from the captured memory.

| file | what it is |
|---|---|
| `x87.py` | single-precision arithmetic as the demo's FPU does it (control word 0x1c7f: 24-bit mantissa, rounding toward zero; `fist` truncates), with `MODE` = `chop24` (default), `near24`, `near64` or `chop53` for comparison |
| `memview.py` | `Mem(path)`: reads a memory dump (u8, u32, i32, f32) and walks the polygon lists (`queue()`, in the order the flush mode 7 draws them) |
| `raster_model.py` | the polygon path: the dispatcher 0x425d48, the edge walkers, the gradients and the fillers 1, 4, 5, 7 and feedback with every shading variant the demo uses (plain true colour, 8-bit, additive, gouraud, fog, fog + gouraud), perspective and affine; `python3 raster_model.py runs/fcNNNN [--mode near24] [--diff out.png]` draws every queued polygon of a flush capture and compares the picture and the z-buffer with the emulator's |
| `sprite_model.py` | the scaled blit 0x425738 and its loops 0x436410 .. 0x437123 (texture modes 2, 3, 4; image formats 8 and 2, modes 0, 1, 2 with blend bits 4 and 8); `python3 sprite_model.py runs/bNNNN` compares one call |
| `blur_model.py` | the horizontal box blur 0x426d00 / 0x42cbcd; `python3 blur_model.py runs/blurNNNN` compares one call |
| `tables_check.py` | checks the shade, blend, reciprocal and fog tables of a memory dump against their formulas (`python3 tables_check.py runs/fc3083`) |
| `run_raster.py` | a copy of `../../run_hyper.py` with `--plugin FILE` (a module with `install(mu, st, args)` that returns a finish function) and `--parg STR` |
| `plug_count.py` | plugin: per frame routine, how often each raster routine runs per frame, with the filler variant and flags of each polygon (`--parg OUT.txt[,blocks]`) |
| `plug_flushcap.py` | plugin: at the K-th call of the polygon flush 0x40de88 saves memory (`OUT.mem`, `OUT.regs`) and, at the flush's end, the back buffer and z-buffer (`OUT.after`), then stops (`--parg OUT,K`) |
| `plug_callcap.py` | plugin: at the K-th call of ADDR saves memory and registers, and at its return the 320 x 200 picture (`--parg OUT,ADDR,K`) |
| `dumpasm.py START END OUT` | linear disassembly of a range that restarts after undecodable bytes (the fillers' self-modified immediates) |
| `ctx.py BEFORE AFTER ADDR...` | prints dwords and floats at addresses in two memory dumps |
| `vtables.py`, `fpcw.py` | the raster object's vtable; the FPU control word in a snapshot |

Runs behind the notes (all from the snapshots in `hyper/re/snaps`):

- counts: `run_raster.py --load --snap snaps/fF.snap --out models/raster/runs/cF --frames F+10 --no-frames --plugin models/raster/plug_count.py --parg models/raster/runs/cF.txt,blocks` for F = 432, 2236, 3083, 3917, 4776, 5412, 5623, 6047, 6469, 7317, 8143, 8398, 8636, 8822, 9053, 9901, 10748;
- flush captures `fc432`, `fc3083`, `fc3917`, `fc4776`, `fc5412`, `fc8822`, `fc9053`, `fc9901`, `fc10748` (`plug_flushcap.py`, K = 2 or 3), checked with `raster_model.py`;
- blit captures `b3083a`, `b3083b`, `bb1` .. `bb12` (room3's flares), `b5412` (piikit2's feedback blit), `b7317`, `b8636` (the writer's palette pictures), checked with `sprite_model.py`;
- blur captures `blur432`, `blur3917` (`plug_callcap.py` on 0x426d00), checked with `blur_model.py`.
