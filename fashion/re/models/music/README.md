# Models of the music scope (notes-music.md)

Run everything inside the toolbox, from this directory: `toolbox run -c acme303 python3 -B <script> ...`. What they make goes to `runs/` (not in Git).

| file | what it is |
|---|---|
| `vrf.py` | reads the module (overlay file 00) as main's loader does and prints it: the header, the order list, the samples with their addresses on the card, the instruments with their envelopes, and how often every effect and volume column command stands in the song. `--order N` prints the rows of an order, `--played ../../dump/full.ticks` counts only the rows that the headless run plays |
| `fuzz.py` | checks what the song does not use: makes random modules (all effects and volume column values, key offs, instruments without notes, random envelopes with loops and sustain points, fadeouts, pans, finetunes), plays each with the original's code (0x6132 and 0x64e9 in unicorn, on the memory of `snaps/part_03.snap`) and with the remake's port, and compares every register write and the position after every tick. `python3 -B fuzz.py TESTS TICKS SEED` |
| `playvrf.cpp` | the port's side of `fuzz.py`: the remake's player on any VRF file, printing the register log. Its first lines say how to build it |
| `parts.py` | compares the port with the register logs of the runs that start at a later part (`run_fashion.py --from-part`): `python3 -B parts.py ../../dump/p/p*.gus` |
| `playpart.cpp` | the port's side of `parts.py`: starts the song at any position, with the end part's pause, jump and resume |

The song itself is checked by `fashion/remake/tools/test_music.cpp`, which compares the port with the capture (`dump/full.*`).

Results: 490 random modules of 300 ticks (`150 300` with seeds 2, 3 and 4, `40 300 5`): 5,687,549 lines, no difference.
