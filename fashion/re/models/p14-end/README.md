# Checks of part 14 and the end part (notes-p14-end.md)

Run them in the toolbox. What they write goes to `runs/` (not in Git).

| file | what it is |
|---|---|
| `room.py CAPTURE [FRAME ...]` | part 14's room in integers, with the engine's model (`../engine/engine.py`), for the still pictures (s1, s2, s3) and the frames of the flight, compared with a capture. 1,800 to 6,200 of 64,000 pixels differ, by a texel or an edge pixel |
| `large.py [STEP]` | counts, along the flight, the faces the filler refuses and the ones with a vertex nearer than the projection's limit |
| `lag.py CAPTURE` | how old the picture of a record is, in timer interrupts, from the frame clock |
| `align.py REMAKE CAPTURE SHIFT RECORD ...` | the offset in time at which the remake looks most like a record |
| `pcx.py [SHEET.png]` | the PCX files of overlay file 15, what changes from one to the next, and the show list from main's code |

The runs used for the notes: `dump/p/p14.*` (part 14 from 4a:32 on and the end part), and here `runs/start.*` (`--from-part 13@71:20 --frames 1000`: the end of part 13 and part 14's first fade), `runs/end.*` (`--from-part 14@95:55`: part 14 without its flight, then the end part to the text mode) and `runs/cue.*` (the same with `--trace 1eb5a,1ebaa,1ebaf,1ebc7,1ed05,1ed42`).
