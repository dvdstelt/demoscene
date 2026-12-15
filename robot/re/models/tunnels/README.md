# models/tunnels: scripts of the "tunnels" scope (parts 2 and 5)

The record of how the findings in [../../notes-tunnels.md](../../notes-tunnels.md) were checked. Run everything from this folder inside the toolbox (`toolbox run -c acme303 python3 ...`). Emulator runs and images go to `runs/` (ignored by Git), listings (`*.lst`) and contact sheets (`*.jpg`) are ignored too.

| script | what it does | result |
|---|---|---|
| `common.py` | helpers: snapshots, the capture, `full.ticks`, the integer cosine recurrence, the text printer 0x3a304 (layout and OR into the planes), mode X page pictures | |
| `lin.py` | linear capstone listing: `lin.py START END` (copy of `../core/lin.py`); made `p2_code.lst` (0x5dfd1..0x5ed70) and `p5_code.lst` (0x6738d..0x68100) | |
| `dump.py`, `snapinfo.py` | hex dump of `religion.bin` at code32 addresses; variables from a snapshot | |
| `run_robot.py` | copy of `../../run_robot.py` with logpoints: `--logpoints A,B,.. --logmem ADDR:N,..` writes record, time, raster line and the memory at each hit to `<out>.lp` | `runs/p2.*`: from `snaps/part_5e143.snap` to record 5940 with logpoints 5eaa9 (callback), 5e239 (frame start), 5e5c2/5e6bd/5e7bd/5e8bd (planes), 5e9cb (caption), 5e9e7 (flip); `runs/p5.*`: from `snaps/part_675a5.snap` to 11222 with 67e4c, 676cc, 67dcd, 67de3; `runs/p2run.*`: an earlier part 2 run with fewer logpoints |
| `tunnel_table.py` | rebuilds main's tunnel table (0x3a259, 0x3a18f, 0x3a5d7) and spot map (0x3a0e7) and compares them with the snapshots; fits the continuous geometry | table equal in all 128,000 bytes, spot map in all 65,536, ramp in all 256 (and its closed form); the fit statistics quoted in the notes, section 0.1 |
| `p2model.py` | part 2 from the snapshot plus the callback count (positions and drawn frames from `runs/p2.lp`); `--pos ticks` takes the positions from `full.ticks`, `--simple` ignores callbacks during a frame | records 4170..5932: 1763 of 1763 pictures equal, 1761 of 1763 DACs (the two others explained in the notes); `--pos ticks`: 17 pictures differ, `--simple`: 34 |
| `p5model.py` | part 5 the same way (`runs/p5.lp`) | records 9459..11216: 1758 of 1758 pictures equal, 1757 of 1758 DACs |
| `cont.py` | the continuous per-pixel formulas of the notes (sections 1.6, 2.6) at the original's pixel centres against the exact indices; `--scale N` also renders them at N times the resolution | mean difference 2.0..2.2 palette steps (part 2), 1.0..1.3 (part 5), no bias; `runs/cont_*.png` |

To redo the runs (each takes several minutes):

```
toolbox run -c acme303 python3 run_robot.py --load ../../snaps/part_5e143.snap --out runs/p2 --frames 5940 \
    --logpoints 5eaa9,5e239,5e5c2,5e6bd,5e7bd,5e8bd,5e9cb,5e9e7 \
    --logmem 3d983:2,3d986:1,3d985:1,5db18:1,5ce14:2,bbb0:4,5bda0:4,5bd9c:0x68
toolbox run -c acme303 python3 run_robot.py --load ../../snaps/part_675a5.snap --out runs/p5 --frames 11222 \
    --logpoints 67e4c,676cc,67dcd,67de3 --logmem 3d983:2,3d986:1,3d985:1,6725e:1,64518:2,bbb0:4,64514:4,63494:0x6c
```

The models read field 4 (row word), field 5 (order) and field 9 (`[0xbbb0]`) of the `.lp` lines, so keep the first six `--logmem` entries in this order.
