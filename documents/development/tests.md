# The scripts

Python 3 programs, in `source/scripts`, run on the PC.

| Script | Does |
| --- | --- |
| [control.py](../control.md) | Controls the emulator, on the board or the PC |
| `getroms.py [directory]` | Gets the ROM from its own project, and checks it : [roms.md](../roms.md) |
| `boardlog.py [seconds] [-n]` | Restarts the board, and shows its log for a time (10 seconds). `-n` : without restarting it |
| `mamecompare.py [-frames n] <program> ...` | Runs a program here and in MAME, and compares the memory it leaves. The start of the file says where MAME's ROMs have to be |
| `sdimage.py <image> <command>` | Looks in SD card images, puts files in them, makes new ones, and copies one to another (which makes the emulators' image work here) |
| `z80gen.py <directory>` | Makes the Z80's instructions, `source/shared/parts/z80/src/z80_*.h`. Run it after changing it |

`control.py` and `boardlog.py` need pyserial (`pip install pyserial`) for the board.

## The tests

In `source/tests`. Each ends by saying how many results were wrong. They need z80asm, and `make -C source/next emulator` first.

| Test | Of |
| --- | --- |
| `make -C source/tests/z80` | The Z80N's instructions, against a model and MAME. `make zex` runs ZEXDOC and ZEXALL |
| `make -C source/tests/machine` | Memory, ports, interrupts, timing, contention, devices, loading |
| `make -C source/tests/video` | Random pictures, against a separate model. It uses every processor : one at a time |
| `make -C source/tests/sound` | The AYs, DACs and beeper, measured in what they make |
| `make -C source/tests/input` | Joysticks and the mouse (it pretends they are there), and the menu |
| `make -C source/tests/games` | The 20 games and demos on the Next's own card, started by NextZXOS : three pictures of each against `games.txt`. `games.py -sheet all.png` shows them. It needs `next.img` in `/systems/roms/spectrum-next` |
| `video/worst.py` | How long the slowest pictures take to draw, on the board |
| `speed/speed.py` | How fast the Z80N is on the board, for each kind of work |
| `speed/programs.py` | Whether real programs keep up, on the board |
| `testdisplay`, `testinput`, `testsound`, `teststorage` | Small programs for the board's hardware, one each |
