# Hyperventilation: music (scope "music": MIDAS Sound System 0.7 beta 1, Hypermmx.xm, the GUS device)

Addresses are linear addresses of the running program (`unpacked/hyper_img.bin` from 0x400000). "Interrupt i" = the i-th timer interrupt (the stamp of `full.gus`, the `irqs` column of `full.ticks`); "record k" = record k of `full.frames` / `full.ticks`, written at program time (k + 1) * FRAME; "refresh" = one screen refresh, FRAME = 1,193,182 / 59.94048 = 19,906.1148 PIT clocks; the retrace of refresh k starts at k * FRAME + 490 * LINE (LINE = FRAME / 525) in `run_hyper.py`'s timing. PIT clock 1,193,182 Hz. "PIT time" = program time in PIT clocks; PARTS.md's t = (PIT time - 432 * FRAME) / 1,193,182 s.

This file is written against Contrast's MIDAS 0.50a, decompiled in `contrast/re/notes-music.md` ("Contrast" below) and ported in `contrast/remake/src/xmplay.*`, `gusdev.*`, `gf1.*`, `music.*`. HYPER.exe has MIDAS 0.7 beta 1: a later version with a rewritten timer, a new GMP channel layout and command set, and the "Gravis Ultrasound Sound Device v4.10". Sections 2 to 6 list every difference; section 9 is the list of changes to Contrast's C++ port.

Everything below was checked, not only read (scripts in `models/music/`, see its README):

- `player.py` loads Hypermmx.xm through a routine-by-routine port of MIDAS 0.7 (`midas07.py`: loader, GMP, GUS device), runs it from a port of the 0.7 timer and reproduces **every GUS register write of `full.gus`**: all 124,540 writes of the complete capture, from MIDASinit to MIDASclose at the end of the demo (interrupt 21,268): same values, same order, same interrupt stamps; the GUS memory at the end equals `full.dram` (1 MB, byte for byte);
- the **order / row columns of `full.ticks`**: all 11,149 records with the music playing (records 431 .. 11,581) equal the model's position at the record's time, and the interrupt count of all 11,151 records from 431 on equals the model's (the timer model is exact to the interrupt);
- `snapcheck.py`: the module the loader builds equals snapshot f432's (header, orders, all 52 converted patterns byte for byte, the 31 instruments with their envelopes, auto-vibrato bytes and sample records); in all 20 snapshots taken while the music plays (f432 .. f10748; f11582 comes after MIDASstopModule) the timer's counts, the PIT count and the time of the next interrupt, the GMP's play handle, the 36 fields and the info memory of each of the 6 channels, the GUS device's 18 fields of each voice record, the 31 sample records and the whole GUS memory (1 MB) equal the model's state after the same interrupt;
- `gmptest.py`: Hypermmx.xm uses 13 of the 33 commands (1..0x21), no volume column effect, no envelope sustain or loop, no fadeout and no auto-vibrato, so the original gmpPlay (0x41f28c) was run in unicorn on snapshot f432's memory with random patterns (every command with random info, the volume column 0x00..0xff, notes, key offs, instruments) and random instruments (volume and panning envelopes with sustain and loops, fadeout, auto-vibrato of the four types, sample volume, panning, finetune and relative note), with Amiga and linear frequencies, and compared tick by tick with the port: 200 patterns x 400 ticks, every device call (PlaySound, SetSample, SetRate, SetVolume, SetPanning, SetPosition, SetUpdRate), the timer callback and the sync callback with their arguments, and every channel and handle field equal.

There is no audio capture to compare a render with.

---------------------------------------------------------------------------------------------------------------

## 0. Summary

- **Music system**: MIDAS Sound System 0.7 beta 1 (1997, Housemarque): `midasdll.c`'s API (0x40a400..0x40b180), the timer `dostimer.c` (0x41d8ff..0x41e4e0), the Generic Module Player (`gmplayer.c` 0x41ec00..0x420940, commands `gmpcmds.c` 0x433cd0..0x4348b3), the XM loader (`loadxm.c`: xmLoadModule 0x421520, pattern conversion 0x421190) and the "Gravis Ultrasound Sound Device v4.10" (structure 0x45bce8, code 0x42f940..0x431564, its DRAM heap 0x431049..). The software-mixing GUS device (`gusmix.c`, 0x431564..0x432a00), the MOD / S3M loaders and the other sound devices are linked in but not used: midasDetectSD finds the GUS (from `ULTRASND`) first.
- **The song**: `Hypermmx.xm`, read from disk (`hyper/original/Hypermmx.xm`, 1,009,022 bytes): FastTracker 2.00 format 0x104, 6 channels, 52 orders, 52 patterns of 64 rows, 31 instruments with one 8-bit sample each, Amiga periods, speed 3, tempo 136 (section 1). The F00 at order 50 row 63 would restart the song at order 0 (order 51 is never played; one pass lasts 11,157.06 refreshes, 186.14 s), but the demo ends at order 50 row 60: the capture has 10,113 player ticks, interrupts 7 .. 21,267.
- **Same as Contrast**: the tables (Amiga and linear periods, vibrato sine, GUS output rates and volume table: the same bytes, at new addresses), the module / instrument / sample / envelope structures of the loader, the period and frequency routines (notePeriod, periodToRate), the GUS device's per-channel calls, OpenChannels, ClearChannels and the DRAM upload through port 3X7, the register sequences of the volume ramps.
- **Different**: (1) the **timer** is 0.7's: the screen interrupt comes 96.5 % of a refresh after the retrace (S = 19,209, R = 697 of 19,906 clocks, from the refresh rate in mHz, not from a measured count), waits for the end of the retrace and then for its start, and counts below 10 are raised to 10 (section 6); (2) the GMP's **play handle** is 0x58 bytes and its **channel 0x74 bytes**, with a **per-command info memory** instead of Contrast's one shared byte; (3) **34 commands** (0x00..0x21) with a new numbering, the raw XM info kept by the loader and decoded by the handlers; Pxy, Rxy, X1y / X2y and E6x (pattern loop), which Contrast drops or ignores, work, and the instruments' auto-vibrato is applied (Contrast has none); E2y has a bug (a tiny porta up); (4) **envelopes interpolated from a position** (as Vivid's 0.5), fadeout for every instrument at twice the XM value; (5) XM **setPanning only stores** the panning, update() passes it on every tick; (6) the GUS device takes **mono / stereo from the mode** (HYPER.exe: stereo) and its **Play writes the frequency once** and stops a voice in the start loop (`r00 3` twice there) instead of after the ramp-down; (7) MIDASinit calls the device's **Detect twice**.
- **The demo's cues are the module's Wxx (sync) commands**: the W row handler stores the value in the handle and calls the demo's callback 0x400d2c(value, position, row) at once (section 7). `MIDASgetPlayStatus` (0x40afac) gives the position, pattern, row and the last sync value; the script runs by order:row.
- **GUS**: 6 channels on voices 0..5, 14 active voices (GF1 output 44,100 Hz). Stereo: sample panning 128 gives GF1 pan 7, 160 gives 9; the panning envelopes of instruments 16 and 27..31 move it between 5 and 9 (`r0c` writes in the capture: 73 x 5, 578 x 6, 1,162 x 7, 584 x 8, 76 x 9).
- **Time**: the player interrupt comes every P = 0x71ca5f0 / (40 * BPM) clocks of a timer that counts 19,906 clocks per refresh and restarts from each retrace: tempo 136 → 21,933 clocks (54.40 Hz), tempo 139 → 21,459. tmrSyncScr waits for the retrace of refresh 431 after 5 interrupts of MIDAS's 50 Hz timer; MIDASplayModule runs before the next interrupt; the first player tick is interrupt 7 (refresh 433.132, PARTS.md t = 0.01889 s); order 0 row 0 is read at interrupt 11 (refresh 435.336); the first notes are written at interrupt 19 (row 1 read at interrupt 17). Section 6 has the exact time of every tick.

---------------------------------------------------------------------------------------------------------------

## 1. What runs when, and the song

| when | what |
|---|---|
| main (notes-core.md 13) | `delay(2000)`; `MIDASgetDisplayRefreshRate()` (0x40a408 → 0x41dff0, measured with the PIT) → [0x45dbcc] = 59,940 (mHz) in the capture (0 would become 59,500) |
| | `MIDASinit` (0x40a4e4): midasDetectSD (0x40a458: the GUS's Detect, stamp 0 `g r4c 0, g r4c 1`), then MIDASinit calls the device's Detect itself (0x40a560; `g r4c 0, g r4c 1`), tmrInit 0x41debc, SD Init(44100, mode 0) 0x42fa33 (stamp 0: `g r4c 0, g r4c 1, p220 3, v0 r0e df`, 32 x `r00 3, r09 500, r0c 8, r0d 3, r06 3f` for voices 0, 31 .. 1, `g r4c 3, p220 0`), tmrPlaySD 0x41e154 (the timer calls the device at 50 Hz: interrupts 1..5, records 426..430; the device is not open, so nothing is written), gmpInit 0x41ec00 |
| | `MIDASloadModule("hypermmx.xm")` (0x40a94c → xmLoadModule 0x421520) → [0x45db8c]: patterns converted, the 31 samples uploaded (no logged writes) |
| | `MIDASsetTimerCallbacks(59940, 1, preVR 0x400e80, immVR 0, inVR 0x400e94)` (0x40a7fc → tmrSyncScr 0x41e2e4): waits for the retrace of refresh 431 (PIT time 8,598,114.5), PIT = S = 19,209 (NOTES.md's "Clock" paragraph calls 0x400e94 preVR and 0x400e80 immVR; the arguments of the call at 0x400421 and tmrSyncScr's stores (preVR [0x56a7a0], immVR [0x56a78c], inVR [0x56a784]) give preVR 0x400e80, inVR 0x400e94, as notes-core.md 13 has them) |
| | `MIDASplayModule(module, 0)` (0x40aa44), before the timer's next interrupt (stamp 5): OpenChannels(6) (`v1 r0e cd`, v0 .. v5 `r0c 8`, `p220 0`), gmpPlaySong 0x41ec90 (tempo 136: SD SetUpdRate(5440)), tmrPlayMusic 0x41e288 (gmpPlay 0x41f28c becomes the timer's player), gmpSetUpdRateFunct(tmrSetUpdRate) 0x41ec5c (P = 21,933 at once); `MIDASsetMusicSyncCallback(0x400d2c)` (0x40b108: handle +0x50) |
| interrupt 6 | the first screen interrupt (retrace(431) + 19,209 = 8,617,323.5, refresh 432.898) |
| interrupt 7 | the first player interrupt, first GMP tick (8,621,977.6, refresh 433.132); ticks 1, 2 run tick commands only (gmpPlaySong sets tick 0; the row is read when the tick reaches the speed) |
| interrupt 11 | order 0 row 0 read (refresh 435.336): F03, F88 (tempo 136), W1C (sync 28), E01 (nothing) |
| interrupt 17 | row 1: notes on channels 0..3 with C00; their writes at interrupt 19 (start with volume 0) |
| end | the script entry at order 50 row 60 ends the demo (PARTS.md): the last tick is interrupt 21,267 (order 50 row 60 tick 2, refresh 11,581.378; the last music writes are at stamp 21,080); after the screen interrupt 21,268 main runs MIDASremoveTimerCallbacks 0x40a838 (tmrStopScrSync 0x41e470), MIDASstopModule 0x40abe8 (gmpSetUpdRateFunct(0), tmrStopMusic 0x41e2d0, gmpStopSong 0x41f098, SD CloseChannels: v0 .. v5 `r00 3, r00 3, r0c 8`), MIDASfreeModule 0x40acf8 (gmpFreeModule 0x41f0d0: RemoveSample writes nothing), MIDASclose 0x40a688 (SD Close: `g r4c 0, g r4c 1, v5 r19 0, p220 0`), all stamped 21,268; the capture ends at record 11,588 |

The song (`models/music/xm.py ../../../original/Hypermmx.xm`): 'hyperventilation', orders `45 26 21 22 21 11 31 30 23 24 37 20 25 24 37 20 27 14 38 29 15 16 43 39 17 42 40 28 41 3 1 33 32 18 19 2 4 7 8 5 6 9 10 12 13 47 48 49 50 51 44 46`, restart 0. Effects in the played patterns: 1 (porta up, 3), 2 (porta down, 60), 3 (tone porta, 92), 9 (sample offset, 168), A (volume slide, 441), C (set volume, 672), D (pattern break, 1: order 0 row 31, so order 0 has 32 rows), E (117: E0 2, E9 retrig 5, EB fine volume down 105, ED note delay 5), F (22), W (sync, 773; 784 in all patterns); volume column: set volume only (1x 9, 2x 2, 3x 1). No key-off notes, no Bxx, Gxx, Hxy, Kxx, Pxy, Rxy, X. Instruments: one sample each, all 8-bit, finetune -32 (instruments 1, 2, 19, 26) or 0, relative note 0, sample panning 128 (160 for 17, 18), forward loops on 2, 3, 10, 15, 16, 17, 27..31; every instrument has a volume envelope (2 points, (0, 64), (1, 64): constant, no sustain, no loop); instruments 16 and 27..31 have a panning envelope (4 points (0, 32), (21, 40), (52, 23), (86, 32), no sustain, no loop); fadeout 0, no auto-vibrato. Samples total 972,640 bytes of GUS memory with the padding (handle 1 at 0 .. handle 31 at 0xe35e0).

Speed / tempo changes in song order (`runs/song_events.txt`: every speed, tempo and sync change with the interrupt, PIT time and refresh of the tick that reads its row; `runs/order_starts.txt`: the tick that reads row 0 of every order):

```
order  0 row  0  speed 3, tempo 136, sync 28        interrupt    11  refresh   435.336
order  0 row 31  D00 (to order 1)
order 33 row  0  speed 6                            interrupt 13131  refresh  7315.341
order 33 row 27 / 28 / 32  speed 7 / 8 / 6          refresh 7493.952 / 7501.665 / 7536.952
order 33 row 60  speed 9, tempo 139                 interrupt 13907  refresh  7722.174
order 34 row  0  speed 6, tempo 136                 interrupt 13982  refresh  7761.012
order 34 row 27 / 32 / 61  speed 8 / 6 / 9          refresh 7939.600 / 7983.702 / 8175.563
order 35 row  0  speed 3                            interrupt 14829  refresh  8205.341
order 50 row 63  F00: back to order 0               (order 51 never plays)
order  0 again                                      interrupt 21288  refresh 11592.396
```

---------------------------------------------------------------------------------------------------------------

## 2. Routine map and data

### 2.1 Contrast (0.50a) → Hyper (0.7b1)

| routine | Contrast | Hyper | |
|---|---|---|---|
| API: init / close / play module / stop module / sync callback / status / set position | midas.c 0x19e18 / 0x19f80 / 0x1a1c8 / 0x1a2d8 / - / - / - | midasdll.c `MIDASinit` 0x40a4e4, `MIDASclose` 0x40a688, `MIDASplayModule` 0x40aa44, `MIDASstopModule` 0x40abe8, `MIDASsetMusicSyncCallback` 0x40b108, `MIDASgetPlayStatus` 0x40afac, `MIDASsetPosition` 0x40b01c | 0.7's DLL interface; Contrast's demo calls the GMP itself |
| refresh rate / timer callbacks | tmrGetScrSync 0x1d0f6 | `MIDASgetDisplayRefreshRate` 0x40a408 → 0x41dff0; `MIDASsetTimerCallbacks` 0x40a7fc, `MIDASremoveTimerCallbacks` 0x40a838 | 6 |
| timer: setNext / handler / tmrInit / tmrPlaySD / tmrStopPlay / tmrPlayMusic / tmrStopMusic / tmrSyncScr / tmrStopScrSync / tmrSetUpdRate | 0x1cd8d / 0x1ce42 / 0x1d185 / 0x1d22a / - / tmrAddPlayer 0x1d31b / - / 0x1d363 / 0x1d41f / 0x1d461 | 0x41d92c / 0x41db58 (playSD 0x41da90) / 0x41debc / 0x41e154 / 0x41e258 / 0x41e288 / 0x41e2d0 / 0x41e2e4 / 0x41e470 / 0x41e4bc | rewritten (6) |
| gmpInit / gmpClose / gmpSetUpdRateFunct | 0x1d7a0 / 0x1d7d4 / 0x1d7fc | 0x41ec00 / 0x41ec34 / 0x41ec5c | equal |
| gmpPlaySong / gmpStopSong / gmpFreeModule | 0x1d830 / 0x1dbb4 / 0x1dbe8 | 0x41ec90 / 0x41f098 / 0x41f0d0 | layouts (4.1, 4.2) |
| gmpPlay / gmpGetInformation / gmpSetPosition | 0x1ddb4 / 0x1de08 / - | 0x41f28c / 0x41f2f0 / 0x4208a8 | handle offsets |
| update | 0x1de38 | 0x41f334 | 4.3 |
| playRow / tickCommands | 0x1e220 / 0x1e9dc | 0x41fa6c / 0x4201d4 | 4.4, 4.5 |
| setTempo / notePeriod / playNote / periodToRate / setPeriod / changePeriod / setVolume / setPanning / newNote | 0x1eab4 / 0x1eafc / 0x1ed20 / 0x1ed58 / 0x1ede0 / 0x1ee44 / 0x1ee9c / 0x1eeec / 0x1ef8c | 0x4202e8 / 0x420334 / 0x420558 / 0x42059c / 0x420624 / 0x42065c / 0x42068c / 0x4206dc / 0x420758 (vol2 only: 0x4206b4) | setPanning 4.3; the rest equal apart from offsets |
| command tables (row, tick) | XM 0x39cd0 / 0x39d44 (29) | MOD 0x45c730 / 0x45c7b8, XM 0x45c840 / 0x45c8c8, S3M 0x45c950 / 0x45c9d8 (34 each) | 4.6 |
| xmLoadModule / pattern conversion | 0x1badc / 0x1b668 | 0x421520 / 0x421190 (cleanup 0x421450) | 3 |
| GUS: delay / Detect / Init / reset / Close / OpenChannels / CloseChannels / ClearChannels / Mute | 0x1f8c0 / 0x1f8d5 / 0x1f987 / 0x1fb60 / 0x1fb87 / 0x1fbed / 0x1fcf8 / 0x1fd14 / - | 0x42f940 / 0x42f955 / 0x42fa33 / 0x42fc8f / 0x42fcb6 / 0x42fd32 / 0x42fe83 / 0x42fea1 / 0x42ff78 | 5.1 |
| GUS: PlaySound / ReleaseSound / StopSound / SetRate / SetVolume / SetSample / SetPosition / SetPanning / MuteChannel | 0x1ff36 / 0x20054 / 0x2007b / 0x200c9 / 0x20192 / 0x2021b / 0x203a0 / 0x20591 / - | 0x4300ef / 0x4301a0 / 0x4301c9 / 0x4301f6 / 0x430298 / 0x430303 / 0x43041b / 0x4305ce / 0x430677 | 5.2 |
| GUS: AddSample / RemoveSample / SetUpdRate / StartPlay / Play / heap | 0x2072b / 0x20aca / 0x20b55 / 0x20b65 / 0x20b68 / 0x21285 | 0x4306b9 / 0x4308fa / 0x430973 / 0x430983 / 0x430986 / 0x431049 (allocate 0x4310bb) | 5.3, 5.4 |

The GUS device structure (0x45bce8; NOTES.md's 0x45bd18 is its first function pointer) has the same layout as Contrast's: +0 tempo-polled 1, +8 port 0x220, then the calls from +0x30: Detect 0x30, Init 0x34, Close 0x38, GetMixRate 0x3c, GetMode 0x40, OpenChannels 0x44, CloseChannels 0x48, ClearChannels 0x4c, Mute 0x50, Pause 0x54, SetMasterVolume 0x58, GetMasterVolume 0x5c, SetAmplification 0x60, GetAmplification 0x64, PlaySound 0x68, ReleaseSound 0x6c, StopSound 0x70, SetRate 0x74, GetRate 0x78, SetVolume 0x7c, GetVolume 0x80, SetSample 0x84, GetSample 0x88, SetPosition 0x8c, GetPosition 0x90, GetDirection 0x94, SetPanning 0x98, GetPanning 0x9c, MuteChannel 0xa0, AddSample 0xa4, RemoveSample 0xa8, SetUpdRate 0xac, StartPlay 0xb0, Play 0xb4.

### 2.2 Data

| | Contrast | Hyper |
|---|---|---|
| Amiga periods (96 dwords; notePeriod reads up to 9 dwords before) | 0x37bbc | 0x459850 |
| linear frequencies (768 dwords) | 0x37d6c | 0x459a00 |
| MOD periods | | 0x459530 |
| vibrato sine (32 bytes) | 0x39ba8 | 0x45c6f0 |
| auto-vibrato sine (256 signed bytes) | - | 0x45a600 |
| Rxy volume factor / change (16 signed bytes each) | - | 0x45c710 / 0x45c720 (read as dwords at 0x45c70d / 0x45c71d, sar 24) |
| command info memory flags (34 bytes: 1 = info 0 takes the command's last info) | - | 0x45a700 |
| XM effect → command (36 bytes) / Exy → command (16 bytes) | 0x377c0 / 0x377e4 | 0x45a72c / 0x45a750 (contents: 3.1) |
| GUS output rates (19 words) / volume table (65 words) | 0x39486 / 0x394ac | 0x45be56 / 0x45be7c |
| InterWave panning (words; InterWave cards only) | - | 0x45bf7e |
| GUS globals: channels, voice port, register port, output rate, update rate, next handle, mute, paused, master volume, every-volume, max handle, DRAM size, free, largest free, heap list (2), mono, scratch, uploading, open, amplification | 0x38984 .. 0x389d0 | 0x45b390, 0x45b394, 0x45b398, 0x45b39c, 0x45b3a0, 0x45b3a4, 0x45b3a8, 0x45b3ac, 0x45b3b0, 0x45b3b4, 0x45b3b8, 0x45b3bc, 0x45b3c0, 0x45b3c4, 0x45b3c8 / 0x45b3cc, 0x45b3d0, 0x45b3d4, 0x45b3d8, 0x45b3dc, 0x45b3e0; card type (1 GUS, 2 InterWave) 0x45bcfc, base port 0x45bcf0 |
| GUS voice records / sample records | 0x389d8 (0x4c bytes) / [0x39358] (0x30 bytes) | 0x45b3e4 (0x48 bytes, 32) / [0x45bce4] (0x2c bytes, 256) |
| timer: scrCount, mode, SD, S, syncScr, R, system count, playSD, inVR, inPlayer, immVR, inScr, P, scrSync, four-per-frame, preVR, playCount, BIOS vector, players, callMP, noSync | 0x377fa .. 0x3787e | 0x56a760, 0x56a764, 0x56a768, 0x56a76c, 0x56a770, 0x56a778, 0x56a77c, 0x56a780, 0x56a784, 0x56a788, 0x56a78c, 0x56a790, 0x56a794, 0x56a798, 0x56a79c, 0x56a7a0, 0x56a7a4, 0x56a7aa, 0x56a720.., 0x56a7b0, 0x459484 |
| GMP: 16 handle slots, current channel, module, type, handle, SD, update-rate callback, tempo, in gmpPlaySong | 0x6988c, 0x698d0 .. 0x698e4 | 0x56a8cc, 0x56a90c, 0x56a910, 0x56a914, 0x56a918, 0x56a91c, 0x56a920, 0x56a924, 0x45952c |
| API: play handle / module / status | | [0x56a834] / [0x45db8c] (main's) / [0x4982b4] (gmpGetInformation's info pointer) |

The period, frequency, vibrato, rate and volume tables were compared with CONTRAST.EXE's byte for byte (including the 4 dwords before the Amiga table): equal. The remake reads them from HYPER.exe at these addresses.

---------------------------------------------------------------------------------------------------------------

## 3. The loader

### 3.1 Pattern conversion (0x421190)

Arguments: the XM pattern header and data, the output; [0x56a9c0] channels, [0x56a9b8] highest instrument, [0x56a998] the 256 "used" flags. Rows above 256 or 0: error 0xf. A packed size of 0 gives `rows` zero bytes (every row empty). Per row, per channel:

```
read the cell (bit 7 of the first byte: a mask follows; else all five bytes)
flag = 0; note = 0xff; inst = 0xff; vol = 0; cmd = 0; info = 0
if (has note) {                                    // note byte n
    if (n > 0x60) note = 0xfe;                     // 97 (key off) and above
    else { n -= 1; note = (n / 12) << 4 | n % 12; }   // C division: note 0 gives 0xff (no note)
    flag |= 0x20;
}
if (has instrument) { inst = byte - 1;              // kept with a key off (Contrast too)
    if (inst != 0xff) { maxInst = max(maxInst, inst); used[inst] = 1; flag |= 0x20; } }
if (has volume && byte != 0) { vol = (0x10 <= byte <= 0x50) ? byte - 0x10 : byte; flag |= 0x40; }
if (fx || fp) {
    cmd = table_45a72c[fx];  info = fp;            // the raw parameter (Contrast converted 5, 6, A, H, E1/E2, EA/EB)
    switch (fx) {
    case 0xe: cmd = table_45a750[fp >> 4]; info = fp & 0xf; break;
    case 0xf: cmd = fp >= 0x20 ? 0x10 : 0xf; break;
    case 0x14: note = 0xfe; flag |= 0x20; cmd = 0; break;      // Kxx: key off now, the tick ignored
    case 0x21: cmd = (fp & 0xf0) == 0x10 ? 0x1f : (fp & 0xf0) == 0x20 ? 0x20 : 0; info = fp & 0xf; break;
    }
    if (cmd) flag |= 0x80;
}
if (flag) out: flag | channel, [note, inst] (0x20), [vol] (0x40), [cmd, info] (0x80)
end of row: 0
```

Table 0x45a72c (XM effect → GMP command): 0 → 1 (arpeggio), 1 → 2, 2 → 3, 3 → 4, 4 → 5, 5 → 6, 6 → 7, 7 → 8 (tremolo: no handler), 8 → 9, 9 → 0xa, A → 0xb, B → 0xc, C → 0xd, D → 0xe, E → 0, F → 0xf, G (0x10) → 0x1b, H (0x11) → 0x1c, K (0x14) by code, L → 0, P (0x19) → 0x21, R (0x1b) → 0x1d, T → 0, W (0x20) → 0x1e, X (0x21) by code. Table 0x45a750 (Exy): E1 → 0x11, E2 → 0x12, E6 → 0x13, E8 → 0x14, E9 → 0x15, EA → 0x16, EB → 0x17, EC → 0x18, ED → 0x19, EE → 0x1a; E0, E3, E4, E5, E7, EF → 0 (dropped). An effect 0 with parameter 0 is no command; 000 is dropped, but an arpeggio 0xy is command 1.

### 3.2 xmLoadModule (0x421520)

The structures are Contrast's (module 0x4c bytes, instrument 0x3c + n * 0x54, sample 0x54 (at +0x20 the device handle, +0x28 length, +0x2c type, +0x2d loop, +0x2e loop type, +0x30 loop start, +0x34 loop end, +0x40 volume, +0x44 panning, +0x48 relative note, +0x4c finetune, +0x50 file offset), envelope 0x34 bytes: n, sustain, loop start, loop end, 12 points (x, y words) as in the file). Header size below 0x104: error 0xf. Module: +0x20 type 3, +0x24 length, +0x28 restart, +0x30 patterns (raised to the highest order + 1 if the orders use more; a missing pattern gets 64 empty rows), +0x34 channels, +0x35 global volume 0x40, +0x36 speed, +0x37 tempo, +0x38 panning table (0x80 per channel), +0x3c orders (words), +0x40 instruments, +0x44 patterns (each: +0 size including this 8-byte header, +4 rows, +8 the converted data), +0x48 flags (bit 3: linear frequencies, from the XM flags bit 0). Instruments: max(the header's count, highest used + 1); an instrument no pattern uses gets no sample records. For a used instrument: n = max(keymap) + 1 records (at least 1); the keymap (96 bytes) is kept only if n > 1 (else every note plays sample 0); volume envelope if type bit 0: sustain = type bit 1 ? the sustain point : 0xff, **loop = type bit 2 and loop start != loop end ? (start, end) : (0xff, 0xff)** (Contrast keeps a loop of one point); the same for the panning envelope; +0x30 fadeout, +0x34 auto-vibrato type, +0x35 sweep, +0x36 depth, +0x37 rate (Contrast ignores them); +0x38 used. Samples: loop type 1 → loop 1, type 1; 2 → loop 1, type 2 (bidirectional); a loop whose end equals its start → no loop. Sample data is delta-decoded; with the GUS device **16-bit samples stay 16-bit** (type 2, signed words; Contrast converts them to 8 bits), 8-bit samples become unsigned (+0x80); a length of 0 gives type 0. Every sample is added to the device (AddSample) in instrument / sample order after the whole file is read. Hypermmx.xm has only 8-bit samples.

---------------------------------------------------------------------------------------------------------------

## 4. The GMP

### 4.1 Play handle (0x58 bytes) and channel (0x74 bytes)

```
handle: +0x00 slot  +0x04 module  +0x08 pattern data pointer (0: find row +0x14 in pattern +0x10)  +0x0c position
        +0x10 pattern  +0x14 row  +0x18 loop end (length - 1)  +0x1c restart  +0x20 tempo  +0x24 speed  +0x28 tick
        +0x2c pattern delay  +0x30 channels  +0x34 max period 0xd600  +0x38 min period 0x39  +0x3c period shift 2
        +0x40 max volume 0x40  +0x44 / +0x45 S3M pattern loop row / count  +0x46 global volume (byte)
        +0x48 channels (Contrast +0x44)  +0x4c info (Contrast +0x48)  +0x50 sync callback (Contrast +0x4c)
        +0x54 sync value, -1 at the start (Contrast +0x50)
info (0x1c bytes): +0 position, +4 pattern, +8 row (written by playRow when it starts a row), +0xc tempo ([0x56a924]),
        +0x10 speed, +0x14 sync value, +0x18 channels; +0xc..+0x14 are filled by gmpGetInformation
channel: +0x00 period  +0x04 instrument (-1)  +0x08 new instrument (-1)  +0x0c tone porta target
        +0x10 sample offset  +0x14 sample (0xff)  +0x15 SD channel  +0x16 volume column (kept after its row)
        +0x17 note (0xff)  +0x18 (S3M)  +0x1c .. +0x3d info memory, one byte per command  +0x40 volume  +0x41 command
        +0x42 info (raw)  +0x43 tone porta speed  +0x44 volume used (vol2)  +0x45 volume envelope held
        +0x46 panning envelope held  +0x48 panning (dword, 0..255)  +0x4c volume envelope position
        +0x50 panning envelope position  +0x54 fadeout volume (0x10000)  +0x58 key off  +0x59 retrig count
        +0x5a final volume  +0x5b last note  +0x5c vibrato speed  +0x5d vibrato depth  +0x5e vibrato position
        +0x5f sample offset memory  +0x60 real period (the one sent)  +0x64 final period (with auto-vibrato)
        +0x68 auto-vibrato depth << 8  +0x6c auto-vibrato position  +0x6d / +0x6e pattern loop row / count
        +0x6f volume slide memory  +0x70 flags: 1 note, 2 volume, 4 instrument, 8 command, 0x10 delayed note
```

### 4.2 gmpPlaySong (0x41ec90)

Allocates the handle and the channels (fresh heap: every field not set below is 0, as the snapshots show), puts the handle in the first free slot (+0 slot index), and sets: pattern data 0, tempo, speed, tick 0, row 0, pattern delay 0, sync -1, global volume from the module, channels; setTempo(tempo) (SD SetUpdRate(tempo * 40); the update-rate callback is not set yet); position 0, loop end, restart, pattern = orders[0]; XM: max period 0xd600, min 0x39, shift 2, max volume 0x40. The GMP type [0x56a914] is set **before** the channel loop, so each channel's setPanning(module panning 0x80) takes the XM branch (stores 0x80; Contrast's type was still 0 there: MOD branch, SD panning 0x40, channel 0x40). Per channel: period, real and final period, target, porta speed, offset, offset memory 0; instrument and new instrument -1; sample, note, last note 0xff; volume and vol2 0x40; key off, vibrato fields, auto-vibrato fields, pattern loop fields, volume slide memory, command, info 0; the info memory cleared; the SD channel from the table.

### 4.3 update (0x41f334) and setPanning (0x4206dc)

Per channel, every tick (XM branch):

```
vol = ch.vol2;
if (ch.inst != -1) {
    vol = vol * ch.fade >> 16;                          // Contrast: only with a volume envelope
    if (ch.keyoff) ch.fade = max(0, ch.fade - 2 * ins.fadeout);   // Contrast: - fadeout
    if (ins.volEnv) {
        value = envValue(volEnv, ch.vpos, last_if_beyond = n - 1);
        vol = clamp(value * vol >> 14, 0, 0x40);
        envStep(volEnv, &ch.vpos, &ch.vdone, ch.keyoff);
    }
}
vol = clamp(vol * globalVolume >> 6, 0, 0x40);  ch.final = vol;  SD.SetVolume(ch.sdch, vol);
pan = ch.pan;
if (ch.inst != -1 && ins.panEnv) {
    value = envValue(panEnv, ch.ppos, last_if_beyond = n);    // quirk: point n (not a point) past the end
    d = (value >> 8) - 0x20;
    pan += (pan >= 0x80 ? 0x80 - (pan - 0x80) : pan) * d / 32;    // C division
    pan = clamp(pan, 0, 0xff);                         // Contrast: below 0 -> 0xff
    envStep(panEnv, &ch.ppos, &ch.pdone, ch.keyoff);
}
SD.SetPanning(ch.sdch, clamp((pan - 0x80) / 2, -0x40, 0x40));    // every tick, every channel
if (ch.inst == -1) continue;
if (ins.vibDepth == 0) ch.finalPeriod = ch.realPeriod;        // auto-vibrato (Contrast: none)
else {
    if (ins.vibSweep == 0) ch.avDepth = ins.vibDepth << 8;
    else if (!ch.keyoff) { ch.avDepth += (ins.vibDepth << 8) / ins.vibSweep;
                           if ((ch.avDepth >> 8) > ins.vibDepth) ch.avDepth = ins.vibDepth << 8; }
    ch.avPos = (ch.avPos + ins.vibRate) & 0xff;
    v = type 0: (int8)sine_45a600[avPos]; 1: avPos & 0x80 ? 0x40 : -0x40;
        2: ((0x40 + (avPos >> 1)) & 0x7f) - 0x40; 3: ((0x40 - (avPos >> 1)) & 0x7f) - 0x40   (jump table 0x41f324)
    ch.finalPeriod = clamp(ch.realPeriod + (v * ch.avDepth >> 14), minPeriod, maxPeriod);   // signed compares
}
if (ch.finalPeriod) SD.SetRate(ch.sdch, periodToRate(ch.finalPeriod));

envValue(env, pos, beyond):                            // as Vivid's 0.5 (Contrast steps segment by segment)
    pt = the first point k < n with x[k] >= pos, else beyond;
    if (x[pt] == pos) return y[pt] << 8;
    return (y[pt-1] << 8) + ((y[pt] - y[pt-1]) << 8) / (x[pt] - x[pt-1]) * (pos - x[pt-1]);   // C division
envStep(env, &pos, &done, keyoff):
    if (x[sus] == pos && !keyoff && sus != -1) done = 1;      // sus, ls, le: signed bytes; x[-1] reads the header
    if (done) return;
    if (x[n-1] > pos) pos++;
    if (x[le] <= pos && le != -1) pos = x[ls];
    if (x[sus] == pos && !keyoff && sus != -1) done = 1;
```

x and y are the words of the points, read signed. The non-XM branch is `vol = vol2 * gv >> 6; SetVolume; SetRate(periodToRate(realPeriod))` (not used).

setPanning(p): XM: `ch.pan = clamp(p, 0, 255)` only (Contrast: SD.SetPanning((p + 1) / 2 - 64) at once); MOD / S3M: `p == 0xa4 ? 0x80 : clamp(p - 0x40, -0x40, 0x40)`, SD.SetPanning, store.

In Hypermmx.xm the volume envelopes are constant 64 and the panning envelopes run from position 0 to 86 (point 3) and stay there; fadeout is 0, so key offs (none in the song) would only stop the envelopes.

### 4.4 playRow (0x41fa6c)

```
info.pos = pos; info.pattern = pattern; info.row = row;
if (patternDelay) { for each channel with flags & 8: rowTable[cmd](raw info);  tickCommands();  patternDelay--; return; }
if (!patternData) patternData = pattern's data after `row` rows;
for each channel: flags &= ~0xf;                     // 0x10 (delayed note) stays
parse the row: channel = flag & 0x1f (channels >= the module's skipped);
    0x20: if (note != 0xff) { ch.note = note; flags |= 1; }  if (inst != 0xff) { ch.newInst = inst; flags |= 4; }
    0x40: ch.volcol = byte; flags |= 2;              0x80: ch.cmd, ch.info = bytes; flags |= 8;
for each channel:
    if (flags & 4) {                                 // instrument byte
        ch.vdone = ch.ppos = ch.pdone = 0; ch.fade = 0x10000; ch.avPos = ch.avDepth = 0; ch.keyoff = 0; ch.vpos = 0;
        if ((flags & 1) && note < 0xfe && !((flags & 8) && cmd == 4))      // a tone portamento keeps the instrument
            { ch.inst = ch.newInst; ch.sample = keymap ? keymap[clamp(note's octave * 12 + semitone, 0, 0x5f)] : 0; }
        if (ch.sample != 0xff) {                     // instrument ch.inst
            ch.vol = ch.vol2 = min(max(sample.volume, 0), maxVolume);
            setPanning(sample.panning);  ch.offset = 0;
            if ((flags & 1) && sample.handle) SD.SetSample(ch.sdch, sample.handle);
        }
    }
    if (flags & 2) { if (ch.volcol <= 0x40) ch.vol = ch.vol2 = min(volcol, maxVolume); else volumeRow(); }  // 0x4347a0
    if ((flags & 8) && cmd) {
        if (cmd >= 0x22) return error 0x11;
        info = ch.info; if (info) ch.mem[cmd] = info; else if (memFlag_45a700[cmd]) info = ch.mem[cmd];
        rowTable[cmd](info);
    }
    if (flags & 1) {                                 // note
        if (ch.inst != -1) {
            if (note < 0xfe) ch.sample = keymap of instrument ch.inst (the old one);
            if (ch.sample != 0xff && note != 0xfe) {
                ch.offset = 0;  ch.inst = ch.newInst;
                if (that instrument's sample handle) SD.SetSample(ch.sdch, handle);
            }
        }
        newNote();
    } else if (!((flags & 8) && cmd == 5) && (ch.volcol & 0xf0) != 0xb0)      // vibrato keeps its period
        ch.realPeriod = clamp(ch.period, minPeriod, maxPeriod);            // unsigned compares
if (patternData) { row++; if (row >= rows) { row = 0; advance: pos++; (pos > loopEnd or order 0xffff) -> restart;
                   skip 0xfffe; pattern = orders[pos]; patternData = 0; } }

newNote (0x420758): ch.vibPos = 0;
    if (ch.inst != -1 && ch.sample != 0xff) {
        if (note == 0xfe) { ch.vdone = ch.pdone = 0; ch.keyoff = 1;
                            if (!ins.volEnv && !(flags & 4)) ch.vol = ch.vol2 = 0; }
        else { ch.lastNote = note; ch.period = notePeriod(note); ch.realPeriod = ch.period;
               SD.PlaySound(ch.sdch, periodToRate(ch.period));  if (ch.offset) SD.SetPosition(ch.sdch, ch.offset); }
    }
    flags &= ~1;
```

notePeriod (0x420334) and periodToRate (0x42059c) are Contrast's: XM Amiga `n = clamp(octave * 12 + semitone + relNote, 0, 0x76)`, `p1 = T[s * 8 + ft / 16]`, `p2 = T[s * 8 + ft / 16 + (ft < 0 ? -1 : 1)]`, `period = (p1 * (16 - |ft| % 16) + p2 * (|ft| % 16)) * 2 >> octave` (T = 0x459850; a negative finetune reads up to 9 dwords before the table); linear `0x1e00 - n * 64 - ft / 2`; rate: Amiga `0xda7790 / period`, linear `T[p % 0x300] >> (p / 0x300)`; period 0 is error 0x11. setPeriod (0x420624): 0 ignored, else clamp (unsigned: a negative period becomes the maximum), period = real period. changePeriod (0x42065c): real period only. setVolume (0x42068c): clamp 0..maxVolume into vol and vol2. setTempo (0x4202e8): 0 ignored; [0x56a924] = bpm; SD.SetUpdRate(bpm * 40); the update-rate callback (bpm * 40) if set.

### 4.5 tickCommands (0x4201d4)

```
for each channel:
    if ((flags & 2) && ch.volcol > 0x40) volumeTick();          // 0x43481c
    if (flags & 8) { if (cmd >= 0x22) return error 0x11;
                     info = ch.info; if (!info && memFlag_45a700[cmd]) info = ch.mem[cmd];
                     tickTable[cmd](info); }
```

gmpPlay (0x41f28c): unless [0x45952c] (gmpPlaySong running): for each of the 16 slots with a handle: `tick++; if (tick >= speed) { tick = 0; playRow(); } else tickCommands(); update();`.

### 4.6 Commands (XM row table 0x45c840, tick table 0x45c8c8)

"info" is what playRow / tickCommands pass (the row's raw info, or the command's memory for the commands marked in 0x45a700: 2, 3, 0x11, 0x12, 0x16, 0x17, 0x1c, 0x1f, 0x20); "raw" means the handler reads ch.info itself.

| cmd | XM | row | tick | what |
|---|---|---|---|---|
| 1 | 0xy arpeggio | | 0x434604 | needs instrument, sample and a note (not key off); tick % 3: +0, +x, +y semitones (past 11: next octave); changePeriod(notePeriod) |
| 2, 3 | 1xx, 2xx | | 0x433f7c, 0x433ff4 | setPeriod(period -/+ (info << 2)) |
| 4 | 3xx tone porta | 0x434160 | 0x434134 (core 0x434144) | row: with a note, instrument and sample: target = notePeriod(note), the note is not played. Tick: core(raw): no target → nothing; info → porta speed; step = speed << 2 towards the target, setPeriod |
| 5 | 4xy vibrato | | 0x4341cc (core 0x4341dc) | raw: y → depth, x → speed (if not 0); d = sine_45c6f0[pos & 0x1f] * depth >> 5; changePeriod(period -/+ d) by pos & 0x20; pos += speed |
| 6 | 5xy | 0x434160 | 0x4341a8 | volume slide (info), then the tone porta core with 0 |
| 7 | 6xy | | 0x434250 | volume slide (info), then the vibrato core with 0 |
| 8 | 7xy tremolo | | | none |
| 9 | 8xx | 0x433d88 | | setPanning(raw) |
| 0xa | 9xx offset | 0x43425c | | raw != 0 → memory +0x5f; with a note: offset = memory << 8, newNote() now (so the note starts at the offset) |
| 0xb | Axy | | 0x433d9c | info 0 → its own memory +0x6f, else memory = info; x ? vol + x : vol - y |
| 0xc | Bxx | 0x4343d8 | | pos = raw (past the end: restart), pattern, row 0, pattern data 0 |
| 0xd | Cxx | 0x433d54 | | setVolume(raw) |
| 0xe | Dxx | 0x434440 | | if the row was read (pattern data set): advance to the next order; row = raw <= 0x63 ? x * 10 + y : 0x3f (a row past the pattern's end would read past its data) |
| 0xf | Fxx < 0x20 | 0x433cd4 | | raw ? speed = raw : restart the song (pos = restart, row 0) |
| 0x10 | Fxx >= 0x20 | 0x433d34 | | setTempo(raw) |
| 0x11 | E1y | 0x43406c | | setPeriod(period - (info << 2)) |
| 0x12 | E2y | 0x43408c | | **setPeriod(period - (info >> 2))**: a fine porta up by y / 4 (a MIDAS 0.7 bug; Contrast: + y << 2) |
| 0x13 | E6y loop | 0x434704 | | y = 0: loop row = row; else count = y the first time, then count-- ; while counting: row = loop row, pattern data 0 |
| 0x14 | E8y | 0x4345bc | | setPanning(y < 7 ? y << 3 : y <= 8 ? 0x40 : 0x80 - (15 - y) * 8) |
| 0x15 | E9y retrig | 0x4342b8 | 0x4342c4 | row: count = 1. Tick (raw): if y and count >= y: SD.SetPosition(offset), count = 0; count++ |
| 0x16, 0x17 | EAy, EBy | 0x433f18, 0x433f34 | | setVolume(vol +/- info) |
| 0x18 | ECy | 0x4344f8 | 0x4344f8 | raw == tick → setVolume(0) |
| 0x19 | EDy | 0x434524 | 0x434564 | row: raw and a note → flags |= 0x10, the note waits; tick: raw == tick and 0x10 → newNote() |
| 0x1a | EEy | 0x434598 | | pattern delay = raw if none runs |
| 0x1b | Gxx | 0x433d68 | | global volume = min(raw, 0x40) |
| 0x1c | Hxy | | 0x433ed8 | global volume +x / -y, 0..64 |
| 0x1d | Rxy | 0x4342b8 | 0x434334 | row: count = 1. Tick: count >= y (unsigned): SD.SetPosition(offset), count = 0, factor_45c710[x] ? setVolume(factor * vol >> 4) : setVolume(vol + change_45c720[x]); count++ |
| 0x1e | Wxx sync | 0x4346c8 | | handle +0x54 = raw; if the callback is set: callback(raw, pos, row) (cdecl) |
| 0x1f, 0x20 | X1y, X2y | 0x4340ac, 0x4340c0 | | setPeriod(period -/+ info) |
| 0x21 | Pxy | | 0x433f50 | setPanning(pan + x or pan - y) |

Volume column above 0x40: row (0x4347a0): 0x8y setVolume(vol - y), 0x9y vol + y, 0xAy vibrato speed = y, 0xCy setPanning(y * 17), 0xFy tone porta row; tick (0x43481c): 0x6y vol - y, 0x7y vol + y, 0xBy vibrato core with depth y, 0xDy pan - y, 0xEy pan + y, 0xFy tone porta core with y << 4. Hypermmx.xm's commands are 2, 3 (porta up / down, 63 in all), 4 (tone porta), 0xa, 0xb, 0xd, 0xe, 0xf, 0x10, 0x15, 0x17, 0x19 and 0x1e; the rest were checked with `gmptest.py`.

Contrast's 29 commands are numbered differently (0x11 E1 / E2 with a signed info, 0x12 E6 doing nothing, 0x13 E8, 0x14 E9, 0x15 EA / EB signed, 0x16 EC, 0x17 ED, 0x18 EE, 0x19 G, 0x1a H, 0x1c W) and share one info memory (+0x18) between all commands; the loader converted the x / -y infos. In 0.7 every handler decodes the raw info itself.

---------------------------------------------------------------------------------------------------------------

## 5. The GUS device (v4.10)

### 5.1 Detect, Init, OpenChannels, Close

Detect (0x42f955): the `INTERWAVE` variable (card type [0x45bcfc] 2) or `ULTRASND` (type 1; the port); reset (0x42fc8f: `g r4c 0`, two delays, `g r4c 1`, two delays; a delay (0x42f940) is 8 reads of port 0x300, registers kept); a DRAM poke test. Init (0x42fa33): next handle 1, **mono = mode & 1** ([0x45b3d0]; Contrast then forces stereo; HYPER.exe passes mode 0, so both are stereo), reset, the memory test of 64 banks of 256 KB ([0x45b3bc]: 16 MB on the capture's card, whose memory repeats every MB; the heap only uses the first 972,640 bytes), port 2X0 = 3, reg 0x0e = 0xdf on the voice selected before, voices 32 .. 1 (32 selects voice 0): r00 3, r09 0x500, r0c 8, r0d 3, r06 0x3f; reg 0x4c = 3; port 2X0 = 0; the heap; the sample table (256 records of 0x2c bytes, [0x45bce4]). OpenChannels(n) (0x42fd32): amplification 0x40, channels n, mute and paused 0, voices = max(n, 14), output rate = rates_45be56[voices - 14] (44,100 for 14; InterWave: 44,100), reg 0x0e = (voices - 1) | 0xc0 on the voice selected before (`v1 r0e cd` in the capture), the voice records cleared, per channel v: select v, r0c 8, panning 0, flags 1; open; port 2X0 = 0; Mute(0) (writes `g r4c 1 / 3` only if the mute state changes: not in the capture). ClearChannels (0x42fea1, from CloseChannels 0x42fe83): per channel: select, r00 3, delay, r00 3, r0c 8, panning 0, sample 0, playing 0, flags 1. Close (0x42fcb6): reset, **reg 0x19 = 0** (8-bit, logged with the voice selected last), port 2X0 = 0, the heap and the sample table freed, next handle 1.

### 5.2 The per-channel calls (they change the voice record; Play writes the registers)

Voice record (0x48 bytes, Contrast 0x4c without the surround field): +0 flags (1 stop, 2 start, 4 volume, 8 rate, 0x10 sample addresses, 0x20 paused, 0x40 panning, 0x80 muted, 0x100 released), +4 sample, +8 playing, +0xc FC, +0x10 rate, +0x14 volume, +0x18 sample type, +0x1c loop mode, +0x20 loop 1 type, +0x24 loop 2 type, +0x28 start, +0x2c loop start, +0x30 loop end, +0x34 / +0x38 loop 2, +0x3c panning, +0x40 GF1 panning, +0x44 active. Sample record (0x2c): +0 type (0 free), +4 DRAM address, +8 length, +0xc loop mode, +0x14 loop 1 type, +0x18 / +0x1c loop 1 start / end, +0x20 loop 2 type, +0x24 / +0x28 loop 2.

SetRate, PlaySound, ReleaseSound, StopSound, SetVolume, SetSample are Contrast's (FC = (rate << 10) / output rate & ~1, flags 8 when the rate changes; PlaySound: start = sample address, flags = flags & ~0x101 | 2, active; SetVolume: min(v, 64), flags 4 when it changes; SetSample: same handle → nothing, else the loop addresses (mode 0 / 4: the whole sample), flags 0x10). SetPosition (0x43041b): a 16-bit sample's position is made even (Contrast doubled it); past the length: loop mode 5 → loop start, else StopSound. SetPanning (0x4305ce): selects the voice (port 3X2), then if the panning changed: store; mono → return; GF1 pan = (pan sar 3) + (pan < 0) + 7; flags 0x40; voice ch + channels (if < 32) flags 0x80; every-volume = 1 (no surround branch: 0x80 is not special). MuteChannel (0x430677): 1 → flags |= 0x84, else flags = flags & ~0x80 | 4.

### 5.3 AddSample (0x4306b9) and the heap (0x431049, allocate 0x4310bb)

Types 0, 1 (8-bit), 2 (16-bit); others error 0x10. Size = (length & ~0x1f) + 0x40, best fit (on equal sizes the later block); a 16-bit sample must not cross a 256 KB bank (the block is split and the search repeated). 8-bit data is XORed with 0x80 for the upload and back afterwards; the upload is byte by byte through reg 0x44 / 0x43 and port 3X7 (not logged), [0x45b3d8] set meanwhile. Padding: 0x40 - (end & 0x1f) bytes after the sample: loop modes 1, 3, 5 copy from the loop start (loop 2 start for mode 3 with a loop 2), others repeat the last byte. Then the next free handle, the highest handle. Contrast's heap is the same for 8-bit samples (one free block, samples in order): the 31 samples of Hypermmx.xm are at the same addresses either way, and the GUS memory equals the capture's.

### 5.4 Play (0x430986): the register writes of one player interrupt

```
if (paused || !open) { *callMP = 0; return; }
save the voice select (read 3X2) and the register select (read 3X3; 0x43 if an upload runs)
for each active voice v < channels:                               // pass 1
    select v
    if (flags & 3) { r07 = 0x15; r0d = 0x40; delay; r0d = 0x40; }       // ramp down; Contrast also stopped
                                                                         // the voice here (r00 3, r00 3) and cleared 1
    else if (everyVolume || flags & 4) { flags &= ~4;
        cur = read16(0x89) & 0xff00;  tgt = voltab[(muted ? 0 : volume) * master >> 6] & 0xff00;
        if (cur != tgt) { d = cur > tgt ? 0x40 : 0;  r0d = 3; delay; r0d = 3; r07 = min >> 8; r08 = max >> 8;
                          r0d = d; delay; r0d = d; } }
    if (flags & 8) { flags &= ~8; r01 = FC; }                             // once (Contrast: read back until equal)
    if (flags & 0x40) { flags &= ~0x40; InterWave ? (words 0x0c, 0x1b, 0x13, 0x1c from 0x45bf7e) : r0c = gf1pan; }
    if ((flags & 0x10) && loop mode is 4 or 5 && !(flags & 2)) MOD loop emulation (not used)
do {                                                               // pass 2: voices to stop or start
    retry = 0
    for each active voice v < channels with flags & 3:
        select v; if (!(read8(0x8d) & 1)) { retry = 1; continue; }      // the ramp-down still runs
        if (flags & 0x10) { r04 = end >> 7; r05 = end << 9; r02 = loopstart >> 7; r03 = loopstart << 9;
                            flags &= ~0x10; }                             // 16-bit: (a >> 1) & 0x1ffff | a & 0xc0000
        r00 = 3; delay; r00 = 3; flags &= ~1;                            // the stop
        if (flags & 2) { r0a = start >> 7; r0b = start << 9; delay; r0b = start << 9; r0a = start >> 7; r00 = 3;
            playing = sample; c = loop1 type 0 ? 0 : 1 ? 8 : 0x18 (| 4 for 16-bit); r00 = c;
            r08 = voltab[volume * master >> 6] >> 8; r0d = 0; delay; r0d = 0; r00 = c; flags &= ~6; }
} while (retry);
restore the selects; everyVolume = 0; *callMP = 1                 // the timer then calls gmpPlay
```

So a note start in the capture is `r07 15, r0d 40, r0d 40` (with `r01 FC` after it if the rate changed and `r0c` if the panning changed) for every starting voice, then per voice `r04, r05, r02, r03` (with a new sample), `r00 3, r00 3, r0a, r0b, r0b, r0a, r00 3, r00 ctl, r08 vol, r0d 0, r0d 0, r00 ctl`. Contrast's start writes `r00 3` once before the address and stops the voice in pass 1. A voice with only a stop (flags 1: SetPosition past the sample's end, a sample of length 0) goes through pass 2 too (the loop addresses and `r00 3, r00 3`); Contrast's pass 2 skipped it.

---------------------------------------------------------------------------------------------------------------

## 6. The timer and the time of every player tick

dostimer.c in 0.7 runs the display-synchronised mode from a refresh rate in mHz instead of a measured count:

```
tmrSyncScr(rate, sync, preVR, immVR, inVR)      // 0x41e2e4: (59940, 1, 0x400e80, 0, 0x400e94)
    F = 1193180000 / rate = 19,906;  S = F * 965 / 1000 = 19,209;  R = F - S = 697     // Contrast: S = 950 / 2000 of
    syncScr = 1; scrCount = S; mode 2; scrSync = 1;                                    // the measured count
    wait while in retrace; wait until retrace;  PIT = S          // playCount is kept: 0x5d37 from the 50 Hz timer
tmrSetUpdRate(rate) (0x41e4bc): if (SD tempo-polled) P = 0x71ca5f0 / rate        // rate = BPM * 40
tmrPlaySD (0x41e154): GUS (tempo-polled): playCount = P = 0x5d37 (50 Hz), 4-per-frame off
setNext (0x41d92c), scrSync with a tempo-polled SD:
    if (playCount < scrCount) { if (playCount < 10) playCount = 10; mode 1; PIT = playCount; }   // Contrast: < 0 -> 10
    else { if (scrCount < 10) scrCount = 10; mode 2; PIT = scrCount; }
interrupt (0x41db58), mode 2 (the screen):
    if (inScr) { playCount -= scrCount + R; system += scrCount + R; scrCount = S; setNext(); EOI; return; }   // nested
    inScr = 1;
    wait while in retrace;  preVR();                       // 0x400e80 (calls [0x45db88], 0 here)
    system += scrCount + R;  playCount -= scrCount + R;  scrCount = S;
    wait until retrace;  immVR();  setNext();  sti; EOI or the BIOS's handler (when system passes 0x10000)
    inVR();  inScr = 0                                     // 0x400e94: the demo's refresh counters, notes-core.md
interrupt, mode 1 (the player):
    if (inPlayer) { scrCount -= playCount; system += playCount; playCount = P; setNext(); EOI; return; }
    inPlayer = 1;  scrCount -= playCount;  system += playCount;  playCount = P;  setNext();  EOI or BIOS
    oldP = P;  SD.StartPlay(); SD.Play(&callMP); if (callMP) gmpPlay();          // playSD 0x41da90
    if (P != oldP) { playCount = P; if (mode == 1) setNext(); }                    // a tempo change starts at once
    inPlayer = 0
```

Contrast's handler (Vivid's timer, Contrast section 6) calls preVR at once, without first waiting for the end of a retrace; the times of the interrupts do not depend on that (the handlers take no time in the model, and the PIT is programmed at the retrace in both). inVR runs with interrupts enabled after the EOI, so a player interrupt that falls due while the demo's 0x400e94 runs nests in it; the mode 1 path does not check inScr, so nothing changes for the music. In the capture the screen interrupt comes at line 471.6 of the next refresh (refresh k + 0.898), 697 clocks before its retrace, and a refresh counts 19,906 clocks against the real 19,906.1148.

The start (all checked against the capture): interrupts 1..5 are the 50 Hz timer's (records 426..430); tmrSyncScr waits for the retrace of refresh 431 (PIT time 8,598,114.5); MIDASplayModule runs before interrupt 6, so P = 21,933 and playCount = 0x5d37 = 23,863; interrupt 6 (screen, 8,617,323.5): playCount = 23,863 - 19,906 = 3,957, mode 1 from the retrace of 432; interrupt 7: the first tick (8,621,977.6); then screen and player interrupts alternate (6 screen, 7 player, 8 screen, 9 player ...) until the player falls behind.

So a tick comes playCount clocks after the last retrace or tick, and a tick whose count runs out in the 697 clocks between a screen interrupt and its retrace is taken 10 clocks after the retrace (259 of the 10,123 ticks of one pass). The mean tick interval over one pass is 21,946.0 clocks (P 21,933, +0.06 %). A remake must run this state machine (in PIT clocks within a refresh, anchored at each retrace) to get the capture's tick times. `player.py --ticks FILE` writes every tick of a run (interrupt, PIT time, refresh = time / FRAME, order, row, tick, sync); `runs/full_model.ticks` has the capture's 10,113 ticks (interrupts 7 .. 21,267), `runs/song_model.ticks` (`songinfo.py`) one pass through the song to its restart (interrupts 7 .. 21,288).

The register writes of a tick are made at the next player interrupt (Play runs before the GMP), so what a tick changes is heard one tick later.

---------------------------------------------------------------------------------------------------------------

## 7. The position and sync the demo reads

- **The sync callback** 0x400d2c(value, position, row) (cdecl, from the W row handler in the player interrupt): [0x45dbc8] = value, [0x45dbc0] = [0x45dba0] (refreshes since the start), [0x45dbc4] = 1. Main handles one value per iteration (notes-core.md, PARTS.md): several W in one tick leave the last (the handler runs per channel in channel order), and two ticks in one refresh lose the first.
- **MIDASgetPlayStatus**(module, &status) (0x40afac → gmpGetInformation 0x41f2f0): gmpGetInformation writes info +0x10 = speed, +0xc = tempo [0x56a924], +0x14 = handle +0x54 (the last sync value) and returns the info pointer in [0x4982b4]; status = {info +0 position, +4 pattern, +8 row, +0x14 sync}. Main copies it to [0x45db78..0x45db84] each iteration. Position, pattern and row are those of the row read last (written by playRow when it starts the row); `run_hyper.py`'s `.ticks` columns are the same three words.
- **MIDASsetPosition**(N) (0x40b01c → gmpSetPosition 0x4208a8), only with `-pos N`: N >= length → restart, N < 0 → length - 1; skipping 0xfffe / 0xffff orders downwards if N is below the current position (wrapping to length - 1), else upwards (wrapping to restart); pattern data 0, row 0, position N, pattern = orders[N].

The sync values (784 W effects, values 0 .. 0x4f) with the tick and refresh at which each arrives are in `runs/song_events.txt` (one pass); which parts use them is the core / parts scope (notes-core.md, PARTS.md).

---------------------------------------------------------------------------------------------------------------

## 8. The register stream (for checking a port against `full.gus`)

| stamps | writes |
|---|---|
| 0 | Detect: g r4c 0, g r4c 1; Detect again: g r4c 0, g r4c 1; Init: g r4c 0, g r4c 1, p220 3, v0 r0e df, 32 x (r00 3, r09 500, r0c 8, r0d 3, r06 3f) for voices 0, 31 .. 1, g r4c 3, p220 0 (170 writes) |
| 5 | OpenChannels(6): v1 r0e cd, v0 .. v5 r0c 8, p220 0 |
| 19 .. | the music (5.4); with the capture's card every volume ramp starts at 0x05 (reg 0x89 reads back Init's 0x0500 in the high byte) and every ramp wait ends at once |
| 21268 | the end (section 1): v0 .. v5 (r00 3, r00 3, r0c 8), g r4c 0, g r4c 1, v5 r19 0, p220 0 (the last music writes are at stamp 21,080: the song is quiet from there to the end) |

Every music write is made by Play at the player interrupt after the tick that changed the voice; the stamp is that interrupt's number.

`player.py ../../full.gus --positions ../../full.ticks --dram ../../full.dram --end 21268` compares the stream (writes equal in place, the first difference), every record's order / row and interrupt count, and the GUS memory; `snapcheck.py ../../snaps/f*.snap` the loader's module and the state at the snapshots.

---------------------------------------------------------------------------------------------------------------

## 9. Porting Contrast's C++ to Hyper

Contrast's port (`contrast/remake/src/`) reproduces Contrast's capture register for register; with these changes it plays Hyperventilation as `models/music/midas07.py` and `player.py` do. Where 0.7 is back to Vivid's 0.5 (envelopes, pattern loop, X, P, the stored XM panning, one frequency write), Vivid's port (`vividexp/remake/src/xmplay.*`, `gusdev.*`) has code to start from.

**xmplay.h / xmplay.cpp** (loader and GMP)

1. Addresses: an image class for HYPER.exe; kXmFx 0x45a72c, kXmEfx 0x45a750, kAmiga 0x459850, kLinear 0x459a00, kVibSine 0x45c6f0; new: the info memory flags 0x45a700, the auto-vibrato sine 0x45a600, the Rxy tables 0x45c710 / 0x45c720; the routine addresses of 2.1 in the comments.
2. `convertPattern` (3.1): keep the raw parameter for every effect (drop the 5 / 6 / A / H / E1 / E2 / EA / EB conversions); commands from the two tables; X1y → 0x1f, X2y → 0x20 (info & 0xf); F and K as before.
3. Loader: an envelope loop whose start equals its end is no loop; keep the instrument's auto-vibrato bytes (type, sweep, depth, rate); 16-bit samples stay 16-bit for the GUS (not needed for Hypermmx.xm).
4. `Module` / `Player`: 0x22 commands; the global volume is the handle's (+0x46), set from the module by playSong; `sync_` is handle +0x54; position as before (info +0, +4, +8).
5. `Channel` (0x74 bytes, 4.1): replace the stepped envelope state (vpt, vval, vdelta, vhold, vnew and the panning ones) by `vpos, ppos` (ints) and `vdone, pdone`; replace the shared `info` (+0x18) by `mem[0x22]`; add `volSlideMem` (+0x6f), `loopRow, loopCount` (+0x6d, +0x6e), `realPeriod, finalPeriod` (+0x60, +0x64), `avDepth, avPos` (+0x68, +0x6c); `pan` is an int 0..255.
6. `playSong`: the XM setPanning for the initial panning (store 0x80, no device call).
7. `setPanning`: XM: `cur_->pan = clamp(p, 0, 255)` only; MOD / S3M with the ±0x40 clamp and 0xa4 → 0x80.
8. `update()` (4.3): fade for every channel with an instrument, at 2 x fadeout per tick; envelope value interpolated from the position (`envValue`, with point n for an ended panning envelope) and stepped by `envStep`; the clamp of the volume after the global volume; the panning clamp 0..255; SetPanning((pan - 0x80) / 2 clamped to ±0x40) every tick; auto-vibrato; SetRate(periodToRate(finalPeriod)) when finalPeriod != 0. `setPeriod` / `changePeriod` no longer call SetRate (Contrast's did, at once): they store period and realPeriod (`realPeriod` only for changePeriod), newNote sets realPeriod with its PlaySound, and the rate reaches the device only through update() (the device ignores an unchanged rate).
9. `playRow()` (4.4): the instrument block resets vpos, ppos, vdone, pdone, fade, keyoff, avPos, avDepth (no sustain-0 rule); the command limit 0x22; the info memory per command (`if (info) mem[cmd] = info; else if (memFlag[cmd]) info = mem[cmd];`), also in tickCommands; the period reset skipped for command 5 and for a volume column 0xBy (stale volume column included).
10. Commands (4.6): renumber both tables; volume slide with its own memory and the x / y decoding (0xb, and inside 6, 7); E1 (0x11) and E2 (0x12, period - (y >> 2)) apart; EA / EB (0x16, 0x17) as setVolume(vol +/- y); add pattern loop (0x13), Gxx (0x1b), Hxy (0x1c tick), Rxy (0x1d row and tick, the two tables), X1 / X2 (0x1f, 0x20), Pxy (0x21 tick), E8 with 16 positions (0x14); tone porta tick and vibrato tick read the raw info; arpeggio checks instrument, sample and note; Wxx calls the callback (value, position, row) right away.

**gusdev.h / gusdev.cpp** (device)

11. Addresses: kRates 0x45be56, kVolTab 0x45be7c.
12. `init(mode)`: `mono_ = mode & 1` without forcing stereo (HYPER.exe: mode 0, stereo); `close()`: reset, reg 0x19 = 0, port 2X0 = 0.
13. `Voice` without `surround`; `setPanning` without the 0x80 branch.
14. `play()` (5.4): pass 1 for flags & 3 writes only `r07 0x15, r0d 0x40, r0d 0x40` and keeps flag 1; the frequency once (no read-back loop); pass 2 takes voices with flags & 3: after the ramp wait the loop addresses (if 0x10), `r00 3, r00 3`, clear 1, and the start only if flag 2.
15. `setPosition`: a 16-bit position is made even (not doubled). 16-bit samples, MuteChannel and the bank split of the heap only if a song needs them.
16. OpenChannels(6): 14 voices, 44,100 Hz, `r0e 0xcd` (logged on voice 1, the last voice Init selected).

**gf1.h / gf1.cpp**

17. Nothing changes for the card: stereo with reg 0x0c per voice is already there (GF1 pans 5..9 here), 14 voices at 44,100 Hz.

**music.h / music.cpp** (driver)

18. The run: Detect **twice**, Init(mode 0), load Hypermmx.xm (from the file next to HYPER.exe, as the demo reads it), then the 0.7 timer (6) with rate 59,940 mHz: S = 19,209, R = 697, the clamp to 10, the retrace of refresh k at k * FRAME + 490 * LINE with FRAME = 1,193,182 / 59.94048 and LINE = FRAME / 525; tmrSyncScr at the retrace of refresh 431 after 5 interrupts with playCount 0x5d37; MIDASplayModule before interrupt 6 (OpenChannels(6), playSong, P = 21,933). The first tick is interrupt 7.
19. The sync value per tick with its interrupt (the callback's value, position, row) and the refresh from which main sees it; the position per tick.
20. The end of the demo (section 1): after interrupt 21,268 (the screen interrupt after the tick that plays order 50 row 60 tick 2), CloseChannels and Close, stamped 21,268.

**tools/test_music.cpp**: compare with `hyper/re/full.gus` (the same format: `stamp vN rXX val`, `g rXX`, `p220`), `full.ticks` columns 2 and 4 (order and row; column 3 is the pattern) and column 10 (interrupts), and the snapshots' GUS memory.

---------------------------------------------------------------------------------------------------------------

## 10. Open points

1. What a real GUS reads from reg 0x89 / 0x8d: the capture's card answers the last value written (every ramp starts from 0x05, every ramp wait ends at once), as Contrast's capture. A remake should use a card model whose ramps take time (Contrast's `gus::Hardware`): then Play's start loop waits for each ramp-down to end; the stamps stay the same, only the instants of the writes within the interrupt move.
2. The capture's card has 16 MB of DRAM in MIDAS's memory test (its memory repeats); a real 1 MB card gives the same sample addresses (one free block, 8-bit samples in order).
3. Paths the capture does not exercise were checked against the original code in unicorn (`gmptest.py`: all commands, the volume column, envelopes with sustain and loops, fadeout, auto-vibrato, linear frequencies) but not through the GUS device: 16-bit samples, the heap's bank split, MuteChannel, the MOD loop emulation, the InterWave branches and SetPosition with loop mode 5 are read from the code only.
4. A Dxx with a BCD row at or past the pattern's rows (not in Hypermmx.xm) makes playRow look for the row past the pattern's data; the port raises an error there.
