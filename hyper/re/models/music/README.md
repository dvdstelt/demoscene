# Models of the music scope (notes-music.md)

Run everything inside the toolbox, from this directory: `toolbox run -c acme303 python3 <script> ...`. Generated listings and outputs go to `runs/` (not in Git).

| file | what it is |
|---|---|
| `midas07.py` | the port of MIDAS 0.7 beta 1 as HYPER.exe uses it: the XM loader and pattern conversion (0x421520, 0x421190), the Generic Module Player (gmpPlaySong, gmpPlay, playRow, tickCommands, update, all 34 commands and the volume column; `check_tables()` compares its handler tables with the image's), the GUS device v4.10 (Detect, Init, OpenChannels, the per-channel calls, AddSample with the DRAM layout, Play) and `Gf1Port`, which logs register writes as `run_hyper.py` does and answers reads like its card. Tables are read from the image through `../../rep.py` |
| `player.py` | the timer (dostimer.c 0.7, display-synchronised, in PIT clocks) and the run (two Detects and Init at stamp 0, the load, tmrSyncScr at the retrace of refresh 431 after 5 interrupts, MIDASplayModule at stamp 5); compares with a `.gus` capture (`python3 player.py ../../full.gus --positions ../../full.ticks --dram ../../full.dram --end 21268 [--out FILE] [--ticks FILE] [--irqs N]`; `--end`: the interrupt after which main ends the demo, CloseChannels and Close): writes equal in place, every record's order / row and interrupt count |
| `snapcheck.py` | `python3 snapcheck.py ../../snaps/f*.snap`: the loader's module against f432's (header, orders, converted patterns, instruments, envelopes, samples); the model's timer counts, PIT count, next interrupt, play handle, channels (36 fields and the info memory), GUS voice records, sample records and GUS memory against each snapshot |
| `gmptest.py` | `python3 gmptest.py ../../snaps/f432.snap [tests] [ticks]`: HYPER.exe's gmpPlay (0x41f28c) in unicorn on the snapshot's memory with random patterns and instruments (every command, volume column, envelopes with sustain and loops, fadeout, auto-vibrato, Amiga and linear frequencies) against `midas07.Gmp`: device calls, callbacks and every channel / handle field per tick (`runs/gmptest.txt`) |
| `songinfo.py` | one pass through the song: speed / tempo / sync changes (`--events`), order starts (`--orders`), every tick (`--ticks`), the number of ticks moved to 10 clocks after a retrace |
| `xm.py` | an XM parser (copied from `contrast/re/models/music/xm.py`); `python3 xm.py ../../../original/Hypermmx.xm` prints the song, the effects used and the instruments |
| `fmap.py` | `python3 fmap.py START END`: a map of the functions in an address range (size, callers, globals, calls, strings) |

`runs/`: `gmplayer.txt`, `gmpcmds.txt`, `loadxm.txt`, `convpat.txt`, `gus.txt`, `timer.txt`, `timer2.txt` (listings of the routines), `fmap_*.txt`, `model.gus` (the model's stream), `full_model.ticks` (the capture's ticks), `song_model.ticks`, `song_events.txt`, `order_starts.txt`, `gmptest.txt`.
