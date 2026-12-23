// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      next_contended.c
//      Purpose :   The Z80 at 3.5MHz, held up when the ULA wants the memory.
//      Date :      23rd December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      The rules are zxula.vhd's. While the ULA draws its screen, in each 8 T-states it leaves the
//      memory to the Z80 for 2 (or 1, on a +3), and the Z80 waits for them. Only some banks are shared
//      with it. The 48K and 128K hold up some ports too.
//

#include "next_module_local.h"
#include "next_devices.h"
#include "z80_module.h"

#define FIRST_LINE      (32)                                                        // Before the ULA's screen

static uint8_t delays[8];                                                           // By T-state in the 8

/**
 * @brief      How long the Z80 would wait for the ULA.
 *
 * @param[in]  cycles  T-states since it was last started
 */
static inline int _Delay(int cycles) {
    const int time = (nx.now >> 3) + cycles,width = nx.frame->lineTicks >> 3;
    const int line = time / width - FIRST_LINE;
    if ((unsigned)line >= 192) return 0;
    const int across = time % width;
    return (across < 128) ? delays[across & 7] : 0;
}

static inline int _Memory(int cycles,uint16_t address) {
    return nx.contended[address >> 13] ? _Delay(cycles) : 0;
}

/**
 * @brief      The same for a port. What is at the same address in memory matters too.
 */
static int _Port(int cycles,uint16_t port) {
    if (nx.timing == MACHINE_PLUS3) return 0;
    const bool shared = (port & 1) == 0 || port == 0x7FFD || port == 0xBF3B || port == 0xFF3B;
    int wait = _Memory(cycles,port);
    if (shared) return wait + _Delay(cycles + wait + 1);
    if (nx.contended[port >> 13]) for (int i = 1;i < 4;i++) wait += _Delay(cycles + wait + i);
    return wait;
}

/**
 * @brief      Is there contention now ? Something it depends on may have changed.
 */
void KEEPINRAM(NXContentionChanged)(void) {
    static const uint8_t banks[5] = { 0x20,0x20,0xAA,0xF0,0 };                      // A bit for each bank, by timing
    static const uint8_t held[8] = { 0,0,6,5,4,3,2,1 },waits[8] = { 1,0,7,6,5,4,3,2 };
    nx.contention = nx.shift == 3 && (nx.nr[0x08] & 0x40) == 0 && nx.timing != MACHINE_PENTAGON;
    if (!nx.contention) return;
    for (int i = 0;i < 8;i++) {
        delays[i] = (nx.timing == MACHINE_PLUS3) ? waits[i] : held[i];
        nx.contended[i] = nx.mmu[i] < 16 && ((banks[nx.timing] >> (nx.mmu[i] >> 1)) & 1);
    }
}

#define Z80_NAME                NXExecuteContended
#define Z80_CONTEND(t,a)        _Memory(t,a)
#define Z80_CONTEND_PORT(t,p)   _Port(t,p)
#include "next_cpu.h"
