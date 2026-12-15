# You Am I You Am The Robot: reverse-engineering notes and tools

Everything learned from `RELIGION.EXE`, and the tools that learned it. Addresses are code32 offsets: offsets in PMODE's 32-bit segment, the program's own near pointers (file offset in `unpacked/religion.bin` = 0xec0 + offset; linear address in the headless run = 0x8fc0 + offset).

## Notes

| file | contents |
|---|---|
| [NOTES.md](NOTES.md) | overview: unpacking (RNC ProPack), the image layout, what is shared with The Sea Robot of Love, main's flow, the two video modes, the parts' common structure, the music, how the headless run works |
| [PARTS.md](PARTS.md) | the timeline: every part with its records, video mode, music positions and what is on screen |
| [BRIEF.md](BRIEF.md) | the brief for the decompiling agents |
| `notes-*.md` | one per scope |

## Tools

You need Python 3 with `unicorn`, `capstone`, `numpy` and `pillow` (in the toolbox: `toolbox run -c acme303 ...`), ffmpeg for the video (the host's, reached through `flatpak-spawn --host` from the toolbox), and `RELIGION.EXE` in [`../original/`](../original/). Run them from this folder:

```
python3 unpack.py ../original/RELIGION.EXE                 # unpacked/religion.bin, .exe, .txt (stub in unicorn + Python decoder)
python3 rep.py code32 func 5b4bc                            # capstone helper: func / dis / calls / xref / funcs / str / ints / ports
python3 run_robot.py --out full --snap-parts > full.log     # the whole intro headless: full.frames, .ticks, .gus, .dram
                                                            # and snaps/part_<entry>.snap where each part starts (~25 min)
python3 frames2mp4.py full.frames robot_reference.mp4       # watch the capture (60 fps video)
python3 sheet.py full.frames overview.jpg --every 3 --cols 10 --scale 0.5   # one frame every 3 s
python3 sheet.py full.frames sheet.jpg 621 2331 3471        # chosen records
python3 run_robot.py --load snaps/part_5e143.snap --out x --frames 4500     # resume at the second part
```

`run_robot.py --help` lists the options (`--mips` speed, `--frames`, `--snap-at`, `--trace`, `--keys`). The emulator runs the program instruction by instruction at 100 M instructions per second of emulated time: about 0.8x real time in the chained parts, about 0.25x in the mode X parts.

The program asks two questions in text mode before it starts ("1. gus / 2. sb/nosound / esc for weenies", then "1. no looping / 2. yes looping"); the runner holds the key "1" through both by default (`--keys`).

The generated files (`unpacked/`, `full.*`, `snaps/`, `*.mp4`, `*.jpg`) are ignored by Git. They are made from the original and stay on your machine.

## Agent scripts

`models/<scope>/` holds the Python models and verification scripts of the decompiling agents, one folder per scope, each with a README (see BRIEF.md).
