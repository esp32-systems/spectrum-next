# The scripts

Python 3 programs, in `source/scripts`, run on the PC.

| Script | Does |
| --- | --- |
| [control.py](control.md) | Controls the emulator, on the board or the PC |
| `boardlog.py [seconds] [-n]` | Restarts the board, and shows its log for a time (10 seconds). `-n` : without restarting it |
| `mkroms.py <C file> <ROM> ...` | Makes the C file of the ROMs that are built in, from `documents/reference`. The build runs it |
| `z80gen.py <directory>` | Makes the Z80's instructions, `source/components/z80/src/z80_*.h`. Run it after changing it |

`control.py` and `boardlog.py` need pyserial (`pip install pyserial`) for the board.

## The tests

In `source/tests`. Those in Python use the board, or with `-r` the PC's emulator, started with `-control`. Each ends by saying how many checks passed.

| Test | Of |
| --- | --- |
| `make -C source/tests/machine` | The Z80, memory, ports and interrupts, on the PC |
| `make -C source/tests/sound` | The AY, against a simple model. `sound/play.py` checks what is really played |
| `video/video.py` | The picture, against a separate model |
| `video/speed.py [seconds]` | How long the worst pictures take to draw, on the board |
| `keyboard/keyboard.py`, `basic/basic.py` | Every key, and plusBASIC with its files |
| `esp32/esp32.py`, `network/network.py` | The ESP32's messages, and the network |
| `input/input.py`, `menu/menu.py` | Gamepads and the mouse (it pretends they are there), and the menu |
| `speed/speed.py` | How fast real programs run |
| `make -C source/tests/input live` | A person tries every key, the mouse and pads, and it lists those seen |
| `testdisplay`, `testinput`, `testsound`, `teststorage` | Small programs for the board's hardware, one each |
