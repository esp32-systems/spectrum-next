# To do

Outstanding work only. **When something is done, take it out of here**, and tick its box in `development/plans.md` if it has one. As of 25th December 2026.

## Before the first push

- The boot ROM is GPLv3, and in the older commits (`development/sources.md`). Either the licence's text goes in, or the owner has it taken out of the history.

## On the PC

- The developer guide's sample programs, compared with what the guide says they show. (Needs the assembler sjasmplus.)
- Pentagon programs. (Needs some : there are none on the Next's card.)
- The tests in `tests/z80` and `tests/machine` need z80asm, which wasn't installed on 25th December 2026, so they weren't run after the framework was changed.

## On the board

**Only when the owner says that it can be used.**

- The boot ROM, which is now read from `/roms/next/` on the SD card : starting with it, the list when it is missing, and `control.py roms`.
- Upload the latest version. The C128's display, storage and other shared parts, and the menu's move to `source/next`, have only been compiled for it.
- The edges beside the picture, which are now made black in `next_video.c`.
- TX-1696, from a card image with its large sound files.
- CP/M.
- `CONFIG_SPIRAM_XIP_FROM_PSRAM`, which the C128 uses, isn't turned on here. Try it, and keep it only if it measures faster.

## For the owner

- Listen to the sound, on the board and the PC : the beeper, the three AYs, and the DACs.
- A real USB gamepad, or two, in a game on the board.
- A real USB mouse on the board, with `show512` or a paint program.

## Later, if wanted

- WiFi, by the ESP's AT commands, over the board's Ethernet. Tapes. Core 3.03.
