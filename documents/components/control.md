# Control

`source/components/control`

Control of the emulator from the PC : on the board through the USB-C socket that the log uses, on the PC a TCP port (`-control`, 127.0.0.1:6565). `source/scripts/control.py` is the other end : see [its document](../scripts/control.md).

## Usage

```c
while (COMAppRunning()) {
    CTLUpdate();                                            // Do what has come in, for up to 20ms
    ...
}
```

## The protocol

A command is a line of text : a word, then its arguments, separated by spaces. Numbers, names and data are all in hex (names and data as two digits a byte), so nothing needs quoting. The reply is a line : `OK`, perhaps with an answer, or `ERR` and a message.

`HELLO` starts it, and turns the log off. `BYE`, or 10 seconds with no commands, turns it on again.

```
HELLO                       Start : the log is turned off
BYE                         End : the log is turned on again (also after 10s silence)
STATUS                      OK <paused> <frames left to run> <frame count>

DIR <dir>                   OK <entries> : each <D or F>:<size>:<name>, comma separated
READ <file> <offset> <n>    OK <data> : up to n bytes (n up to 4096) from offset
WRITE <file> <offset> <data>   Write into an existing file (extending it at its end)
ZERO <file> <offset> <n>    Write n zeros
CREATE <file>               A new empty file (replacing any)
DELETE <file>               Delete a file, or an empty directory
RENAME <old> <new>
MKDIR <dir>

REGS                        OK then AF BC DE HL IX IY SP PC AF' BC' DE' HL' I R IM IFF1
SETREG <reg> <value>        AF BC DE HL IX IY SP PC, or A F B C D E H L I R
PEEK <address> <n>          OK <data> : up to 4096 bytes, as the Z80 sees them now
POKE <address> <data>
PAGE <page> <offset> <n>    OK <data> : from one of the 8K pages, wherever it is
IN <port>                   OK <data> : read a port, as the Z80 does (16 bits)
OUT <port> <value>          Write a port
NEXTREG <reg> [value]       OK <value> : read a NextREG, or write it first

LOAD <file>                 Start a .nex, .sna or .snx that is on the storage
NMI [drive]                 The NMI button, or with 1 the Drive one
RESET [hard]                0 the reset key, 1 off and on
PAUSE, RESUME               Stop and start the machine
RUN <frames>                Run that many frames, then pause
SPEED [n]                   OK <n> : times real speed, 0 flat out
KEYS <modifiers> [codes]    Hold these USB keys (hex pairs, 6 at most), until the next KEYS
REPORT <type> <id> <data>   Pretend that a USB device sent this : D (its descriptor), G
                            (a pad), U (unplugged) or M (mouse). id is its VID and PID
MENU                        OK, and if the menu is open what it shows
NETWORK                     OK <state> <address> : 0 off, 1 broken, 2 no cable, 3 no address,
                            4 ready

LINE <y>                    OK <count><colour>... : a line of the display (720), count 3
                            digits, colour 6 (red, green, blue) ; or = as the one above
SOUND                       OK <data> : the last 10ms played, 16 bit samples, left, right
STATS                       OK <us> <T-states> <us busy> <frames> <drawn> <free memory>
TASKS                       OK <name>:<core>:<us>, ... since the last TASKS (the board)
PROFILE <us> <core>         Look at where a core is, every so many microseconds (the board)
PROFILE 0 <from>            Stop, and OK <addresses> : from that one, four bytes each
```

## Files

`include/control_module.h` and `src/control.c`.
