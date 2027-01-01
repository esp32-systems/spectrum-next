# Sources

Where the facts in `hardware.md`, and the behaviour emulated, came from. No code was copied from any of these : they were read to find out what the machine does. Where they disagree, the first in this list is followed.

| Source | What was taken from it |
| --- | --- |
| The FPGA, https://gitlab.com/SpectrumNext/ZX_Spectrum_Next_FPGA, branch `30205`, commit `48d6d24`, 19th December 2026 (GPLv3) | |
| `cores/zxnext/src/zxnext.vhd` | Memory decoding, paging, contention, the wait state, reset values, how many CTCs |
| `src/video/zxula_timing.vhd`, `zxula.vhd` | Lines, frames, interrupts, contention |
| `src/device/divmmc.vhd`, `multiface.vhd`, `copper.vhd` | Those parts |
| `nextreg.txt`, `ports.txt` | What each register and port does |
| https://github.com/tomaz/zx-next-dev-guide (GNU Free Documentation License) | Explanations |
| https://wiki.specnext.dev/, https://www.specnext.com/ | The Z80N's instructions, sprites, the DMA |
| The FPGA's `audio/ym2149.vhd`, `turbosound.vhd`, `soundrive.vhd`, `audio_mixer.vhd` ; `input/membrane` and `ps2_mouse.v` | Sound, joysticks and the mouse |
| https://github.com/MrKWatkins/ZXSpectrumNextTests | Test programs, and photographs of what a real Next shows. Run to compare, and not kept here |
| MAME, `src/mame/sinclair/next` at `e025bfc` (BSD) | Comparison only. **None of its code is used** |

## Where they differ

- The colour where everything is transparent is `$E3` after a reset. The page of ports on specnext.com, for an older core, says 0.
- `ports.txt` describes eight CTC channels. There are four.

## Where MAME differs

Found by running the same program in both. The FPGA source says which is right : here, this emulator.

| | MAME 0.289 | The FPGA |
| --- | --- | --- |
| `LDIX`, `LDDX`, `LDIRX`, `LDDRX`, `LDPIRX` | No flags change | The same flags as `LDI` (`I_BT` in `t80n.vhd`). What `LDPIRX` does to bits 3 and 5 isn't worked out |
| `ADD HL,A` (and `DE`, `BC`) | Carry is kept | Carry is cleared |
| `LDWS` | Carry is kept | Carry is set only if D becomes 0, as nothing preserves it |
| `PIXELDN` at the last line | Carries into the top bits of H | They don't change |

## The boot ROM

It isn't in the repository now, but was built in until 25th December 2026, and was then taken out of the history as well. `../roms.md` says where it goes. Checked that day :

- It is from the FPGA's repository, whose licence is GPLv3, with no other notice on the ROM. So it can be published, under the GPL's terms : with the licence's text, and saying where its source is. That text would have to go with it, so it is simpler left out.
- Sinclair's ROMs, which are Amstrad's, and NextZXOS aren't here. They are read from the user's card image. The Next's distribution has its own licence : it can't be sold, only exact and whole copies are allowed, and Amstrad's permission for its ROMs is only for emulators. So don't add parts of it.

## Code from elsewhere

Everything else is the owner's, from `aquarius-plus` at commit `c45ee14`, except :

| | |
| --- | --- |
| `source/shared/systems/display/src/lt8912b.c`, `esp_lcd_lt8912b.h` | Espressif's HDMI bridge driver, Apache 2.0 (`LICENSE.lt8912b`) |
| `source/shared/systems/common/src/font.c` | The debugger's and menu's font, from the Neo6502 firmware, MIT |
| TinyUSB, ESP-IDF, esp_codec_dev | Downloaded when building, not kept here |

## Other documents

- Zilog's Z80 CPU User Manual, and "The Undocumented Z80 Documented" by Sean Young : the Z80.
- USB HID Usage Tables : `usb_keycodes.h`.
- Olimex's ESP32-P4-PC manual and demos : the board.

## The licence

**MIT** (`LICENSE`), with the parts by others in `NOTICE`. On 25th December 2026 the code was compared with xemu's own source, as some of the C128's is from it : there is none here.
