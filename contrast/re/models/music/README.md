# models/music: Contrast's MIDAS, compared with Vivid Experiment's and checked against the capture

The findings are in `../../notes-music.md`. Run everything inside the toolbox from this folder (`toolbox run -c acme303 python3 ...`); the snapshots need unicorn, the comparisons need VIVID.EXE's unpacked image from the main checkout (`../../../../../demoscene/vividexp/re/unpacked/vivid_img.bin`, read only).

| file | what |
|---|---|
| `midas.py` | the port: XM loader and pattern conversion, the GMP (XM branch, all commands Contrast has), the GUS sound device writing through a logging GF1 port, as CONTRAST.EXE runs them. Copied from `vividexp/re/models/music/midas.py`; every Contrast difference is marked "Contrast:". Tables are read from `unpacked/contrast_img.bin` through `../../rep.py`. |
| `player.py` | MIDAS's screen-synchronised timer (the same as Vivid's) driving the port as the demo does; compares with a capture. `python3 player.py full ../../full.gus --positions ../../full.ticks` (register writes, order / row columns), `--dram ../../full.dram`, `--ticks FILE` (every player tick: interrupt, PIT time, refresh, order, row, tick, sync), `--out FILE` (the stream), `--irqs N` (run to interrupt N). |
| `statecheck.py` | `python3 statecheck.py ../../snaps`: the loaded module and the GUS memory against the first snapshot, then the play handle, channels and voice records against every snapshot after the same number of interrupts. |
| `xm.py` | XM file reader (copied from Vivid's models); `python3 xm.py ../../../original/CONTRAST.XM` prints the song. |
| `snapinfo.py` | prints the timer, GMP and GUS globals of a snapshot (`--chans`: the channels and voice records). |
| `img.py` | both program images (Contrast's and Vivid's) with a recursive-descent disassembler and an address-normalised listing. |
| `cmpfn.py` | compares a Contrast routine with a Vivid routine instruction by instruction (`python3 cmpfn.py C_ADDR V_ADDR`, `--pairs runs/gus_pairs.txt`, `--map`). |
| `matchall.py` | maps every MIDAS routine of Vivid to Contrast's from the device table, the API and the GMP, follows the calls, and counts differing instructions per pair (`runs/matchall.txt`; `--diff` prints them). |

`runs/` (outputs and one-off scripts):

| file | what |
|---|---|
| `full_model.gus`, `full_model.ticks` | the model's register stream and tick list for the capture (`player.py --out / --ticks`) |
| `song_model.gus`, `song_model.ticks` | the same for one pass through the song (`player.py full --irqs 70200 --no-end --out runs/song_model.gus --ticks runs/song_model.ticks`): the reference `test_music` compares the C++ port with beyond the capture |
| `sync_times.py` → `sync_times.txt` | every change of the sync value (Wxx), tempo and speed with its interrupt, PIT time and refresh, for one pass through the song and the start of the next |
| `order_starts.py` → `order_starts.txt` | the refresh of every order's first row; mean tick interval per tempo |
| `song_events.py` | the song's speed, tempo, jump, break, delay, global volume and sync commands in order (from the converted patterns) |
| `matchall.txt` | per routine pair: instructions and how many differ |
| `gus_pairs.txt` | the GUS device's routine pairs (Contrast, Vivid, name) for `cmpfn.py --pairs` |
| `c_update.txt`, `c_playrow.txt`, `c_playsong.txt`, `c_convpat.txt` | disassembly of Contrast's update, playRow, gmpPlaySong and pattern conversion (`rep.py func`) |

Results (notes-music.md, top): the model reproduces `full.gus` write for write and the order / row columns of `full.ticks` record for record; the module, the GUS memory and the player state equal the snapshots'.
