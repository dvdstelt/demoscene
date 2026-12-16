# Hyperventilation: reverse-engineering notes and tools

Everything learned from `HYPER.exe`, `Hyper.dat` and `Hypermmx.xm`, and the tools that learned it. Addresses are linear addresses of the running program: `unpacked/hyper_img.bin` holds object 1 (code) at 0x400000 and object 2 (data, BSS, stack) at 0x450000, where PMODE/W and the headless run load them, so address A is at offset A - 0x400000 of the file.

## Notes

| file | contents |
|---|---|
| [NOTES.md](NOTES.md) | overview: the PMODE/W program, Hyper.dat, main's flow, the video, the clock, the main loop and the script, the code map, how the headless run works |
| [PARTS.md](PARTS.md) | the timeline: every part with its refreshes, music positions, script entries and what is on screen |
| [BRIEF.md](BRIEF.md) | the brief for the decompiling agents, with the scopes table |
| `notes-*.md` | one per scope |

## Tools

You need Python 3 with `unicorn`, `capstone`, `numpy` and `pillow` (in the toolbox: `toolbox run -c acme303 ...`), ffmpeg for the video (the host's, reached through `flatpak-spawn --host` from the toolbox), and the original release in [`../original/`](../original/). Run them from this folder:

```
python3 unpack.py ../original/HYPER.exe                # unpacked/hyper_img.bin: the program as PMODE/W loads it
python3 files.py                                       # the files in Hyper.dat
python3 files.py --extract unpacked/files              # ... extracted to unpacked/files
python3 rep.py func 403f68                             # capstone helper: func / dis / calls / xref / funcs / str / ints / ports
python3 run_hyper.py --out full --snap-script > full.log   # run the demo headless: full.frames, .ticks, .script, .gus,
                                                       # .dram and snaps/f<frame>.snap at every part's start-up
python3 frames2mp4.py full.frames hyper_reference.mp4  # watch the capture (59.94 fps, from the music start)
python3 sheet.py full.frames overview.jpg --every 4    # one frame every 4 s
python3 sheet.py full.frames sheet.jpg 1200 3000       # frames at chosen refreshes (or --pos 10:0 17:32)
python3 run_hyper.py --load --snap snaps/f432.snap --out x --frames 700   # resume at a snapshot
python3 run_hyper.py --load --snap snaps/f4776.snap --out x --frames 4830 --hooks models/scenes-a/hooks_frames.py   # with a scope's hooks
```

`unpack.py` decompresses the program's objects and fixups with a Python port of PMODE/W 1.33's decompressor, checks it against the extender's own code run in unicorn, and applies the 32-bit offset fixups. The full run executes the demo instruction by instruction in unicorn at 300 M instructions per second of emulated time, with PMODE/W's DPMI and DOS services, VBE 2.0 (320x240 modes with a linear frame buffer), the VGA retrace (59.94 Hz), the PIT and the keyboard emulated in Python and a fake Gravis Ultrasound that records every register write. The video-mode menu gets '1' (320x240, 32 bits); `--mode-key` picks another mode. DOS's clock starts at 12:00:00 on 13 June 1998, which seeds the demo's random numbers the same way on every run.

The generated files (`unpacked/`, `full.*`, `snaps/`, `*.mp4`, `*.jpg`) are ignored by Git. They are made from the original and stay on your machine.
