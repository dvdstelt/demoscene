# models/voxel: scripts for the voxel part (0x63069, set-up 0x62fad)

Run from this folder inside the toolbox: `toolbox run -c acme303 python3 <script>`. The notes are `robot/re/notes-voxel.md`.

| script | what it does | result |
|---|---|---|
| `lst.py` | linear capstone listing of code32 ranges (`lst.py 62535 63350`) | `dis_all.txt` (0x61b00..0x63350), `dis_code.txt` (0x62535..0x63350, without the alignment nops) |
| `snaputil.py` | loads a snapshot, reads code32 addresses from it and from `unpacked/religion.bin` | |
| `setup_model.py` | model of the set-up 0x62fad: projection table, shade table 0x629dc, terrain 0x62e44 (midpoint displacement 0x6268e, clamp, smoothing 0x62992 twice, power curve, slope light, colour map); compares every table with `snaps/part_5b4bc.snap` (right after the set-up) and `snaps/part_63069.snap` | all four tables equal in every byte in both snapshots, and the random state after the generator (0xf5faf5ff, 43,690 calls); writes `heights_raw.png`, `heights.png`, `colours.png`, `shade.png`, `maps.png` |
| `model.py` | model of the callback 0x631b4, the frame set-up 0x62b07 and the column caster 0x62d35 (160 rays, y buffer), and the faded palette | used by the scripts below |
| `capture.py` | reads records and `full.ticks` | |
| `verify.py` | renders every record 5933..7593 from the file's initial state (checked equal to `part_63069.snap`) plus the callback count of each drawn frame, keeping the three pages, and compares the whole 320x240 screen and the DAC with the capture | 1548 of 1548 drawn frames and all 1661 records equal in all 76,800 indices; the DAC of all 1661 records equal (records 5933/5934: main's full palette, the others the model's fade); writes `verify.log`, `frame_seq.npy` (record, callback count of every drawn frame) |
| `match_first.py` | first brute-force search of the callback count of each drawn frame (found the rule n = timer IRQs - 1) | superseded by `verify.py` |
| `diffcheck.py` | locates differing pixels for the first 23 frames (used while finding the rule above) | no differences |
| `path_stats.py` | ranges of the camera path (headings, speed, eye height filter) and of the maps (black cells, light) | numbers quoted in the notes |

Also here: `tex64.png` (the 64x64 texture in the palette, 8x), `pal.png` (the palette), `sheet1.jpg` (a contact sheet of the part's records). Not committed: the listings, images, `verify.log`, `frame_seq.npy`.
