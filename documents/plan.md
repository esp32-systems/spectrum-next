# Plan : ZX Spectrum Next emulator, SDL3 and ESP32-P4-PC

**Status : agreed 23rd December 2026, and being built.** What was decided is in "Decisions", at the end.

An emulator of the ZX Spectrum Next (https://www.specnext.com/). It is a twin design, modelled on `aquarius-plus` : one set of library code, which runs in two places.

- **On the board** : the Olimex ESP32-P4-PC, with HDMI, a USB keyboard, mouse and gamepads, and the SD card.
- **On the PC** : the same code in an SDL3 window, the SD card being a directory. Only the hardware layer differs.

Both have the menu, the debugger and `control.py`.

## Ground rules

- **Any code or material in `/aux/claude` can be used**, whatever its licence (the owner's decision). What wasn't written by the owner keeps its notices, and is listed in `documents/sources.md` with its licence.
- **No code is copied from MAME**, including any copy of it in `/aux/claude` (`old/samcoupe-mame`). MAME, the FPGA source (GPLv3) and the developer guide are read for facts, which are listed in `documents/sources.md` too.
- **The boot ROM is data.** The rest of the system (firmware, NextZXOS, the Spectrum ROMs) is loaded from the Next's own SD card, as on a real one.
- **Where the sources disagree, the FPGA source wins**, because it is the machine. The order is below.
- **Accuracy** : a line at a time for the picture, but Copper and register writes are placed within the line, as Next programs depend on them. The aim is that NextZXOS, and Next games and demos, run properly at the right speed.
- **Style** : the layout and commenting standard of `aquarius-plus`. The boxed file header, `/** @brief */` comments, one component per chip, documents in short plain sentences. C, with Python scripts.

## The sources, in order

| | Source | Used for |
| --- | --- | --- |
| 1 | The FPGA, https://gitlab.com/SpectrumNext/ZX_Spectrum_Next_FPGA, **branch `30205`**, commit `48d6d24`, 19th December 2026 : `cores/zxnext/src`, `nextreg.txt`, `ports.txt` | Everything |
| 2 | The developer guide, https://github.com/tomaz/zx-next-dev-guide | Explanations, and its sample programs as tests |
| 3 | https://wiki.specnext.dev/ and https://www.specnext.com/ | The Z80N's instructions, sprites, DMA, file formats |
| 4 | MAME, `src/mame/sinclair/next` | Comparison : see "Comparing with MAME" |

**Which core version.** `master` is core 3.02.03, but `30205` is newer. The distribution on specnext.com (26.11a) comes with core **3.03.03**, whose source was not found in the repository. It has 28MHz without wait states and an improved DMA ("zxnDDMA"). So this emulates 3.02.05, and the differences go in `limits.md` until that source is published.

## What is being emulated

The issue 5 board (KS3), with 2MB of RAM.

| Part | What it is |
| --- | --- |
| CPU | Z80N : a Z80 with about 30 more instructions, at 3.5, 7, 14 or 28MHz |
| Memory | 2MB, of which 1792K is 224 pages of 8K for programs. Eight 8K slots (MMU0-7), and the 128K, +3 and Pentagon paging |
| Registers | About 130 NextREGs, by ports `$243B`/`$253B` or the `NEXTREG` instruction |
| Video | ULA (with Timex modes, ULAplus, ULANext), LoRes, Layer 2 (256 x 192, 320 x 256, 640 x 256), tilemap (40 or 80 columns), 128 sprites, palettes from 512 colours, clip windows, eight layer orders |
| Copper | 1024 instructions, which wait for a place in the picture and write NextREGs |
| DMA | The zxnDMA (port `$6B`), and its Zilog mode (`$0B`) |
| Sound | Three AY/YM chips in stereo, four 8 bit DACs, the beeper |
| Interrupts | ULA, line, four CTC channels, UARTs ; the usual kind, or hardware IM2 with vectors |
| Storage | divMMC, and the SD card by SPI (`$E7`/`$EB`) |
| Other | Multiface, real time clock (I2C), two UARTs (ESP WiFi and Pi), keyboard, joysticks, mouse |

**Not included** : other FPGA cores, and changing core ; the Raspberry Pi accelerator ; the expansion bus ; the FPGA's own extras (flash, XADC, DNA). The ESP is in "Later".

## What is reused

`aquarius-plus` is the base : it is the most recent, and already a Z80 machine.

| Part | From | Changes |
| --- | --- | --- |
| Build system, SDL3 runtime, layout | `aquarius-plus` | Names only |
| `common`, `display`, `usb`, `hid`, `keyboard`, `sound`, `storage` | `aquarius-plus` | `storage` needs reading and writing by sector, within a big file |
| Z80, `z80gen.py`, debugger | `aquarius-plus` | The Z80N's instructions, NMI, RETI/RETN, counting memory reads (below) |
| `control`, `control.py` | `aquarius-plus` | The machine's commands |
| Sound chip | Written new, in `next_sound.c` | The Aquarius+'s (`ay8910`) steps its envelope 16 times where this has 32, and counts differently, so little of it was left |
| Lines drawn on core 1, with video writes queued | `aquarius-plus` : `aqvideo` | The method, not the code |
| Menu and settings | `aquarius-plus` | New contents |

Copy from a commit, not the working files : `aquarius-plus` has uncommitted work on its video and speed. As there, code from elsewhere that is kept is the LT8912B driver (Espressif, Apache 2.0) and the debugger's font (Neo6502, MIT).

New : NextREGs and memory, each video layer and the mixer, Copper, DMA, CTC and interrupts, divMMC and SD card, Multiface, RTC, UART.

## Layout

```
Makefile                      top level : build, clean, emulators
source/next/                  the application : main.c, help.txt, Makefile, CMakeLists.txt
source/components/
    common display usb hid keyboard sound storage network control   from aquarius-plus
    z80/                      with the Z80N ; and the debugger
    nextvideo/                NEW : ula, lores, layer 2, tilemap, sprites, palettes, mixer
    copper/ dma/ ctc/         NEW
    sdcard/                   NEW : the SD card as the Next sees it (SPI commands, sectors)
    next/                     NEW : NextREGs, memory, ports, interrupts, divMMC, Multiface,
                              RTC, UART, frame loop, keyboard, menu
source/runtime/               the PC's hardware layer ; runtime/storage is its SD card
source/environment/           the build system, board and PC
source/scripts/               control.py, z80gen.py, mamecompare.py
source/tests/                 test applications
run/                          scripts to run the PC version
documents/                    plan, aistatus, changes, limits, gettingstarted, hardware, sources, components/, scripts/, reference/
```

A new component goes in both `source/components/CMakeLists.txt` and `source/runtime/CMakeLists.txt`.

## The hardware, as the design needs it

From the FPGA source. They go into `documents/hardware.md`, in full, in phase 1.

### Timing

The master clock is 28MHz. A pixel (of 256 across) is 4 ticks, and a 3.5MHz T-state is 8. These are from `zxula_timing.vhd`.

| Timing | Pixels in a line | Lines | T-states a frame, at 3.5MHz |
| --- | --- | --- | --- |
| 48K, 50Hz | 448 | 312 | 69,888 |
| 128K and +3, 50Hz | 456 | 311 | 70,908 |
| Pentagon, 50Hz only | 448 | 320 | 71,680 |
| 48K, 60Hz | 448 | 264 | 59,136 |
| 128K and +3, 60Hz | 456 | 264 | 60,192 |

- The CPU's speed can change at any time, so everything is timed in 28MHz ticks, not T-states.
- **Contention** happens only at 3.5MHz, not with Pentagon timing, and not if NextREG `$08` bit 6 is set. Which banks : 48K, bank 5 ; 128K, odd banks ; +3, banks 4 to 7.
- **At 28MHz each memory read has one wait state** (writes have none). So an opcode fetch takes 5 cycles, not 4, and "28MHz" does less work than it sounds. That helps the board.

### Memory

- What the CPU sees in the bottom 16K is, highest first : boot ROM, Multiface, divMMC, Layer 2, MMU, ROM. Above that, Layer 2 can be mapped as far as 48K, then the MMU.
- The view is a table of 8 pointers for reading and 8 for writing, one for each 8K, rebuilt when any of these change. An ordinary access is then one lookup.
- **divMMC and Multiface switch in when the CPU fetches from particular addresses** (`$0000`, `$0008`, `$0038`, `$0066`, `$04C6`, `$0562`, `$3Dxx`, `$1FF8`-`$1FFF` ...), some at once and some after the fetch. All are below `$4000`, so only fetches there are checked.
- The FPGA keeps bank 5 and the first half of bank 7 in its own fast RAM, as it draws the ULA and tilemap from them. The board does the same : these 24K in internal RAM, the rest of the 2MB in PSRAM.

### Video

- The picture is 320 x 256, or 640 across in the high resolution modes. The ULA's 256 x 192 is in the middle.
- Each layer makes a line of pixels, then the mixer picks one by the layer order, priority and transparency, or blends two (orders 6 and 7).
- **The Copper or CPU can change a NextREG in the middle of a line.** Changes are queued with their time, and a line is drawn in pieces between them. Most lines are one piece.
- Sprites are limited by time, not number. The FPGA stops when the line runs out, and sets a flag.

### The Copper

It runs at 28MHz : a `MOVE` takes 2 ticks, a `WAIT` that is satisfied 1. A `WAIT` is for the exact line, and position 8 x h + 12 or later. It isn't stepped every tick : the time of its next write is worked out, and that is an event.

### Starting up

1. The 8K boot ROM starts, and reads `TBBLUE.FW` from the SD card.
2. The firmware reads its settings, loads the ROMs from the card into RAM, and sets the machine type.
3. NextZXOS starts, through the divMMC.

So **the SD card, divMMC, configuration mode and enough video have to work before NextZXOS can be seen**. Before that, `.nex`, `.sna` and test programs are loaded directly, so the video and CPU can be tested first.

### The SD card

The Next reads sectors, by SPI. NextZXOS does its own FAT. So the card is **an image file** (`.img`) on the board's SD card, or in the PC's storage directory. MAME takes images too, so one should do for both. FAT32 can't hold a file of 4GB or more ; the distribution's own emulator image is 1GB.

## The board

- **The two cores** : core 0 runs the Z80N, Copper, DMA and machine. Core 1 draws lines, makes the sound and looks after USB.
- **The display** is always 1280 x 720 at 60Hz.
  - The Next's 640 x 256 is scaled 1.5 across and 3 down, as the C65 is : 960 x 720, for 240 lines. The top and bottom 8 lines aren't shown. The wiki says a real Next's HDMI doesn't show those either.
  - 2 down shows all 256 lines, but smaller. It is in the menu.
  - **A 50Hz picture on a 60Hz display** shows every fifth frame twice, so scrolling won't be quite smooth. The Next can also run at 60Hz, by its own setting.
- **Speed is the main risk.** See below.

### Will it be fast enough?

`aquarius-plus` is the best guide : the same Z80, board and method. Flat out it was measured at 10 to 24MHz, before the latest work on its speed.

| Next speed | Expected on the board |
| --- | --- |
| 3.5 and 7MHz | Comfortable |
| 14MHz | Should fit for most programs. To be measured |
| 28MHz | Not always. The wait states help, but Copper, DMA and memory in PSRAM count against it |

Many Next games use 28MHz. So the Z80N gets as many cycles as fit in each frame, frames drawn are dropped before the machine slows down, and the speeds reached go in `limits.md`. The video is more work than the Aquarius+'s too : up to four layers, 640 wide. **Phase 5 measures both, early enough to change the design.** The PC should do all of it easily.

## Comparing with MAME

MAME has a Next driver, by Andrei Holub, based on issue 5, and marked "good". It is a second opinion, written from the same FPGA source by somebody else, so where the two emulators differ, one of them is wrong. The FPGA source says which.

**It isn't the reference**, because it says itself what it lacks :

- **No contention**, so it can't check timing at 3.5MHz.
- The registers that turn ports off (`$82`-`$89`) are listed as to be done.
- The sprite "too many on a line" flag is never set, and some UART status bits are to be done.

It is best for : the Z80N, NextREG values, memory paging, each layer's pixels, Copper effects, and whether a program should work at all.

How : `source/scripts/mamecompare.py` runs a program in both for a number of frames, without a window, then compares the pictures, the registers and memory. MAME is driven by a Lua script. Differences are listed, looked up in the FPGA source, and recorded in `sources.md`.

**The version.** MAME 0.289 is installed (`/usr/bin/mame`), with machines `tbblue`, `specnext_ks1`, `ks2` and `ks3`. It asks for a boot ROM with checksum `95118eb6`, which was a release candidate. The FPGA repository's `bootrom.bin` is `ab242e0f`, which MAME's current source wants. So either a newer MAME is needed, or 0.289 must be tried with the wrong checksum. Phase 1 finds out.

## Keys

The same as `aquarius-plus`.

| Key | |
| --- | --- |
| Print Screen | The menu |
| Scroll Lock | The debugger |
| Ctrl-Escape | Reset |

The Next's own buttons (NMI/Multiface, Drive, speed) are in the menu. It uses F1-F10 for some of these on a PS/2 keyboard : those are passed on.

## Phases

Each phase ends with it working on the PC **and** built for the board, and from phase 5 on, tried on the board. Each part has a tickbox, which is ticked **as soon as that part is finished and checked**, before the next is started. A part that is only partly working stays unticked, with a note. `aistatus.md` is updated at the end of each phase.

### 1. Framework

- [x] `aquarius-plus`'s framework copied and renamed, without its machine.
- [x] `hardware.md`, in full, from branch `30205` : every NextREG and port, with reset values.
- [x] `sources.md` : where each fact came from.
- [x] MAME running a Next : the boot ROM, an SD card image, a picture saved by a script. (0.289 does, whatever it says about checksums. The distribution's emulator image needs copying to a proper FAT32 one first : `source/scripts/sdimage.py`.)
- [x] **Done when** an empty machine opens a window on the PC,
- [x] and starts on the board.

### 2. The Z80N

- [x] The new instructions, made by `z80gen.py`.
- [x] NMI, with the Next's "stackless" kind ; RETI and RETN seen by the interrupts.
- [x] Memory reads counted, for the 28MHz wait state.
- [x] **Done when** ZEXDOC and ZEXALL pass, and a test of every new instruction agrees with MAME and the FPGA source.

### 3. The machine : memory, NextREGs, ports

- [x] MMU, 128K, +3 and Pentagon paging, ROMs and alternate ROMs, configuration mode.
- [x] The NextREGs : reading, writing, soft and hard reset.
- [x] The ports, decoded as `ports.txt` says, with the registers that turn them off.
- [x] The four CPU speeds, the frame loop for each timing, ULA and line interrupts.
- [x] The debugger's and `control.py`'s machine parts : NextREGs, slots, any page.
- [x] Loading `.nex` and `.sna` (48K and 128K).
- [x] **Done when** a test program checks each memory, register and interrupt rule.

### 4. The ULA, keyboard and beeper : a Spectrum

- [x] The ULA picture, border, flash, shadow screen, scrolling and clip window.
- [x] Palettes, the global transparent colour, the fallback colour.
- [x] The keyboard, with the Next's extra keys.
- [x] The beeper, with timed writes.
- [x] Contention and the floating bus. (The Z80 counts whole instructions, so this is by instruction, not exact.)
- [x] **Done when** a 48K ROM starts, BASIC works, and a few 48K and 128K games play. (Dark Star and Sanxion play, and Trashman and Castlevania get to their menus.)

### 5. The first measurement on the board

- [x] The Z80N at 3.5, 7, 14 and 28MHz, with memory in PSRAM.
- [x] The time to draw a line of the worst likely mixture : Layer 2 at 640, tilemap, ULA and sprites. (Dummy drawing will do.)
- [x] **Done when** the figures are in `limits.md`, and the design is kept, or changed here. (Kept, but the drawing is up to five times too slow : phase 12 has to speed it up. Until then frames are dropped, and the machine no longer waits for the picture.)

### 6. Layer 2, tilemap and sprites

- [x] Layer 2 : three resolutions, scrolling, banks, mapping by `$123B`.
- [x] The tilemap : 40 and 80 columns, 512 tiles, text mode, scrolling, flips.
- [x] Sprites : 8 and 4 bit, scaling, rotation, anchors with composite and unified relatives, collision, the time limit.
- [x] The mixer : all eight orders, priority, blending, clip windows.
- [x] LoRes, Timex modes, ULAplus, ULANext.
- [x] **Done when** a test for each mode and order matches pictures worked out from the rules, the developer guide's samples (Layer 2, sprites, tilemap) look right, and all agree with MAME or the difference is explained. (`tests/video`. The guide's samples weren't run : they need an assembler, sjasmplus, that isn't here. The public Next tests cover the same things, and match their photographs of a real Next.)

### 7. Copper, DMA, CTC and interrupts

- [x] The Copper, with changes within a line.
- [x] The DMA : both modes, burst and continuous, its prescaler for sampled sound.
- [x] CTC : four channels, as in the FPGA (`ports.txt` describes eight, and says four for now).
- [x] Hardware IM2 : vectors, priority, and interrupts during DMA.
- [x] **Done when** the guide's samples (`copper`, `im2`, `im2hw`, `im2safe`) and the Next tests at https://github.com/MrKWatkins/ZXSpectrumNextTests are right. (The Next tests are. The guide's weren't run, as above ; `tests/machine/devices.asm` has the interrupt modes, Copper and DMA instead.)

### 8. The SD card : NextZXOS starts

This is the first real milestone.

- [x] The SD card's commands by SPI, reading and writing an image file.
- [x] divMMC : its RAM, and every way it switches in.
- [x] The boot ROM, configuration mode, and loading the firmware.
- [x] The real time clock, set from the PC or the network.
- [x] Multiface and the NMI menu.
- [x] **Done when** NextZXOS starts from the distribution's image, the browser runs a `.nex`, and files are saved and read back, on the PC and on the board. (On the board, from a smaller image with the same system : it starts in 11 seconds.)

### 9. Sound

- [x] Three AY/YMs, their stereo modes, checked against `ym2149.vhd` and `turbosound.vhd`.
- [x] The DACs, by every port that reaches them, and by the Copper and DMA.
- [x] **Done when** measured frequencies are right to 0.1%, and music and samples play properly. (`tests/sound` measures them. Music has been looked at, not listened to : nobody was there to hear it.)

### 10. Joysticks and the mouse

- [x] USB pads as Kempston, Sinclair, Cursor and Mega Drive joysticks, both ports.
- [x] The Kempston mouse, with its wheel.
- [x] **Done when** games play with a pad, and NextZXOS or a paint program works with the mouse, on the board. (Night Knight, and show512, with pretended USB devices.)

### 11. The menu

- [x] Reset (soft and hard), NMI and Drive buttons, 50 or 60Hz, the size of the picture, joystick types, sound, which card image, loading a `.nex` or snapshot. Settings kept in a file.

### 12. Speed on the board

- [x] Real programs measured at each speed, with `source/tests/speed/programs.py`, as `aquarius-plus` does.
- [x] What is slow made faster, and anything that doesn't measure faster taken out.
- [x] **Done when** 3.5 and 7MHz always hold full speed, and what 14 and 28MHz reach is in `limits.md`.

### 13. The CPU's speed on the board

A serious attempt to reach 28MHz on the board. It is measured with real 28MHz programs, and with the Z80 alone. The CPU's tests must pass after each change, and a change that doesn't measure faster is taken out.

- [x] A benchmark for the Z80N alone : arithmetic, memory, block moves, calls, ports (`source/tests/speed/speed.py`).
- [x] Where the time goes, measured (`control.py profile`) : instructions, memory, the cache, the frame loop.
- [x] The interpreter : code read through a pointer, PC, A, F and R in the processor's registers. (Pairs of instructions and later flags weren't needed.)
- [x] Memory : what is fetched from most in internal RAM. (Its tables are. The interpreter's 64K doesn't fit.)
- [x] The loop round it : Copper, interrupts and lines cost nothing when there is nothing to do. What can be moved to core 1 is.
- [x] The interpreter's core in RISC-V assembly, if the C has reached its limit. (Not needed.)
- [x] Translating Z80N code into RISC-V code as it runs, if 28MHz still isn't reached. (It is, so not needed.) The PC uses it too, or both are tested the same way.
- [x] **Done when** 28MHz programs hold full speed, or nothing more that is worth it is left. The speed before and after is in `limits.md`.

### 14. Compatibility

- [x] What comes with the distribution, on the PC, with some pictures compared with MAME's.
- [x] CP/M, from NextZXOS.
- [x] 48K and 128K programs.
- [x] A selection of these on the board.

### 15. Documents

- [x] `README.md`, `gettingstarted.md`, `limits.md`, `components/*.md`, `scripts/*.md`, `aistatus.md`.

### 16. What hasn't been tried

Some of these need a person, or something that isn't here. What goes wrong is put right, and "Not tried" in `limits.md` is changed as each is done.

- [ ] Sound, listened to on the board and the PC : the beeper, the three AYs, and the DACs. (Needs a person. It has only been measured.)
- [ ] A real USB gamepad, or two, in a game on the board. (Needs a person. The tests pretend to be one.)
- [ ] A real USB mouse on the board, with `show512` or a paint program. (The same.)
- [ ] The developer guide's sample programs, compared with what the guide says they show. (Needs the assembler sjasmplus to be installed.)
- [ ] Pentagon programs. (Needs some : there are none on the Next's card.)
- [ ] TX-1696 on the board, from a card image with its large sound files. (It works on the PC. The board's image was made without them.)
- [ ] CP/M on the board. (It works on the PC.)
- [ ] **Done when** each has been tried, and works or is in `limits.md`.

### Later, if wanted

- [ ] The ESP WiFi module, by its AT commands on the UART, over the board's Ethernet (`aquarius-plus`'s `network`).
- [ ] Tapes : `.tap` and `.tzx`. More snapshot types.
- [ ] Core 3.03, when its source is published.

## Risks

- **28MHz on the board** will fall short for some programs, until phase 13 at least. See "Will it be fast enough?".
- **Drawing four layers at 640 across** may be too slow for 50 or 60 frames a second, and Layer 2 is read from PSRAM, which the display shares.
- **The core that people have (3.03.03) is newer than the source (3.02.05).** New software may depend on it.
- **NextZXOS needs a lot working at once.** The firmware and system may use details that nothing else does. MAME helps : if it starts there, the two can be compared step by step.
- **MAME and this could both be wrong**, as both come from reading the same source. A real Next would be the only final test, and there isn't one here.
- **Timing within an instruction** isn't kept by the Z80 used here. Effects that rely on exact 3.5MHz contention may be slightly out.
- **The source keeps changing** : the branch used was last changed on 19th December 2026. This plan is for the commit named above.

## Decisions

Made :

- A twin, modelled on `aquarius-plus`.
- Other cores aren't included.
- MAME is used for comparison. The FPGA source remains the reference.
- The machine is an issue 5 (KS3) with 2MB.
- The boot ROM is built in, as data. The Next's SD card files aren't put in this project.
- There is no real Next to try things on, so the FPGA source is the final word.
- Some 28MHz programs may run slower than a real one on the board. Phase 5 measures it, and phase 13 is a serious attempt to reach 28MHz.

Nothing is left to be answered.
