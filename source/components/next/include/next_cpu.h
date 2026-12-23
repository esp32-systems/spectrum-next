// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      next_cpu.h
//      Purpose :   The Z80, joined to the machine's memory, ports and interrupts.
//      Date :      23rd December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      Include it to make a copy of the Z80, with Z80_NAME as what it is called, and Z80_CONTEND and
//      Z80_CONTEND_PORT if it is to have contention.
//

static inline __attribute__((always_inline)) uint8_t _Read(uint16_t address) {
    uint32_t a = address;
    return nx.read[a >> 13][a];
}
static inline __attribute__((always_inline)) void _Write(uint16_t address,uint8_t data) {
    uint32_t a = address;
    nx.write[a >> 13][a] = data;
}
static inline __attribute__((always_inline)) uint8_t _FetchOpcode(uint16_t address) {
    uint32_t a = address;
    if (__builtin_expect(a < nx.trapLimit,0) && nxTraps[a >> 3]) return NXTrapFetch(a);
    return nx.read[a >> 13][a];
}

#ifndef Z80_CONTEND
#define Z80_PAGES(p)        (nx.read[p])
#define Z80_TRAPS           (nx.trapLimit)
#endif
#define Z80_READ(a)         _Read(a)
#define Z80_FETCH(a)        _Read(a)
#define Z80_M1(a)           _FetchOpcode(a)
#define Z80_WRITE(a,d)      _Write(a,d)
#define Z80_IN(p)           NXPortRead(p)
#define Z80_OUT(p,d)        NXPortWrite(p,d)
#define Z80_NEXTREG(r,d)    NXRegisterWrite(r,d)
#define Z80_RETN()          NXReturnedFromNMI()
#define Z80_RETI()          NXInterruptReturn()
#define Z80_ACKNOWLEDGE()   NXInterruptAcknowledge()
#define Z80_IM()            NXInterruptUpdate()
#ifndef Z80_CONTEND
static
#endif
int Z80_NAME(int cyclesWanted);
#include "z80_execute.h"
