// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      next_nmi.c
//      Purpose :   The divMMC and Multiface switching in and out, and the NMI.
//      Date :      23rd December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      Both are put at $0000 by the Z80 fetching an instruction from certain addresses. Fetches from
//      anywhere near one of those come here (nxTraps, below $4000 only) ; the rest never do.
//

#include "next_module_local.h"
#include "next_devices.h"
#include "z80_module.h"

//
//      For each 8 bytes up to $4000 : is there an address in them that matters ?
//
uint8_t nxTraps[0x4000 / 8] = {
    [0x0000 / 8 ... 0x0038 / 8] = 1,[0x0066 / 8] = 1,[0x04C6 / 8] = 1,[0x04D7 / 8] = 1,
    [0x0562 / 8] = 1,[0x056A / 8] = 1,[0x1FF8 / 8] = 1,[0x3D00 / 8 ... 0x3DFF / 8] = 1
};

#define AUTOMAP_ON      ((nx.nr[0x0A] & 0x10) && (nx.nr[0x83] & 1))                 // Allowed to, and there
#define MULTIFACE_THERE (nx.nr[0x83] & 2)

/**
 * @brief      Something that lets either in has changed : is it worth looking at fetches ?
 */
void KEEPINRAM(NXTrapsChanged)(void) {
    if (!AUTOMAP_ON && (nx.automap || nx.driveButton)) { nx.automap = nx.driveButton = false;NXMapLow(); }
    nx.trapLimit = (AUTOMAP_ON || nx.nmiCause != NMI_NONE) ? 0x4000 : 0;
}

/**
 * @brief      Does a fetch let the divMMC in ?
 *
 * @param      instant  Set if this fetch is already from it, rather than the next
 */
static bool KEEPINRAM(_EntryPoint)(uint16_t address,bool *instant) {
    uint8_t extra = nx.nr[0xBB];
    *instant = false;
    if (address < 0x40 && (address & 7) == 0) {                                     // The RSTs
        int bit = 1 << (address >> 3);
        *instant = (nx.nr[0xBA] & bit) != 0;
        return (nx.nr[0xB8] & bit) != 0 && ((nx.nr[0xB9] & bit) != 0 || NXIsROM3());
    }
    if (address == 0x0066) {
        *instant = (extra & 2) != 0;
        return nx.driveButton && (extra & 3) != 0;
    }
    if ((address >> 8) == 0x3D) { *instant = true;return (extra & 0x80) != 0 && NXIsROM3(); }
    bool on = (address == 0x04C6 && (extra & 4)) || (address == 0x0562 && (extra & 8)) ||
              (address == 0x04D7 && (extra & 0x10)) || (address == 0x056A && (extra & 0x20));
    return on && NXIsROM3();
}

/**
 * @brief      Fetch an opcode from below $4000, near one of the addresses that matter.
 */
uint8_t KEEPINRAM(NXTrapFetch)(uint16_t address) {
    if (address == 0x0066 && nx.nmiCause != NMI_NONE) {
        nx.nmiFetched = true;
        if (nx.mfActive) { nx.mfMapped = true;NXMapLow(); }
    }
    if (!AUTOMAP_ON || nx.mfMapped) return nx.read[address >> 13][address];
    bool instant,enters = _EntryPoint(address,&instant);
    if (enters && instant && !nx.automap) { nx.automap = true;NXMapLow(); }
    uint8_t opcode = nx.read[address >> 13][address];
    bool stays = enters || (nx.automap && !((address & 0xFFF8) == 0x1FF8 && (nx.nr[0xBB] & 0x40)));
    if (stays != nx.automap) { nx.automap = stays;NXMapLow(); }
    if (nx.automap) nx.driveButton = false;
    return opcode;
}

/**
 * @brief      Has the last NMI finished with ? The next has to wait for it.
 */
static void _CheckNMI(void) {
    if (nx.nmiCause == NMI_NONE || !nx.nmiFetched) return;
    if (nx.nmiCause == NMI_MULTIFACE ? nx.mfActive : (nx.automap || nx.driveButton)) return;
    nx.nmiCause = NMI_NONE;
    NXDMAWake();
    NXTrapsChanged();
}

/**
 * @brief      The Multiface (NMI) button, or the Drive one, or what NextREG $02 does.
 *
 * @param[in]  drive  true for the Drive button, the divMMC's
 *
 * @return     false if it isn't allowed, or something else has the NMI.
 */
bool NXPressNMI(bool drive) {
    _CheckNMI();
    if (nx.config || nx.nmiCause != NMI_NONE) return false;
    if (drive) {
        if ((nx.nr[0x06] & 0x10) == 0 || nx.mfMapped || nx.mfActive) return false;
        nx.nmiCause = NMI_DIVMMC;
        nx.driveButton = true;
    } else {
        if ((nx.nr[0x06] & 8) == 0 || (nx.portE3 & 0x80) || nx.automap || nx.driveButton) return false;
        nx.nmiCause = NMI_MULTIFACE;
        if (MULTIFACE_THERE) nx.mfActive = nx.mfVisible = true;
    }
    nx.nmiFetched = false;
    nx.trapLimit = 0x4000;
    Z80NMI();
    return true;
}

/**
 * @brief      A RETN : either goes out again.
 */
void KEEPINRAM(NXReturnedFromNMI)(void) {
    if (nx.mfActive || nx.mfMapped) nx.mfActive = nx.mfMapped = false;
    else nx.automap = nx.driveButton = false;
    NXMapLow();
    _CheckNMI();
}

void NXResetNMI(void) {
    nx.automap = nx.driveButton = nx.mfActive = nx.mfVisible = nx.mfMapped = false;
    nx.nmiCause = NMI_NONE;nx.nmiFetched = false;
    NXTrapsChanged();
}

//
//      The Multiface's two ports, for each type it can be.
//
static void _MultifacePorts(int *enable,int *disable) {
    int type = nx.nr[0x0A] >> 6;
    *enable = (type & 2) ? 0x9F : (type == 1) ? 0xBF : 0x3F;
    *disable = (type & 2) ? 0x1F : (type == 1) ? 0x3F : 0xBF;
}

/**
 * @brief      A port is being read : is it one of the Multiface's ?
 *
 * @param[in]  port  The port
 * @param      data  Set to what is read, if there is anything
 *
 * @return     true if there is.
 */
bool NXMultifaceRead(uint16_t port,uint8_t *data) {
    if (!MULTIFACE_THERE) return false;
    int enable,disable,type = nx.nr[0x0A] >> 6;
    _MultifacePorts(&enable,&disable);
    if ((port & 0xFF) == disable) {
        if (type == 0) nx.mfActive = false;
        nx.mfMapped = false;
        NXMapLow();_CheckNMI();
    }
    if ((port & 0xFF) != enable) return false;
    nx.mfMapped = nx.mfVisible || type == 3;
    NXMapLow();
    if (!nx.mfMapped || type == 3) return false;                                    // (The Multiface 1 has nothing to read.)
    if (type != 0) { *data = ((nx.port7FFD & 8) << 4) | 0x7F;return true; }
    switch (port >> 12) {                                                           // The +3's : the paging ports
        case 0x1: *data = nx.port1FFD;break;
        case 0x7: *data = nx.port7FFD;break;
        case 0xD: *data = nx.portDFFD & 0x5F;break;
        case 0xE: *data = nx.portEFF7;break;
        default: *data = nx.portFE & 7;break;
    }
    return true;
}

void NXMultifaceWrite(uint16_t port) {
    if (!MULTIFACE_THERE) return;
    int enable,disable;
    _MultifacePorts(&enable,&disable);
    bool on = (port & 0xFF) == enable,off = (port & 0xFF) == disable;
    if (!on && !off) return;
    nx.mfActive = false;
    if ((nx.nr[0x0A] >> 6) == 0 ? on : off) nx.mfVisible = false;
    _CheckNMI();
}
