# The components

Each is a directory in `source/components`, with an `include` (its interface) and a `src`. They are the same code on the board and the PC ; what differs is inside `#ifdef RUNTIME`, or has a PC version in `source/runtime/source`.

| Component | Does |
| --- | --- |
| [next](next.md) | The machine : memory, ports, NextREGs, video, sound, cards, the menu and settings |
| [control](control.md) | Control from the PC |
| [network](network.md) | The network, and the clock set from it |
| [z80](z80.md) | The Z80N, and its debugger |

The rest are the hardware, and come from aquarius-plus and c65-emulator, by the same author : `common` (logging, time, starting, the font, the profiler), `display` (HDMI, or a window), `sound` (the codec, or SDL), `storage` (the SD card, a USB key, or a directory), `usb`, `keyboard` and `hid` (mice and gamepads).

## Which core does what, on the board

| Core | |
| --- | --- |
| 0 | The Z80 and the machine, making the sound, `control.py`'s commands |
| 1 | Drawing the lines, playing the sound, USB, the network |
