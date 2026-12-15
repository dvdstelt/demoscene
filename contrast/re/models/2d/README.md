# Scope 2d: models

Models and checks for `notes-2d.md` (part 4 0x184a0, part 6 0x18ba0). Run inside the toolbox from `contrast/re`; big outputs go to `runs/` and `dump/` (not in Git).

| file | what |
|---|---|
| `gif.py` | minimal GIF decoder returning the raw indices and the palette (as the loader 0x11340 stores them) |
| `bobz.py` | parses `bobz.bin` (the part 6 ball sprites); as a script prints them and writes `dump/bobz.png` |
| `part4.py` | model of part 4: the ball table, the ball positions per counter, the drawn frame (balls added as dwords, greetings over them), the fades; `verify` compares with a capture's records |
| `part6.py` | model of part 6: point files, the 8.8 morph, the 16-bit matrix and projection, the depth-tested sprite drawer, the dissolves, the variables as a function of the counter |
| `verify4.py` | checks a part 4 run of `run_contrast.py` (with `--grab`) against `part4.py`: tables, ball state, drawn frames, phases B and C, the VGA records |
| `verify6.py` | checks a part 6 run (with `--grab`) against `part6.py`: the variables of every frame and the drawn buffers; `records`: the run's VGA records and DAC (whole or torn between the last two drawn frames); `capture`: a capture's part 6 records without grabs |
| `grabs.py` | reads the `--grab` records |
| `run_contrast.py` | copy of `../../run_contrast.py` with `--grab CODE:PTR:OFF:SIZE:FILE[:MOD]` (dump memory when an address runs), `--setreg CODE:REG:VALUE` and `--call ADDR` (after `--load`, call a part routine at once with the arena reset); its snapshots go to `runs/snaps` |

The runs used (from the part 3 snapshot, calling the part directly and forcing the sync value; the remaining output is `.frames`, `.ticks` and the grab files in `runs/`):

```
R=models/2d/runs/p4
python3 models/2d/run_contrast.py --load --snap snaps/f6634.snap --call 184a0 --setreg 18798:edx:4 --out $R --frames 9900 \
  --grab 188d6:44e38:0:fa00:$R.bufa:8 --grab 188d6:0:3028c:140:$R.bobs \
  --grab 18778:62a94:0:2400:$R.field --grab 18778:6290c:0:1f400:$R.list7 --grab 18778:62a7c:0:200:$R.cnt7 --grab 18778:62a9c:0:200:$R.start7 \
  --grab 189c9:44e38:0:fa00:$R.bufb:16 --grab 189c9:0:62a98:4:$R.kb --grab 18ad7:44e38:0:fa00:$R.bufc:16 --grab 18ad7:0:62a98:4:$R.kc \
  --grab 18aaf:6290c:0:1f400:$R.list3 --grab 18aaf:62a7c:0:200:$R.cnt3 --grab 18aaf:62a9c:0:200:$R.start3
python3 models/2d/verify4.py $R
python3 models/2d/part4.py verify --frames $R.frames          # or --frames full.frames: the reference capture

R=models/2d/runs/p6
python3 models/2d/run_contrast.py --load --snap snaps/f6634.snap --call 18ba0 --setreg 18eca:ebx:6 --out $R --frames 11500 \
  --grab 19003:696f4:6000:25800:$R.buf1:8 --grab 1925e:696f4:6000:25800:$R.buf2:8 --grab 19405:696f4:6000:25800:$R.buf3:8 \
  --grab 18fe1:0:303cc:8:$R.ang1 --grab 1923c:0:303cc:8:$R.ang2 --grab 193fb:0:303cc:8:$R.ang3 \
  --grab 18fe1:0:696b0:70:$R.var1 --grab 1923c:0:696b0:70:$R.var2 --grab 193fb:0:696b0:70:$R.var3
python3 models/2d/verify6.py $R
python3 models/2d/verify6.py $R records
python3 models/2d/verify6.py full.frames capture 5              # the reference capture, without grabs

R=models/2d/runs/p6b                                               # the morph frames and projected lists of phase 1
python3 models/2d/run_contrast.py --load --snap snaps/f6634.snap --call 18ba0 --setreg 18eca:ebx:6 --out $R --frames 7020 --no-frames \
  --grab 18eaf:696fc:0:64000:$R.morph --grab 18fe6:696dc:0:1860:$R.proj --grab 18fe1:0:303cc:8:$R.ang --grab 18fe1:0:696b0:70:$R.var
```

(The p6b comparison was run inline: the morph buffer against `part6.Part6().debut`, each projected list against `part6.project(state(1, c))`.)
