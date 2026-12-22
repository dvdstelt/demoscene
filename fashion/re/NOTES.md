# FASHION.EXE: the program

*Fashion* by Logic Design (1st in the PC demo competition at X'96, 1996). Code Jace and Balance, graphics Danny and Lowlife, music Jenkins and Rogue. Everything here is about the release in `fashion/original/`; "The beta" at the end says how the Symposium '96 version differs. All numbers are hexadecimal when they start with 0x.

## File layout

FASHION.EXE is a chain of MZ programs in one file, followed by the demo's data. `unpack.py` takes it apart.

| file offset | what |
|---|---|
| 0x0000..0x06cf | MZ 1, packed with WWPACK: a program runner. It opens its own EXE, hooks int 21h and runs the MZ programs that follow it one after the other: a program's exit starts the next one |
| 0x06cf..0x252b | MZ 2: a small program behind an anti-debug decryptor (int 1 / int 3). It prints nothing and leaves the demo's data alone |
| 0x252b..0xbfbf | MZ 3, packed with WWPACK (compressed data from image offset 0x41, the first byte is a literal without a flag bit): Tran's PMODE kernel (0xea0 bytes, 16 bit) and the 32-bit program (`unpacked/fashion_img.bin`, 164,720 bytes: offset = near pointer) |
| 0xbfbf.. | the overlay: 16 files one after the other |
| end - 0x84.. | the directory: 16 × {file offset, size} (dwords), then the number of files (dword 0x10) |

Every byte of an overlay file is XORed with 0xab. Then it starts with "LZ", the unpacked size (dword) and LZW codes (9 to 12 bits, least significant bit first, 0x100 = clear, 0x101 = end; decoder 0x1db9e). The other signature the loader knows (raw bytes e7 ef) means "only XORed"; no file uses it.

| file | unpacked size | what |
|---|---|---|
| 00 | 564,155 | the music: "Een Vaag Roulerende Mod", with its samples (notes-music.md) |
| 01 | 172,800 | the picture of part "sys" for machines without VESA |
| 02 | 327,680 | the same picture, 640x512 in 256 colours |
| 03..14 | 118,776..907,240 | the twelve parts, a 32-bit program each ("LD" files) |
| 15 | 526,830 | the end part's pictures: 320x256 PCX files one after the other |

## The program

Protected mode with Tran's PMODE. Selectors: 0x08 / 0x10 code and data based at the 32-bit segment, 0x18 data based at 0. `int 33h` with al = the interrupt number is a real-mode interrupt with the register image at 0xc0. Services (near pointers in a table at 0x24..): [0x24] = 0x88c getirqvect, [0x28] = 0x8b2 setirqvect, [0x2c] = 0x8da set a selector's base, 0x391 / 0x3c4 allocate and free a selector, 0x2f1 IRQ mask, 0x9a3 / 0x9c7 getmem, 0x92c print.

Main (0xc41):

1. memory, 0x186d2 opens "fashion.exe" and reads the directory, 0x1833a looks for VESA ([0x18231] = 1), 0x14b1 reads the command line (/H /? /D /S /N /P);
2. asks "Do you want [B]igscreen mode or [M]onitor mode?": [0x123e] = 0 or 1 (the parts get it in bl: it chooses brighter palettes for a big screen);
3. 0x49bc finds the sound card ([0xec2] = 0 none, 1 Gravis Ultrasound, 2 Sound Blaster), loads file 00 and sends the samples to the card (0x3a4a);
4. mode 13h, 0x6132 starts the music and the timer;
5. loads and runs the parts: loads 05, 04, 03, runs 03, 04, 05; loads 10, 09, 08, 07, 06, runs 06, 07, 08, 09, 10; the picture (0x18390 with esi = 1: file 02 in VESA mode 0x101, or file 01); loads 12, 11, runs 11, 12; loads and runs 13; loads and runs 14; the end part (0x1eb5a, in main itself, file 15);
6. text mode, 0x6316 stops the music, exit (0x3e6).

## The clocks

- **The timer** (IRQ 0, 0x7e45) only counts [0x7ccd]. Main programs it with the count 0x4295 (0x603d), so it runs at 1193182 / 17045 = 70.002 Hz, a little slower than the screen (70.086 Hz): a part that draws a frame per refresh loses a tick in about 830 frames.
- **The music**: GUS timer 2 (0x5e09) calls the player's tick 0x64e9. The position: [0x63fe] order, [0x63ff] row, [0x6404] speed, [0x6405] ticks left in the row. [0x5dff] = 1 stops the player.
- **The parts** get far pointers to nothing of this but the addresses of [0x7ccd] and [0x63fe] (below), and wait for the vertical retrace once per frame.

## A part ("LD" file)

A 32-byte header: "LD", dword 0x20 (the image's offset in the file), dword entry point. The program runs with selectors 0x50 (code) and 0x58 (data) based at the image, so its near pointers are offsets in the image (file offset - 0x20; `partdis.py`). Main calls it far (0x1de1a) with the image's linear address in eax, the monitor flag in bl and on the stack: far pointer to 0xa1f (al = interrupt number: a real-mode interrupt service), far pointer to 0x9eb (getmem: edx bytes, returns the linear address), the linear address of [0x7ccd], the linear address of [0x63fe]. The start code stores them at 0x8020..0x8042 (minus the image's base, so they are near pointers), with 0x8000 at [0x802a]. Offsets 0..0x7fff are the stack (all zero in the file).

The parts are linked from the same library, so most routines are in several parts at different addresses. The names below are used in all notes; the addresses are part: address.

Empty: the part does not have the routine; `*`: other instructions in it (a variant). Made by `models/engine/sharedmap.py`; the routines are described in notes-engine.md.

| routine | 03 | 04 | 05 | 06 | 07 | 08 | 09 | 10 | 11 | 12 | 13 | 14 |
|---|---|---|---|---|---|---|---|---|---|---|---|---|
| init | 8046 | 8047 | 8047 | 8046 | 8046 | 8046 | 8046 | 8046 | 8047 | 8046 | 8047 | 8047 |
| getmem | 8057 | 8058 | 8058 | 8057 | 8057 | 8057 | 8057 | 8057 | 8058 | 8057 | 8058 | 8058 |
| key | 8095 | 8098 |  | 80a3 | 8097 | 8095 | 8095 | 8097 | 809e | 8095 | 8096 | 8096 |
| vsync | 81d5 | 81d8 | 815b | 81e3 | 81d7 | 81d5 | 81d5 | 81d7 | 81de | 81d5 | 81d6 | 81d6 |
| timerReset | 8280 | 8283 |  | 828e | e8be | 83b1 | 8280 | 8282 | f690 | 8280 | 83e6 | 83e6 |
| timerDelta | 8297 | 829a |  | 82a5 | e8d5 | 83c8 | 8297 | 8299 | f6a7 | 8297 | 83fd | 83fd |
| waitMusic | 82c7 |  | 83b4 | 82d5 | e905 | 83fa |  | 82cb | f6d9 |  | 842f | 842f |
| musicReached |  | 120ee |  | 82c0 | e8f0 |  |  |  |  |  |  |  |
| setMode |  |  | 81e0 |  |  | 825a |  |  |  |  | 825b | 825b |
| boxReset | 82e6 |  |  |  |  |  | 82e6 | e929 |  | 82e8 |  | 844e |
| boxCopy | 830b |  |  |  |  |  | 830b | e94e |  | 830d |  | 8473 |
| divTable | a042 | 120b4 |  | 9e46 | 13310 | 9ebe | a042 | 13518 | f630 | a046 | 9ef4 | a1aa |
| rotate | 10e10 | f6c0 |  | c5fc | 10490 | bc5c | 2c2ac | 1069c | d7f0 | 1bc20 | 207ac | 1dfb4 |
| project | 110e4 | f994 |  | c8d0 | 10764* | bf30* | 2c580 | 10970 | dac4* | 1bef4 | 20a80 | 1e288* |
| faces | 13bfc | 11d04 |  | d764 | 12f60 | ce08 | 31168 | 13168 | f280 | 1f2a4 | 25c6c | 248d8* |
| sort | 13eeb | 11ff3 |  | da53 | 1324f | d0f7 | 31457 | 13457 | f56f | 1f593 | 25f5b | 24bc7 |
| triangle | 13fa8 | 12128 |  | db10 | 13350 | d1b4 | 31514 | 13558 | f7e0 |  | 26018 | 24c84* |
| envSetup | 166f8 | 14878 |  | 10260 | 15aa0 | f904 | 33c64 | 15ca8 | 11f30 | 228d8 | 28768 | 273d4 |
| envMap | 16900 | 14a80 |  | 10468 | 15ca8 | fb0c | 33e6c | 15eb0 | 12138 | 22ae0 | 28970 | 275dc |
| drawFaces | 1698c |  |  |  |  |  |  |  |  |  |  | af14 |
| drawFaces1 |  | 14b0c |  | 104f4 | 15d34 | fb98 | 33ef8 | 15f3c | 121c4 | 22b6c |  |  |
| palFade | 16a33 |  | 8437 |  | 15dbf | fc23 | a0e3 |  | f75b |  | 28d1f | a24b |
| palLoad |  | 14b30 |  | 1075b | 15e3f |  |  | 15f62 | 121e8 |  |  |  |
| blitPlanar |  |  | 853d |  |  |  |  |  |  |  | 2921f | a5df |

## The headless run

`run_fashion.py` (inside the toolbox) runs the program in unicorn with a faked VGA, VESA BIOS, timer and GUS, see its header. It writes a record per refresh (`.frames`, `.index`), the GUS register writes (`.gus`), a line per refresh (`.ticks`) and the frame clock (`.clock`): a line each time a part looks for a key, which it does once per frame it draws. `--snap-parts` saves the machine at the start of each part (`snaps/part_NN.snap`), and `--load` goes on from there.

## The beta

`fashion/re/symposium-beta/` (git-ignored) is the version shown at Symposium '96 in Germany (5 to 8 April 1996), where it came second; its FASHION.DOC calls it a beta and promises a final version. That is the release: it was shown at X'96 in the Netherlands on the same weekend (6 to 9 April) and its FASHION.EXE is dated 6 April. It is the same demo: the same parts in the same order. The differences:

| what | release | beta |
|---|---|---|
| module (file 00) | 564,155 bytes | 2,225 bytes less, another order list and other notes in some patterns |
| GUS detection | tries several base addresses | takes the one of ULTRASND |
| part 04 | border colour index 0x3c | 0x64 |
| part 13 | speed constant 10 (`mov edx, 10; imul` with [0x83c0], file offset 0x2a9b7) | 200 |
| part 14 | 1,056 bytes longer: other data and small code changes | |
| MZ 2 | 7,772 bytes, with the anti-debug code | 517 bytes |

Files 01 to 03, 05 to 12 and 15 are identical.
