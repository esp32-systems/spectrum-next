# ROMs

The emulator needs one, the FPGA's boot ROM. It isn't in the repository, or built in. The Next's own system is a second thing : it is on the Next's card image.

## Where they go

**`/systems/roms/spectrum-next/` on the SD card**, each as a file of its own, with the name it has below. Download them, make the two directories, and put them there. There is nothing to build or join.

- If any is missing, or is the wrong size, the display lists it. It starts by itself when they are all there.
- Or fetch them on the PC (below), and send them to a board that is running, even one that is waiting for them : `python3 source/scripts/control.py roms`.
- **On the PC** the "SD card" is the `-storage` directory, so it is `systems/roms/spectrum-next/` in that. If they aren't there, `build/roms/spectrum-next/`, beside the program, is looked in. That is where `getroms.py` puts them.

## The boot ROM

| File | Bytes | What it is | SHA-256 |
| --- | --- | --- | --- |
| `bootrom.bin` | 8192 | The FPGA's boot ROM, which loads the firmware from the card | `33f04fd104eb428eff1afe18854e3fc232019a20948ce8efed01f04f1196d815` |

From the Next's FPGA project, branch `30205`. Download this, and put it in the directory above :

https://gitlab.com/SpectrumNext/ZX_Spectrum_Next_FPGA/-/raw/30205/cores/zxnext/src/rom/bootrom.bin

Or this does it, to `build/roms/spectrum-next`, and checks it :

```
python3 source/scripts/getroms.py
```

It was compared on 25th December 2026. The one on the `master` branch is different.

## On the Next's card image

The firmware loads the rest from the card image. They aren't in the repository. They come with the Next's system, which is free to download.

### How to get it

1. Go to https://www.specnext.com/latestdistro/ and download "image for emulators". On 25th December 2026 that was https://downloads.specnext.com/distro/26.11a/sn-emulator-26.11a.zip (69MB).
2. Unpack it. The file you need is `cspect-next-1gb.img`, which is 1GB.
3. Its format is too small for the Next's own firmware, so it has to be copied to a new image, called `next.img`. In a terminal, in this project's directory, type :

   ```
   python3 source/scripts/sdimage.py next.img create 1024
   python3 source/scripts/sdimage.py next.img copy cspect-next-1gb.img
   ```

4. Put `next.img` in `/systems/roms/spectrum-next` on the board's SD card, beside the ROM. On the PC, put it beside the program, or in the `-storage` directory.

The first time it starts, the Next shows a test picture, and tries each display mode. Press ENTER to choose the one that is showing.

The files are also at https://gitlab.com/thesmog358/tbblue, one by one.

### What is in it

These are what the standard machine uses, at that repository's commit `72a3b88b` (25th December 2026). **They change with each release**, so another sum doesn't mean a bad file :

| File | Bytes | What it is | SHA-256 |
| --- | --- | --- | --- |
| `TBBLUE.FW` | 635904 | The firmware | `d99835771a0fc035b1871b597a68ff11f465a0c6317ebb26b4089ac203962e64` |
| `machines/next/enNextZX.rom` | 65536 | NextZXOS and NextBASIC | `6f7fcd3579e84e390bcdf89907b78f90a01aa848b25fe7807f80c66b3aa69d5e` |
| `machines/next/enNxtmmc.rom` | 8192 | The card's DivMMC ROM | `51854634758ddace36d5fc8b81f5e97a34c0538c511bc895bb9821c463235e84` |
| `machines/next/enNextMf.rom` | 8192 | The Multiface | `96b57f9b1ecba422c46ae567f5aaba7736d9a6efc66585cd33a83804ce6485c7` |
| `machines/next/keymap.bin` | 1024 | The keyboard | `0562011661feba338be40d47fe2b935811cb9e1d2b724851c4dd1b14cfbe82e3` |

`machines/next` there also has the 48K, 128K and +3 ROMs, for the firmware's other machines, and for `-rom`.

## May they be published?

The boot ROM may, under the GPLv3. The card's files only as an exact copy of the whole distribution, and never sold. See `development/sources.md`.

## Checking

```
sha256sum <file>
```
