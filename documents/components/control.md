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
HELLO                       Start : the log is turned off. OK AQPLUSCONTROL <version>
BYE                         End : the log is turned on again (also after 10s silence).
STATUS                      OK <paused> <frames left to run> <frame count>
DIR <dir>                   OK <entries> : each <D or F>:<size>:<name>, comma separated
READ <file> <offset> <n>    OK <data> : up to n bytes (n up to 4096) from offset
WRITE <file> <offset> <data>   Write into an existing file (extending it at its end)
CREATE <file>               A new empty file (replacing any)
DELETE <file>               Delete a file, or an empty directory
RENAME <old> <new>
MKDIR <dir>
REGS                        OK then AF BC DE HL IX IY SP PC AF' BC' DE' HL' I R IM IFF1
SETREG <reg> <value>        AF BC DE HL IX IY SP PC, or A F B C D E H L I R
PEEK <address> <n>          OK <data> : up to 4096 bytes, as the Z80 sees them now
POKE <address> <data>
PAGEREAD <page> <offset> <n>      The same, from a page (0-3F), whatever the banks are
PAGEWRITE <page> <offset> <data>
PORTS                       OK <data> : what $E0-$FF read, with no side effects
IN <port> [n]               OK <data> : read a port, n times, as the Z80 does (16 bits)
OUT <port> <value>          Write a port
ESP32 <data>                OK <data> : a message to the ESP32, and its reply
RESET <cold> [skip]         0 the reset key, 1 off and on ; 1 to skip the first screen, if
                            that is chosen (without it, it is always shown)
PAUSE, RESUME               Stop and start the Aquarius+
RUN <frames>                Run that many frames, then pause
SPEED [n] [turbo]           OK <n> : times real speed, 0 flat out. <turbo> 1 for 7.16MHz at least
JOY <n> <value>             What is on hand controller 0 or 1 (0 bits pressed), until it is
                            FF
KEYS <modifiers> [codes]    Hold these USB keys (hex pairs, 6 at most), until the next KEYS
TEST <n>                    1 start the test program in page 32, 2 how is it doing, 0 go back
                            to the ROMs : OK <exit code, - if running> <what it printed>
CARTRIDGE [file]            Put it in, or with no file take it out. RESET 1 to use it
NETWORK [<in>]              OK <state> <address> : 0 off, 1 broken, 2 no cable, 3 no address,
                            4 ready. <in> 0 pretends that the cable is out, 1 in
MENU                        OK, and if the menu is open the row chosen and its text, 36 x 18
REPORT <type> <id> <data>   Pretend that a USB device sent this : D (its descriptor), G
                            (a pad), U (unplugged) or M (mouse). id is its VID and PID
KEYSJOY <0 or 1>            The keyboard is the first hand controller
TYPE [data]                 OK <n> : type these characters ; n are waiting to be
SCREEN                      OK <columns> <rows> <data> : the text screen's characters
STATS                       OK <us> <T-states> <us busy> <frames> <drawn> <free memory>
SOUND                       OK <data> : the last 10ms played, 16 bit samples, left, right
LINETIMES                   OK <cycles> <lines> <slowest> <cycles per us> <making> :
                            drawing (making is part of cycles), since the last LINETIMES (the board)
TASKS                       OK <name>:<core>:<us>, ... since the last TASKS (the board)
LINE <y>                    OK <count><colour>... : a line of the display (720), count 3
                            digits, colour 6 (red, green, blue) ; or = as the one above
```

## Files

`include/control_module.h` and `src/control.c`.
