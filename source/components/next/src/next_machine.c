// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      next_machine.c
//      Purpose :   The ZX Spectrum Next : memory, ports, and running a frame.
//      Date :      23rd December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      So far it is empty : a Z80 at 3.5MHz with 64K of RAM, no ports and no picture of its own.
//      It is there for the framework to run. Phases 2 and 3 of documents/plan.md replace it.
//

#include <string.h>
#include <stdlib.h>
#include <stdio.h>
#include "next_module_local.h"
#include "z80_module.h"
#ifdef CPU_DEBUGGER
#include "z80_debugger.h"
#endif

#define RAM_SIZE        (0x10000)
#define LINES           (312)                                                       // The 48K's timing, at 50Hz
#define PIXELS          (448)                                                       // in a line, with the border and blanking
#define LINE_TICKS      (PIXELS * NX_TICKS_PER_PIXEL)
#define TICKS_PER_T     (8)                                                         // At 3.5MHz

static uint8_t *ram = NULL;
static uint32_t frameCount = 0;
static int cyclesOver = 0;                                                          // T-states run past a line's end

static inline uint8_t _Read(uint16_t address) { return ram[address]; }
static inline void _Write(uint16_t address,uint8_t data) { ram[address] = data; }

uint8_t NXReadMemory(uint16_t address) { return _Read(address); }
void NXWriteMemory(uint16_t address,uint8_t data) { _Write(address,data); }

static uint8_t _In(uint16_t port) { return 0xFF; }
static bool testing = false;                                                        // A test program has two ports more

static void _Out(uint16_t port,uint8_t data) {
    if (testing && (port & 0xFF) == NX_TEST_PRINT) { fputc(data,stdout);fflush(stdout); }
    if (testing && (port & 0xFF) == NX_TEST_EXIT) SYSExit(data);
}

uint8_t NXReadPort(int port) { return _In(port); }
void NXWritePort(int port,uint8_t data) { _Out(port,data); }

#define Z80_READ(a)         _Read(a)
#define Z80_FETCH(a)        _Read(a)
#define Z80_WRITE(a,d)      _Write(a,d)
#define Z80_IN(p)           _In(p)
#define Z80_OUT(p,d)        _Out(p,d)
#define Z80_NEXTREG(r,d)
#define Z80_RETN()
#define Z80_RETI()
#define Z80_ACKNOWLEDGE()   (0xFF)
#include "z80_execute.h"

#ifdef CPU_DEBUGGER
int Z80Execute(int cycles) { return DBGExecute(cycles); }

static void _DebugReset(void) { NXReset(false); }

//
//      The debugger's lines : only the frame, so far.
//
static void _DebugInfo(int line,char *buffer) {
    if (line == 0) sprintf(buffer,"FRAME %u",(unsigned)frameCount);
    if (line == 1) buffer[0] = '\0';
}
#else
int Z80Execute(int cycles) { return Z80ExecuteInstructions(cycles); }
#endif

/**
 * @brief      Set up the machine, and turn it on.
 *
 * @return     false if there is no memory.
 */
bool NXInitialise(void) {
    ram = malloc(RAM_SIZE);
    if (ram == NULL) { LOG("No memory for the RAM");return false; }
    #ifdef CPU_DEBUGGER
    DBGSetMachine(NXReadMemory,_DebugInfo,_DebugReset);
    #endif
    NXReset(true);
    return true;
}

/**
 * @brief      Reset.
 *
 * @param[in]  hard  true to do what turning it off and on does ; false leaves the memory.
 */
void NXReset(bool hard) {
    if (hard) memset(ram,0,RAM_SIZE);
    Z80Reset();
    Z80SetIRQ(false);
    cyclesOver = 0;
    NXRedrawAll();
}

/**
 * @brief      Run a test program : it is put at NX_TEST_START, and started there.
 *
 * @param[in]  data  The program
 * @param[in]  size  Its size in bytes
 */
void NXStartTest(const uint8_t *data,int size) {
    testing = true;
    for (int i = 0;i < size && i < NX_TEST_SIZE;i++) NXWriteMemory(NX_TEST_START + i,data[i]);
    z80.pc = NX_TEST_START;
}

int NXFrameTicks(void) { return LINES * LINE_TICKS; }
uint32_t NXGetFrameCount(void) { return frameCount; }

/**
 * @brief      Run a frame.
 *
 * @param[in]  draw  false not to draw it
 */
void KEEPINRAM(NXRunFrame)(bool draw) {
    const int cycles = LINE_TICKS / TICKS_PER_T;
    for (int line = 0;line < LINES;line++) {
        while (cyclesOver < cycles) {
            int done = Z80Execute(cycles - cyclesOver);
            if (done == 0) break;                                                   // (The debugger : closing.)
            cyclesOver += done;
        }
        cyclesOver -= cycles;
        if (cyclesOver < 0) cyclesOver = 0;
        NXCountCycles(cycles);
    }
    if (draw) NXDrawEmpty();
    frameCount++;
}
