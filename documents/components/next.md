# Next

`source/components/next`

The machine. [hardware.md](../development/hardware.md) says what it does ; this says where that is, and how it runs.

## Usage

`include/next_module.h` is the interface for the application and `control` :

```c
if (!NXInitialise()) ...                                    // Make it, and turn it on
while (COMAppRunning()) NXUpdate();                         // Run what is due, and draw it
```

## Files

| File | |
| --- | --- |
| `next_run.c` | Real time : how many frames are due, which are drawn, pausing |
| `next_machine.c` | A frame, line by line |
| `next_memory.c`, `next_ports.c`, `next_registers.c` | What the Z80 sees, the ports, the NextREGs |
| `next_contended.c` | The copy of the Z80 with contention, only used at 3.5MHz |
| `next_interrupts.c`, `next_nmi.c`, `next_ctc.c` | Interrupts, the divMMC and Multiface, the timers |
| `next_copper.c`, `next_dma.c` | Those |
| `next_video.c` | Queues what is to be drawn, and shows it |
| `next_paint.c`, `next_layers.c`, `next_sprites.c` | Drawing a line |
| `next_sound.c` | The three AYs, the DACs and the beeper |
| `next_keys.c`, `next_joystick.c` | Input |
| `next_sdcard.c`, `next_clock.c` | The SPI cards, and the I2C clock |
| `next_load.c` | Loading programs without NextZXOS |
| `source/next/menu.c`, `settings.c` | The menu, and `specnext.cfg`. They are in the application, not here |
| `next_empty.c` | What isn't emulated : the UARTs and the FPGA's buttons |

`next_module_local.h` has `nx`, the machine's state. `next_devices.h` has what each device offers the rest.

## Time

Everything is timed in ticks of 28MHz from the start of the frame. `nx.now` is up to where the Z80 has run, and `NXTime()` is now, in the middle of an instruction too. `_RunLine()` finds what is next (an interrupt, the Copper, a timer, the DMA, the end of the line), and runs the Z80 to there. Anything that changes what is next sets `z80.stop`.

## Drawing

Before anything that is seen changes, `NXVideoSync()` queues the picture as far as the beam. A job is part of a line : a copy of the registers and of the ULA's bytes. Layer 2, tiles and LoRes are read when it is drawn. Colours, sprites and patterns are the drawing's own copies, changed by a second queue, in order with the jobs. On the board core 1 does the jobs ; on the PC they are done at once. The queue holds more than a frame, so the machine never waits for the drawing : a frame that isn't finished in time means the next isn't drawn.

`NXPaintPart()` paints the layers over each other, from the back. It returns false for what it can't do : blending, stencil, and a few orders of layers. `NXDrawPart()` then makes each layer apart, and mixes them pixel by pixel, which is slower. `source/tests/video` checks both against its own model.

A line is 320 pixels, or 640 halves if anything on it needs them. One that is the same as the last frame's isn't sent to the display.

## Sound

`next_sound.c` works out when something audible next changes, and makes the samples up to there in one go. Each chip keeps its own next change. Tones above 21kHz are their average.
