# Limits

What this emulator can't do, or does differently from a real ZX Spectrum Next.

**Nothing is built yet, so these are what is expected from the plan.** Each is to be replaced by what is measured or found.

## Speed, on the board

Not measured. Phase 5 of `plan.md` is the first measurement, and phase 12 the full one.

| Next speed | Expected |
| --- | --- |
| 3.5MHz, 7MHz | Full speed |
| 14MHz | Full speed for most programs |
| 28MHz | Slower than a real one for some programs. Drawn frames are dropped first |

The PC is expected to do all of it.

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
- **The picture** : on the board the top and bottom 8 of the 256 lines aren't shown, unless the smaller picture is chosen in the menu.
- **The SD card** is an image file, not the board's card itself. The file must be smaller than 4GB.
- Print Screen is the emulator's menu, and Scroll Lock its debugger, so programs don't see them.

## Comparing with MAME

MAME is used to check this emulator, but it can't check everything : it has no contention, doesn't set the sprite limit flag, and lists turning ports off as unfinished. Those are checked only against the FPGA source.

No real Next has been used to check anything.
