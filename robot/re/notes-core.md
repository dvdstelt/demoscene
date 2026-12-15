# Scope "core": main, the start-up tables, the retrace timer, the clocks, the text printer and its font

Routines: main 0x3a725 (prompts 0x3a689 / 0x3a653, DOS print 0x3a62d, black palette 0x3a713, buffers 0x3a474, music start 0x3a6dc), the keyboard handler 0x3fc70 (install 0x3fce1, restore 0x3fd0a), the start-up tables 0x3a51a with 0x3a0e7 and 0x3a259 / 0x3a18f, the retrace timer (seven copies of okean's), the parts' main loops and callbacks as far as they concern the clocks, the fake music clock, the shared text printer 0x3a304 with der piipo's font 0x23fa and its glyph table 0xbb3a.

Addresses are code32 offsets (file offset in `unpacked/religion.bin` = 0xec0 + address; linear in the emulator and the snapshots = 0x8fc0 + address). "Refresh k" = screen refresh k, "record k" = record k of `full.frames` (taken at the end of refresh k), "line" = scan line of a refresh: **mode A** (320x200 chained) has 524 lines of 808 dots, vertical retrace at lines 442..443; **mode B** (320x240 mode X) has 527 lines of 800 dots, retrace at lines 490..491. "Callback n" = the n-th call of a part's retrace callback; F = the refresh of a part's first callback; X = the refresh in which a part's main loop leaves. Positions are order:row in hexadecimal, as in PARTS.md (decimal where marked). Parts are named by their entry: 0x5b4bc (part 1, particles), 0x5e143 (2, tunnel), 0x63069 (3, voxel), 0x61640 (4, greetings), 0x675a5 (5, smooth tunnel), 0x6a942 (6, credits), 0x6b3a4 (7, "orange" relief). Scripts and outputs are in `models/core/` (README there).

Verified:

| what | how | result |
|---|---|---|
| the seven timer copies | `find_timers.py`: each 0x13c bytes against okean's 0x14be0 copy (KORSO2.EXE) | byte-identical apart from relocated addresses and the callback pointer |
| start-up tables | `tables.py`: regenerated from the formulas of section 2, compared with the snapshot where main calls 0x5b359 | equal: the ramp 0x39a0a, the spot map `[0xbbc8]` and its copy `[0xbbf0]`, the cosine table 0xbc00, the tunnel table `[0xbbc4]` in plane order, the mirrored texture `[0xbbdc]`, the font shifted by 6 |
| event-log runs | `run_core.py` (a copy of `run_robot.py` with an event log), each part from its snapshot to the next part; `check_runs.py` | every `.ticks` record equal to `full.ticks` (all columns but the EIP); from a snapshot the GUS timer interrupts come at the times of `full.gus` to the microsecond (the run from program start, p0, is 0.4 ms earlier: only used for the set-up) |
| callbacks | `clock.py` | one callback per refresh at line 442.00..442.03 (mode A) or 490.00 (mode B) in every part, except refresh 3038 (section 5.2) |
| which frame each record shows | `clock.py --table` writes `record_clock.txt` | every record of the seven parts; misses of the retrace explained (a GUS handler across the retrace, or a draw that ended after it) |
| the refresh grid | `grid.py` | all record start times from one recursion (section 5.1), within 1 microsecond |
| the time of every music row | `rows.py` writes `rows.txt` (4,266 rows) | the position at the end of every refresh agrees with `full.ticks` in all 14,645 records with music |
| captions | `printer.py` (a model of the printer, all strings of section 6) | every caption pixel equal in every record: part 1 3,954 records, part 2 451 (1,314 with no caption), part 4 1,853, part 5 1,758, part 6 848; no mismatch |
| part 1's caption fade | `fades.py` replays it from the callbacks | the record ranges of section 6.1 |

---------------------------------------------------------------------------------------------------------------

## 1. main 0x3a725

```c
void main(void)                                       // 0x3a725
{
    sti();
    kbd_install();                                    // 0x3fce1
    prompt_sound();                                   // 0x3a689 (below); Esc sets esc = [0xbbfc] = 1
    if (esc) goto quit;
    for (i = 0; i < 13; i++) {                        // 0x3a73d..0x3a7f1, still in text mode (70.09 Hz)
        while (!(inb(0x3da) & 8)) ;  while (inb(0x3da) & 8) ;
    }
    prompt_loop();                                    // 0x3a653 (below)
    int10(0x0013);                                    // [0xe0] = 0x13; int 33h with AL = 0x10
    black_palette();                                  // 0x3a713: DAC index 0, 768 zeros
    alloc_buffers();                                  // 0x3a474 (below)
    if (no_memory) goto no_mem;                       // [0xbbfe] == 1
again:                                                // 0x3a81c
    tables();                                         // 0x3a51a (section 2)
    memset32([0xbbd0], 0, 0xc000);                    // [0xbbd0], [0xbbd4], [0xbbd8]
    setup_5b359(); setup_6aff0(); setup_62fad();      // part 1's points, part 7's light map, part 3's maps
    music_start();                                    // 0x3a6dc (below)
    black_palette();
    row = 0; row_word = 0; order = 0; pattern = 0;    // [0x3d982], [0x3d983], [0x3d985], [0x3d986]
    mode_A(); memset32(0xa0000, 0, 0x4000);
    part_5b4bc();                                                         if (esc) goto quit;
    black_palette(); mode_B(); map_mask(0xf); memset32(0xa0000, 0, 0x4000);
    if (esc) goto quit;
    [0xaec] = 0x3e80;                                 // the printer's target: row 200 of 240
    part_5e143();                                                         if (esc) goto quit;
    map_mask(0xf); memset32(0xa0000, 0, 0x4000);
    outb(0x3c8, [0x39709]); outsb(0x3c9, 0x3970a, 768);                 // part 3's palette, at full brightness
    part_63069();                                                         if (esc) goto quit;
    black_palette(); map_mask(0xf); memset32(0xa0000, 0, 0x3fff);        // (the last dword is not cleared)
    mode_A(); crtc_start(0);
    part_61640();                                                         if (esc) goto quit;
    black_palette(); mode_B(); map_mask(0xf); memset32(0xa0000, 0, 0x4000);
    memcpy32([0xbbc8], [0xbbf0], 0x4000);             // restore the spot map (parts 4 and 6 overwrite its upper half)
    part_675a5();                                                         if (esc) goto quit;
    map_mask(0xf); memset32(0xa0000, 0, 0x4000);
    while (!(inb(0x3da) & 8)) ;  while (inb(0x3da) & 8) ;                // one retrace
    mode_A(); crtc_start(0); map_mask(0xf);
    part_6a942();                                                         if (esc) goto quit;
    memset32(0xa0000, 0, 0x4000);
    part_6b3a4();
    if (!esc) { order = 0; row = 0; }
quit:                                                 // 0x3b120
    if (gus) { player_stop(); gus_driver_exit(); }    // 0x3ed87 (call [0x3d964], [0x3d987] = 0), call [0x3d95c]
    if (!esc && looping) goto again;                  // [0xdc02] == 1
    memset(0xdc03, 0, 0x2ab04);                       // wipe the module (174,852 bytes) from memory
    int10(0x0003);
    kbd_restore();                                    // 0x3fd0a
    pmode_exit();                                     // jmp 0x3f3
no_mem:                                               // 0x3b177
    int10(0x0003); kbd_restore();
    dos_print("more memory! I need more memory! get me something to eat!$");   // 0x39b55
    pmode_exit();
}
```

The set-ups and the parts are called with `push cs; call` and return with a near `ret`: 4 bytes stay on the stack per call (40 per pass), harmless. "esc" is `[0xbbfc]`: set by the first prompt or by a part's exit test when the Esc key is held (`[0x3fa59]` == 1, tested once per frame next to the exit condition); the part then returns and main goes to `quit` without looping. "gus" is `[0xbbfd]`.

### The prompts

```c
void dos_print(const char *s)                         // 0x3a62d: eax = code32 address of a '$'-terminated string
{
    u32 lin = s + [0x18];                             // code32 base
    [0xe8] = lin >> 4; [0xd8] = lin & 15; [0xe1] = 9; // DS:DX, AH = 9 in PMODE's real-mode register image
    int33(0x21);                                      // DOS print string
}
void prompt_sound(void)                               // 0x3a689
{
    dos_print("1. gus\r\n2. sb/nosound\r\nesc for weenies\r\n$");        // 0x39b0a
    for (;;) {                                        // polls the table of held keys (no BIOS, no buffer)
        if (held[0x02]) { gus = 1; return; }          // '1': [0x3fa5a]
        if (held[0x03]) { gus = 0; return; }          // '2': [0x3fa5b]
        if (held[0x01]) { esc = 1; return; }          // Esc: [0x3fa59]
    }
}
void prompt_loop(void)                                // 0x3a653
{
    dos_print("\r\n1. no looping\r\n2. yes looping\r\n$");               // 0x39b33
    for (;;) {
        if (held[0x02]) { looping = 0; return; }      // [0xdc02]
        if (held[0x03]) { looping = 1; return; }      // no Esc here
    }
}
```

Both prompts test keys that are held at that moment, 13 retraces (0.19 s) apart: a "1" held through both answers both. The capture's run holds "1" from 0.02 to 0.40 s (`run_robot.py --keys`): GUS, no looping; the second prompt and mode 13h come at record 13 (0.1986 s).

### The keyboard handler 0x3fc70

`kbd_install` (0x3fce1) saves PMODE's IRQ 1 vector (`[0x3fa50]`, service [0x28]), sets 0x3fc70 (service [0x2c]) and installs PMODE's real-mode pass-up (0x346 with edi = 0x3fb5b, previous vector in `[0x3fa54]`); `kbd_restore` (0x3fd0a) undoes both (0x388 with `[0x3fa54]`, then `[0x3fa50]`).

```c
void irq1(void)                                       // 0x3fc70
{
    u8 c = inb(0x60), sc = c & 0x7f, make = !(c & 0x80);
    held[sc] = make;                                  // [0x3fa58 + sc]
    sticky[sc] |= make;                               // [0x3fad8 + sc]
    if (make) {
        int shift = held[0x2a] | held[0x36];          // [0x3fa82], [0x3fa8e]
        u8 a = ascii[sc + 128 * shift];               // 0x3fb70 (unshifted), 0x3fbf0 (shifted)
        if (a) { [0x3fb58] = a; [0x3fb5a] = 1;
                 [0x3fb59] = held[0x1d] << 2 | held[0x38] << 1 | shift; }   // ctrl, alt, shift
    }
    outb(0x20, 0x20); sti(); iretd();                 // no E0 prefix handling, no BIOS chain
}
```

Only `held[]` is used (prompts and the parts' Esc test). The routines 0x3fd22 (get a key) and 0x3fd39 (clear the tables) are never called.

### The video modes

`mode_A()` and `mode_B()` are inline register writes (0x3a86d.., 0x3a9f4.., 0x3ac.., 0x3ae.., 0x3b0..; listed by `outs.py`). Both first clear CRTC 0x11 bit 7 (write protect).

| register | mode A (before parts 1, 4, 6) | mode B (before parts 2, 5) |
|---|---|---|
| misc output 0x3c2 | 0x63 (25.175 MHz, 400-line sync polarity) | 0xe3 (25.175 MHz, 480-line polarity) |
| CRTC 0x00..0x09 | 60 4f 50 82 54 80 0a 3e 00 41 | 5f 4f 50 82 54 80 0d 3e 00 41 |
| CRTC 0x10..0x17 | ba 8c 8f 28 40 90 08 a3 | ea ac df 28 00 e7 06 e3 |
| sequencer | 1 = 01, 3 = 00, 4 = 0e (chain 4) | 1 = 01, 4 = 06 (unchained; 3 not written) |
| graphics | 5 = 40, 6 = 05 | 5 = 40, 6 = 05 (written twice); map mask 0x0f |
| result | horizontal total 101 characters = 808 dots, vertical total 524, retrace 442..443, display 400 lines (200 rows doubled), CRTC 0x14 = 0x40 dword mode: 320x200 chain-4 at 25.175 MHz / (808 x 524) = **59.4603 Hz** | 800 dots, 527 lines, retrace 490..491, display 480 lines (240 rows doubled), byte mode: 320x240 mode X at 25.175 MHz / (800 x 527) = **59.7130 Hz** |

Mode A is mode 13h with one more character per line and 524 lines (close to the 525 of the 480-line mode) of which 400 are shown: all seven parts run at about 60 Hz. Before parts 4 and 6 main also sets the CRTC start address to 0 (0x0c / 0x0d); mode B parts write their own start addresses.

### The buffers 0x3a474

```c
void alloc_buffers(void)                              // 0x3a474
{
    u32 a = getmem_high(0x1a0000);                    // PMODE 0x2b9; carry: no_memory = [0xbbfe] = 1
    a = (a | 0xffff) + 1;                             // 64 KB aligned (an aligned block loses 64 KB)
    [0xbbf0] = a; [0xbbf4] = a + 1 * 0x10000; [0xbbf8] = a + 2 * 0x10000; [0xbbe0] = ...; [0xbbe4]; [0xbbc8];
    [0xbbdc]; [0xbbcc]; [0xbbd0]; [0xbbd4]; [0xbbd8]; [0xbbe8]; [0xbbec] = a + 12 * 0x10000;   // 64 KB apart
    [0xbbc4] = [0xbbec] + 0x80000;                    // [0xbbec] gets 512 KB (part 3's projection table)
}
```

In the capture a = 0x110000, `[0xbbec]` = 0x1d0000, `[0xbbc4]` = 0x250000. `[0xbbc4]` has between 320 and 384 KB left in the 1.625 MB block; the tunnel table uses 0x2f400 bytes of it.

### music_start 0x3a6dc

With a GUS: volume `[0x3d99c]` = 0; 0x3f145 (detection), 0x3f15f (copies the driver table to 0x3d954), call `[0x3d958]` (GUS init), 0x3ed97 with esi = 0xdc03 (the module: upload and tables, interrupts off), 0x3ed20 (start: speed countdown 1, row 0x3f = break row, order 0xff, so that the first tick would play 0:00). Main then sets row, row word, order and pattern counter to 0, which **skips row 0:00**: the first tick increments the row and plays 0:01 (section 5.5). Without a GUS nothing is started; the parts call their own AdLib routines (the `[0xaf8]` generator `x = ror16(x + 0x9d, 7) ^ 0x9d`) and step the fake clock (section 4.2).

### Looping

With "2. yes looping" main runs 0x3a51a and the three set-ups again after part 7 and plays everything again. 0x3a51a shifts the font left by 6 a second time: every font byte becomes 0, so **the second pass has no text**. The parts' variables (fades, list pointers, generator states, the fake clock's `[0xbbac]`) are not reset; part 1 sets the pattern counter to 1 again and the music restarts (0x3a6dc).

---------------------------------------------------------------------------------------------------------------

## 2. The start-up tables (0x3a51a, 0x3a0e7, 0x3a259)

```c
void tables(void)                                     // 0x3a51a
{
    memset32([0xbbc4], 0, 0xbd00);
    for (y = 0; y < 256; y++) for (x = 0; x < 256; x++)          // [0xbbdc]: the texture, doubled and mirrored
        [0xbbdc][256 y + x] = tex[64 * (F(y) >> 1) + (F(x) >> 1)];   // tex = 0x38708, F(i) = i < 128 ? i : 255 - i
    tunnel_table();                                   // 0x3a259
    spot_map();                                       // 0x3a0e7
    for (i = 0; i < 0x9740; i++) font[i] <<= 6;      // 0x23fa: levels 0..3 -> 0x00, 0x40, 0x80, 0xc0
    reorder_planes();                                 // 0x3a5d7: [0xbbc4] (320x200 words) in mode X plane order:
                                                      //   plane p = pixels p, p + 4, ..., 16,000 words each; built in
                                                      //   [0xbbcc] (runs 128,000 bytes into [0xbbd0]), copied back
    memcpy32([0xbbf0], [0xbbc8], 0x4000);             // a copy of the spot map
}
```

**The ramp 0x39a0a and the spot map `[0xbbc8]`** (0x3a0e7):

```c
// ramp: 256 bytes, built with finite differences (v = 0, d1 = 0, d2 = 3000, d3 += 6 per step)
//   ramp[i] = min(255, E(i) >> 22) >> 2,   E(i) = 1500 i (i - 1) + i (i - 1) (i - 2) (i - 3) / 4   (0 below i = 77)
for (y = -128; y < 128; y++) for (x = -128; x < 128; x++) {
    n = max(1, ceil(sqrt(x * x + y * y)));            // by subtracting odd numbers
    [0xbbc8][256 * ((y + 128 + (x < 0)) & 0xff) + x + 128] = ramp[(256 - n) & 0xff];   // left half one row down
}
```

A bright round spot (ramp 0..63, quartic falloff) centred in a 256x256 map; the left half is shifted down by one row. Used only by part 5 (0x67508). Parts 4 and 6 use `[0xbbcc]` - 0x8000 and `[0xbbd0]` - 0x8000 as buffers and so overwrite the upper half of `[0xbbc8]`; main restores it from `[0xbbf0]` before part 5.

**The cosine table 0xbc00 and the tunnel table `[0xbbc4]`** (0x3a259, 0x3a18f):

```c
// 4096 signed words, a recurrence in 64-bit integers keeping the low 32 bits:
//   t0 = 0x1000000, t1 = 0xffffec, t[n] = ((t[n-1] * 0xffffec) >> 23) - t[n-2];   cos[n] = t[n] >> 14
// period 4069.21 entries (not 4096), amplitude 1024 drifting to -1050 at the end
for (n = 1; n <= 625; n++) {                          // rings from the inside out
    u = (0x1e00 / (((n - 1) >> 1) + 19)) & 0xff;      // [0xdc01]: depth (256 and more, wrapped, for n <= 24)
    acc = n << 8;
    for (k = 0; k < 2048; k++) {                      // a = 2k
        y = ((n * cos[2k]) >> 12) + 100;              // (>> 11 then >> 1)
        x = ((n * -cos[(2k + 0x400) & 0xfff]) >> 11) + 160;
        if (inside and the pixel is still free)       // occupancy map at [0xbbc4] + 0x1f400: the first ring wins
            [0xbbc4][320 y + x] = (u + (acc >> 24)) & 0xff | ((acc >> 16) & 0xff) << 8;
        acc += 0x2000;
    }
}
```

An ellipse per ring (x radius n/2, y radius n/4 pixels), low byte = depth, high byte = angle (254.3 parameter steps per turn because of the cosine's period; the x index's wrap closes the turn, so there is no seam: notes-tunnels.md section 0.1). Built in a temporary 0x4000-byte buffer (main saves `[0xbbcc]` and `[8]`). Used by part 2 (0x5e1da halves the low byte), part 5 and part 7 (0x6b2cc, 0x6b5f8); details in notes-tunnels.md. The cosine table and the ramp are used only by these set-ups.

**The 64x64 texture 0x38708** is data in the file (4,096 bytes, values 0..141, 128 distinct, edges not tileable), not generated by any code: a grey stone surface with dark cracks, digitised or painted. 0x3a51a mirrors it four ways into the tileable 256x256 `[0xbbdc]` (`tex256.png`). Only part 3's set-up reads it (0x62f86, with the height map `[0xbbe4]` and the shade table `[0xbbe8]`; notes-voxel.md). The palette at 0x3970a (DAC start index at 0x39709) is part 3's (0x63025, 0x63074).

---------------------------------------------------------------------------------------------------------------

## 3. The retrace timer

Each part has its own copy of okean's timer (okean/re/notes-core.md section 2: install, restore, measure, IRQ 0 handler, real-mode stub; 0x13c bytes). `find_timers.py` compares the seven copies with okean's 0x14be0 copy: no byte differs except relocated addresses and the callback pointer.

| copy (callback pointer) | part | callback | install (+0xc) | restore (+0x60) | measure (+0x87) | count load (+0xcc) | IRQ 0 handler (+0xd8) | count word (+0x12d) |
|---|---|---|---|---|---|---|---|---|
| 0x3fd60 | 0x5b4bc | 0x5ba32 | 0x3fd6c | 0x3fdc0 | 0x3fde7 | 0x3fe2c | 0x3fe38 | 0x3fe8d |
| 0x5bc60 | 0x5e143 | 0x5eaa9 | 0x5bc6c | 0x5bcc0 | 0x5bce7 | 0x5bd2c | 0x5bd38 | 0x5bd8d |
| 0x61b00 | 0x63069 | 0x631b4 | 0x61b0c | 0x61b60 | 0x61b87 | 0x61bcc | 0x61bd8 | 0x61c2d |
| 0x5ed70 | 0x61640 | 0x6193d | 0x5ed7c | 0x5edd0 | 0x5edf7 | 0x5ee3c | 0x5ee48 | 0x5ee9d |
| 0x63350 | 0x675a5 | 0x67e4c | 0x6335c | 0x633b0 | 0x633d7 | 0x6341c | 0x63428 | 0x6347d |
| 0x68100 | 0x6a942 | 0x6ac37 | 0x6810c | 0x68160 | 0x68187 | 0x681cc | 0x681d8 | 0x6822d |
| 0x6ad20 | 0x6b3a4 | 0x6b67e | 0x6ad2c | 0x6ad80 | 0x6ada7 | 0x6adec | 0x6adf8 | 0x6ae4d |

The copies do not sit in their parts' order (part 3 uses the copy at 0x61b00, part 5 the one at 0x63350); the IRQ 0 vectors in `full.log` confirm the handler column.

In short: install sets the IRQ 0 handler and a one-shot PIT count of 0x4100 (never reached); measure turns interrupts off, waits for the next retrace start, counts one refresh with the PIT, sets count = measured - 192 PIT ticks, waits for the end of the following retrace and loads the count (interrupts on again). The handler adds 1 to the count (or subtracts 7 if it arrives inside the retrace), busy-waits for the retrace start with interrupts off, reloads the PIT and calls the callback. In the capture the count is 19,874 PIT ticks in mode A (16.818 ms - 161 µs) and 19,789 in mode B; the first IRQ comes about 5 lines before the retrace and creeps 1 tick (0.84 µs) later per refresh, so **the callback runs at the start of the vertical retrace, line 442 (mode A) or 490 (mode B)**, once per refresh. Every part calls install and measure back to back.

---------------------------------------------------------------------------------------------------------------

## 4. The parts' main loops

```c
void part(void)
{
    set-up (tables, the first palette);
    timer_install(); timer_measure();
    do {
        wait for the retrace start, then its end (line 444 / 492);      // the callback of this refresh has run
        draw the frame; caption (printer 0x3a304); palette; show it (copy, direct draw, or start address);
    } while (!exit_condition() && !held[Esc]);      // the order of these steps differs per part (table)
    timer_restore();
}
```

| part | mode | loop | the frame | DAC written | exit test | exit condition (pattern `[0x3d986]`, row word `[0x3d983]`) |
|---|---|---|---|---|---|---|
| 0x5b4bc | A | wait 0x5b526, printer 0x5b56b (`[0xaf4]` = 0), palette, particles into `[0xbbcc]`, blend copy to A0000 from 0x5b977 (rows 0..179, then 180..199 ORed with the caption) | blend copy in the next refresh, from line 90..354 (median 118) to 151..416 (median 181) | after the wait | 0x5b9e6, after the copy | >= 0x13, or >= 0x12 and row >= 0x3d (12:3d) |
| 0x5e143 | B | draw into the back page from 0x5e239 (palette first), printer 0x5e9dc, start address, wait, rotate the three pages | start address written at line 272..454 (median 277; 5 to 95 %) of the next refresh, latched at its retrace | at the start of the draw | 0x5ea5d, right after the wait (line 492) | >= 0x1b, or >= 0x1a and row >= 0x3e (1a:3e) |
| 0x63069 | B | draw from 0x63073, own pages `[0x62228..0x62230]`, wait 0x63110 | as part 2, start address at line 57..351 (median 183) | at the start of the draw (0x3970a scaled by `[0x61c44]`) | 0x63168, after the wait | >= 0x23, or >= 0x22 and row >= 0x21 (22:21) |
| 0x61640 | A | wait 0x616ed, palette and DAC, draw, copy 0x618b5..0x618fc | copied at lines 25..93 of the next refresh (to 356 at most) | after the wait | 0x6190c, after the copy | >= 0x2b (2b:00) |
| 0x675a5 | B | wait 0x676be, draw, printer 0x67dde, start address | start address written at line 302..471 (median 310) of the next refresh | after the wait | 0x67e1b, after the start address | >= 0x33 (33:00) |
| 0x6a942 | A | as part 4 (wait 0x6a9ef, copy 0x6ab94..0x6abdb) | lines 25..93 of the next refresh | after the wait | 0x6abeb, after the copy | >= 0x37, or >= 0x36 and row >= 0x3a (36:3a) |
| 0x6b3a4 | A | wait 0x6b3e8, palette and DAC, height field 0x6b205, direct draw into A0000 + 0x24 from 0x6b5eb | the direct draw runs from about line 510 of the next refresh to line 75 of the one after: one frame per two refreshes | after the wait | 0x6b64d, after the draw | master volume `[0x3d99c]` == 0 |

### 4.1 Callbacks and the music volume

Every callback advances the part's animation state by one step (details in each part's notes). Two callbacks also drive the music's master volume `[0x3d99c]` (0..63):

- part 1 (0x5ba32): every 8th callback (`[0x3feb4]` wraps at 8) the volume goes up by 1 until 63: the music fades in over 504 callbacks (8.5 s) from the start (music_start sets it to 0);
- part 2 (0x5e143) sets the volume to 63 at its start (part 1's fade-in has reached it long before);
- part 7 (0x6b67e): from pattern 0x3f, every second callback `fade` `[0x6cc36]` drops by 1 (from 512) and the volume is set to fade >> 3; the part leaves when the volume is 0, 1,010 callbacks after the first callback of pattern 0x3f (notes-texts.md section 12). Part 7 sets the volume to 63 at its start.

### 4.2 The fake music clock (no GUS)

Every callback ends with the same code (here from part 1, 0x5bc09):

```c
if (!gus) {                                           // [0xbbfd] != 1
    acc += 0x40;                                      // [0xbbac], shared by all parts, never reset
    if (acc >= 0xe5) {
        acc -= 0xe5;
        row_word = (row_word + 1) & 0x3f;             // [0x3d983]
        if (row_word == 0) pattern++;                 // [0x3d986]; the order and row bytes are not touched
    }
}
```

64 rows per 229 callbacks: one row per 3.58 callbacks, 16.6 rows per second in mode A and 16.7 in mode B, against 17.36 with the GUS (3 ticks of 19.2 ms per row): without a GUS the intro runs about 4 % slower. The remake follows the GUS case.

---------------------------------------------------------------------------------------------------------------

## 5. The clocks

### 5.1 The refresh grid

- Program time 0 = the start of refresh 0. The refresh length depends on the mode the refresh ends in: text mode and mode 13h 14.268 ms (70.086 Hz, records 0..210), **mode A 16.817954 ms, mode B 16.746773 ms**. Refresh k + 1 starts one length of record k's mode after refresh k: `grid.py` reproduces all start times of `full.ticks` from refresh 211 (3.010573 s) within 1 µs.
- Main switches the mode inside a refresh: 13h to A at 211 line ~387 (of 449), A to B at 4168 line 171 and 9456 line 93, B to A at 7594 line ~492 and 11217 line ~492. **In the emulator the refresh in which the CRTC timing changes takes the new mode's whole length** (its end and its line numbers are recomputed from the new registers; the line jumps, e.g. 93.47 to 94.41). A real VGA keeps counting lines: the old line length up to the switch, the new one after it, up to the new vertical total. The difference is L x (808 - 800) dots for a switch at line L (at most 0.16 ms, for the switches at line ~492), and for 13h to A 0.12 ms; no retrace is gained or lost (the switches from B to A come after both modes' retrace lines). The misc register changes the sync polarity (400-line / 480-line), which a monitor may answer with a short resync; the screen is black at every switch (section 5.4).
- Records: **record k is video memory, the latched start address and the DAC at the end of refresh k** (line 524 or 527). The `full.ticks` time column is the start of refresh k; position and tick count are read at its end.

### 5.2 Callbacks

Part p's callback c runs in refresh F_p + c - 1 at line 442.00..442.03 (mode A) or 490.00 (mode B), one per refresh, from F_p to the part's end, in all seven parts; with one exception: **in refresh 3038 (part 1, 50.57 s) there is no callback.** The PIT interrupt was due at the retrace start (line 442.0) but the IRQ 0 handler only started at line 448.2, 0.2 ms (one emulation quantum) late, after the retrace; it saw no retrace (count + 1) and busy-waited, interrupts off, for the next retrace start (3039 line 442), holding the GUS timer interrupt due at 50.5745 s until then (served 50.5859 s). The main loop also missed that retrace (record 3039 repeats 3038). On a real PC the interrupt is taken within a microsecond and the handler finds the retrace (count - 7): this is an emulator artefact (the interrupt is delivered at the end of a quantum in which the polling loop had been fast-forwarded). From refresh 3038 on, part 1 has done k - F callbacks by the end of refresh k instead of k - F + 1, one behind the real-hardware rule; `record_clock.txt` gives the capture's counts. The remake uses one callback per refresh.

### 5.3 Which frame each record shows

A frame drawn after the retrace wait of refresh j uses state c(j) = the callbacks done by then (the callback of j included); `record_clock.txt` lists for every record the part, the n of the frame it shows, the n of its DAC, F and d = n - c(k - 1):

- **Mode A parts 1, 4, 6** (copy after the wait): the frame drawn after the wait of refresh k - 1 is copied in refresh k (lines 25..416), so **record k shows n = k - F** (one callback per refresh); the first frame (n = 1) is record F + 1; records up to F show the previous content (black, section 5.4). **The DAC of record k already holds the palette of frame n + 1**: it is written right after the wait of refresh k, during the vertical blank, and the copy of frame n + 1 follows in refresh k + 1. On a monitor, refresh k + 1 shows frame n + 1 with its own palette except in the top rows: the copy overtakes the beam at about row 15 in parts 4 and 6 (copy at lines 25..93) and about row 70 in part 1 (lines ~118..181); above that row frame n is still on screen. The record pairs the image with the next palette (notes-texts.md section 8).
- **Mode B parts 2, 3** (draw first, wait last): the first frame (n = 0) is drawn before the first callback and latched at the retrace of F; **record k shows n = k - F** from record F on. Part 5 waits first: record k shows n = k - F from F + 1 (n = 1). In mode B the record is exactly what the monitor shows in refresh k + 1 (page flipping: the start address is latched at the retrace start). The DAC is written at the start of each draw, i.e. after the wait of refresh k: **record k (and the screen in refresh k + 1) shows frame n with the palette of frame n + 1**, a property of the original.
- **Part 7** (direct draw, one frame per about 1.3 refreshes of work): frames are drawn every second refresh (56 times every third); the draw that starts after the wait of refresh j writes video memory from about line 510 of j + 1 to line 75 of j + 2, so **record j + 1 shows the new frame's top rows over the old one (torn, 1,164 records) and record j + 2 the whole frame** (d = -1 or -2, -3 after a long draw). The DAC changes in refresh j, two records before the frame is complete.
- **Missed retraces**: a refresh in which the main loop does not see the retrace (its wait loop does not run between line 442 and 444, or 490 and 492) draws no frame: the record repeats the previous one (d = -1 at the next record, then back to 0; the state c of that refresh is never drawn). All are explained:

  | part | records with d = -1 | GUS handler across the retrace | draw ended after the retrace |
  |---|---|---|---|
  | 0x5b4bc | 63 | 63 | 0 |
  | 0x5e143 | 172 | 99 | 35 |
  | 0x63069 | 114 | 109 | 2 |
  | 0x61640 | 70 | 71 | 0 |
  | 0x675a5 | 206 | 82 | 52 |
  | 0x6a942 | 26 | 26 | 0 |
  | 0x6b3a4 | (30 Hz) | 83 | 1,334 |

  (In mode B a slow draw delays its page by one refresh, so one miss gives two records with d = -1.) The GUS case: the player's timer interrupt handler sends its EOI, enables interrupts and waits inside the interrupt for volume-ramp interrupts of the GUS before it starts new notes (`full.gus`: one `irq t`, then up to 7 `irq r` over up to ~8 ms on rows with new notes). The IRQ 0 handler nests in it and the callback still runs at the retrace, but the main loop gets the CPU back only when the GUS handler returns; if that is after the 2-line retrace, the wait loop misses it. They come where a row with new notes starts within a few ms before a retrace. This is frame-rate behaviour of the original at this CPU speed; **the remake draws every refresh with n = k - F**.

### 5.4 Part changes

The exit test runs once per drawn frame at a fixed place in the loop (table in section 4). The part ends at the first test after the tick that plays the exit row; main then switches the mode if needed, clears video memory and calls the next part, whose set-up runs before `timer_install`; `timer_measure` waits for the next retrace start R0 (in the install refresh if the install comes before the retrace line, else in the next), measures to R0 + 1, loads at the end of that retrace, and the first callback comes at the retrace of **F = R0 + 2**. From the continuous event-log runs (refresh:line; positions hex):

| change | exit row (tick, time, refresh:line) | exit test X:line | next part entered | timer install | load | F | F - X |
|---|---|---|---|---|---|---|---|
| start | first tick plays 0:01 (tick 1, 3.023501 s, 211:403) | (main) | 0x5b4bc at 211:~400 | 211:415 | 212:444 | 213 | |
| 1 to 2 | 12:3d (3466, 69.563305 s, 4168:127.9) | 4168:171.0 | 4168:179.0 | 4168:292.2 | 4169:492 | 4170 | 2 |
| 2 to 3 | 1a:3e (5005, 99.112105 s, 5932:364.4) | **5933**:492.0 (5932 missed: tick 5005's handler, 5.9 ms) | 5933:492.0 | 5933:492.0 | 5935:492 | 5936 | 3 |
| 3 to 4 | 22:21 (6454, 126.932905 s, 7593:503.2) | 7594:492.0 | 7594:493.4 (mode A lines) | 7600:49.9 | 7601:444 | 7602 | 8 |
| 4 to 5 | 2b:00 (8083, 158.228905 s, 9454:431.5) | **9456**:93.5 (9454 missed: tick 8083's handler, 7.5 ms) | 9456:107.0 | 9456:119.6 | 9457:492 | 9458 | 2 |
| 5 to 6 | 33:00 (9619, 187.720105 s, 11215:435.5) | **11217**:356.6 (11215 missed: tick 9619's handler, 6.5 ms) | 11217:493.4 (after one retrace wait; mode A lines) | 11222:498.1 | 11224:444 | 11225 | 8 |
| 6 to 7 | 36:3a (10369, 202.139305 s, 12073:105.2) | 12074:93.5 | 12074:99.7 | 12075:284.8 | 12076:444 | 12077 | 3 |
| end | part 7's volume reaches 0 at callback 2780 (refresh 14856; pattern 0x3f began at tick 11923, 231.976105 s, 13847:159.7) | 14857:68.6 | main stops the GUS, mode 3 at 248.9611 s (refresh 14857) | | | | |

The set-up times (refreshes from entry to install: part 2 0.2, part 3 0, part 4 5.1, part 5 0.02, part 6 5.0, part 7 1.4) depend on the CPU speed (100 M instructions per second in the run); a remake should take F - X from the table. Three of the six exits are one refresh later than the rule without drops would give, because the exit row's own first tick (an order start with many new notes) holds the CPU across the retrace before the test; a remake that wants the capture's part changes to the refresh uses the X of the table (or models the GUS handler's ramp time, notes-music.md).

What the screen shows between X and the first frame (all from `full.frames`):

| records | shows |
|---|---|
| 0..210 | text (the prompts, records 0..12), then black: mode 13h with the black palette from record 13, during main's buffers, tables, the three set-ups (1.00..3.02 s; CPU-dependent) and the music start |
| 211..213 | black (part 1's first frame is record 214) |
| 4168..4169 | black (main's black palette; part 2's first page, n = 0, is record 4170) |
| **5933..5934** | **one flat dark brown, (16, 10, 8) of 63**: main has cleared video memory and written part 3's palette at full brightness (entry 0); part 3's first DAC write (scaled by its fade-in, 0) makes it black at 5935; first frame 5936 |
| 7594..7602 | black (part 4's set-up; first picture 7603) |
| 9456..9458 | black (9458 shows a few pixels at DAC 1; first frame 9459) |
| 11217..11225 | black (first picture 11226) |
| 12074..12078 | black (DAC entry 0 = (0, 0, 1)); 12078 shows the top rows of part 7's first frame, still black (fade 2/512); 12079 the whole frame |
| 14857 | text mode; the program exits |

### 5.5 Music ticks and rows

- The player tick (entry 0x3e24c) runs from the GUS timer 2 interrupt (`irq t` in `full.gus`; the tick count `mtick` of `full.ticks` counts them). In the capture ticks 1..20 come at intervals of **19.84 ms** (62 x 320 µs; 19.48 ms from tick 1 to 2) and from tick 20 on every **19.2 ms** (60 x 320 µs, set at row 1:00): 12,475 of 12,806 intervals are 19.200 ms. 79 pairs of 19.264 / 19.136 ms and a few like them are ticks held by the IRQ 0 handler's retrace poll (interrupts off); the gaps at part starts are listed below. The tick grid, the held and lost ticks and the tempo are in notes-music.md section 8, which agrees with these times.
- **The first tick (3.023501 s, refresh 211 line 403) plays row 0:01**: main's reset of the row after the player's start skips 0:00 (section 1). Order 0 has speed 6 and plays rows 1..3 only (the song breaks to order 1 after row 3); order 1 starts at tick 19; from there every row lasts **3 ticks = 57.6 ms** (3.425 mode A refreshes, 3.440 mode B), an order of 64 rows 3.6864 s. The program stops the music at 43:26 (row 38 of order 0x43), during part 7's fade.
- At the part starts the measure keeps interrupts off from its `cli` to the load (1 to 2 refreshes); the GUS timer interrupt that falls into it is held to the load (part 2: served 69.5916 s, part 3: 99.1664 s; part 5 and part 7 about 1 to 2.5 ms after the load, at the end of the refresh, 158.2822 s and 202.2032 s). At the starts of parts 4 and 6 the emulator served the held interrupt only at the next GUS overflow (127.067305 s, 187.873705 s), and that overflow was **lost**: two served ticks 38.4 ms apart, and the song is 19.2 ms behind the GUS clock from 127.07 s and 38.4 ms from 187.87 s. notes-music.md section 8.2 explains this as an emulator effect (the interrupt is delivered at the end of a quantum): on a PC no overflow is lost in this run, and the song is 2 ticks ahead of the capture's from 187.9 s (part 7's fade starts 2 refreshes earlier). The tick held by the artefact of section 5.2 (tick 2477, due 50.5745 s, served 50.5859 s) is not lost.
- `models/core/rows.txt` lists every row played (4,266): order, row (decimal and hex), the tick, its time from `full.gus`, ticks to the next row, the refresh and line of that time, the part. A tick that comes exactly at the end of a refresh is served after the record (the record is taken first).

### 5.6 Rules for the remake's schedule

1. Refresh grid: refresh 0 at program time 0 (or start the remake at refresh 211); record k's length is the length of the mode it ends in (5.1); parts 1, 4, 6, 7 are mode A, parts 2, 3, 5 mode B; the switch refreshes are X of 1, 3, 4 and 5 (4168, 7594, 9456, 11217 in the capture).
2. Music: tick times from the music model (notes-music.md section 8.1: 19.84 ms up to overflow 20, then 19.2 ms; the held ticks at part starts; the capture's two lost overflows only to reproduce the capture); the row each tick plays from the song, the first tick playing 0:01. With the PC's tick times (none lost) the exit rows from part 6 on come one or two ticks earlier than in the capture and X can move by a refresh; apply rules 4 and 5 to whichever tick times are used.
3. Part 1: F = R0 + 2 with R0 the refresh of part 1's timer install (211 line 415 in the capture, 0.4 ms after the first tick at line 403; both follow main's music start by about 20 ms): F = 213. Callback c of a part at refresh F + c - 1, line 442 or 490; the callback sees the position of the last tick before that time.
4. Part p's end X: the first exit test (once per refresh at the line of the table in section 4: part 1 after its copy, ~181; parts 2 and 3 at 492; parts 4 and 6 at 93.5; part 5 at ~310) after the tick of the exit row; plus one refresh where the capture missed the retrace (parts 2, 4, 5: use the X of the table in 5.4). Part 7's volume reaches 0 at callback c0 + 1009 (c0 = its first callback that sees pattern 0x3f); the loop leaves at the exit test after its next draw (refresh 14857 in the capture, the refresh after that callback), and main stops the music and sets text mode in that refresh.
5. The next part's F = X + (2, 3, 8, 2, 8, 3) for parts 2..7. Records X..F show black except the brown screen before part 3 (5.4).
6. Within a part, refresh k shows frame n = k - F (state after n callbacks) with that frame's own palette (n of the DAC in the capture: n + 1 for parts 1..6, n + 2 for part 7); one frame per refresh in every part, also in part 7 (its animation is per callback).

---------------------------------------------------------------------------------------------------------------

## 6. Text: the strings and when they are shown

All captions are drawn with the shared printer (section 7) in der piipo's font. Strings are stored with a skipped byte in front (the printer starts at `[0xae8]` + 1) and end at the byte 0x01; a list ends where the byte after a 0x01 is 0x02.

### 6.1 Part 1 (0x5b4bc): two captions on rows 180..199

The loop sets `[0xae8]` = 0x4b22b ("You am I") before its first frame; the callback sets 0x4b234 ("See the Robot inside") from pattern 0x0f on. The printer renders into the line buffer every frame (`[0xaf4]` = 0); the blend copy ORs it onto rows 180..199, so the text pixels are indices 64 L + background (L = 1..3, the font level). The caption is visible only through the palette: entry 64 L + i = (base[i] x (64 - b) + 63 b) >> 6 with b = (21 L x f) >> 8, f = `[0x3fec4]` (0..256), stepped in the callback (0x5bb50):

```c
if (pattern >= 0x0b && pattern < 0x0d && f < 256) f += 1;    // 0x5bb43: skipped from 0x0d on
if (pattern >= 0x0d && pattern < 0x0f && f > 0) f -= 2;
if (pattern == 0x0f) [0xae8] = 0x4b234;
if (pattern >= 0x0f && pattern < 0x11 && f < 256) f += 1;
if (pattern >= 0x11 && f > 0) f -= 2;
```

Net: +1 per callback up to 256 in patterns 0b..0c and 0f..10, -2 down to 0 in 0d..0e and from 11 (an odd f would end at -1, a darkening of 1/64 at most). The part 1 model of notes-particles.md section 5, which reproduces every DAC byte of the capture, has the same steps. "You am I" is in the line buffer in records 214..3302, fades in from 0b:00 (refresh 2425) to full at 0c:0a (2680) and out from 0d:00 (2863) to 0 about 128 callbacks later (2991); "See the Robot inside" is in records 3303..4167, in from 0f:00 (3301) to full about 256 callbacks later (3557) and out from 11:00 (3740) to 0 about 128 callbacks later (3868).

### 6.2 Part 2 (0x5e143): the word list on rows 200..219

`[0xae8]` = 0x5dbd9 + `[0x5bda0]` every frame, printed straight into the back page (`[0xaf4]` = 1, `[0xaec]` = 0x3e80: frame rows 200..219). The list at 0x5dbda alternates a phrase and an empty string (52 phrases, `printer.py` prints them with widths and x positions): "human resources", "robot invaders", "evil duplicates", "human facilities", "solar sequences", "robot facilities", "neurologicity", "ancient artillery", "parallax multilingual", "planet earth gone", "afx", "metric system", "plasticity", "australian aboriginals", "tax raises", "french nuclear tests", "chinese war drill", "american ninjas", "AFX", "injection engine", "strained testicles", "agent mulder has died", "what could happen if..", "war zones among us", "civil disorder anywhere", "neural inactivity", "custodian discounts", "rare animal species", "overpolluting cities", "corrupted government", "disrespect of the law", "zone wars", "sixteen innocent kids", "watch me. no brains", "underestimation", "what has this world come", "comet planet hollywood", "erase your mind", "fall behind the curtains", "robot masters", "mass producing of robots", "attacking machines", "innocent victims around", "neutron acid milk kiss", "foresea attractions", "beneathe the waves", "distorted minds", "absorbed thoughts", "stolen visions", "wholesale greediness", "upgradeable robots", "acknowledgementalists" (spellings as in the program).

```c
// callback 0x5eaa9, from 0x5ec3c
if (pattern > 0x12 && row_word != last && advance[row_word]) {   // last = [0x5ce14] (0 at start), advance = 0x5db1a
    last = row_word;
    p = past the next 0x01 after p;  if (the byte after it is 0x02) p = 0;     // p = [0x5bda0]
    if (advance[(row_word + 1) & 63] == 2 && pattern > 0x16) [0x5bd9c] = 0x182;   // the table has no 2: never
}
```

The table 0x5db1a is 1 at rows 0, 1, 2, 3, 6, 7, 10, 11, 12, 13, 18, 19, 22, 23, 26, 27, 28, 29, 32, 33, 34, 35, 38, 39, 42, 43, 44, 45, 50, 51, 54, 55, 58, 59, 60, 61 (decimal): in pairs, so **each phrase is shown for exactly one row (57.6 ms, 3 to 4 records), followed by one row of nothing**, 18 phrases per order, and the list wraps around. The first phrase is shown from the part's first frame (record 4170) until 13:01 (row 13:00 equals `last` = 0, so the first advance is at 13:01); then "robot invaders" at 13:02, "evil duplicates" at 13:06, and so on to "robot masters" at 1a:3c. The caption has the fade W = `[0x5bda4]`: +1 per callback (with the background `[0x5bda8]`) while pattern < 0x1a up to 256, -1 per callback from 0x1a (43/256 at the end); colour = blend of the tunnel colour towards white by (L/3)(W/256)(63/64) (notes-tunnels.md section 1.5).

### 6.3 Part 5 (0x675a5): eight captions, one per order

`[0xae8]` = 0x6725f + `[0x64514]`, printed into the back page at rows 200..219. The list at 0x67260 has nine captions, each stored twice: "float Robot float", "and the Robot floats", "let it float", "it floats back to you", "duplication process", "human robots", "you am I", "you am the Robot", "auralworks".

```c
// callback 0x67e4c, from 0x68048
if (row_word != last && (row_word & 0x1f) == 0) {    // last = [0x64518], 0 at start
    last = row_word;
    p = past the next 0x01 after p;  if (the byte after it is 0x02) p = 0;     // p = [0x64514]
}
W = envelope[row_word];                               // [0x63498] = 0x6661c[row]: 8 r for rows 0..31, 8 (63 - r) for 32..63
```

So each caption is shown for one whole order (its two copies, advanced at rows 0x20 and 0x00), fading in over 32 rows and out over 32 rows (W in steps of 8 per row, peak 248 at rows 31 and 32). Captured: "float Robot float" records 9459..9675 (2b:01..2c:00), "and the Robot floats" 9676..9894, "let it float" 9895..10115 (2d), "it floats back to you" 10116..10335 (2e), "duplication process" 10336..10555 (2f), "human robots" 10556..10776 (30), "you am I" 10777..10996 (31), "you am the Robot" 10997..11216 (32). "auralworks" would come at order 0x33, when the part has ended: it is never shown.

### 6.4 Parts 4 and 6: the greetings and the credits (notes-texts.md section 5)

The same printer and font, rendered with `[0xaf4]` = 0 into a buffer by the page routines 0x61538 / 0x6a83a: eight lines, centred, tops at rows 16 + 21 j, the letters separated by spaces ("A m e n"). Part 4 page 1 (0x61246): Amen, CNCD, Complex, Halcyon, Hirmu, NoooN, Parallax, Stellar; page 2 (0x612bf, from pattern 0x27): Coma, Darkzone, Jamm, Karma, MFX, Sonic Clique, Zuul Desing, Xes. Part 6 (0x6a5da): two empty lines, DUNE, DER PIIPO, LEMMING, an empty line, "the super jazz quartet", an empty line. Captured exactly: part 4 page 1 in records 7603..8578, page 2 in 8579..9455; part 6 in 11226..12073. Their fades are the same palette blend as part 1 (`[0x5eeb8]`, `[0x6824c]`).

### 6.5 Other text on screen

The word "orange" in part 1 (particles gathering into it) and the relief of part 7 come from the 320x200 picture at 0x4b24a (copied to `[0xbbf4]` by 0x5b359; part 7 reads it at 0x6b34a), not from the font or the printer. Parts 3 and 7 print nothing. The prompts and the memory message are DOS text.

---------------------------------------------------------------------------------------------------------------

## 7. The shared text printer 0x3a304 and the font

### 7.1 The font (hand-drawn, two bits per pixel)

- Pixels at 0x23fa..0xbb3a: 22 rows of 0x6e0 (1,760) bytes, one byte per pixel with values 0..3 (coverage levels; 0x9740 bytes). The printer reads rows 0..19; rows 20 and 21 are empty. 55 glyph cells of 32 columns: glyph k at column 32 k.
- Glyph table at 0xbb3a: 55 pairs (character, width in pixels), ending at 0xbba8: A 19, B 12, C 15, D 15, E 12, F 11, G 17, H 16, I 4, J 10, K 14, L 10, M 25, N 17, O 17, P 12, Q 17, R 13, S 13, T 12, U 16, V 17, W 25, X 19, Y 15, Z 17, a 14, b 14, c 11, d 14, e 15, f 9, g 14, h 13, i 4, j 4, k 12, l 4, m 20, n 13, o 15, p 14, q 14, r 9, s 11, t 9, u 13, v 15, w 25, x 15, y 14, z 14, "." 5, 0x84 24 (a glyph "æ"), 0x94 15 ("ø"). Any other byte (the space) advances 8 pixels. æ and ø are not used by any string.
- Metrics: capitals on rows 0..14 (cap height 15), x-height rows 3..14, baseline under row 14, descenders to row 18 (j to 19). The ink usually covers columns 0..w-3 of a glyph of width w: the letter spacing is inside the width.
- Levels: 33,913 pixels 0, 881 at 1, 778 at 2, 3,148 at 3: strokes about 2 pixels wide at level 3 with anti-aliased edges at 1 and 2 (about 1/3 and 2/3 coverage). A geometric sans in the style of ITC Avant Garde (single-storey a), hand-made by der piipo for 320x200 (INFO credits him with the graphics); a redraw candidate.
- main's 0x3a51a shifts every byte left by 6 (levels to 0x00, 0x40, 0x80, 0xc0, the two top bits of an index), once per pass.
- Sheets (not committed): `font_sheet_indexed.png` (the 1760x22 levels), `font_sheet_x4.png`, `font_glyphs.png` (each glyph with its width), `font_levels.png`.

### 7.2 The printer 0x3a304

```c
// in: [0xae8] = string - 1, [0xaf0] = centre (file value 1), [0xaf4] = copy to video memory (file value 1),
//     [0xaec] = target offset in a page, [0xbbb0] = the page (file values 0 / 0x5000 / 0xa000 for [0xbbb0..0xbbb8];
//     part 5 sets 0, 0x4b00, 0x9600)
void printer(void)                                    // 0x3a304, called with push cs; call, returns with retf
{
    memset32(line, 0, 0x640);                         // line = 0xafa: 320 x 20 bytes
    x = 0;                                            // [0xae4]
    if ([0xaf0]) {
        w = 0;
        for (s = [0xae8] + 1; *s != 1; s++) w += glyph(*s) ? width(*s) : 8;
        x = (320 - w) >> 1;                           // arithmetic shift
    }
    for (s = [0xae8] + 1; *s != 1; s++) {
        if (!glyph(*s)) { x += 8; continue; }
        k = index(*s); src = font + 32 k; dst = line + x;
        for (r = 0; r < 20; r++, src += 0x6e0, dst += 320)
            for (j = 0; j < width(*s); j++) dst[j] |= src[j];      // OR: neighbouring glyph cells may overlap
        x += width(*s);
    }
    if ([0xaf4] == 1)
        for (p = 0; p < 4; p++) {                     // mode X: map mask 1 << p, read map p
            for (i = 0; i < 1600; i++) vram[[0xaec] + [0xbbb0] + i] |= line[4 i + p];
        }
}
```

Parts 2 and 5 use the copy to video memory (frame rows 200..219 of the back page); parts 1, 4 and 6 set `[0xaf4]` = 0 and OR the line buffer into their own frame. In every case a text pixel is index 64 L + background, and each part maps palette bank L over background colour i to a blend towards white: **entry 64 L + i = (base[i] (64 - b) + 63 b) >> 6, b = (21 L f) >> 8** with the part's caption fade f (0..256; part 5 per row). Continuous form for the remake: colour = lerp(background, white, (L / 3) (f / 256) (63 / 64)), the font drawn as coverage L / 3 with its anti-aliased edges; no caption is wider than 320 pixels (the widest is 296, "what has this world come").

---------------------------------------------------------------------------------------------------------------

## 8. Shortcuts for the remake to evaluate exactly

- The refresh rates: mode A 25.175 MHz / (808 x 524), mode B 25.175 MHz / (800 x 527); keep them per part (the parts animate per callback, i.e. per refresh).
- One frame per refresh in every part with n = k - F; no dropped frames, no tearing (part 7), no repeated frames. Pair each frame with its own palette (the capture's DAC is one frame ahead, part 7 two).
- The callbacks see the music position at the retrace line; exits and F from section 5.6 reproduce the capture's part changes to the refresh.
- The cosine table 0xbc00 has a period of 4069.21 entries: the tunnel table's parameter spans 254.3 of 256 steps per turn, and the wrap of the x index closes the turn, so the table has no seam; compute the tunnel coordinates from the formula of notes-tunnels.md section 0.1 with float maths.
- The spot map: ramp(256 - ceil(r)) as a continuous function of r = sqrt(x² + y²) (quartic: E(i) above), without the one-row shift of the left half.
- The captions: the font redrawn at high resolution (coverage), the same layout (x0 = (320 - w) >> 1, rows 180..199 / 200..219 of the 200 / 240-row frame, rows 16 + 21 j on the pages), the blend towards white with b = 21 L f / 256 per level.
- The texture 0x38708 is a hand-made picture (a redraw or upscale candidate, notes-voxel.md).

## 9. Open points

- The missing callback at refresh 3038 is attributed to the emulator's quantum (section 5.2; traced in notes-music.md section 8.3); a run with a smaller quantum would confirm it.
- Set-up durations on a 1996 PC (486 / Pentium) are unknown; F - X in the capture comes from 100 M instructions per second.
