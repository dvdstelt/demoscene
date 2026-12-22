# Fashion: music (the VRF module, the player, the Gravis Ultrasound)

Addresses are near pointers in main (`unpacked/fashion_img.bin`). "Tick n" is the n-th timer interrupt of the card after main starts the player (the first number of a line in `dump/full.gus`). "Program time" is the time column of `full.ticks`; "music time" is program time minus 0.438075 s, the instant of tick 1. The Sound Blaster path (`[0xec2]` = 2) is left out.

What is checked: the port (`fashion/remake/src/vrfplay.*`, `gf1.*`, `music.*`) makes the register stream of the capture; section 9 has the numbers. What the song does not use is checked too, with random modules that the original's code plays in unicorn (`models/music/fuzz.py`).

## 1. Summary

- The module is overlay file 00, 564,155 bytes, in the group's own format VRF ("Een Vaag Roulerende Mod", its name inside is "Fashion theme - 512kc"): a FastTracker 2 module written out again, with its patterns cut into tracks and events. 12 channels, 109 orders, 300 tracks, 450 different events, 44 instruments with one 8-bit sample each, linear frequencies, speed 2, tempo 146.
- The player is the group's own ("vrf-play" in its messages; "wave irq found! and balance isn't supporting it!" names its author). It is **not related to JIZZ's player**: that one is a cut-down MXMPlay, which plays MXM modules from IRQ 0 and writes the previous tick's results to the card before it computes the next. This player runs on the card's timer 2, writes at once, has its own module format, channel record, tables and volume table. A search for equal byte sequences of 10 and more in the two programs finds only English words of the messages.
- 14 voices are active (12 used), so the card makes 44,100 frames per second.
- The tick is 17.6 ms (56.82 per second): register 0x47 = 0xc9, (256 - 201) x 320 microseconds. A row is 2 ticks, 35.2 ms. Only order 0x61, under the end part, is slower: row 0 sets speed 17, row 5 sets speed 29 and tempo 64, so its last rows take 1.14 s each.
- Nothing the parts do changes the music. Main starts the player paused, lets it go when the first part starts, and the end part pauses it, moves it to order 0x61 row 0x20 and lets it go on (section 8). There is no fade: the end of the program resets the card.

## 2. The module format

The loader 0x3a4a reads it front to back with 0x3a2a (copy ecx bytes from [0x1897e] to edx). All values are little endian.

| what | size | goes to |
|---|---|---|
| "Een Vaag Roulerende Mod:" | 0x18 | 0x3556, compared with 0x39ea |
| the song's name | 0x16 | skipped |
| orders (word), instruments (byte), channels (byte; bit 7: to [0x3a29], not read by anything), restart order (word, 0xffff = none), speed (byte), tempo (byte, beats per minute) | 8 | 0x3a21..0x3a28 |
| the order list: per order a track number (word) per channel | orders x channels x 2 | 0x1556, 0x40 bytes per order |
| the number of events (word) and the events | 2 + 5 per event | [0x39d6], memory at [0x39da] |
| the number of tracks (word) and the tracks: 64 event numbers (words) | 2 + 0x80 per track | [0x39de], memory at [0x39e2] |
| the instruments | 0x170 each | memory, pointers at 0x35d6 |
| the number of samples (word) and their headers | 2 + 0x11 each | [0x39e6], memory (0x15 bytes each), pointers at 0x37d6 |
| the samples' data, one after the other | | the card |

**Event** (5 bytes): note (0 none, 1 = C-0 .., 0xff key off), instrument (0 none), effect (0..0xf), parameter, volume column (FastTracker's byte).

**Sample header** (0x11 bytes): +0 length, +4 loop start, +8 loop length (dwords), +0xc volume 0..64, +0xd finetune (signed), +0xe pan 0..255, +0xf type (bit 0 loop, bit 1 bidirectional, bit 7 16 bits; no sample has bit 7), +0x10 relative note (signed). The loader adds +0x11: the address on the card.

**Instrument** (0x170 bytes): +2 the sample number of note 1, 2, .. (the code reads byte note + 1; every instrument of this song has the same sample for all notes); the volume envelope's points from +0x101 and the panning envelope's from +0x131, 12 of {tick, value 0..64} (words) each; +0x161 / +0x162 their numbers of points; +0x163 volume sustain point, +0x164 / +0x165 its loop's start and end point; +0x166..+0x168 the same for the panning; +0x169 flags (volume: bit 0 on, 1 sustain, 2 loop; panning: bits 4, 5, 6); +0x16e fadeout (word).

`models/music/vrf.py` prints all of it.

## 3. The sample upload (0x3d8c)

```c
[0x1552] = 0;                                        // the end of the last sample on the card
for each sample s {
    acc = 0;                                         // [0x4249]
    [0x1552] = s.address = (([0x1552] >> 5) + 1) << 5;    // the next multiple of 32, never the same one: the first is 0x20
    for (chunks of up to 0x4000 bytes) {             // through the buffer [0xefc]
        for each byte b: b = acc += b;               // 0x424b: the data is delta coded, signed (the Sound Blaster gets b + 0x80)
        write the chunk to the card at [0x1552];     // 0x4177
        [0x1552] += size;
    }
    print(".");
}
```

0x4177 sends the chunk by DMA only after the switch /D ([0x7678] = 1). By default it pokes and reads back every byte (0x4277, 0x42d5: registers 0x43 and 0x44, port base + 0x107). The samples fill the card up to 0x7b35b (504,667 bytes: they need a card with 512 KB). Nothing is changed around loop ends.

## 4. The start (0x49bc, 0x6132)

- 0x49bc: 0x4902 finds the card (0x43ab pokes 0xaa and 0x55 and reads back), 0x495a resets it with 32 voices (0x4618), programs its interrupt and DMA latches (0x4819), sets the interrupt handlers (0x5f94: the card's IRQ to 0x5e09, IRQ 0 to 0x7e45, the PIT to 0x4295 in mode 3 = 70.0 Hz; it also sets [0x5dff] = 1, which is 1 in the file too) and resets the card again.
- 0x4618, the reset: r4c = 0, r4c = 1, port base + 0x100 = 3 then 0, r41 = r45 = r49 = 0, r0e = voices - 1; for all 32 voices r00 = 3, r0d = 3, r01 = 0x400, r02..r05, r0a, r0b = 0, r06 = 0x30, r07 = 0x10, r08 = 0xe0, r09 = 0 (twice), r0c = [0x4338 + voice] (3, 12, 3, 12, ..); r4c = 7.
- 0x6132:

```c
order = row = 0; speed = ticksLeft = module.speed;
[0x6407] = tempo; [0x5e04] = [0x6409 + tempo - 0x20];     // the tempo table, section 7
voices [0x4358] = max(14, channels);
clear the channel records (0x4f9f, 0x398 dwords);
for each channel c { c.on = [0xf06 + c]; c.pan = [0x4338 + c] << 4; [c + 0x71] = 1; }    // on is always 1
for (i = 0; i < 0x2400; i++) freq[i] = (uint64)freq[i] * 1024 / rate[voices];            // 0x1f370, 0x6e40: section 6
r0e = voices - 1; r4c = 7; r47 = [0x5e04]; r45 = 0; r45 = 8; port base + 8 = 4; port base + 9 = 2;    // timer 2 runs
```

## 5. The tick

### The interrupt 0x5e09

It loops while the card's status (base + 6) has a cause. For timer 2 (bit 3): reads 0x8f, writes r47 = [0x5e04], r45 = 0, r45 = 8, calls 0x64e9, and ends. The voices' ramp and wave interrupts are never switched on.

```c
void tick() {                                        // 0x64e9
    if (paused) return;                              // [0x5dff]
    envelopes();                                     // 0x72fa  \  these three do nothing before the first row
    if ((int8)--ticksLeft <= 0) row();               // 0x6524   | ([0x6406] = 0)
    else tickEffects();                              // 0x7010   |
    updateCard();                                    // 0x7981  /
}
```

### The channel record (0x73 bytes, channel 0 at 0x4f9f)

| at | what | at | what |
|---|---|---|---|
| 0x4f9f | on | 0x4fdd | the row's volume column |
| 0x4fa0 | trigger: bit 0 note, bit 1 instrument | 0x4fdf, 0x4fe0 | note, the one before |
| 0x4fa1, 0x4fa3 | volume 0..63, as it was at the last update | 0x4fe1, 0x4fe4 | the row's note and instrument |
| 0x4fa2 | pan as last written | 0x4fe2, 0x4fe3 | instrument, the one before |
| 0x4fa4, 0x4fa5 | the row's effect and parameter | 0x4fe5 | sample number |
| 0x4fa6, 0x4fa7 | effect; the last parameter that was not 0 | 0x4fe9, 0x4feb | volume envelope: tick (word), next point |
| 0x4faa | the period to slide to | 0x4fec, 0x4fee, 0x4fef | its value (8.8), changed, hold |
| 0x4fae, 0x4fb2 | period; the period a slide goes on from | 0x4ff5 | its step per tick (8.8) |
| 0x4fb6, 0x4fbb | frequency register; the one before | 0x4ff7 | update the volume (never set) |
| 0x4fbf | slide speed x 4 | 0x4ff8..0x4ffe, 0x5004 | the same for the panning envelope |
| 0x4fc3, 0x4fc4 | countdown of E9 / EC / ED and its start value | 0x5006 | fade, 0x8000 = none |
| 0x4fc5, 0x4fc9 | sample address on the card; offset | 0x5008 | fadeout (copy, not used) |
| 0x4fcd, 0x4fd1, 0x4fd5 | length - 1, loop start, loop length | 0x500a | the key is off |
| 0x4fd9..0x4fdc | type, sample volume (at most 63), finetune, pan | | |

### A row (0x6524)

```c
started = 1; ticksLeft = speed;
if (row >= 64 || breakSet) {
    breakSet = 0; order++;
    if (order >= orders) order = restart == 0xffff ? 0 : restart;
    row = breakRow; breakRow = loopRow = loopCount = 0;
}
for each channel c {
    ev = events[tracks[orderList[order][c]][row]];
    c.trigger = 0;
    if (ev.note) {
        c.fade = 0x8000; c.keyOff = 0;
        if (ev.note == 0xff) { c.volEnv.hold = c.panEnv.hold = 2; c.keyOff = 1; }
        else { c.trigger |= 1; c.note = ev.note; }
    }
    if (ev.instrument) {
        c.trigger |= 2; c.offset = 0; c.instrument = ev.instrument;
        volEnv = {tick 0, point 0, value: on ? first point << 8 : 0x4000, changed, hold 0};
        c.fade = 0x8000; c.keyOff = 0;
        s = samples[instrument.byte[c.note + 1]];
        c.note += s.relativeNote;                    // also without a note: it adds up. Harmless: the period is not made then
        address, length - 1, loop, min(volume, 63), finetune, pan, type from s;
        if (c.trigger & 1) c.volume = sample volume;
        panEnv = {tick 0, point 0, value: on ? first point << 8 : 0x2000, changed};    // its hold stays as it was
    }
    if (ev.note) {                                   // also for a key off, with the old note
        c.slideFrom = c.period;                      // [0x4fb2]
        c.period = c.target = c.note * 64 + (finetune >> 1);    // 0x6e2a
        c.frequency = freq[c.period - 64];           // 0x6ec0
        if (ev.instrument) c.volume = sample volume;
    }
    c.effect = ev.effect; if (ev.param) c.param = ev.param;
    volume column; effect;
}
row++;                                               // so [0x63ff] is one more than the row that plays
```

### The effects

The tables of handlers: row 0x6875, row E 0x692d, tick 0x7242. "x" is the low digit. The columns "used" count the whole module.

| effect | on the row | on the other ticks | used |
|---|---|---|---|
| 1 slide up | | 0x70c5: period += 4 x param | yes |
| 2 slide down | | 0x7095: period -= 4 x param | yes |
| 3 slide to the note | 0x6a06: trigger = 0 (the sample goes on); period = slideFrom; if param: slideSpeed = 4 x param | 0x70f3: towards the target by 4 x param, or by 4 x slideSpeed if param is 0, not past it; slideFrom = period | yes |
| 5 the same with a volume slide | 0x6a29: as 3 without the speed | 0x7172: the volume slide of A, then 0x70f3 with param 0, so four times as fast as effect 3 | no |
| 9 sample offset | 0x6a3d: offset = param x 256 | | yes (3) |
| A volume slide | | 0x71a2: volume += high digit - low digit, 0..63 | yes |
| B jump | 0x6a47: order = param, row = 0xff (+ 1 at the end of the row) | | no |
| C volume | 0x6a62: volume = min(param, 63) | | yes |
| D break | 0x6a75: the next row is row param (binary) of the next order | | no |
| E1, E2 fine slides | 0x6a91 period -= x, 0x6ac0 period += x (the other way round than 1 and 2) | | no |
| E5 finetune | 0x6aed: the sample's finetune = x << 4 | | no |
| E6 loop | 0x6b06; its count never ends | | no |
| E9 retrigger | 0x6b38: countdown = x | 0x71e5: at 0 again x and trigger = 1 | no |
| EA, EB fine volume | 0x6b47, 0x6b65: volume + x, - x, 0..63 | | no |
| EC cut | 0x6b80: sets only the start value of the countdown | 0x7202: volume = 0 when the countdown reaches 0 | no |
| ED delay | 0x6b89 (the note also starts on the row) | 0x721f: trigger = 3 when it reaches 0 | no |
| EE pattern delay | 0x6b98: ticksLeft = x times the speed | | no |
| F speed, tempo | 0x6ba8: below 0x20 speed = ticksLeft = param; else [0x5e04] = [0x6409 + param - 0x20] | | yes: 02, 92; 11, 1d, 40 in the last orders |
| 0, 4, 6, 7, 8 and all others | nothing: no arpeggio, vibrato or tremolo (a sine table for them is at 0x69e5, not used) | | 0 with a parameter stands 44 times in the song and does nothing |

The volume column: 0x10..0x5f volume (effect C with the value - 0x10); 0x60..0x6f slide down x and 0x70..0x7f slide up x per tick (effect A); 0x80 and 0x90 fine slides (EB, EA; not used); 0xc0..0xcf pan = x << 4; 0xf0..0xff slide to the note with speed x (not used); the others nothing. The song's empty-looking 0x61 commands are these slides: they make the short notes die away.

A slide writes the frequency register (r01) of the voice at once (0x7ca7), for every effect that runs, also when the new value is the same.

### The envelopes (0x72fa), per channel with an instrument

```c
volEnv.changed = 0;
if (c.keyOff) { c.fade -= instrument.fadeout; if ((int16)c.fade < 0) c.fade = 0; }   // a fadeout of 0 ends the note at once: 0x8000 is negative
envelope(volume, flags bit 0, 1, 2);
panEnv.changed = 0;
envelope(panning, flags bit 4, 5, 6);

envelope: if (!on || hold == 1 || point >= count) return;
    if (point != 0 && x[point] != tick) {            // between two points
        value += step; changed = (value's high byte is another one); tick++; return;
    }
    if (loop && point == loopEnd) { point = loopStart; tick = x[loopStart]; }
    point++; if (point >= count) return;             // the last point: the value stays
    i = point - 1;
    if (sustain && i == sustainPoint && hold != 2) hold = 1;
    step = ((y[i+1] - y[i]) << 8) / (x[i+1] - x[i]);  // signed 16-bit idiv, towards 0
    value = y[i] << 8; if (hold != 1) { value += step; tick++; }
    changed = 1;
```

Two slips in the panning envelope's copy: the hold is set to 1 or 0 at every point (a key off holds for one point only), and at the loop's end 0x75bc writes `bl`, the low byte of the instrument's address, where the start point (`cl`) should go. That byte is 0x9a and 0x7a for the two instruments with a panning loop (28 and 30), more than any point number, so **a panning envelope with a loop runs once and then stays**. On a real machine the byte ends in 0xa too as long as the memory starts at a multiple of 16, so this does not depend on the machine.

### The card's update (0x7981), per channel

```c
select voice c;
if (panEnv.changed) {
    d = (int8)(c.pan - 128); if (d >= 0) d = -d; d = (int8)(d + 128);     // the distance to the nearer side; -128 for pan 128
    shift = (d * (int8)((panEnv.value >> 8) - 32)) >> 5;                  // int16
    p = (uint8)(c.pan + shift);
    if (p != c.lastPan) {
        c.lastPan = p; p >>= 4; if (p == 0 && (shift >> 8 & 0xff) == 0) p = 15;
        if (p != c.lastPan) { c.lastPan = p; r0c = p; }
    }
}
if (trigger == 1 || trigger == 3) { start the sample; ramp the volume; }
else if (volume != lastVolume) ramp the volume;
else if ((keyOff || volEnv.changed) && final volume != volume) ramp the volume;
lastVolume = volume; trigger = 0;
```

- For a pan of 128 the 8-bit arithmetic gives a distance of -128 instead of 128, so at the centre the panning envelope moves the sound to the wrong side (kept: it is what the original sounds like).
- Since the last written position (0..15) is compared with a new pan of 0..255, r0c is written again for nearly every new instrument.
- **Starting a sample**: r00 = 3 (stop); position r0a = a >> 7, r0b = (a << 9) & 0xffff with a = address + offset; only for trigger 3 (a note with an instrument) the loop registers r02 / r03 = address + loop start and r04 / r05 = address + end - 1, where end is loop start + loop length for a loop and length - 1 for a one-shot (so it stops 2 samples before its end); r01 = frequency; r00 = 3; r00 = type bits 0 and 1 << 3 (8 = loop, 0x18 = bidirectional).
- **The volume** (0x7be8): final = ((64 x (volEnv.value >> 8) x volume) >> 11) x fade >> 16, 0..63; r0d = 3 (stop the ramp); from = the current volume (register 0x89) >> 8; to = [0x7679 + final]; if they differ: r07 = the lower, r08 = the higher, r06 = 0x3f, r0d = 0 (up) or 0x40 (down). A ramp takes at most 65 frames, 1.5 ms, so at the next tick it has always ended.

## 6. The tables

| at | what |
|---|---|
| 0x1f370 | 0x2400 dwords: the frame rate of 144 half tones x 64 steps; entry 0x1200 (note 73 of the module's numbering) is 8,363; 0x6132 scales it to the card's register: rate x 1024 / 44,100 |
| 0x6e40 | dwords: the card's frame rate for 0..32 voices (44,100 up to 14, then 617,400 / voices) |
| 0x6409 | 224 bytes: register 0x47 for 32..255 beats per minute (255 - 7812.5 / tempo, rounded: one less than the right count, so every tick is 0.32 ms too long) |
| 0x7679 | 64 bytes: volume 0..63 to the high byte of the card's logarithmic volume (0 -> 2, 1 -> 0xa8, .. 63 -> 0xff) |
| 0x4338 | 32 bytes: the pan positions 3 and 12 in turn (only until a channel's first instrument) |
| 0xf06 | 32 bytes: the channels that are on (all) |
| 0x4320, 0x4330 | the card's latch values for an IRQ and a DMA channel |

The pan of the samples: most are at 128 (r0c = 8); 0, 193, 222, 244 and 255 occur, and the volume column sets pans 722 times.

## 7. The timer

Timer 2 overflows every (256 - r47) x 320 microseconds and takes the count that r47 has at that moment. The player writes r47 at the start of an interrupt, so a tempo that a row sets at tick n is written at tick n + 1 and the first interval with the new length is the one from tick n + 2 to n + 3.

| tempo | r47 | tick | where |
|---|---|---|---|
| 146 (0x92) | 201 | 17.6 ms (2.5 / 146 s is 17.12 ms: with the table's extra step the song plays 2.7 % slower than its tempo says) | the module's start value and all orders up to 0x60 |
| 64 (0x40) | 133 | 39.36 ms | from row 5 of order 0x61 on (orders 0x62 and up have it too, but the demo ends before them) |

## 8. What main and the parts do with it

Main and the end part change only the pause flag [0x5dff], the ticks left [0x6405] and the position. The interrupts of the card go on while the player is paused, but no tick is played: the voices sound on as they are.

```c
0x49bc:  [0x5dff] = 1;                               // paused
0x6132:  the timer starts                            // tick 1: program time 0.438075 s, music time 0
0xdd3:   [0x5dff] = 0; [0x6405] = 0x1e;              // before part 03, after the files 05, 04 and 03 are loaded: program time 0.5659 s
         // tick 9 is the first that counts; row 0 of order 0 is tick 38, music time 0.6512 s

0x1eb5a: // the end part (file 0xf); one "step" is: unpack the next picture, 0x1e4f6 (copy it, one retrace 0xc1c, show it),
         // and 0x1e53e (n times four retraces)
         step(30);
0x1ebc7: [0x5dff] = 1;                               // program time 221.880 s: during row 5 of order 0x61, 9 ticks left
         step(2); step(7); step(2); 7 x step(1);     // 9 + 29 + 9 + 35 = 82 retraces
0x1ed04: sti; [0x6405] = 1; [0x63fe] = 0x61; [0x63ff] = 0x20;     // 223.320 s
         step(1); show();                            // 6 retraces
0x1ed42: [0x5dff] = 0;                               // 223.406 s: the next tick plays row 0x20 of order 0x61, the last note
         more pictures, the fade of the palette
0xe93:   call 0x6316;                                // 231.430 s, during row 0x27: r45 = 0 and the reset 0x4618: the sound ends at once, without a fade
```

Part 14 ends when the music reaches 61:00 (row 0 of order 0x61, program time 219.611 s), and all waits of the end part count retraces, of 17.35 ms in part 14's 320x255 mode. So the pause always falls in row 5 or close to it, and the slow ticks of tempo 64 stay after the jump.

**What the parts can read**: they get the address of [0x63fe] and read relative to it: +0 order, +1 row (one more than the row that plays: 1..64; 0 before the first row; after row 63 it stays 64 until the next order's first row), +6 speed, +7 ticks left until the next row (2, 1 at speed 2), +8 "started", +9 tempo. The capture shows that no part writes them.

[0xf04] and [0xf05] get a copy of order and row before the row number goes up (for 0xc2b, "has the music reached ah:al", which nothing in main calls). The help program's leftover at 0x123f (key n: order 0x36) and the routine 0x6edd that prints the pattern are not called either.

## 9. The checks

`fashion/remake/tools/test_music.cpp FASHION.EXE dump/full` compares the port with the capture of the whole program:

| what | result |
|---|---|
| registers | all 149,732 lines of `full.gus` are the same: finding the card, the resets, the start, 12,802 ticks and the last reset |
| interrupts | 12,802, each at most 0.385 ms from the capture's instant |
| card memory | 1,048,576 bytes, all the same as `full.dram` |
| positions, `full.ticks` | order, row and ticks left are the same in 15,630 of 15,639 refreshes; in 4 more the tick is within 0.3 ms of the refresh's end, and 5 were noted while the program was inside the player's interrupt, between two values |
| positions, `full.clock` | the same in 10,504 of 10,561 lines; in the other 57 the tick is within 0.3 ms |

The instants of the end part's pause, jump and resume are known to one refresh (17 ms); between which two ticks they fall is certain. Which tick the pause falls before depends on the refresh's phase: it has 9 ticks left here and 8 in the run that starts at part 14.

`models/music/parts.py` compares it with the runs that start at a later part (`dump/p/p05` to `p14`, which reach the end part's row 0x26 with its pause, jump and resume): 130,774 lines from the start of the player on, and all are the same except 382 frequencies of voices that have not started. Those come from starting in the middle of the song: a channel slides before its first note, and the original reads its frequency table outside its ends. They are silent. `dump/p/pend.gus` (the end part alone, on into order 0x62): its 1,931 lines are the same.

`models/music/fuzz.py` plays random modules with the original's code in unicorn and with the port: 490 modules of 300 ticks, 5,687,549 lines, no difference. They have every effect and volume column value, so this covers what the song does not use. One thing is evened out: a slide past the ends of the frequency table reads other memory in the original, and the nearest entry in the port. The song never gets there.

What cannot be exact: the sound of the card itself. The voices are rendered at the output rate with linear interpolation instead of at 44,100 frames per second, the pan law (left (15 - p) / 15, right p / 15) is the model that the other remakes use, and there is no recording of the original to compare with. On a real machine the time between the start of the player and the first row depends on how long the parts take to load; the remake has the capture's.
