// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      next_registers.c
//      Purpose :   The NextREGs.
//      Date :      23rd December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      What they are is in documents/development/hardware.md. Most just keep what is written, but for bits that
//      aren't there (_masks) ; the rest are in the two switches.
//

#include <string.h>
#include "next_module_local.h"
#include "next_devices.h"
#include "z80_module.h"

//
//      The bits that are kept, of the registers that read back as they were written. (The others are
//      0 here.)
//
static const uint8_t masks[256] = {
    [0x05] = 0xFF,[0x09] = 0xF7,[0x0B] = 0xB1,[0x11] = 0x07,[0x12] = 0x7F,[0x13] = 0x7F,[0x14] = 0xFF,[0x15] = 0xFF,
    [0x16] = 0xFF,[0x17] = 0xFF,[0x23] = 0xFF,[0x26] = 0xFF,[0x27] = 0xFF,[0x2F] = 0x03,[0x30] = 0xFF,[0x31] = 0xFF,
    [0x32] = 0xFF,[0x33] = 0xFF,[0x42] = 0xFF,[0x43] = 0xFF,[0x4A] = 0xFF,[0x4B] = 0xFF,[0x4C] = 0x0F,
    [0x64] = 0xFF,[0x6A] = 0x3F,[0x6B] = 0xFF,[0x6C] = 0xFF,[0x6E] = 0xBF,[0x6F] = 0xBF,[0x70] = 0x3F,[0x71] = 0x01,
    [0x7F] = 0xFF,[0x80] = 0xFF,[0x81] = 0x78,[0x82] = 0xFF,[0x83] = 0xFF,[0x84] = 0xFF,[0x85] = 0x8F,
    [0x86] = 0xFF,[0x87] = 0xFF,[0x88] = 0xFF,[0x89] = 0x8F,[0x8A] = 0x3F,[0x8C] = 0xFF,[0x8F] = 0x03,
    [0x90] = 0xFC,[0x91] = 0xFF,[0x92] = 0xFF,[0x93] = 0x0F,[0x98] = 0xFF,[0x99] = 0xFF,[0x9A] = 0xFF,[0x9B] = 0x0F,
    [0xA0] = 0x39,[0xA2] = 0xDD,[0xA8] = 0x01,[0xB8] = 0xFF,[0xB9] = 0xFF,[0xBA] = 0xFF,[0xBB] = 0xFF,
    [0xC6] = 0x77,[0xCC] = 0x83,[0xCD] = 0xFF,[0xCE] = 0x77,[0xD8] = 0x01,[0xD9] = 0xFF,
};

//
//      What the registers are after a reset, and after a hard one.
//
static const uint8_t softValues[][2] = {
    { 0x07,0 },{ 0x0B,0x01 },{ 0x12,0x08 },{ 0x13,0x0B },{ 0x14,0xE3 },{ 0x15,0 },{ 0x16,0 },{ 0x17,0 },{ 0x22,0 },{ 0x23,0 },
    { 0x26,0 },{ 0x27,0 },{ 0x2F,0 },{ 0x30,0 },{ 0x31,0 },{ 0x32,0 },{ 0x33,0 },{ 0x42,0x07 },{ 0x43,0 },{ 0x4A,0xE3 },
    { 0x4B,0xE3 },{ 0x4C,0x0F },{ 0x64,0 },{ 0x68,0 },{ 0x6A,0 },{ 0x6B,0 },{ 0x6C,0 },{ 0x6E,0x2C },{ 0x6F,0x0C },
    { 0x70,0 },{ 0x71,0 },{ 0x90,0 },{ 0x91,0 },{ 0x92,0 },{ 0x93,0 },{ 0x98,0xFF },{ 0x99,0x01 },{ 0x9A,0 },{ 0x9B,0 },
    { 0xA0,0 },{ 0xA2,0 },{ 0xA8,0 },{ 0xA9,1 },{ 0xB8,0x83 },{ 0xB9,0x01 },{ 0xBA,0 },{ 0xBB,0xCD },{ 0xC0,0 },{ 0xC4,0x80 },
    { 0xC5,0 },{ 0xC6,0 },{ 0xCC,0 },{ 0xCD,0 },{ 0xCE,0 },{ 0xD8,0 },{ 0xD9,0 },{ 0xDA,0 },{ 0x02,0 },
};

static const uint8_t hardValues[][2] = {
    { 0x04,0 },{ 0x05,0x41 },{ 0x06,0 },{ 0x08,0x10 },{ 0x09,0 },{ 0x0A,0x01 },{ 0x11,0 },{ 0x7F,0xFF },{ 0x80,0 },{ 0x81,0 },
    { 0x82,0xFF },{ 0x83,0xFF },{ 0x84,0xFF },{ 0x85,0x8F },{ 0x86,0xFF },{ 0x87,0xFF },{ 0x88,0xFF },{ 0x89,0x8F },
    { 0x8A,0 },{ 0x8C,0 },{ 0x8F,0 },
};

static int frameRate = 0;                                                           // The menu's : 1 50Hz, 2 60Hz always

/**
 * @brief      Set 50 or 60Hz, from what the program and the menu say.
 */
static void _SetRate(void) {
    nx.hz60 = (frameRate != 0 ? frameRate == 2 : (nx.nr[0x05] & 4) != 0) && nx.timing != MACHINE_PENTAGON;
}

int NXGetFrameRate(void) { return frameRate; }
void NXSetFrameRate(int rate) { frameRate = rate;_SetRate(); }

/**
 * @brief      Reset the registers, and what they control.
 */
void NXRegisterReset(bool hard) {
    if (hard) {
        memset(nx.nr,0,sizeof(nx.nr));
        for (unsigned i = 0;i < sizeof(hardValues) / 2;i++) nx.nr[hardValues[i][0]] = hardValues[i][1];
        nx.config = nx.bootROM = true;
        nx.machine = MACHINE_PLUS3;nx.timing = MACHINE_PLUS3;
        nx.timingLock = false;_SetRate();
        nx.resetType = 4;
    } else {
        nx.resetType = ((nx.resetType & 4) >> 1) | ((nx.resetType & 3) ? 1 : 0);
        nx.nr[0x8C] = (nx.nr[0x8C] & 15) * 0x11;                                    // These two are for after a reset
        nx.nr[0x80] = (nx.nr[0x80] & 15) * 0x11;
        nx.bootROM = nx.config;
    }
    for (unsigned i = 0;i < sizeof(softValues) / 2;i++) nx.nr[softValues[i][0]] = softValues[i][1];
    nx.nr[0x06] |= 0xA0;
    nx.nr[0x08] &= ~0x40;
    nx.nr[0x09] &= ~0x10;
    if (nx.nr[0x85] & 0x80) { nx.nr[0x82] = nx.nr[0x83] = nx.nr[0x84] = 0xFF;nx.nr[0x85] = 0x8F; }
    if ((nx.nr[0x89] & 0x80) == 0) { nx.nr[0x86] = nx.nr[0x87] = nx.nr[0x88] = 0xFF;nx.nr[0x89] |= 0x0F; }
    static const uint8_t clips[4][4] = { { 0,255,0,191 },{ 0,255,0,191 },{ 0,255,0,191 },{ 0,159,0,255 } };
    memcpy(nx.clip,clips,sizeof(nx.clip));
    memset(nx.clipIndex,0,sizeof(nx.clipIndex));
    nx.paletteIndex = nx.paletteStored = 0;nx.paletteSecond = false;
    z80.stackless = z80.stacklessReturn = false;z80.nmiReturn = 0;
}

// *******************************************************************************************
//
//                                          Palettes
//
// *******************************************************************************************

/**
 * @brief      Change a colour of the palette chosen by NextREG $43.
 *
 * @param[in]  value     9 bits, RRRGGGBBB
 * @param[in]  priority  NextREG $44's top two bits
 */
static void _SetColour(int value,int priority) {
    int palette = (nx.nr[0x43] >> 4) & 7;
    NXSetColour(palette,nx.paletteIndex,value | (priority << 9));
    if ((nx.nr[0x43] & 0x80) == 0) nx.paletteIndex++;
}

#define NINTH(v)        (((v) << 1) | (((v) & 3) ? 1 : 0))                          // 8 bits to 9 : blue's lowest is the OR of
                                                                                    // the others.
/**
 * @brief      ULAplus's colour port : GGGRRRBB, in the ULA palette that NextREG $43 would write.
 */
void NXULAPlusWrite(uint8_t data) {
    int value = ((data & 0x1C) << 3) | ((data & 0xE0) >> 3) | (data & 3);
    NXSetColour((nx.nr[0x43] >> 4) & 4,0xC0 | nx.ulaPlusIndex,NINTH(value));
}

uint8_t NXULAPlusRead(void) {
    int value = nx.palette[(nx.nr[0x43] >> 4) & 4][0xC0 | nx.ulaPlusIndex];
    return ((value & 0x38) << 2) | ((value & 0x1C0) >> 4) | ((value >> 1) & 3);
}

// *******************************************************************************************
//
//                                          Reading
//
// *******************************************************************************************

uint8_t NXRegisterRead(uint8_t reg) {
    if (reg == 0x20 || reg == 0xC9) NXCTCUpdate(NXTime());                          // What has happened, up to now
    int line,pixel;
    switch (reg) {
        case 0x00: return 0x0A;                                                     // A Next, not an emulator : the firmware
                                                                                    // and NextZXOS behave as they do on one.
        case 0x01: return 0x32;                                                     // Core 3.02.05
        case 0x02: return nx.nr[0x02] | ((nx.nr[0xDA] != 0) ? 0x10 : 0) | (nx.resetType & 3);
        case 0x03: return (nx.paletteSecond ? 0x80 : 0) | (nx.timing << 4) | (nx.timingLock ? 8 : 0) | nx.machine;
        case 0x05: return (nx.nr[0x05] & 0xFB) | (nx.hz60 ? 4 : 0);
        case 0x06: case 0x0A: return nx.nr[reg];
        case 0x07: return (nx.nr[0x07] & 3) * 0x11;
        case 0x08: return (nx.nr[0x08] & 0x7F) | (NXPagingLocked() ? 0 : 0x80);
        case 0x0E: return 0x05;
        case 0x0F: return 0x03;                                                     // Issue 5
        case 0x10: return 0x04 | NXButtons();
        case 0x18: case 0x19: case 0x1A: case 0x1B:
            return nx.clip[reg - 0x18][nx.clipIndex[reg - 0x18]];
        case 0x1C: return nx.clipIndex[0] | (nx.clipIndex[1] << 2) | (nx.clipIndex[2] << 4) | (nx.clipIndex[3] << 6);
        case 0x1E: NXRasterPosition(&line,&pixel);return line >> 8;
        case 0x1F: NXRasterPosition(&line,&pixel);return line & 0xFF;
        case 0x20: {
            uint32_t s = nx.status | nx.requested;
            return ((s & 1) << 7) | (((s >> INT_ULA) & 1) << 6) | ((s >> INT_CTC) & 15);
        }
        case 0x22: return (nx.pulseEnd != 0 ? 0x80 : 0) | ((nx.portFF & 0x40) >> 4) | (nx.nr[0x22] & 3);
        case 0x28: return nx.paletteStored;
        case 0x2C: case 0x2E: return 0x80;                                          // The Pi's sound : none
        case 0x34: return NXSpriteSelected();
        case 0x40: return nx.paletteIndex;
        case 0x41: return nx.palette[(nx.nr[0x43] >> 4) & 7][nx.paletteIndex] >> 1;
        case 0x44: {
            int value = nx.palette[(nx.nr[0x43] >> 4) & 7][nx.paletteIndex];
            return ((value >> 9) << 6) | (value & 1);
        }
        case 0x50: case 0x51: case 0x52: case 0x53: case 0x54: case 0x55: case 0x56: case 0x57:
            return nx.mmu[reg & 7];
        case 0x61: return NXCopperAddress() & 0xFF;
        case 0x62: return (nx.nr[0x62] & 0xC0) | (NXCopperAddress() >> 8);
        case 0x68: return nx.nr[0x68];
        case 0x69: return ((nx.port123B & 2) << 6) | ((nx.port7FFD & 8) << 3) | (nx.portFF & 0x3F);
        case 0x81: return nx.nr[0x81] | 0x80;
        case 0x8E: {
            int all = nx.port1FFD & 1;
            int rom = all ? (nx.port1FFD >> 1) & 1 : (nx.port7FFD >> 4) & 1;
            return ((nx.portDFFD & 1) << 7) | ((nx.port7FFD & 7) << 4) | 8 | (all << 2) | ((nx.port1FFD & 4) >> 1) | rom;
        }
        case 0xA2: return nx.nr[0xA2] | 2;
        case 0xA9: return 0x05;                                                     // The ESP's pins
        case 0xB0: case 0xB1: case 0xB2: return NXExtendedKeys(reg - 0xB0);
        case 0xC0: return (nx.nr[0xC0] & 0xE9) | (z80.im << 1);
        case 0xC2: return z80.nmiReturn & 0xFF;
        case 0xC3: return z80.nmiReturn >> 8;
        case 0xC4: return (nx.nr[0xC4] & 0x80) | (nx.nr[0x22] & 2) | ((nx.portFF & 0x40) ? 0 : 1);
        case 0xC5: return NXCTCInterrupts();
        case 0xC8: case 0xC9: case 0xCA: {
            uint32_t s = nx.status | nx.requested;
            if (reg == 0xC8) return ((s & 1) << 1) | ((s >> INT_ULA) & 1);
            if (reg == 0xC9) return (s >> INT_CTC) & 0xFF;
            return (((s >> INT_UART1_TX) & 1) << 6) | (((s >> INT_UART1_RX) & 1) * 0x30) |
                   (((s >> INT_UART0_TX) & 1) << 2) | (((s >> INT_UART0_RX) & 1) * 3);
        }
        case 0xDA: return nx.nr[0xDA];
    }
    return (masks[reg] != 0) ? nx.nr[reg] : 0;
}

// *******************************************************************************************
//
//                                          Writing
//
// *******************************************************************************************

//
//      $03 : the machine's type and timing, and out of configuration mode.
//
static void _MachineType(uint8_t data) {
    int timing = (data >> 4) & 7,type = data & 7;
    nx.bootROM = false;
    if ((data & 0x80) && !nx.timingLock && (data & 8) == 0) {
        nx.timing = (timing == 0) ? MACHINE_48 : (timing <= 4) ? timing : MACHINE_PLUS3;
        _SetRate();
    }
    if (data & 8) nx.timingLock = !nx.timingLock;
    if (nx.config && type >= 1 && type <= 4) nx.machine = type;
    if (type == 7) nx.config = true; else if (type != 0) nx.config = false;
    NXMapAll();
}

//
//      $02 : resets, and the NMIs.
//
static void _ResetRegister(uint8_t data) {
    bool canStart = nx.nmiCause == NMI_NONE || !nx.nmiFetched;
    if ((data & 0x10) == 0) nx.nr[0xDA] = 0;
    nx.nr[0x02] &= data | 0xF3;
    nx.nr[0x02] = (nx.nr[0x02] & 0x7F) | (data & 0x80);
    if (canStart) nx.nr[0x02] |= data & 0x0C;
    if (data & 8) NXPressNMI(false);
    if (data & 4) NXPressNMI(true);
    if (data & 2) nx.hardReset = true;
    if (data & 1) nx.softReset = true;
    if (data & 3) z80.stop = true;
}

/**
 * @brief      Will writing a register change how the rest of the picture is drawn ? (Colours and sprites
 *             look after themselves.) Programs often write what is already there.
 */
static inline bool _ChangesPicture(uint8_t reg,uint8_t data) {
    static const uint8_t kind[0x72] = {                                             // 1 if its value is all there is to it, 2 always
        [0x12] = 1,[0x14 ... 0x17] = 1,[0x18 ... 0x1B] = 2,[0x26 ... 0x27] = 1,[0x2F ... 0x33] = 1,[0x42 ... 0x43] = 1,
        [0x4A ... 0x4C] = 1,[0x68] = 2,[0x69] = 2,[0x6A ... 0x6C] = 1,[0x6E ... 0x71] = 1
    };
    if (reg > 0x71 || kind[reg] == 0) return false;
    return kind[reg] == 2 || nx.nr[reg] != data;
}

/**
 * @brief      Write a NextREG.
 */
void KEEPINRAM(NXRegisterWrite)(uint8_t reg,uint8_t data) {
    if (_ChangesPicture(reg,data)) NXVideoSync();                                   // Draw up to here first
    switch (reg) {
        case 0x02: _ResetRegister(data);return;
        case 0x03: _MachineType(data);return;
        case 0x04: nx.nr[0x04] = data;NXMapLow();return;
        case 0x05: nx.nr[0x05] = data;NXKeysChanged();_SetRate();return;
        case 0x06: nx.nr[0x06] = nx.config ? data : (data & ~4) | (nx.nr[0x06] & 4);NXSoundChanged();return;
        case 0x07: nx.nr[0x07] = data & 3;NXSpeedChanged();return;
        case 0x08:
            nx.nr[0x08] = data & 0x7F;
            if (data & 0x80) nx.port7FFD &= ~0x20;
            NXContentionChanged();NXSoundChanged();
            return;
        case 0x09:
            if (data & 8) { nx.portE3 &= ~0x40;NXMapLow(); }
            nx.nr[0x09] = data & 0xF7;
            NXSoundChanged();
            return;
        case 0x0A: {
            uint8_t keep = nx.config ? ((data & 4) ? 0 : 0x20) : 0xE0;
            nx.nr[0x0A] = (data & 0xFB & ~keep) | (nx.nr[0x0A] & keep);
            NXTrapsChanged();
            return;
        }
        case 0x12: case 0x13:
            nx.nr[reg] = data & 0x7F;
            if (nx.port123B & 5) NXMapAll();
            NXVideoRegister(reg);
            return;
        case 0x18: case 0x19: case 0x1A: case 0x1B: {
            int n = reg - 0x18;
            nx.clip[n][nx.clipIndex[n]] = data;
            nx.clipIndex[n] = (nx.clipIndex[n] + 1) & 3;
            NXVideoRegister(reg);
            return;
        }
        case 0x1C:
            for (int n = 0;n < 4;n++) if (data & (1 << n)) nx.clipIndex[n] = 0;
            return;
        case 0x20:
            if (data & 0x80) NXInterrupt(INT_LINE,true);
            if (data & 0x40) NXInterrupt(INT_ULA,true);
            for (int n = 0;n < 4;n++) if (data & (1 << n)) NXInterrupt(INT_CTC + n,true);
            return;
        case 0x22:
            nx.nr[0x22] = data & 3;
            nx.portFF = (nx.portFF & 0xBF) | ((data & 4) << 4);
            z80.stop = true;                                                        // (The next one may be sooner.)
            return;
        case 0x23: nx.nr[0x23] = data;z80.stop = true;return;
        case 0x28: case 0x29: case 0x2A: case 0x2B: NXKeymapWrite(reg,data);return;
        case 0x2C: NXSoundDAC(2,data);return;                                       // B ; A and D ; C
        case 0x2D: NXSoundDAC(1 | 8,data);return;
        case 0x2E: NXSoundDAC(4,data);return;
        case 0x34: case 0x35: case 0x36: case 0x37: case 0x38: case 0x39:
        case 0x75: case 0x76: case 0x77: case 0x78: case 0x79:
            NXSpriteRegister(reg,data);
            return;
        case 0x40: nx.paletteIndex = data;nx.paletteSecond = false;return;
        case 0x41: _SetColour(NINTH(data),0);nx.paletteSecond = false;return;
        case 0x43: nx.nr[0x43] = data;nx.paletteSecond = false;NXVideoRegister(reg);return;
        case 0x44:
            if (nx.paletteSecond) _SetColour((nx.paletteStored << 1) | (data & 1),data >> 6);
            else nx.paletteStored = data;
            nx.paletteSecond = !nx.paletteSecond;
            return;
        case 0x50: case 0x51: case 0x52: case 0x53: case 0x54: case 0x55: case 0x56: case 0x57:
            nx.mmu[reg & 7] = data;
            NXMapSlot(reg & 7);
            return;
        case 0x60: case 0x61: case 0x62: case 0x63: NXCopperRegister(reg,data);return;
        case 0x0B: nx.nr[0x0B] = data;NXKeysChanged();return;
        case 0x68: nx.nr[0x68] = data & 0xFD;NXVideoRegister(reg);NXKeysChanged();return;  // (Bit 3 is ULAplus's own switch.)
        case 0x69:
            nx.port123B = (nx.port123B & ~2) | ((data & 0x80) >> 6);
            nx.port7FFD = (nx.port7FFD & ~8) | ((data & 0x40) >> 3);
            nx.portFF = (nx.portFF & 0xC0) | (data & 0x3F);
            NXVideoRegister(reg);
            return;
        case 0x82: case 0x83: case 0x84: case 0x85:
            nx.nr[reg] = data & masks[reg];
            if (reg == 0x83) { NXTrapsChanged();NXMapLow(); }
            return;
        case 0x8C: nx.nr[0x8C] = data;NXMapLow();return;
        case 0x8E: NXPagingRegister(data);NXVideoRegister(reg);return;
        case 0x8F: nx.nr[0x8F] = data & 3;NXPagingChanged(true,false);return;
        case 0xC0:
            nx.nr[0xC0] = data & 0xE9;
            z80.stackless = (data & 8) != 0;
            if (!z80.stackless) z80.stacklessReturn = false;
            if ((data & 1) == 0) nx.requested = nx.serviced = 0;
            NXInterruptUpdate();
            return;
        case 0xC2: z80.nmiReturn = (z80.nmiReturn & 0xFF00) | data;return;
        case 0xC3: z80.nmiReturn = (z80.nmiReturn & 0x00FF) | (data << 8);return;
        case 0xC4:
            nx.nr[0xC4] = data & 0x80;
            nx.nr[0x22] = (nx.nr[0x22] & 1) | (data & 2);
            nx.portFF = (nx.portFF & 0xBF) | ((data & 1) ? 0 : 0x40);
            z80.stop = true;
            return;
        case 0xC5: NXCTCEnable(data);return;
        case 0xC8: nx.status &= ~(((data >> 1) & 1) | ((data & 1) << INT_ULA));return;
        case 0xC9: nx.status &= ~(data << INT_CTC);return;
        case 0xCA:
            nx.status &= ~((((data >> 6) & 1) << INT_UART1_TX) | (((data >> 2) & 1) << INT_UART0_TX) |
                           ((data & 0x30) ? 1 << INT_UART1_RX : 0) | ((data & 3) ? 1 << INT_UART0_RX : 0));
            return;
    }
    if (masks[reg] == 0) return;
    nx.nr[reg] = data & masks[reg];
    if (reg >= 0x12 && reg <= 0x71) NXVideoRegister(reg);
}
