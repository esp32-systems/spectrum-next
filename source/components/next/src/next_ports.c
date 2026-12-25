// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      next_ports.c
//      Purpose :   The ports.
//      Date :      23rd December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      What they are is in documents/development/hardware.md. Ports the Next turns off by NextREG $82 to $85 are
//      looked up by ENABLED().
//

#include <stdio.h>
#include "next_module_local.h"
#include "next_devices.h"
#include "z80_module.h"

#define ENABLED(bit)    ((nx.nr[0x82 + ((bit) >> 3)] >> ((bit) & 7)) & 1)

enum { EN_FF,EN_7FFD,EN_DFFD,EN_1FFD,EN_PLUS3BUS,EN_DMA_6B,EN_1F,EN_37,             // $82
       EN_DIVMMC,EN_MULTIFACE,EN_I2C,EN_SPI,EN_UART,EN_MOUSE,EN_SPRITE,EN_LAYER2,   // $83
       EN_AY,EN_DAC1,EN_DAC2,EN_DAC_AD,EN_DAC_BC,EN_DAC_FB,EN_DAC_B3,EN_DAC_DF,     // $84
       EN_ULAPLUS,EN_DMA_0B,EN_EFF7,EN_CTC };                                       // $85

static bool testing = false;                                                        // A test program has two ports more

void NXSetTesting(bool on) { testing = on; }

/**
 * @brief      The ports after a reset.
 */
void NXPortReset(void) {
    nx.selected = 0x24;
    nx.portE3 = nx.portFE = nx.portFF = nx.port123B = nx.layer2Offset = 0;
    nx.ulaPlusMode = nx.ulaPlusIndex = 0;
}

/**
 * @brief      The +3's disk controller isn't here, but a program can ask for an NMI when it is used.
 *
 * @param[in]  cause  1 $2FFD read, 2 $3FFD read, 3 $3FFD written
 */
static void _Trap(int cause,uint8_t data) {
    if ((nx.nr[0xD8] & 1) == 0 || (nx.nmiCause != NMI_NONE && nx.nmiFetched)) return;
    nx.nr[0xDA] = cause;
    if (cause == 3) nx.nr[0xD9] = data;
    NXPressNMI(false);
}

//
//      Which DACs a port writes, as a bit for each.
//
static int _DACs(int low) {
    int dacs = 0;
    bool mode1 = ENABLED(EN_DAC1),mode2 = ENABLED(EN_DAC2);
    switch (low) {
        case 0x1F: if (mode1) dacs = 1;break;
        case 0x0F: if (mode1 || ENABLED(EN_DAC_BC)) dacs = 2;break;
        case 0x4F: if (mode1 || ENABLED(EN_DAC_BC)) dacs = 4;break;
        case 0x5F: if (mode1 || ENABLED(EN_DAC_AD)) dacs = 8;break;
        case 0x3F: if (ENABLED(EN_DAC_AD)) dacs = 1;break;
        case 0xF1: if (mode2) dacs = 1;break;
        case 0xF3: if (mode2) dacs = 2;break;
        case 0xF9: if (mode2) dacs = 4;break;
        case 0xFB: dacs = mode2 ? 8 : ENABLED(EN_DAC_FB) ? 9 : 0;break;
        case 0xB3: if (ENABLED(EN_DAC_B3)) dacs = 6;break;
        case 0xDF: if (ENABLED(EN_DAC_DF)) dacs = 9;break;
    }
    return dacs;
}

/**
 * @brief      Ports with 01 as the last two bits, by the top ones : paging and sound.
 */
static void _WriteFD(uint16_t port,uint8_t data) {
    const int low = port & 0xFF,top = port >> 12;
    if ((low == 0xF1 || low == 0xF9) && ENABLED(EN_DAC2)) return;                   // They are DACs.
    const bool special = (nx.port1FFD & 1) != 0;
    if (top == 1 && ENABLED(EN_1FFD)) {
        if (!NXPagingLocked()) { nx.port1FFD = data & 7;NXPagingChanged(true,special); }
    } else if (top < 8 && (nx.timing != MACHINE_PLUS3 || top >= 4) && ENABLED(EN_7FFD)) {
        if (!NXPagingLocked()) {
            if ((nx.port7FFD ^ data) & 8) NXVideoSync();
            nx.port7FFD = data;
            NXPagingChanged(true,false);
            NXVideoRegister(0x69);                                                  // (The shadow screen)
        }
    } else if (top == 3) _Trap(3,data);
    if (top == 13 && ENABLED(EN_DFFD)) {
        if (!NXPagingLocked()) { nx.portDFFD = data & 0x5F;NXPagingChanged(true,false); }
    } else if (top >= 12 && (port & 4) && ENABLED(EN_AY)) NXSoundSelect(data);
    if (top >= 8 && top < 12 && (port & 4) && ENABLED(EN_AY)) NXSoundWrite(data);
}

/**
 * @brief      The ports whose low byte is $3B, by the high one.
 */
static void _Write3B(int high,uint8_t data) {
    switch (high) {
        case 0x24: nx.selected = data;break;
        case 0x25: NXRegisterWrite(nx.selected,data);break;
        case 0x10: case 0x11: if (ENABLED(EN_I2C)) NXI2CWrite(high == 0x11,data);break;
        case 0x12:
            if (!ENABLED(EN_LAYER2)) break;
            NXVideoSync();
            if (data & 0x10) nx.layer2Offset = data & 7;
            else nx.port123B = data & 0xCF;
            NXMapAll();
            NXVideoRegister(0x69);
            break;
        case 0x13: case 0x14: case 0x15: case 0x16:
            if (ENABLED(EN_UART)) NXUARTWrite(high - 0x13,data);
            break;
        case 0x18: case 0x19: case 0x1A: case 0x1B: case 0x1C: case 0x1D: case 0x1E: case 0x1F:
            if (ENABLED(EN_CTC)) NXCTCWrite(high & 7,data);
            break;
        case 0x30: if (ENABLED(EN_SPRITE)) NXSpriteSelect(data);break;
        case 0xBF:
            if (!ENABLED(EN_ULAPLUS)) break;
            nx.ulaPlusMode = data >> 6;
            if (nx.ulaPlusMode == 0) nx.ulaPlusIndex = data & 0x3F;
            break;
        case 0xFF:
            if (!ENABLED(EN_ULAPLUS)) break;
            NXVideoSync();
            if (nx.ulaPlusMode == 0) NXULAPlusWrite(data);
            if (nx.ulaPlusMode == 1) { nx.nr[0x68] = (nx.nr[0x68] & ~8) | ((data & 1) << 3);NXVideoRegister(0x68); }
            break;
    }
}

/**
 * @brief      Write a port.
 *
 * @param[in]  port  All 16 bits of it
 * @param[in]  data  What is written
 */
void KEEPINRAM(NXPortWrite)(uint16_t port,uint8_t data) {
    const int low = port & 0xFF;
    if ((port & 1) == 0) {                                                          // The ULA
        if ((nx.portFE ^ data) & 7) { NXVideoSync();NXSetBorder(data & 7); }
        nx.portFE = data & 0x1F;
        NXBeeper(data);
        return;
    }
    if ((port & 3) == 1) _WriteFD(port,data);
    switch (low) {
        case 0x3B: _Write3B(port >> 8,data);return;
        case 0x57: if (ENABLED(EN_SPRITE)) NXSpriteAttribute(data);return;
        case 0x5B: if (ENABLED(EN_SPRITE)) NXSpritePattern(data);return;
        case 0x6B: if (ENABLED(EN_DMA_6B)) NXDMAWrite(data,false);return;
        case 0x0B: if (ENABLED(EN_DMA_0B)) NXDMAWrite(data,true);return;
        case 0xE3:
            if (!ENABLED(EN_DIVMMC)) return;
            nx.portE3 = (data & 0xCF) | (nx.portE3 & 0x40);
            NXMapLow();
            return;
        case 0xE7: if (ENABLED(EN_SPI)) NXSPISelect(data);return;
        case 0xEB: if (ENABLED(EN_SPI)) NXSPIWrite(data);return;
        case 0xF7:
            if ((port >> 12) != 14 || !ENABLED(EN_EFF7)) return;
            nx.portEFF7 = data & 0x0C;
            NXPagingChanged(true,false);
            return;
        case 0xFF:
            if (!ENABLED(EN_FF)) return;
            NXVideoSync();
            nx.portFF = data;
            NXVideoRegister(0x69);
            z80.stop = true;                                                        // (The ULA's interrupt may be on now.)
            return;
        case NX_TEST_PRINT:
            if (testing) { fputc(data,stdout);fflush(stdout); }
            return;
        #ifdef RUNTIME
        case NX_TEST_EXIT:
            if (testing) SYSExit(data);
            return;
        #endif
    }
    if (nx.nr[0x08] & 8) {
        int dacs = _DACs(low);
        if (dacs != 0) NXSoundDAC(dacs,data);
    }
    NXMultifaceWrite(port);
}

/**
 * @brief      Read a port.
 */
uint8_t KEEPINRAM(NXPortRead)(uint16_t port) {
    const int low = port & 0xFF,high = port >> 8,top = port >> 12;
    uint8_t data;
    if ((port & 1) == 0) return NXKeyboardRead(high);
    switch (low) {
        case 0x3B:
            switch (high) {
                case 0x24: return nx.selected;
                case 0x25: return NXRegisterRead(nx.selected);
                case 0x10: case 0x11: return ENABLED(EN_I2C) ? NXI2CRead(high == 0x11) : 0xFF;
                case 0x12: return ENABLED(EN_LAYER2) ? nx.port123B : 0xFF;
                case 0x13: case 0x14: case 0x15: case 0x16: return ENABLED(EN_UART) ? NXUARTRead(high - 0x13) : 0xFF;
                case 0x18: case 0x19: case 0x1A: case 0x1B: case 0x1C: case 0x1D: case 0x1E: case 0x1F:
                    return ENABLED(EN_CTC) ? NXCTCRead(high & 7) : 0xFF;
                case 0x30: return ENABLED(EN_SPRITE) ? NXSpriteStatus() : 0xFF;
                case 0xFF:
                    if (!ENABLED(EN_ULAPLUS)) return 0xFF;
                    return (nx.ulaPlusMode == 0) ? NXULAPlusRead() : (nx.nr[0x68] >> 3) & 1;
            }
            return 0xFF;
        case 0x6B: return ENABLED(EN_DMA_6B) ? NXDMARead(false) : 0xFF;
        case 0x0B: return ENABLED(EN_DMA_0B) ? NXDMARead(true) : 0xFF;
        case 0xE3: return ENABLED(EN_DIVMMC) ? nx.portE3 : 0xFF;
        case 0xEB: return ENABLED(EN_SPI) ? NXSPIRead() : 0xFF;
        case 0xFF:
            if ((nx.nr[0x08] & 4) && ENABLED(EN_FF)) return nx.portFF;
            return (nx.timing == MACHINE_48 || nx.timing == MACHINE_128) ? NXFloatingBus() : 0xFF;
        case 0x37:
            if (ENABLED(EN_37) && NXJoystickThere(1)) return NXJoystickRead(1);
            break;
        case 0xDF: {
            int which = high & 15;
            if (ENABLED(EN_MOUSE)) {
                if (which == 10 || which == 11 || which == 15) return NXMouseRead(which == 10 ? 0 : which == 11 ? 1 : 2);
                break;
            }
            if (!ENABLED(EN_DAC_DF)) break;
            if (ENABLED(EN_1F) && NXJoystickThere(0)) return NXJoystickRead(0);
            break;
        }
    }
    if (NXMultifaceRead(port,&data)) return data;
    if (low == 0x1F && ENABLED(EN_1F) && NXJoystickThere(0)) return NXJoystickRead(0);
    if ((port & 3) == 1) {
        if ((port & 4) && ENABLED(EN_AY)) {
            if (top >= 12) return NXSoundRead(false);
            if (top >= 8 && (port & 8) == 0) return NXSoundRead(true);
            if (top >= 8 && nx.timing == MACHINE_PLUS3) return NXSoundRead(false);
        }
        if (top == 0 && nx.timing == MACHINE_PLUS3 && ENABLED(EN_PLUS3BUS)) return NXFloatingBus();
        if (top == 2 || top == 3) {
            _Trap(top - 1,0);
            if (nx.nr[0xD8] & 1) return 0xFF;
        }
    }
    return 0xFF;
}
