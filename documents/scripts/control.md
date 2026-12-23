# control.py : controlling the emulator from the PC

`source/scripts/control.py` controls the emulator, on the board through its USB-C socket, or on the PC if it was started with `-control`.

```
control.py [options] <command> ...
```

| Option | Does |
| --- | --- |
| `-r` | The emulator on the PC, not the board |
| `--port <port>` | The board's port (`/dev/ttyACM0`), or `tcp:host:port` |
| `-p <page>` | `peek`, `poke`, `load` : in this page of memory, whatever the banks are |
| `-w` | `type` : wait until the screen stops changing |
| `-t <seconds>` | How long `run` waits |
| `-v` | Show what is sent and received |

While it is talking to the board, the board's log is off.

## Commands

```
ls [dir]                      list the storage (SD card)
get <file> [local]            copy a file from the storage
put <local> ... [file|dir/]   copy a file to the storage, or several into a directory
rm <file> ...                 delete files, or empty directories
mv <old> <new>                rename a file
mkdir <dir>                   make a directory

reset [cold]                  reset, as the reset key, or as turning it off and on
pause / resume                stop and start it
run <frames>                  run that many frames (59.94 a second), then pause
speed [n]                     show or set the speed : 1-16 times, 0 flat out
status                        paused or not, and the frame count
cartridge [file]              put in a cartridge from the storage, or take it out, and start again
network                       its state, and its address

regs [reg=value ...]          show the Z80's registers, or change them
                              (AF BC DE HL IX IY SP PC A F B C D E H L I R)
peek <address> [count]        show memory, as the Z80 sees it (-p : in a page)
poke <address> <byte> ...     change memory (-p : in a page)
ports                         the ports $E0-$FF, not changed by reading them
out <port> <byte>             write a port
joy <1|2> <buttons>           hold a hand controller's buttons, joined with + : up down
                              left right k1 k2 k3 k4 k5 k6, or none to let go
key <keys> ...                press keys, one after another. Those joined with + go
                              together (ctrl+shift+a) ; scroll is the debugger's
type <text>                   type text, as the machine takes it : \n or {return}, {esc}
                              {backspace} {tab} {delete} {insert} {home} {end} {up} {down}
                              {left} {right} {pageup} {pagedown} {f1}-{f12} {ctrl-a}-{ctrl-z}
                              are keys. -w waits until the screen stops changing.
screen                        show the text screen
load <local> [address] [go]   put a file from the PC in memory (-p : in a page ; default
                              address 0), and start it there

test <local>                  run a test program (source/tests/machine) from page 32, show
                              what it prints, and go back to the ROMs. The exit code is its.
shot [local]                  save the display, as a PNG file (default shot.png)
bench [seconds]               run flat out for a time (default 10) : its speed
cores [seconds] [speed]       what each core is doing (default : 10 seconds, real speed)

numbers are hex ($ or 0x may go before them, # for decimal).
```

## Examples

```
control.py put game.aqx /games/                 copy a file to the card
control.py type 'RUN "/games/game.aqx"\n'       run it
control.py shot game.png                        a picture of it
control.py load test.bin 4000 go                put a program in memory at $4000, and start it
control.py speed 0                              Turbo
control.py cartridge /roms/Treader.rom          put in a cartridge, and start again
control.py -r regs                              the Z80's registers, on the PC's emulator
```

A script can use it too : `import control`, then `link = control.Link(control.DEFAULT_PORT,False)`. The tests in `source/tests` do.
