# Getting Started

This emulates the ZX Spectrum Next. It starts as a Next does : its boot ROM loads the firmware from an SD card, and that starts NextZXOS.

There are two ways to run it, which behave the same :

- **The board** : the Olimex ESP32-P4-PC, with an HDMI monitor, a USB keyboard and an SD card. A mouse, gamepads and a network cable are optional.
- **The PC** : the same emulator in a window. It has only been tried on Linux.

What is different from a real one is in `limits.md`.

## What you need

- **The Next's boot ROM**, which isn't included : it goes in `/systems/roms/spectrum-next/` on the SD card. `python3 source/scripts/getroms.py` gets it for the PC. See `roms.md`.
- For the PC : make, CMake, a C compiler, Python 3, and SDL3's development files.
- For the board : PlatformIO. The first build downloads ESP-IDF, a few GB.
- For `control.py` with the board : pyserial (`pip install pyserial`).
- An SD card image with the Next's system on it : see below. Without one, only programs loaded from the menu (or with `-load`) work.

## The SD card image

The Next's cards are files here : `next.img` is the one it looks for. Its system is on https://www.specnext.com/, in "Latest distribution". There is an image there for emulators, but its FAT32 is too small for the Next's own firmware. Copying it to a new one puts that right :

```
python3 source/scripts/sdimage.py next.img create 1024
python3 source/scripts/sdimage.py next.img copy downloaded.img
```

- On the PC, put it in `source/runtime/storage`, or anywhere with `-storage <directory>`.
- On the board, copy it to the board's own SD card (FAT32), as `/systems/roms/spectrum-next/next.img`, in a card reader. `control.py image next.img` sends it by the USB cable, at about 2MB a minute.

`sdimage.py` also puts files in an image, and gets them out. The first start shows the Next's welcome and settings screens, as a new Next does.

## Running it on the PC

```
make -C source/next run                         build it, and run it
make -C source/next run ARGS="-debug"           with options
```

Built, it is `build/next`, which can be run from anywhere :

```
build/next -storage mycard
```

| Option | Does |
| --- | --- |
| `<file>` | Start this file, from anywhere on the PC. It can be before or after the options |
| `-start <file>` | Start one that is on the storage |
| `-storage <dir>` | Where its files are : the current directory if not given |
| `-sd <file>`, `-sd2 <file>` | The card images. The first is `next.img` if not given |
| `-tape <file>` | Put a `.tzx` or `.tap` in the tape socket |
| `-load <file>` | Start a `.nex`, `.sna` or `.snx`, without NextZXOS |
| `-rom <file>` | Load ROMs, and be the machine they are for : 16K a 48K, 32K a 128K, 64K a +3 |
| `-speed <n>` | Run at n times the speed, 1 to 16 ; 0 is flat out |
| `-debug` | Start in the debugger |
| `-control` | Let `control.py` control it, on TCP port 6565 (this computer only) |
| `-headless` | No window or sound |
| `-frames <n>` | Close after n frames |
| `-screenshot <file>` | Save the picture when it closes, as a PPM file |
| `-sound <file>` | Save the sound, as a WAV file |

## Running it on the board

1. Put a FAT32 SD card in the board, with `next.img` on it, in `/systems/roms/spectrum-next`.
2. Plug in the monitor and the keyboard.
3. Connect the board's USB-C socket to the PC, and :

```
make -C source/next upload
```

It takes about a minute, or longer the first time. The port is `/dev/ttyACM0` ; `SERIAL_PORT` in `source/environment/common.linux.make` changes it. NextZXOS's menu is up 13 seconds after it starts.

**If the board is powered through its Ethernet socket (PoE), do not connect its USB-C socket to a computer.** Olimex's manual warns that this will damage the board or the computer.

## Using it

NextZXOS is as on a Next. Its Browser starts most things. In NextBASIC :

```
.nexload /games/next/warhawk/warhawk.nex        a .nex program
LOAD "game.bas"                                 a BASIC one
SPECTRUM "/games/classic48/darkstar.z80"        a snapshot
.tapein /games/classic48/game.tap               a tape : then LOAD "t:" and LOAD ""
```

### WiFi

Programs that use the Next's WiFi use the board's Ethernet, or the PC's network, with nothing to set up. It answers as an ESP8266 does, joined to an access point called "Network". It has to be on in the menu ("Network").

### Tapes

`.tzx` and `.tap` files can also go in the tape socket, from the board's own SD card : "Tape" in the menu, `-tape`, or `control.py tape`. Then load it as on a Spectrum, with `LOAD ""` in 48K BASIC. Programs with their own fast loaders work, which `.tapein` can't do.

- The tape moves only while a program listens to it, so there is no PLAY or STOP. "Rewind it" shows how far it has got.
- The Next runs flat out as it loads. "Tapes load" in the menu makes it as slow as a real one.

### Keys

| PC | Next |
| --- | --- |
| Shift, Ctrl | Caps Shift, Symbol Shift |
| Alt | Extend |
| Escape | Break |
| Backspace, Delete | Delete |
| Caps Lock | Caps Lock |
| ` | Edit |
| \ | Graph |
| Page Down, End | True and Inverse Video |
| - = / . , ; ' | What they show, with Shift too. ' is always " |
| F1, F4 | Reset, and soft reset |
| F3 | 50 or 60Hz |
| F8 | The CPU's speed |
| F9, F10 | The NMI and Drive buttons |
| Ctrl-F11 | The menu |
| Ctrl-F12 | Turbo, as fast as it will go, on or off |
| Ctrl-Escape | Restart, as the soft reset |
| Scroll Lock | The debugger |

### The menu

The Next stops while it is open. The cursor keys move and change, Return chooses, and Escape closes it.

| Item | Does |
| --- | --- |
| Reset, Soft reset | As turning it off and on, and as its reset button |
| NMI button, Drive button | Its two buttons. NMI is NextZXOS's own menu, or the Multiface |
| Load a program | A `.nex`, `.sna` or `.snx`, straight into memory |
| SD card 1, SD card 2 | Choose an image (`.img` or `.mmc`), or none |
| Speed | Normal, or flat out |
| Frames | What the program chooses, or always 50 or 60Hz |
| Picture | Normal, or stretched over the whole of a wide screen |
| Volume | |
| Left joystick, Right joystick | What the program chooses, or always one type |
| Mouse speed | How much the mouse's movement is divided by |
| Network | Its address, or what is wrong. It is only used for the clock |
| Time zone | For the clock, which the board sets from the network |

The settings are kept in `/software/spectrum-next/next.cfg` on the card, or `next.cfg` on the PC.

### Joysticks and the mouse

The first two USB gamepads are the left and right joysticks : the stick or D-pad, A to fire, and the other buttons as a Mega Drive pad's. With no gamepad, the numeric keypad is the left joystick : 8 4 6 2, with 0 to fire.

A USB mouse is the Next's Kempston mouse.

## The debugger

**Scroll Lock** stops the Next and shows it, on the board and the PC. It has the registers, the code, the banks, the ports and memory.

| Key | Does |
| --- | --- |
| Scroll Lock, F5 or Escape | Run |
| F7 | Step one instruction |
| F8 | Step over a CALL, RST, DJNZ or repeating instruction |
| F9 | The breakpoint, at the top of the code shown ; again, none |
| F2 | Show the code at the PC again |
| 0-9 A-F | Type the code's address ; with Shift or Ctrl, the memory's |
| Up, Down | The memory, a screenful back or on |
| F3 | Show a page of memory ; again, what the Z80 sees |
| F4, F6 | The page before, and after |
| Tab, held | The Next's screen |
| F1 | Reset it |

## Controlling it from the PC

`source/scripts/control.py` controls the emulator from a PC while it runs : the board, over its USB-C cable, or with `-r` the PC version, if that was started with `-control`. In the Windows and Linux downloads it is beside the emulator, as `control.py`, and needs Python 3. It copies files, starts programs, presses keys, takes pictures, reads and changes memory, and measures the speed. [control.md](control.md) has all its commands, as `-h` does.

```
control.py shot   save the display, as shot.png
```

## The launcher

On a board with the launcher, which keeps several systems in its flash, **Shift-Pause goes to the launcher's menu**, and so does Ctrl-Alt-AltGr with Shift. The machine is stopped at once, as when the board is reset. Without the launcher it does nothing.
