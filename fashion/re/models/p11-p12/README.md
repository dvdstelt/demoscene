# A check of parts 11 and 12

- `model.py 11|12 CAPTURE FIRST N ... [--save DIR]`: drawn frames of the inside view (part 11) or the tube (part 12) in integers, as the program makes them, on top of `models/engine/engine.py`, compared with a capture. FIRST is the record that shows the part's first drawn frame. It prints the pixels that differ and their mean difference in levels, also for the frame before and the frame after.

With the complete capture, in `fashion/re` inside the toolbox:

```
python3 -B models/p11-p12/model.py 11 dump/full.frames 7393 1 60 500 1200
python3 -B models/p11-p12/model.py 12 dump/full.frames 9096 1 100 300 600
```

The results are in notes-p11-p12.md, "The model".
