# Limits

What this emulator can't do, or does differently from a real ZX Spectrum Next.

## Speed, on the board

All measured on 24th December 2026.

**Real programs** hold full speed, with every frame shown. These were measured with `source/tests/speed/programs.py`, some in their games and some at their titles :

| Program | Its speed | Core 0 busy | Drawing, of core 1 |
| --- | --- | --- | --- |
| Halls of the Things | 28MHz | 76% | 14% |
| Warhawk (title) | 28MHz | 74% | 33% |
| Revival Survival | 28MHz | 72% | 49% |
| Tilemap test | 28MHz | 57% | 51% |
| TX-1696 | 28MHz | 55% | 16% |
| Lords of Midnight | 28MHz | 32% | 22% |
| Angry Bloaters | 14MHz | 47% | 56% |
| Night Knight | 14MHz | 45% | 34% |
| Spectron 2084 | 14MHz | 8% | 39% |

ScrollNutter (28MHz), Dark Star and Sanxion (3.5MHz) hold it too. Before phase 12, Warhawk ran at 92% with 9 frames a second, and ScrollNutter at 73%.

**The Z80N alone**, flat out, in times real speed (`speed.py`). Below 1 is too slow :

| Doing | 3.5MHz | 7MHz | 14MHz | 28MHz | 28MHz before |
| --- | --- | --- | --- | --- | --- |
| Arithmetic in registers | 6.9 | 6.6 | 3.8 | 2.5 | 1.5 |
| Flags and jumps | 8.0 | 8.3 | 5.0 | 3.3 | 1.8 |
| 16 bit arithmetic | 8.5 | 7.8 | 4.6 | 2.9 | 1.9 |
| Reading and writing memory | 8.3 | 8.7 | 5.3 | 3.5 | 2.1 |
| IX and IY | 7.8 | 7.9 | 4.8 | 3.2 | 1.9 |
| LDIR | 8.1 | 7.3 | 4.3 | 2.7 | 1.9 |
| Calls, PUSH and POP | 8.6 | 8.2 | 4.9 | 3.2 | 2.2 |
| Waiting for a line, by port | 6.0 | 4.7 | 2.6 | 1.6 | 1.2 |
| 16K of code | 6.7 | 6.9 | 4.0 | 2.6 | 1.5 |
| Changing the scroll every 2 microseconds | 5.1 | 2.9 | 1.1 | 0.7 | 0.7 |

So 3.5 and 7MHz always hold real speed. Only the last falls short at 28MHz, and no real program has been seen doing that.

**Drawing.** Measured by `source/tests/video/worst.py`, with every line different in each frame. There are 20ms for a frame at 50Hz. Anything above that shows every second or third frame, while the machine keeps its speed :

| On the screen | Time to draw a frame | Before phase 12 |
| --- | --- | --- |
| ULA | 9ms | 21ms |
| ULA, tilemap of 40 columns | 17ms | 49ms |
| ULA, tilemap of 80 | 29ms | 80ms |
| Layer 2, 256 across | 12ms | 34ms |
| Layer 2, 320 | 16ms | 41ms |
| Layer 2, 640 | 24ms | 58ms |
| ULA, 128 sprites | 13ms | 37ms |
| Layer 2 at 320, tilemap of 40, sprites | 30ms | 70ms |
| Everything, with Layer 2 and tilemap at 640 | 48ms | 107ms |

Lines that haven't changed since the last frame aren't put on the display again, so most programs do better. Blending and stencil are slower than these.

The PC does all of it.

## Core version

It follows core 3.02.05, the newest source found. The distribution of November 2026 (26.11a) has core 3.03.03, so :

- At 28MHz each memory read has a wait state. Core 3.03.03 has none, so it is faster.
- Its improved DMA ("zxnDDMA") isn't emulated.
- The core version registers say 3.02.05, and a program that asks for 3.03 may refuse to run.

## Not included

- Other FPGA cores, and changing core.
- The Raspberry Pi accelerator, and what uses it.
- The expansion bus, and anything plugged into it.
- The FPGA's flash memory, XADC and DNA registers.
- **WiFi is TCP only**, over the board's Ethernet or the PC's network : no UDP, SSL or server. It is always joined to an access point called "Network". The second UART, a Raspberry Pi's, has nothing on it.
- Saving to the tape socket. (NextZXOS's `.tapeout` makes a `.tap` file on the card.) In a `.tzx`, calls, jumps and choices aren't followed, and compressed `$18` blocks can't be read.
- CTC channels 4 to 7. A real one hasn't got them either, at this version.

## Differences

- **Timing at 3.5MHz** : contention is worked out for each instruction, not each memory access. Border effects and loaders that need exact timing may be slightly out.
- **50Hz on the board** : its display is always 60Hz, so one frame in five is shown twice, and scrolling isn't quite smooth. The Next's own 60Hz setting avoids it.
- **The picture** : on the board the top and bottom 8 of the 256 lines aren't shown, on the PC either.
- **The SD card** is an image file, not the board's card itself. The file must be smaller than 4GB.
- **The mouse on the PC** stops at the edge of the window.
- **Tones above 21kHz**, which can't be heard, are made as a steady level.
- Print Screen (or F12) is the emulator's menu, and Scroll Lock its debugger, so programs don't see them.

## Comparing with MAME

MAME is used to check this emulator, but it can't check everything : it has no contention, doesn't set the sprite limit flag, and lists turning ports off as unfinished. Those are checked only against the FPGA source.

No real Next has been used to check anything.

## Not tried

- Nobody has listened to the sound : what it makes was measured.
- Real gamepads and mice : the tests pretend to be USB devices, on the board as well.
- Pentagon programs. Its timing and paging are tested, but there was no program for it.
- The developer guide's sample programs : they need the assembler sjasmplus, which wasn't installed.
