// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      next_memory.c
//      Purpose :   What the Z80 sees : MMU, paging, ROMs, and Layer 2's mapping.
//      Date :      23rd December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      Reading a byte is one lookup, in a table of 8 pointers, one for each 8K ; and the same for
//      writing. They are worked out here whenever something that chooses them changes.
//

#include <stdlib.h>
#include <string.h>
#include "next_module_local.h"
#include "next_devices.h"
#ifndef RUNTIME
#include "esp_heap_caps.h"
#endif

static uint8_t *nothing = NULL;                                                     // Read where there is no memory,
static uint8_t *unwanted = NULL;                                                    // and written

static const uint8_t *bootROM = NULL;                                               // The FPGA's, 8K
void NXSetBootROM(const uint8_t *data) { bootROM = data; }

/**
 * @brief      Memory that is on the chip, on the board.
 */
static uint8_t *_FastMemory(int size) {
    #ifdef RUNTIME
    return calloc(1,size);
    #else
    return heap_caps_calloc(1,size,MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
    #endif
}

/**
 * @brief      Get the memory.
 *
 * @return     false if there isn't enough.
 */
bool NXMemoryInitialise(void) {
    nx.sram = calloc(1,SRAM_SIZE);
    nx.bank5 = _FastMemory(2 * PAGE_SIZE);
    nx.bank7 = _FastMemory(PAGE_SIZE);
    nothing = malloc(PAGE_SIZE);
    unwanted = malloc(PAGE_SIZE);
    if (nx.sram == NULL || nx.bank5 == NULL || nx.bank7 == NULL || nothing == NULL || unwanted == NULL) return false;
    memset(nothing,0xFF,PAGE_SIZE);
    return true;
}

/**
 * @brief      The memory of one of the pages programs see.
 *
 * @return     It, or NULL if there isn't one (224 up).
 */
uint8_t *KEEPINRAM(NXGetPage)(int page) {
    if (page == 10 || page == 11) return nx.bank5 + (page - 10) * PAGE_SIZE;
    if (page == 14) return nx.bank7;
    return (page < PAGE_COUNT) ? nx.sram + SRAM_PAGES + page * PAGE_SIZE : NULL;
}

uint8_t *NXGetChip(void) { return nx.sram; }

/**
 * @brief      The ROM that would be at $0000.
 *
 * @param      alternate  Set to 1 if the alternate ROM would be the 48K one, 0 if the 128K one
 * @param      rom3       Set to whether it counts as ROM 3
 *
 * @return     0 to 3
 */
static int _ROM(int *alternate,bool *rom3) {
    int lock = (nx.nr[0x8C] >> 4) & 3,rom;
    if (nx.machine == MACHINE_48) {
        *alternate = (lock != 1);*rom3 = true;
        return 0;
    }
    if (nx.machine == MACHINE_PLUS3) {
        rom = (lock != 0) ? lock : ((nx.port1FFD & 4) >> 1) | ((nx.port7FFD >> 4) & 1);
        *alternate = (lock != 0) ? lock >> 1 : rom & 1;
        *rom3 = (rom == 3);
        return rom;
    }
    rom = (lock != 0) ? lock >> 1 : (nx.port7FFD >> 4) & 1;                         // The 128K, and Pentagon
    *alternate = rom;*rom3 = (rom == 1);
    return rom;
}

/**
 * @brief      The page Layer 2 puts at an address, for the ports' mapping.
 *
 * @param[in]  slot  0-5
 */
static uint8_t *_Layer2(int slot) {
    int segment = nx.port123B >> 6;
    int bank = nx.nr[(nx.port123B & 8) ? 0x13 : 0x12] + ((segment == 3) ? slot >> 1 : segment) + nx.layer2Offset;
    int page = bank * 2 + (slot & 1);
    return (page < PAGE_COUNT) ? nx.sram + SRAM_PAGES + page * PAGE_SIZE : NULL;    // (Always in the chip, even bank 5)
}

/**
 * @brief      Work out one of the slots.
 */
void KEEPINRAM(NXMapSlot)(int slot) {
    uint8_t *memory = NXGetPage(nx.mmu[slot]);
    const uint8_t *read = memory;
    uint8_t *write = memory;
    int odd = (slot & 1) * PAGE_SIZE;
    if (slot < 2) {
        if (memory == NULL) {                                                       // No page : a ROM
            if (nx.config) read = write = nx.sram + nx.nr[0x04] * 0x4000 + odd;
            if (nx.config && nx.nr[0x04] >= SRAM_SIZE / 0x4000) read = write = NULL;
            if (!nx.config) {
                int alternate;
                bool rom3;
                read = nx.sram + SRAM_ROM + _ROM(&alternate,&rom3) * 0x4000 + odd;
                write = NULL;
                uint8_t *other = nx.sram + SRAM_ALTROM + alternate * 0x4000 + odd;
                if ((nx.nr[0x8C] & 0xC0) == 0x80) read = other;
                if ((nx.nr[0x8C] & 0xC0) == 0xC0) write = other;
            }
        }
        if (nx.port123B & 4) read = _Layer2(slot);                                  // Layer 2, all or part of it
        if (nx.port123B & 1) write = _Layer2(slot);
        if ((nx.automap || (nx.portE3 & 0x80)) && (nx.nr[0x83] & 1)) {              // The divMMC
            bool mapRAM = (nx.portE3 & 0x40) != 0;
            int bank = (slot == 0) ? 3 : nx.portE3 & 15;
            read = nx.sram + SRAM_DIVMMC_RAM + bank * PAGE_SIZE;
            write = (slot == 0 || (mapRAM && bank == 3)) ? NULL : (uint8_t *)read;
            if (slot == 0 && !mapRAM) read = nx.sram + SRAM_DIVMMC_ROM;
        }
        if (nx.mfMapped) {
            read = nx.sram + SRAM_MULTIFACE + odd;
            write = (slot == 0) ? NULL : (uint8_t *)read;
        }
        if (slot == 0 && nx.bootROM) read = bootROM;                                // (Writes go under it.)
    } else if (slot < 6 && (nx.port123B >> 6) == 3) {
        if (nx.port123B & 4) read = _Layer2(slot);
        if (nx.port123B & 1) write = _Layer2(slot);
    }
    if (nx.contention) NXContentionChanged();
    const int base = slot * PAGE_SIZE;
    nx.read[slot] = ((read == NULL) ? nothing : read) - base;
    nx.write[slot] = ((write == NULL) ? unwanted : write) - base;
}

void KEEPINRAM(NXMapAll)(void) {
    for (int slot = 0;slot < 8;slot++) NXMapSlot(slot);
}

void KEEPINRAM(NXMapLow)(void) {
    NXMapSlot(0);NXMapSlot(1);
}

/**
 * @brief      Is ROM 3, or what counts as it, what a fetch from $0000-$3FFF reads (but for the
 *             divMMC) ? That is what lets the divMMC in at most places.
 */
bool NXIsROM3(void) {
    if (nx.mfMapped || nx.mmu[0] < PAGE_COUNT || nx.config || (nx.port123B & 4)) return false;
    int alternate;
    bool rom3;
    _ROM(&alternate,&rom3);
    return ((nx.nr[0x8C] & 0xC0) == 0x80) ? alternate != 0 : rom3;
}

// *******************************************************************************************
//
//                              The 128K's, +3's and Pentagon's paging
//
// *******************************************************************************************

/**
 * @brief      Is it Pentagon 1024K mapping, and not turned off by $EFF7 ?
 */
static bool _Is1024(void) { return (nx.nr[0x8F] & 3) == 3 && (nx.portEFF7 & 4) == 0; }

bool NXPagingLocked(void) { return !_Is1024() && (nx.port7FFD & 0x20) != 0; }

/**
 * @brief      Set the slots from the paging ports, after one is written.
 *
 * @param[in]  changeRAM   The bank at $C000 as well
 * @param[in]  wasSpecial  It was the +3's all RAM mode until now
 */
void NXPagingChanged(bool changeRAM,bool wasSpecial) {
    if (nx.port1FFD & 1) {                                                          // All RAM
        static const uint8_t banks[4][4] = { { 0,1,2,3 },{ 4,5,6,7 },{ 4,5,6,3 },{ 4,7,6,3 } };
        const uint8_t *bank = banks[(nx.port1FFD >> 1) & 3];
        for (int i = 0;i < 8;i++) nx.mmu[i] = bank[i >> 1] * 2 + (i & 1);
    } else {
        bool low = (nx.portEFF7 & 8) != 0;                                          // The Pentagon's RAM at 0
        nx.mmu[0] = low ? 0 : 0xFF;nx.mmu[1] = low ? 1 : 0xFF;
        if (wasSpecial) { nx.mmu[2] = 10;nx.mmu[3] = 11;nx.mmu[4] = 4;nx.mmu[5] = 5; }
        if (changeRAM || wasSpecial) {
            int bank = nx.port7FFD & 7;
            if ((nx.nr[0x8F] & 3) == 2 || _Is1024()) {
                bank |= (nx.port7FFD & 0xC0) >> 3;
                if (_Is1024()) bank |= nx.port7FFD & 0x20;
            } else bank |= (nx.portDFFD & 15) << 3;
            nx.mmu[6] = bank * 2;nx.mmu[7] = bank * 2 + 1;
        }
    }
    NXMapAll();
}

/**
 * @brief      NextREG $8E, all the paging in one.
 */
void NXPagingRegister(uint8_t data) {
    bool wasSpecial = (nx.port1FFD & 1) != 0;
    if (data & 8) {
        nx.port7FFD = (nx.port7FFD & 0xF8) | ((data >> 4) & 7);
        nx.portDFFD = (nx.portDFFD & 0xF0) | (data >> 7);
    }
    if ((data & 4) == 0) nx.port7FFD = (nx.port7FFD & 0xEF) | ((data & 1) << 4);
    nx.port1FFD = ((data & 2) << 1) | ((data & 1) << 1) | ((data & 4) >> 2);
    NXPagingChanged((data & 8) != 0,wasSpecial);
}

void NXResetPaging(void) {
    static const uint8_t start[8] = { 0xFF,0xFF,10,11,4,5,0,1 };
    memcpy(nx.mmu,start,8);
    nx.port7FFD = nx.portDFFD = nx.port1FFD = nx.portEFF7 = 0;
}
