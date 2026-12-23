// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      next_copper.c
//      Purpose :   The Copper : a list of register writes, timed by the picture.
//      Date :      23rd December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      An instruction is $8000 + (horizontal / 8) << 9 + line, to wait, or register << 8 + value to
//      write. A write takes two ticks of 28MHz and the rest one. The rules are copper.vhd's.
//

#include "next_module_local.h"
#include "next_devices.h"
#include "z80_module.h"

#define INSTRUCTIONS    (1024)
#define WAIT_EXTRA      (12)                                                        // A wait is for this much later (pixels)

static uint16_t list[INSTRUCTIONS];
static int pc = 0;
static int at = 0;                                                                  // When it can do the next, in the frame
static int writeAddress = 0;                                                        // In bytes
static uint8_t stored = 0;                                                          // The first of two, for $63

#define MODE            (nx.nr[0x62] >> 6)                                          // 0 off, 1 from 0, 2 on, 3 each frame

/**
 * @brief      NextREGs $60 to $63 : its list, and turning it on.
 */
void KEEPINRAM(NXCopperRegister)(uint8_t reg,uint8_t data) {
    uint16_t *p = &list[writeAddress >> 1];
    const bool first = (writeAddress & 1) == 0;
    switch (reg) {
        case 0x60:                                                                  // A byte at a time
        case 0x63:                                                                  // or when there are two
            if (first) {
                stored = data;
                if (reg == 0x60) *p = (*p & 0x00FF) | (data << 8);
            } else *p = ((reg == 0x60) ? *p & 0xFF00 : stored << 8) | data;
            writeAddress = (writeAddress + 1) & (INSTRUCTIONS * 2 - 1);
            break;
        case 0x61: writeAddress = (writeAddress & 0x700) | data;return;
        case 0x62: {
            const int was = MODE;
            writeAddress = (writeAddress & 0xFF) | ((data & 7) << 8);
            nx.nr[0x62] = data & 0xC0;
            if (MODE == was) return;
            if (MODE & 1) pc = 0;
            at = NXTime();
            break;
        }
    }
    if (MODE != 0) z80.stop = true;                                                 // What it does next may have changed
}

int NXCopperAddress(void) { return writeAddress; }

void NXCopperReset(void) { nx.nr[0x62] = 0;pc = at = writeAddress = 0;stored = 0; }

/**
 * @brief      A line is starting.
 */
void KEEPINRAM(NXCopperLine)(int line,int start) {
    if (MODE == 3 && line == 0) { pc = 0;at = start + NX_TICKS_PER_PIXEL; }
}

/**
 * @brief      When does it write next ?
 *
 * @param[in]  line   As programs count them
 * @param[in]  start  When the line does
 * @param[in]  end    and the next
 *
 * @return     The time, NX_NEVER if not in this line.
 */
int KEEPINRAM(NXCopperNext)(int line,int start,int end) {
    if (MODE == 0) return NX_NEVER;
    if (at < start) at = start;
    while (at < end) {
        const int instruction = list[pc];
        if (instruction & 0x8000) {
            const int time = start + (((instruction >> 9) & 63) * 8 + WAIT_EXTRA) * NX_TICKS_PER_PIXEL;
            if ((instruction & 0x1FF) != line || time >= end) return NX_NEVER;
            if (at < time) at = time;
        } else if ((instruction >> 8) != 0) return at;
        at++;pc = (pc + 1) & (INSTRUCTIONS - 1);
    }
    return NX_NEVER;
}

/**
 * @brief      Do the writes that are due. Each is done as if it was then, for the picture.
 */
void KEEPINRAM(NXCopperRun)(int line,int start,int end) {
    const int now = nx.now;
    int time;
    while ((time = NXCopperNext(line,start,end)) <= now) {
        const int instruction = list[pc];
        at += 2;pc = (pc + 1) & (INSTRUCTIONS - 1);
        nx.now = time;
        NXRegisterWrite(instruction >> 8,instruction);
        nx.now = now;
    }
}

void NXCopperEndFrame(int ticks) { at -= ticks; }
