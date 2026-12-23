# control.py : controlling the emulator from the PC

`source/scripts/control.py` controls the emulator, on the board through its USB-C socket, or on the PC if it was started with `-control`.

```
control.py [options] <command> ...
```

| Option | Does |
| --- | --- |
| `-r` | The emulator on the PC, not the board |
| `--port <port>` | The board's port (`/dev/ttyACM0`), or `tcp:host:port` |
| `-t <seconds>` | How long `run` waits |
| `-v` | Show what is sent and received |

While it is talking to the board, the board's log is off.

## Commands

```
ls [dir]                      list the storage (SD card)
get <file> [local]            copy a file from the storage
put <local> ... [file|dir/]   copy a file to the storage, or several into a directory
image <local> [file]          copy a card image, but not its empty parts (default /next.img)
rm <file> ...                 delete files, or empty directories
mv <old> <new>                rename a file
mkdir <dir>                   make a directory

reset [hard]                  reset, as the reset key, or as turning it off and on
pause / resume                stop and start it
run <frames>                  run that many frames, then pause
profile [core] [lines]        where the board's time goes, by function or line, over 2 seconds
speed [n]                     show or set the speed : 1-16 times, 0 flat out
status                        paused or not, and the frame count
network                       its state, and its address

regs [reg=value ...]          show the Z80's registers, or change them
                              (AF BC DE HL IX IY SP PC A F B C D E H L I R)
peek <address> [count]        show memory, as the Z80 sees it
poke <address> <byte> ...     change memory
in <port>                     read a port (16 bits)
out <port> <byte>             write a port
nextreg [reg [byte]]          show all the NextREGs, or one, or write one
slots                         the page in each 8K of the Z80's memory
page <page> [offset] [count]  show one of the 8K pages, wherever it is
start <file>                  start a .nex, .sna or .snx that is on the storage
nmi [drive]                   press the NMI button, or the Drive one
key <keys> ...                press keys, one after another. Those joined with + go
                              together (ctrl+shift+a) ; scroll is the debugger's
load <local> [address] [go]   put a file from the PC in memory (at 0 if no address), and
                              start it there

shot [local]                  save the display, as a PNG file (default shot.png)
bench [seconds]               run flat out for a time (default 10) : its speed
cores [seconds] [speed]       what each core is doing (default : 10 seconds, real speed)

numbers are hex ($ or 0x may go before them, # for decimal).
```

`profile` looks many times a millisecond at where a core of the board is, and needs the board to have what was last built. Core 0 is the machine, core 1 the drawing, sound and USB.

## Examples

```
control.py image next.img                       copy a card image to the board, as /next.img
control.py start /games/game.nex                start a program that is on the storage
control.py key n                                press N
control.py nextreg 7 3                          28MHz
control.py shot game.png                        a picture of it
control.py load test.bin 8000 go                put a program in memory at $8000, and start it
control.py speed 0                              flat out
control.py -r regs                              the Z80's registers, on the PC's emulator
```

Copy one image at a time : it takes a minute for each 2MB that isn't empty, and two copies at once spoil the file.

A script can use it too : `import control`, then `link = control.Link(control.DEFAULT_PORT)`. The tests in `source/tests` do.
