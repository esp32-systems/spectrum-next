# Status, for an AI picking this up

Started 23rd December 2026, so that another model (or person) can carry on. It stands alone : read this first, then `plan.md`, then the document for the part you are working on.

Keep it up to date : at the end of each phase, and when you finish a piece of work, change "Where it is now" and "What is left". What has changed goes in `changes.md`.

## What it is

An emulator of the ZX Spectrum Next (https://www.specnext.com/) : a Z80N at up to 28MHz, 2MB of RAM, ULA, Layer 2, tilemap and sprites, Copper, DMA, three AYs, and an SD card with NextZXOS. It is to run on the Olimex ESP32-P4-PC (HDMI, USB keyboard, SD card) and, from the same code, on a PC with SDL3. Only the hardware layer differs : that is what "twin" means here. It is C, with Python scripts.

It is modelled on `/aux/claude/aquarius-plus`, by the same owner, Paul Robson. Read that project's `aistatus.md` and `plan.md` too : its framework, Z80, debugger and `control.py` are the base for this one.

## Where it is now

- **Phases 1 to 3 are done, and 4 but for trying games** : the framework, the Z80N, the machine, and the ULA with keyboard and beeper. **Phase 5 is started** : the CPU has been measured on the board (`limits.md`), the other layers' drawing hasn't.
- It runs on the PC and the board. On the board core 1 draws, from a queue (`next_video.c`).
- The beeper hasn't been listened to. The devices that aren't there are empty functions in `source/components/next/src/next_empty.c`, declared in `next_devices.h`.
- divMMC and Multiface are written but not tested. That is phase 8.
- The directory is a local git repository, not pushed anywhere.

Tests, all in `source/tests` : `z80` (`make`, and `make zex`) and `machine` (`make`). They need z80asm, and `MAMEROMS` set to where MAME's boot ROM is (`scripts/mamecompare.py` says what it wants).

`plan.md` has a tickbox for each part, ticked when that part is finished and checked. It is the exact state.

## Checked, and not checked

Read in the source on 23rd December 2026 :

- Frame and line lengths, contention rules, the 28MHz wait state, the Copper's timing, and that there are four CTC channels : from the FPGA's branch `30205` (`48d6d24`), which is the one to follow. They are the same on `master` (3.02.03, `b047011`).
- MAME's gaps : from its source at `e025bfc`. MAME 0.289 is installed, and runs the Next.
- The repository's `bootrom.bin` has checksum `ab242e0f`. MAME's current source wants that ; the installed 0.289 wants `95118eb6`.

Not checked :

- What core 3.03.03 changes, beyond the one line about it on specnext.com.
- That the test programs in the plan run, or what their licences allow.
- Any speed on the board. The plan's expectations come from `aquarius-plus`'s measurements.

## Traps

- **Use branch `30205`, not `master`.** The default checkout is older.
- specnext.com's page of ports is for core 2.00.27, and is wrong in places for core 3 (the fallback colour, the ULA scroll registers, the AY modes). Use `nextreg.txt` and `ports.txt`.
- `ports.txt` and `nextreg.txt` describe eight CTC channels. The FPGA has four.
- MAME has no contention. Don't "correct" 3.5MHz timing to match it.
- `aquarius-plus` changed its AY's counters to match its own FPGA. Check them against the Next's `ym2149.vhd`.
- On the board, large arrays go on the heap, not in static memory, or it fails while starting (`/aux/claude/c65-emulator/documents/hardware.md`).
- `aquarius-plus` had uncommitted changes when this was written. Copy from a commit, and don't change anything there.

## Working rules

The same as `aquarius-plus`'s :

- **Any code in `/aux/claude` can be used**, whatever its licence. Keep its notices, and list it in `sources.md`. **Never copy code from MAME**, not even `old/samcoupe-mame`. MAME and the FPGA source are read for facts, also listed there.
- Go from one phase to the next without stopping, and without asking.
- **Where sources disagree, the FPGA source wins.** MAME is a comparison.
- **Tick each part of `plan.md` the moment it is written**, never several at the end : the owner watches it to see what is going on. Only the "Done when" lines wait for the tests.
- **On the board the Z80 has core 0**, with only what must be there. Video, sound, USB and any new task go on core 1.
- **Use `aquarius-plus`'s layout and commenting standard.** Source files start with the boxed header (Name, Purpose, Date, Author), functions have `/** @brief */`, and comments after code start in column 85. Compare a new file with the matching one there.
- Documents are in short plain sentences, with " : " before an explanation. If something the user can see changes, change its document.
- A new part has to be added in two places : `source/components/CMakeLists.txt` (board) and `source/runtime/CMakeLists.txt` (PC).
- Test what a change affects, not everything every time.

## What is left

The rest of `plan.md`. Next : the last of phase 5, then phase 6, Layer 2, the tilemap and sprites.
