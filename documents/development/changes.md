# Changes

What has changed, newest first.

## 1st January 2027 : version 1.6

- **Ctrl-F11 opens the menu**, and closes it. It was Print Screen, which Windows and Linux use for a picture of the screen. Print Screen is now an ordinary key.
- **The Windows and Linux downloads have `control.py`**, which works the emulator from a script or the command line. It needs Python 3. `control.md` has its commands.
- `install.md` explains the launcher, which keeps several emulators on the board.

## 1st January 2027 : version 1.5

- **On the SD card, everything but the ROMs is in `/software/spectrum-next`**, which was `/spectrum-next`. Move yours, or it won't find them. That is the games, the disks, and the settings. The ROMs stay in `/systems/roms/spectrum-next`.
- **The function keys are the computer's own again** : of those that controlled the emulator only Ctrl-F12 (turbo) is left, and the rest is in the menu (Print Screen).
- **On the PC, a file is started by its name by itself**, as the last thing on the line. `-start` is for one on the storage. `usage.md` has them.
- The parts that the emulators have in common are in one place, https://github.com/esp32-systems/components, as `source/shared`. Nothing is different to use. A `git clone` needs `--recurse-submodules`, or the first `make` fetches it.

## 29th December 2026 : version 1.4

- **On the SD card, the ROMs go in `/systems/roms/spectrum-next`**, which were in `/roms`. **Everything else is in `/spectrum-next`**, which was `/next`. Move yours, or it won't find them.
- **A quick tap of Scroll Lock always stops it for the debugger**, and quick taps of the debugger's own keys work too. One that was let go before the debugger looked was missed.
- **The menu's lists start in `/spectrum-next`**, if it is there and nothing has been chosen yet, and not at the top of the card. `next.img` is looked for there too, and not at the top of the card.
- **The lists of files show everything.** What can't be used here is grey, after the rest.

## 28th December 2026 : version 1.3

- **Shift-Pause goes to the launcher's menu**, and so does Ctrl-Alt-AltGr with Shift, on a board that has the launcher.
- **`control.py` is the same in every one of these emulators.** What is only for this one is in `machine.py`, beside it. All the commands are in `documents/control.md`. Some have changed : `run` takes its frames in decimal. It can `try` a file from the PC, and `shot` takes PNG or PPM.
- **The debugger's keys are the same in every one of these emulators.** Up and Down move its memory, and Escape runs it. They are all in `documents/usage.md`.
- **The debugger's cycles are those since the frame began**, in decimal.
- **The debugger's names are green and its values cyan**, in columns.

## 26th December 2026 : version 1.2

- **WiFi.** The UART has an ESP8266 on it, which answers its AT commands, with up to five TCP connections over the Ethernet. `source/tests/wifi/wifi.py` tries it with a server of its own.
- **Tapes in the tape socket**, `.tzx` and `.tap` : "Tape" in the menu, `-tape`, and `control.py tape`. The tape moves while a program listens to it, and the Next runs flat out meanwhile. `source/tests/tape/tape.py` loads a program from each kind of block.

## 26th December 2026 : version 1.1

- **The board's green LED flashes while something loads.**
- **The menu doesn't flash** as the selection moves : only the rows that changed are drawn.
- **In a list of files, a letter goes to the first name that starts with it**, and again to the next.

## 25th December 2026

### GitHub builds it, and it is as the reference says

- A Linux version, a Windows one, and a file for the board, on each push, and a release for each tag. `github.md`.
- It is under the MIT licence, with the parts by others in `NOTICE`. `install.md` says how to put it on the board or run it on Windows.
- ROMs are loaded into PSRAM, so the internal memory is left for the machine.
- The Next takes its memory before the ROM is waited for, and the ROM is loaded into PSRAM, as the C128 found it had to.
- Ctrl-F12 is turbo, and Ctrl-Escape a reset. `-type` and `control.py type` type text. The settings are in `next.cfg` ; the old `specnext.cfg` is still read.

### ROMs are files on the SD card

- They aren't built in. Each is a file in `/roms/next/`, read when it starts (`components/roms`). It lists any that are missing, and waits. `../roms.md`.
- The boot ROM was taken out of the history too, at the owner's request, so every commit's ID from before then has changed.
- `getroms.py` fetches them, and `control.py roms` sends them to the board.

### The C128 is the reference design

- The shared parts (`common`, `display`, `storage`, `sound`'s header, the board's build and the PC's `runtime`) are the C128's newer ones.
- The menu and settings are in the application, `source/next`. The machine is given the menu's key handler (`NXSetKeyFilter()`), and `control` its text (`CTLSetMenu()`).
- The old copies of the Z80's made files, `source/z80_*.h`, are gone. Nothing used them.
- The documents are arranged as the C128's are, with `todo.md`, `enhancements.md` and `validation.md` added.

## 24th December 2026

### Phases 14 and 15 : programs, and the documents

- The programs on the Next's card were tried on the PC, and a selection on the board : `limits.md`. CP/M works.
- `README.md`, `usage.md` and `components/next.md`.

### Phases 12 and 13 : the board's speed

- 28MHz programs run at full speed. The Z80 reads its code through a pointer, not by looking up the page for each byte.
- The drawing's queue holds a whole frame, so the machine doesn't wait for it. The registers are only copied when they change.
- Each sound chip is only worked out when it changes. Tones too high to hear are their average.
- LoRes is painted like the rest, and Layer 2 at 320 and 640 reads four lines at once.

- Lines are drawn by painting the layers over each other, sprites are worked out only when one changes, and the display's pixels are made a word at a time. Drawing takes about half as long.
- When the machine is late, 30 frames a second are still drawn, not 10.
- `control.py profile` says where either of the board's cores spends its time.
- `source/tests/speed` : the Z80 alone (`speed.py`), and real programs (`programs.py`).

## 23rd December 2026

### Phase 11 : the menu

- Print Screen or F12 opens it : resets, NMI and Drive, loading programs, the SD cards, speed, 50 or 60Hz, a wide picture, volume, joystick types, mouse speed, network and time zone. They are kept in `specnext.cfg`.
- F1, F3, F4, F8, F9 and F10 are the Next's own function keys.

### Phase 10 : joysticks and the mouse

- Two USB pads, as each of the Next's joystick types, and a Kempston mouse. Without a pad the numeric keypad is the left joystick.

### Phase 9 : sound

- Three AY or YM chips, the four DACs with all their ports, and the beeper. `-sound` saves it as a WAV file.
- The Aquarius+'s AY isn't used any more : this one is written from the Next's.

### Phase 8 : storage, and NextZXOS

- An SD card, from an image file (`-sd`, or `next.img`), and the clock. NextZXOS starts, and loads and saves.
- `control.py image` sends an image to the board, leaving out its empty parts. `scripts/sdimage.py` makes and changes them.

### Phase 7 : the Copper, DMA and CTC

### Phase 6 : Layer 2, the tilemap and sprites

- Every layer, order and blend, checked by `source/tests/video` against a separate model, and by the public Next tests against photographs of a real one.

### Phase 5 : on the board

- Drawing is done by core 1, from a queue with copies of the registers and the ULA's bytes. 28MHz went from 0.55 to 2.4 times real speed, flat out.
- The boot ROM starts on the board, and looks for its SD card.

### Phase 4 : a Spectrum

- The ULA's picture, palettes, keyboard, beeper, contention and floating bus. The 48K and 128K ROMs start, and BASIC works. Games wait for phase 8, to load them.

### Phase 3 : the machine

- Memory, NextREGs, ports, the four speeds, each frame timing, ULA and line interrupts, hardware IM 2, NMI.
- `-load` starts a `.nex`, `.sna` or `.snx`, and `-rom` loads ROMs.
- `control.py` : `nextreg`, `slots`, `page`, `start` and `nmi`.
- `source/tests/machine` tests it, against the FPGA source's rules and MAME.
- The test ports are `$D3` (print) and `$D7` (exit). They were `$D1` and `$D3`, but `$D1` is also `$7FFD`.

### Phase 2 : the Z80N

- The new instructions, 28MHz wait states, and stackless NMI. ZEXDOC and ZEXALL pass.

### Phase 1 : the framework

- `aquarius-plus`'s, with an empty machine, on the PC and the board.

### The start

- The plan (`plans.md`) is agreed : a twin emulator, for the ESP32-P4-PC and the PC, modelled on `aquarius-plus`.
- `aistatus.md`, the state of the project, `limits.md`, and this file.
- The reference is the FPGA source, branch `30205` (core 3.02.05). MAME is for comparison.
- Other FPGA cores are left out.
- Decided : an issue 5 with 2MB, and the boot ROM built in. There is no real Next to test on.
