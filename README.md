# spec-next

### ZX Spectrum Next emulation on the ESP32-P4-PC board

This is an emulator for the [ZX Spectrum Next](https://www.specnext.com/) : its Z80N at up to 28MHz, 2MB of RAM, ULA, Layer 2, tilemap and sprites, Copper, DMA, three sound chips and SD cards. It starts NextZXOS from a card image. It runs on the Olimex ESP32-P4-PC (HDMI, USB keyboard, SD card) and, the same code, on a PC.

`documents/limits.md` has how fast it is, and what differs from a real one.

| | |
| :-: | --- |
| **The machine** | An issue 5 with 2MB, as core 3.02.05 has it. 48K, 128K, +3 and Pentagon timing, with contention. |
| **The video** | Every layer, resolution, order and blend, and changes in the middle of the picture. It is tested pixel by pixel against a separate model. |
| **Speed** | On the board, every 28MHz program tried runs at real speed, with every frame shown. |
| **Sound** | Three AY or YM chips, the DACs and the beeper, in stereo. |
| **Files** | SD card images, for NextZXOS and CP/M. `.nex`, `.sna` and `.snx` programs start from the menu without one. |
| **Joysticks and mouse** | Two USB gamepads, as any of the Next's joystick types, and a USB mouse. |
| **The menu** | Print Screen : resetting, NMI, programs, cards, speed, picture, joysticks. |
| **The debugger** | Scroll Lock, on the board and the PC : registers, code, memory, stepping and a breakpoint. |
| **`control.py`** | Controls either from the PC : files, keys, memory, pictures, measuring. |

## Quick start

On the PC (CMake, a C compiler, and SDL3) :

```
make -C source/next run
```

On the board (PlatformIO), connected by its USB-C socket :

```
make -C source/next upload
```

It needs an SD card image, which isn't here : `documents/gettingstarted.md` says how to make one.

## Documents

| | |
| --- | --- |
| `documents/gettingstarted.md` | How to build it and use it |
| `documents/limits.md` | How fast it is, and what is different |
| `documents/hardware.md` | The Next's hardware, as emulated |
| `documents/components` | Each part of the emulator |
| `documents/scripts` | The Python scripts, and the tests |
| `documents/sources.md` | Where the facts came from |
| `documents/changes.md`, `plan.md`, `aistatus.md` | What has changed, the plan, and where it is now |

## Acknowledgements

- The ZX Spectrum Next team, whose FPGA source says exactly what the machine does, and NextZXOS's author, Garry Lancaster.
- The authors of the public tests, and of the games and demos on the Next's own card, which it was tried with.

The emulator is by Paul Robson and claude.ai. None of the Next's code is in it, but for the boot ROM, which is its authors'.
