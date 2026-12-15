# Contrast: reverse-engineering notes and tools

Everything learned from `CONTRAST.EXE`, `CONTRAST.BIN` and `CONTRAST.XM`, and the tools that learned it. Addresses are linear addresses of the running program: `unpacked/contrast_img.bin` holds object 1 (code) at 0x10000 and object 2 (data, BSS, stack) at 0x30000, where DOS/4GW and the headless run load them, so address A is at offset A - 0x10000 of the file.

## Notes

| file | contents |
|---|---|
| [NOTES.md](NOTES.md) | overview: the bound DOS/4GW program, CONTRAST.BIN, main's flow, the clock, the helpers, the code map, how the headless run works |
| [PARTS.md](PARTS.md) | the timeline: every part with its refreshes, music positions and what is on screen |
| [BRIEF.md](BRIEF.md) | the brief for the decompiling agents, with the scopes table |
| [PORT.md](PORT.md) | the brief for everyone writing remake code: time, colour, layout, building and checking |
| `notes-*.md` | one per scope: core, music, intro, engine, scenes, 2d |

## Tools

You need Python 3 with `unicorn`, `capstone`, `numpy` and `pillow` (in the toolbox: `toolbox run -c acme303 ...`), ffmpeg for the video (the host's, reached through `flatpak-spawn --host` from the toolbox), and the original release in [`../original/`](../original/). Run them from this folder:

```
python3 unpack.py                                      # unpacked/contrast_img.bin: the program as DOS/4GW loads it
python3 files.py                                       # the files in CONTRAST.BIN
python3 files.py --extract unpacked/files              # ... extracted to unpacked/files
python3 rep.py func 11720                              # capstone helper: func / dis / calls / xref / funcs / str / ints / ports
python3 run_contrast.py --out full --snap-parts > full.log   # run the demo headless: full.frames, .ticks, .parts,
                                                       # .gus, .dram and snaps/f<frame>.snap at every part (~3 h)
python3 frames2mp4.py full.frames contrast_reference.mp4    # watch the capture (70.086 fps, from the music start)
python3 sheet.py full.frames overview.jpg --every 4 --cols 8 --scale 0.5   # one frame every 4 s
python3 sheet.py full.frames sheet.jpg 3398 6634       # frames at chosen refreshes (or --pos 10:0 17:32)
python3 run_contrast.py --load --snap snaps/f6634.snap --out x --frames 7000   # resume at part 3
```

`unpack.py` finds the program's own MZ stub behind DOS/4GW (the last MZ header whose `e_lfanew` points at an LE header), loads the two objects at their bases and applies the 32-bit offset fixups; the 16-bit selector fixups are left as object numbers (only unused handlers read them). The full run executes the demo instruction by instruction in unicorn at 100 M instructions per second of emulated time, with DOS/4GW's DPMI and DOS services, the VGA (mode 13h, the DAC, the retrace), the PIT and the keyboard emulated in Python and a fake Gravis Ultrasound that records every register write. MIDAS's set-up asks for the sound card at the start (the menus run every time): the run answers with Enter, which picks the GUS at port 220. `--load --snap file` resumes from a snapshot, `--ips` changes the CPU speed, `--keys` gives other answers to the menus.

The generated files (`unpacked/`, `full.*`, `snaps/`, `*.mp4`, `*.jpg`) are ignored by Git. They are made from the original and stay on your machine.
