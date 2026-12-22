# Checks of parts 04 and 06

Run them in `fashion/re`, inside the toolbox, after `unpack.py` and a capture (`dump/full.*`). The notes are in `../../notes-p04-p06.md`.

- `part04.py [LAST [STEP]]`: part 04 in integers, as in the program (the object, the blurred buffer, the average, the names), compared with the capture: how many pixels differ, by how much, and which name is shown. Writes the last frame's buffers to `runs/` (not committed).
- `part06.py [LAST [STEP]]`: the same for part 06 (the random numbers, the shards, the zooming feedback). It finds the row where the capture's record changes from one frame to the next.
- `check06.py REMAKE FRAME ...`: the remake's part 06 against the model's whole frames, their neighbours and shifts by a pixel. Of these the frame itself must be the nearest.
