# Status, for an AI picking this up

**Version 1.2 is released**, and its own files were tried on Linux, Windows (Wine) and the board, where it keeps to full speed (26th December 2026).

Started 23rd December 2026, so that another model (or person) can carry on. It stands alone : read this first, then `plans.md`, then the document for the part you are working on.

Keep it up to date : at the end of each phase, and when you finish a piece of work, change "Where it is now" and "What is left". What has changed goes in `changes.md`.

**The Commodore 128 (`/aux/systems/commodore-128`) is the reference design** for all of these emulators. `/aux/systems/common/reference.md` says what that is : layout, build, modules, comments, documents, and how the work is done. Follow it. What is outstanding is in `../todo.md`.

## What it is

An emulator of the ZX Spectrum Next (https://www.specnext.com/) : a Z80N at up to 28MHz, 2MB of RAM, ULA, Layer 2, tilemap and sprites, Copper, DMA, three AYs, and an SD card with NextZXOS. It is to run on the Olimex ESP32-P4-PC (HDMI, USB keyboard, SD card) and, from the same code, on a PC with SDL3. Only the hardware layer differs : that is what "twin" means here. It is C, with Python scripts.

It is modelled on `/aux/systems/aquarius-plus`, by the same owner, Paul Robson. Read that project's `aistatus.md` and `plans.md` too : its framework, Z80, debugger and `control.py` are the base for this one.

## Where it is now

- **Phases 1 to 15 are done.** Phase 16 is what hasn't been tried : listening to the sound, real USB devices, and some programs. It starts NextZXOS from a card image on the PC and the board, and runs the games and demos on the Next's card, all at full speed. `components/next.md` says how it works inside.
- On the board core 0 runs the machine and core 1 draws, from a queue (`next_video.c`). Lines are drawn by `next_paint.c`, which paints one layer over another ; `next_layers.c` does the few that need every layer at once.
- `_RunLine()` in `next_machine.c` is the heart : it runs the Z80 up to whatever is next (an interrupt, the Copper, a CTC, the DMA). Time is in ticks of 28MHz from the start of the frame.
- Nobody has listened to the sound, or used a real pad or mouse : tests measure them, with pretended USB devices.
- `next_empty.c` has what is left that does nothing : the UARTs (WiFi and the Pi), and the FPGA's buttons.

Tests, all in `source/tests`, each with `make` : `z80` (and `make zex`), `machine`, `video` (random screens against a separate model), `sound`, `input` (pads, mouse, menu). `speed` measures the board. They need z80asm, and `MAMEROMS` set to where MAME's boot ROM is (`scripts/mamecompare.py` says what it wants).

`plans.md` has a tickbox for each part, ticked when that part is finished and checked. It is the exact state.

## Checked, and not checked

Read in the source on 23rd December 2026 :

- Frame and line lengths, contention rules, the 28MHz wait state, the Copper's timing, and that there are four CTC channels : from the FPGA's branch `30205` (`48d6d24`), which is the one to follow. They are the same on `master` (3.02.03, `b047011`).
- MAME's gaps : from its source at `e025bfc`. MAME 0.289 is installed, and runs the Next.
- The repository's `bootrom.bin` has checksum `ab242e0f`. MAME's current source wants that ; the installed 0.289 wants `95118eb6`.

Not checked :

- What core 3.03.03 changes, beyond the one line about it on specnext.com.
- What the public test programs' licences allow. They were run from elsewhere, and aren't in the repository.
- The developer guide's samples : they need the assembler sjasmplus, which isn't here.

## Traps

- **Use branch `30205`, not `master`.** The default checkout is older.
- specnext.com's page of ports is for core 2.00.27, and is wrong in places for core 3 (the fallback colour, the ULA scroll registers, the AY modes). Use `nextreg.txt` and `ports.txt`.
- `ports.txt` and `nextreg.txt` describe eight CTC channels. The FPGA has four.
- MAME has no contention. Don't "correct" 3.5MHz timing to match it.
- After a restart NextZXOS takes 13 seconds to reach its menu on the board. Keys typed sooner go astray.
- `tests/video/layers.py` uses all the PC's processors and fixed ports : run one at a time.
- On the board, large arrays go on the heap, not in static memory, or it fails while starting (`/aux/claude/c65-emulator/documents/development/hardware.md`).
- `aquarius-plus` had uncommitted changes when this was written. Copy from a commit, and don't change anything there.

## Working rules

The same as `aquarius-plus`'s :

- Commit at the end of each stage, and push it : that is routine (the owner, 25th December 2026). It is https://github.com/esp32-systems/spectrum-next, which is public. GitHub builds each push, and makes the releases : `github.md`, which says what to check first.
- **Any code in `/aux/claude` and `/aux/systems` can be used**, whatever its licence. Keep its notices, and list it in `sources.md`. **Never copy code from MAME**, not even `old/samcoupe-mame`. MAME and the FPGA source are read for facts, also listed there.
- Go from one phase to the next without stopping, and without asking.
- **Where sources disagree, the FPGA source wins.** MAME is a comparison.
- **Tick each part of `plans.md` the moment it is written**, never several at the end : the owner watches it to see what is going on. Only the "Done when" lines wait for the tests.
- **On the board the Z80 has core 0**, with only what must be there. Video, sound, USB and any new task go on core 1.
- **Use the C128's layout and commenting standard.** Source files start with the boxed header (Name, Purpose, Date, Author), functions have `/** @brief */`, and comments after code start in column 85. Compare a new file with the matching one there.
- Documents are in short plain sentences, with " : " before an explanation. If something the user can see changes, change its document.
- A new part has to be added in two places : `source/components/CMakeLists.txt` (board) and `source/runtime/CMakeLists.txt` (PC).
- Test what a change affects, not everything every time.

## What is left

`../todo.md`.
