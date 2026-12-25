# The Next's hardware, as emulated

What the ZX Spectrum Next does, as far as this emulator needs it. It is from the FPGA source, branch `30205` (core 3.02.05), for the issue 5 board. `sources.md` says which file each part came from. Numbers with a `$` are hex. "Soft" and "hard" are what a register is after that kind of reset ; a hard reset does the soft ones too.

## Clocks

- The master clock is 28MHz. A pixel (of 256 across) is 4 ticks. A T-state is 8, 4, 2 or 1 ticks at 3.5, 7, 14 and 28MHz.
- At 28MHz a memory read has one wait state : from the RAM, and from bank 5. A write has none.

## The frame

Horizontal positions are in pixels, and count from the start of blanking.

| Timing | Pixels | Lines | The 256 x 192 starts at | Interrupt at (pixel, line) |
| --- | --- | --- | --- | --- |
| 48K, 50Hz | 448 | 312 | 128, 64 | 116, 0 |
| 48K, 60Hz | 448 | 264 | 128, 40 | 116, 0 |
| 128K, 50Hz | 456 | 311 | 136, 64 | 128, 1 |
| 128K, 60Hz | 456 | 264 | 136, 40 | 128, 0 |
| +3, 50Hz | 456 | 311 | 136, 64 | 126, 1 |
| +3, 60Hz | 456 | 264 | 136, 40 | 126, 0 |
| Pentagon | 448 | 320 | 128, 80 | 439, 319 |

- The line that programs see (NextREG `$1E`/`$1F`, the line interrupt and the Copper) is 0 at the first line of the 256 x 192. `$64` is added to it.
- The 320 x 256 picture has 32 pixels, or lines, on each side of the 256 x 192.

## Contention

Only at 3.5MHz, not with Pentagon timing, and not with NextREG `$08` bit 6 set. Only 16K banks 0 to 7 have it.

| Timing | Banks |
| --- | --- |
| 48K | 5 |
| 128K | 1, 3, 5, 7 |
| +3 | 4, 5, 6, 7 |

- Ports : even ones, `$7FFD`, and ULAplus's `$BF3B` and `$FF3B`.
- 48K and 128K hold the clock. The +3 uses WAIT, for memory only.

## Memory

The RAM chip is 2MB. Programs number it in 8K pages, 0 to 223, and page 0 is at `$040000`.

| Address | What |
| --- | --- |
| `$000000` | The Spectrum's ROMs, 64K : ROM 0 to 3 |
| `$010000` | The divMMC's ROM, 8K |
| `$014000` | The Multiface : ROM 8K, then RAM 8K |
| `$018000` | Alternate ROM, 128K's, 16K |
| `$01C000` | Alternate ROM, 48K's, 16K |
| `$020000` | The divMMC's RAM, 128K : 16 banks of 8K |
| `$040000` | Pages 0 to 223 |

Pages 10, 11 (bank 5) and 14 (the first half of bank 7) aren't in the chip, but in the FPGA's own RAM, where the ULA and tilemap read them.

### What the CPU sees

`$0000`-`$3FFF`, the first of these that applies :

1. The boot ROM, at `$0000`-`$1FFF` and for reading only, until NextREG `$03` is written.
2. The Multiface. Its RAM, at `$2000`, can be written.
3. The divMMC's ROM or RAM. (Not over the Multiface.)
4. Layer 2, if it is mapped for this kind of access.
5. The MMU's page, if it isn't `$FF`.
6. In configuration mode, the 16K of the chip that NextREG `$04` chooses. It can be written.
7. The alternate ROM, or the ROM. The ROM can't be written.

`$4000`-`$BFFF` : Layer 2, but only if it is mapped as 48K, then the MMU's page. `$C000`-`$FFFF` : the MMU's page. With a page of `$E0` or more there is no memory.

### The ROM

| Machine type | ROM |
| --- | --- |
| 48K | Always ROM 0. It counts as "ROM 3" for the divMMC |
| 128K, Pentagon | `$7FFD` bit 4 : 0 or 1. ROM 1 counts as ROM 3 |
| +3 | `$1FFD` bit 2 and `$7FFD` bit 4 : 0 to 3 |

- NextREG `$8C` bits 5 and 4 lock it, whether or not the alternate ROM is on. +3 : if either is set they are the ROM's number. 128K : if either is set the ROM is bit 5.
- Alternate ROM : with bit 7 set, and bit 6 clear, it is read instead of the ROM. With bit 6 set the ROM is read, and writes go to the alternate ROM. It is the 48K one if the ROM would be the 48K one.

### Paging

- A write to `$7FFD`, `$DFFD`, `$1FFD` or `$EFF7` sets MMU0 and 1 to `$FF`, and MMU6 and 7 to the bank chosen. So does NextREG `$8E`, but the bank only if its bit 3 is set.
- The bank is `$DFFD` bits 3-0, then `$7FFD` bits 2-0. With Pentagon mapping (NextREG `$8F`) it is `$7FFD` bits 7, 6, 2, 1, 0, and for 1024K bit 5 as well, above them.
- `$7FFD` bit 5 locks the paging ports, except in Pentagon 1024K mapping. NextREG `$08` bit 7 unlocks it.
- `$1FFD` bit 0 is the +3's all RAM mode. Bits 2-1 choose the banks, from `$0000` up : 0,1,2,3 ; 4,5,6,7 ; 4,5,6,3 ; 4,7,6,3. Leaving it puts MMU2-5 back to banks 5 and 2.
- After a reset the MMUs are `$FF`, `$FF`, 10, 11, 4, 5, 0, 1.

## The divMMC

Port `$E3` : bit 7 `conmem`, bit 6 `mapram` (stays set until NextREG `$09` bit 3), bits 3-0 the bank.

While `conmem` is set, or it has mapped itself :

| | `mapram` clear | `mapram` set |
| --- | --- | --- |
| `$0000`-`$1FFF` | Its ROM | Bank 3, read only |
| `$2000`-`$3FFF` | The bank | The bank, but bank 3 is read only |

It maps itself in when an instruction is fetched from an entry point, if NextREG `$0A` bit 4 is set. "Instant" means that this fetch comes from the divMMC, "delayed" that the next does.

- The RST addresses : `$B8` turns each on, `$B9` says whether always or only when ROM 3 is there, `$BA` whether instant.
- `$BB` has the rest : bit 7 `$3D00`-`$3DFF` (instant) ; 5 `$056A`, 4 `$04D7`, 3 `$0562`, 2 `$04C6` (delayed). All of these need ROM 3. Bits 1 (instant) and 0 (delayed) are `$0066`, only after the Drive button.
- It goes out again after a fetch from `$1FF8`-`$1FFF` (`$BB` bit 6), or at a RETN.

## The Multiface

- The button causes an NMI. A fetch from `$0066` then maps it in. RETN, or reading the disable port, takes it out.
- Reading the enable port maps it in, if it isn't "invisible". The button makes it visible. Writing the disable port (the enable port, for the +3's) makes it invisible. The Multiface 1 is never invisible.
- The ports, by NextREG `$0A` bits 7-6 (enable, disable) : 0 `$3F`, `$BF` ; 1 `$BF`, `$3F` ; 2 and 3 `$9F`, `$1F`.
- An NMI from it, or the divMMC, waits while the other is in use.

## Ports

`x` is any digit. Bits of the address not given aren't looked at. NextREG `$82`-`$85` turn most of them off : the last column is the bit, 0 being `$82` bit 0.

| Port | | What | Bit |
| --- | --- | --- | --- |
| Even | RW | ULA. Read : keys 4-0, EAR 6. Write : border 2-0, MIC 3, speaker 4 | |
| `$FF` | RW | Timex mode : screen 2-0, hi-res colour 5-3, ULA interrupt off 6. Reads the floating bus unless `$08` bit 2 is set | 0 |
| `$7FFD` | W | Address `0xxxxxxxxxxxxx01`, or `01xxxxxxxxxxxx01` with +3 timing | 1 |
| `$DFFD` | W | `1101xxxxxxxxxx01`. Before the AY | 2 |
| `$1FFD` | W | `0001xxxxxxxxxx01` | 3 |
| `$0FFD` | R | `0000xxxxxxxxxx01`. The +3's floating bus | 4 |
| `$2FFD` `$3FFD` | RW | The +3's disk : only traps (`$D8`) | |
| `$EFF7` | W | `1110xxxx11110111`. Pentagon 1024K : bit 3 bank 0 at `$0000`, bit 2 set for ordinary mapping | 26 |
| `$243B` `$253B` | RW | NextREG number, and its value | |
| `$103B` `$113B` | RW | I2C clock and data, bit 0 | 10 |
| `$123B` | RW | Layer 2 | 15 |
| `$133B`-`$163B` | RW | UART : transmit and status, receive and prescaler, select, frame | 12 |
| `$183B`-`$1F3B` | RW | CTC channels 0-7, of which 0-3 are there | 27 |
| `$BF3B` `$FF3B` | RW | ULAplus : register, data | 24 |
| `$0B` | RW | DMA, as a Zilog one | 25 |
| `$6B` | RW | DMA, as the Next's | 5 |
| `$FFFD` | RW | `11xxxxxxxxxxx101`. AY : register, chip and channels | 16 |
| `$BFFD` | RW | `10xxxxxxxxxxx101`. AY data. Read only with +3 timing | 16 |
| `$BFF5` | R | `10xxxxxxxxxx0101`. The AY chosen 7-6, and its register 4-0 | 16 |
| `$E3` | RW | divMMC | 8 |
| `$E7` `$EB` | RW | SPI : chip select, data | 11 |
| `$FADF` `$FBDF` `$FFDF` | R | Mouse : buttons 2-0 and wheel 7-4, X, Y | 13 |
| `$1F` `$37` | R | Joysticks 1 and 2 : right, left, down, up, B, C, A, start from bit 0. `$DF` is `$1F` too, with the mouse off | 6, 7 |
| `$303B` | RW | Write : the sprite, and pattern. Read : collision 0, too many 1. Reading clears them | 14 |
| `$57` `$5B` | W | Sprite attributes, patterns | 14 |

The DACs, all written : A `$1F` `$F1` `$3F` ; B `$0F` `$F3` ; C `$4F` `$F9` ; D `$5F` ; A and D `$DF` `$FB` ; B and C `$B3`. With soundrive mode 2 on, `$FB` is only D. The bits are 17 for `$1F` `$0F` `$4F` `$5F`, 18 for `$F1` `$F3` `$F9` `$FB`, 19 for `$3F` `$5F`, 20 for `$0F` `$4F`, 21 for `$FB`, 22 for `$B3`, 23 for `$DF`.

### Layer 2, `$123B`

- With bit 4 clear : map writes 0, show it 1, map reads 2, use the shadow bank (`$13`) not `$12` for mapping 3, what to map 7-6. That is the first, second or third 16K at `$0000`, or all 48K.
- With bit 4 set : bits 2-0 are added to the bank mapped.

### ULAplus

`$BF3B` : bits 7-6 0 choose the colour in bits 5-0, 1 choose the mode. `$FF3B` is then the colour, as `GGGRRRBB`, or bit 0 turns it on. The 64 colours are 192-255 of the ULA palette being written.

### The AYs

`$FFFD` with bits 7-5 clear chooses a register. With bits 7 and 4-2 set, if turbosound is on, bits 1-0 choose the chip (3 the first, 2 the second, 1 the third), and bits 6 and 5 turn on its left and right.

### The UARTs

- `$153B` : bit 6 the UART (0 ESP, 1 Pi) ; with bit 4 set, bits 2-0 are the top of the prescaler.
- `$163B`, `$18` after a hard reset : reset 7, break 6, flow control 5, bits in a byte less 5 4-3, parity 2, odd 1, two stop bits 0.
- `$133B` read : break 7, framing error 6, error before the next byte 5, transmit empty 4, receive 3/4 full 3, overflow 2, transmit full 1, a byte waiting 0. Reading clears 6 and 2.
- `$143B` read : a byte, 0 if there is none. Write : with bit 7 set the prescaler's bits 13-7, else 6-0.
- 512 bytes to receive, 64 to send. The speed is the master clock over the prescaler.

## The NextREGs

The Copper can only write `$00` to `$7F`.

### The machine

| | | What | Reset |
| --- | --- | --- | --- |
| `$00` | R | Machine : `$0A` for a Next, `$08` for an emulator | |
| `$01` | R | Core version : `$32` | |
| `$02` | RW | Reset. Write : bus and ESP reset 7, clear I/O trap 4, Multiface NMI 3, divMMC NMI 2, hard reset 1, soft reset 0. Read : bits 1 and 0 are which the last was | |
| `$03` | RW | Machine type 2-0, only written in configuration mode : 1 48K, 2 128K, 3 +3, 4 Pentagon. 7 goes into configuration mode. Timing 6-4 (the same numbers), written if bit 7 is set and not locked. Bit 3 locks the timing, or unlocks it. Any write turns the boot ROM off | |
| `$04` | W | Configuration mode : the 16K at `$0000` | Hard 0 |
| `$05` | RW | Joystick 1 mode 3, 7-6 ; joystick 2 mode 1, 5-4 ; 60Hz 2 ; scan doubler 0 | |
| `$06` | RW | Speed key 7, beeper only to the speaker 6, 50/60Hz key 5, Drive button 4, Multiface button 3, PS/2 mode 2, sound chips 1-0 (YM, AY, ZXN8950, held in reset) | Soft : 7 and 5 set. Hard : the rest 0 |
| `$07` | RW | CPU speed 1-0. Read : the actual speed 5-4 | Soft 0 |
| `$08` | RW | Unlock `$7FFD` 7 (reads 1 if unlocked), no contention 6, stereo ACB 5, speaker 4, DACs 3, read Timex port 2, turbosound 1, issue 2 keyboard 0 | Soft : 6 clear. Hard `$10` |
| `$09` | RW | Mono for AY 2, 1, 0 7-5, sprite numbers tied 4, clear `mapram` 3, HDMI silent 2, scan lines 1-0 | Soft : 4 clear. Hard 0 |
| `$0A` | RW | Multiface type 7-6, swap SD cards 5 (if bit 2 set), both in configuration mode ; divMMC automap 4, swap mouse buttons 3, mouse speed 1-0 | Hard `$01` |
| `$0B` | RW | Joystick I/O mode | Soft `$01` |
| `$0E` | R | Core version, the last part : `$05` | |
| `$0F` | R | Board : 3 for issue 5 | |
| `$10` | RW | Change core. Read : Drive button 1, Multiface button 0 | |
| `$11` | RW | Video timing | |
| `$7F` | RW | For the user | Hard `$FF` |
| `$80` `$81` `$8A` | RW | The expansion bus | Hard 0 |
| `$82`-`$85` | RW | Turns ports off, by a 0 : see "Ports". `$85` bit 7 : reset by a soft reset, else only a hard | `$FF` |
| `$86`-`$89` | RW | The same for the expansion bus | `$FF` |

Joystick modes : 0 Sinclair 2, 1 Kempston 1, 2 Cursor, 3 Sinclair 1, 4 Kempston 2, 5 Mega Drive 1, 6 Mega Drive 2, 7 keys chosen by the user.

### Memory

| | | What | Reset |
| --- | --- | --- | --- |
| `$50`-`$57` | RW | The page in each 8K | See "Paging" |
| `$8C` | RW | Alternate ROM : on 7, for writing 6, lock ROM 1 5, lock ROM 0 4. Bits 3-0 are copied to them by a soft reset | Hard 0 |
| `$8E` | RW | Paging together : bank 7-4, change it 3, all RAM 2, ROM 1-0 (or the all RAM banks) | |
| `$8F` | RW | Mapping : 0 ordinary, 2 Pentagon 512K, 3 Pentagon 1024K | Hard 0 |
| `$B8` `$B9` `$BA` `$BB` | RW | The divMMC's entry points | Soft `$83` `$01` `$00` `$CD` |

### The picture

| | | What | Soft reset |
| --- | --- | --- | --- |
| `$12` `$13` | RW | Layer 2's bank, and its shadow | 8, 11 |
| `$14` | RW | The transparent colour for the ULA, LoRes and Layer 2 : the top 8 bits of the final colour | `$E3` |
| `$15` | RW | LoRes 7, sprite 0 in front 6, clip sprites over the border 5, layer order 4-2, sprites over the border 1, sprites on 0 | 0 |
| `$16` `$71` `$17` | RW | Layer 2 scroll : X low, X bit 8, Y | 0 |
| `$18` | RW | Clip Layer 2 : X1, X2, Y1, Y2 in turn | 0, 255, 0, 191 |
| `$19` | RW | Clip sprites | 0, 255, 0, 191 |
| `$1A` | RW | Clip the ULA and LoRes | 0, 255, 0, 191 |
| `$1B` | RW | Clip the tilemap. X is doubled | 0, 159, 0, 255 |
| `$1C` | RW | Read : whose turn it is, 2 bits each, tilemap at the top. Write : start again, tilemap 3, ULA 2, sprites 1, Layer 2 0 | 0 |
| `$1E` `$1F` | R | The line, bit 8 and the rest | |
| `$26` `$27` | RW | ULA scroll X, Y | 0 |
| `$2F` `$30` `$31` | RW | Tilemap scroll : X high, X low, Y | 0 |
| `$32` `$33` | RW | LoRes scroll X, Y, in half pixels | 0 |
| `$40` | RW | Palette : the colour to change | 0 |
| `$41` | RW | Its value, `RRRGGGBB`. The ninth bit is the OR of the two blue ones | |
| `$42` | RW | ULANext : the mask for ink | 7 |
| `$43` | RW | Don't step on 7 ; the palette to change 6-4 ; second palette for sprites 3, Layer 2 2, ULA 1 ; ULANext 0 | 0 |
| `$44` | RW | A 9 bit value, in two writes : `RRRGGGBB`, then the last blue in bit 0, and Layer 2 priority in 7 | |
| `$4A` | RW | The colour where everything is transparent | `$E3` |
| `$4B` `$4C` | RW | The transparent index for sprites, and the tilemap | `$E3`, `$F` |
| `$64` | RW | Added to the line | 0 |
| `$68` | RW | ULA off 7, blending 6-5, extended keys not in the matrix 4, ULAplus 3, half pixel scroll 2, stencil 0 | 0 |
| `$69` | RW | Layer 2 on 7, shadow screen 6, Timex mode 5-0 : the same as the ports' | |
| `$6A` | RW | LoRes : Radastan 5, its other screen 4, palette offset 3-0 | 0 |
| `$6B` | RW | Tilemap : on 7, 80 columns 6, no attributes 5, second palette 4, text mode 3, 512 tiles 1, over the ULA 0 | 0 |
| `$6C` | RW | The attribute, when there are none : palette 7-4, flip X 3, flip Y 2, rotate 1, under the ULA (or tile bit 8) 0 | 0 |
| `$6E` `$6F` | RW | The map and the tiles : bank 7 rather than 5 7, address over 256 5-0 | `$2C`, `$0C` |
| `$70` | RW | Layer 2 : resolution 5-4 (256 x 192, 320 x 256, 640 x 256), palette offset 3-0 | 0 |

The layer orders in `$15`, front first : 0 SLU, 1 LSU, 2 SUL, 3 LUS, 4 USL, 5 ULS, 6 and 7 blend Layer 2 with the ULA or tilemap : 6 adds them, 7 adds them less 5, each of red, green and blue kept from 0 to 7. The palettes in `$43` bits 5-4 : 0 ULA, 1 Layer 2, 2 sprites, 3 tilemap ; bit 6 is the second one.

### Sprites

`$34` is the sprite, `$35`-`$39` its five attributes, and `$75`-`$79` the same, going on to the next sprite.

| Byte | Bits |
| --- | --- |
| 0 | X, low |
| 1 | Y, low |
| 2 | Palette offset 7-4, flip X 3, flip Y 2, rotate 1, X bit 8 0 (for a relative one : its palette is relative) |
| 3 | Visible 7, there is a fifth byte 6, pattern 5-0 |
| 4 | 4 bit 7, pattern bit 6 6, relative ones are unified 5, X size 4-3, Y size 2-1, Y bit 8 0. Bits 7-6 both 01 make it a relative one |

- 128 sprites, over 320 x 256. Pattern memory is 16K.
- A line's sprites are put in a line buffer, one pixel a tick, in the line before. When it runs out of time the rest aren't shown, and "too many" is set.

### The Copper

| | | What | Soft reset |
| --- | --- | --- | --- |
| `$60` `$63` | W | Program it, a byte or a pair at a time | |
| `$61` `$62` | RW | The address, 0-`$7FF` ; mode 7-6 : stopped, run from 0, go on, run from 0 at each frame | 0 |

- `1hhhhhhvvvvvvvvv` waits for line v, and position 8h + 12 or later. `0rrrrrrrvvvvvvvv` writes v to register r ; r = 0 does nothing.
- A write takes 2 ticks, and a wait that is over 1.

### Sound

`$2C`, `$2D` and `$2E` write DAC B, DACs A and D, and DAC C. They are `$80` after a reset. A and B are on the left, C and D on the right. `$A2` is the Pi's sound.

### Interrupts

| | | What | Soft reset |
| --- | --- | --- | --- |
| `$20` | RW | Cause an interrupt : line 7, ULA 6, CTC 3-0 | |
| `$22` `$23` | RW | ULA's on now 7 (read), ULA's off 2, line's on 1, line bit 8 0 ; the rest of the line | 0 |
| `$C0` | RW | Vector 7-5, stackless NMI 3, the Z80's mode 2-1 (read), hardware IM2 0 | 0 |
| `$C2` `$C3` | RW | The NMI's return address | 0 |
| `$C4` `$C5` `$C6` | RW | On : bus 7, line 1, ULA 0 ; CTC ; UART 1 sent 6, near full 5, received 4, UART 0 2-0 | `$81`, 0, 0 |
| `$C8` `$C9` `$CA` | RW | The same : has happened. Writing a 1 clears it | 0 |
| `$CC` `$CD` `$CE` | RW | Those that can interrupt the DMA. `$CC` bit 7 is the NMI | 0 |
| `$D8` `$D9` `$DA` | RW | Traps for the +3's disk ports : on, what was written, why | 0 |

In hardware IM2 mode the vector is `$C0` bits 7-5, then in bits 4-1 the source, which is also the priority, highest first : 0 line, 1 UART 0 received, 2 UART 1 received, 3-10 CTC 0-7, 11 ULA, 12 UART 0 sent, 13 UART 1 sent. RETI ends one.

### Input, and the rest

| | | What |
| --- | --- | --- |
| `$28`-`$2B` | W | The PS/2 key map, and the keys joysticks press. `$28` reads the first byte written to `$44` |
| `$B0` | R | Keys : ; " , . up down left right, from bit 7 |
| `$B1` | R | Delete, Edit, Break, Inv Video, True Video, Graph, Caps Lock, Extend |
| `$B2` | R | Mega Drive pads : right's X Z Y Mode, left's X Z Y Mode |
| `$90`-`$9B` `$A0` | RW | The Pi's pins |
| `$A8` `$A9` | RW | The ESP's pins |
| `$F0` `$F8`-`$FA` | RW | The FPGA's own : not emulated |

## The CTC

Like Zilog's. The end of each channel's count is the next one's trigger, and channel 3's is channel 0's. A soft reset needs its control word twice if a time constant is being waited for. It counts at 28MHz, whatever the CPU's speed.
