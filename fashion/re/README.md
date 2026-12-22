# Fashion: reverse-engineering notes and tools

Everything learned from `FASHION.EXE`, and the tools that learned it. Main's addresses are near pointers of its 32-bit segment, which are also offsets in `unpacked/fashion_img.bin`. A part's addresses are near pointers of that part: the offset in its file `unpacked/files/NN.bin` minus the 32-byte header.

## Notes

| file | contents |
|---|---|
| [NOTES.md](NOTES.md) | overview: the chain of programs in the file, the overlay, main's flow, the clocks, what a part is, how the headless run works, how the Symposium '96 beta differs |
| [PARTS.md](PARTS.md) | the timeline: every part with its refreshes, music positions and what is on screen |
| [notes-engine.md](notes-engine.md) | the library that all parts share: the frame loop and the 3D engine |
| [notes-music.md](notes-music.md) | the module format, the player and the Gravis Ultrasound driver |
| `notes-p*.md` | the parts |
| [BRIEF.md](BRIEF.md), [PORT.md](PORT.md) | the briefs for the decompiling and porting work, with the scopes |

## Tools

You need Python 3 with `unicorn`, `capstone`, `numpy` and `pillow` (in the toolbox: `toolbox run -c acme303 ...`), ffmpeg for the video, and the original release in [`../original/`](../original/). Run them from this folder:

```
python3 unpack.py ../original/FASHION.EXE                  # unpacked/: main, the kernel, the 16 files of the overlay
python3 rep.py func 0x1049                                 # disassemble main: func / dis / calls / xref / funcs / ports / str
python3 partdis.py 3 func 0x0                              # the same for the program of a part (file 03)
python3 pictures.py --sheet dump/pics.png                  # every picture, texture and map, by address
python3 run_fashion.py --out dump/full --snap-parts > dump/full.log   # run the demo headless: .frames, .ticks, .gus, .dram
                                                           # and a snapshot at the start of every part
python3 run_fashion.py --out dump/p07 --from-part 07@13:34       # start at a part, without what comes before it
python3 sheet.py dump/full.frames dump/overview.jpg --every 4   # one frame every 4 s
python3 frames2mp4.py dump/full.frames dump/fashion.mp4    # watch the capture; it starts at the remake's time 0
```

`models/` holds the scripts that check the notes: `models/engine/engine.py` draws frames of a part with a Python model of the engine and compares them with the capture; the other folders do the same for the music and the parts. `scripts/render-videos.sh fashion-compare` expects the capture as `full.frames` in this folder.

The generated files (`unpacked/`, `dump/`, `snaps/`, `*.jpg`) are ignored by Git. They are made from the original and stay on your machine.
