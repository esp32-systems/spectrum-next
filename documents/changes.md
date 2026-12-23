# Changes

What has changed, newest first.

## 23rd December 2026

### Phase 3 : the machine

- Memory, NextREGs, ports, the four speeds, each frame timing, ULA and line interrupts, hardware IM 2, NMI.
- `-load` starts a `.nex`, `.sna` or `.snx`, and `-rom` loads ROMs.
- `control.py` : `nextreg`, `slots`, `page`, `start` and `nmi`.
- `source/tests/machine` tests it, against the FPGA source's rules and MAME.
- The test ports are `$D3` (print) and `$D7` (exit). They were `$D1` and `$D3`, but `$D1` is also `$7FFD`.

### Phase 2 : the Z80N

- The new instructions, 28MHz wait states, and stackless NMI. ZEXDOC and ZEXALL pass.

### Phase 1 : the framework

- `aquarius-plus`'s, with an empty machine, on the PC and the board.

### The start

- The plan (`plan.md`) is agreed : a twin emulator, for the ESP32-P4-PC and the PC, modelled on `aquarius-plus`.
- `aistatus.md`, the state of the project, `limits.md`, and this file.
- The reference is the FPGA source, branch `30205` (core 3.02.05). MAME is for comparison.
- Other FPGA cores are left out.
- Decided : an issue 5 with 2MB, and the boot ROM built in. There is no real Next to test on.
