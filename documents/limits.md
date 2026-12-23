# Limits

What this emulator can't do, or does differently from a real ZX Spectrum Next.

The emulator is still being built, so some of these are what is expected. Each is to be replaced by what is measured or found.

## Speed, on the board

Measured on 23rd December 2026, running ZEXDOC from PSRAM with the ULA's picture only, and no Layer 2, tilemap, sprites, Copper or DMA yet :

| Next speed | Flat out, times real speed |
| --- | --- |
| 3.5MHz | 7.9 |
| 7MHz | 7.1 |
| 14MHz | 3.8 |
| 28MHz | 2.4 |

At 28MHz and real speed the machine takes 45% of core 0, and drawing the ULA 31% of core 1. ZEXDOC is small, so most of it stays in the cache : bigger programs will be slower. Phase 12 of `plan.md` measures real ones.

**Drawing.** Measured by `source/tests/video/worst.py`, with every line different in each frame. There are 20ms for a frame at 50Hz, so anything above that shows fewer frames. The machine itself keeps its speed :

| On the screen | Time to draw a frame | Before phase 12 |
| --- | --- | --- |
| ULA | 12ms | 21ms |
| ULA, tilemap of 40 columns | 21ms | 49ms |
| ULA, tilemap of 80 | 35ms | 80ms |
| Layer 2, 256 across | 18ms | 34ms |
| Layer 2, 320 | 24ms | 41ms |
| Layer 2, 640 | 37ms | 58ms |
| ULA, 128 sprites | 17ms | 37ms |
| Layer 2 at 320, tilemap of 40, sprites | 37ms | 70ms |
| Everything, with Layer 2 and tilemap at 640 | 57ms | 107ms |

Lines that haven't changed since the last frame aren't put on the display again, so many programs do better.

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
- WiFi and tapes, at first. They are in "Later" in the plan.
- CTC channels 4 to 7. A real one hasn't got them either, at this version.

## Differences

- **Timing at 3.5MHz** : contention is worked out for each instruction, not each memory access. Border effects and loaders that need exact timing may be slightly out.
- **50Hz on the board** : its display is always 60Hz, so one frame in five is shown twice, and scrolling isn't quite smooth. The Next's own 60Hz setting avoids it.
- **The picture** : on the board the top and bottom 8 of the 256 lines aren't shown, on the PC either.
- **The SD card** is an image file, not the board's card itself. The file must be smaller than 4GB.
- Print Screen (or F12) is the emulator's menu, and Scroll Lock its debugger, so programs don't see them.

## Comparing with MAME

MAME is used to check this emulator, but it can't check everything : it has no contention, doesn't set the sprite limit flag, and lists turning ports off as unfinished. Those are checked only against the FPGA source.

No real Next has been used to check anything.
