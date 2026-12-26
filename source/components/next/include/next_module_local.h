// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      next_module_local.h
//      Purpose :   The ZX Spectrum Next : the machine's internals.
//      Date :      23rd December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************

#pragma once

#include "next_module.h"

//
//      The memory chip (documents/development/hardware.md). Programs' page 0 is at PAGE_BASE. Pages 10, 11 and 14
//      aren't in it, as programs see them, but in fast memory that the ULA and tilemap read too.
//
#define SRAM_SIZE       (0x200000)
#define SRAM_ROM        (0x000000)
#define SRAM_DIVMMC_ROM (0x010000)
#define SRAM_MULTIFACE  (0x014000)
#define SRAM_ALTROM     (0x018000)
#define SRAM_DIVMMC_RAM (0x020000)
#define SRAM_PAGES      (0x040000)
#define PAGE_SIZE       (0x2000)
#define PAGE_COUNT      (224)

enum { MACHINE_48 = 1,MACHINE_128,MACHINE_PLUS3,MACHINE_PENTAGON };                 // NextREG $03's types, and timings

//
//      What can interrupt, in order of priority (it is the vector too).
//
enum { INT_LINE,INT_UART0_RX,INT_UART1_RX,INT_CTC,INT_ULA = 11,INT_UART0_TX,INT_UART1_TX,INT_COUNT };

typedef struct _NXTIMING {
    int lineTicks,lines;
    int interruptLine,interruptPixel;                                               // The ULA's, from the start of the 192 lines
} NXTIMING;

typedef struct _NXMACHINE {
    //
    //      Read for every byte, so first. A pointer is to where the slot's page would be if the Z80's
    //      address was added to it.
    //
    const uint8_t *read[8];
    uint8_t *write[8];
    bool contended[8];                                                              // The ULA shares it (if contention)
    bool contention;                                                                // The Z80 has to wait for it, now
    uint32_t trapLimit;                                                             // Fetches below this can change the memory

    uint8_t *sram;                                                                  // The chip
    uint8_t *bank5,*bank7;                                                          // 16K, 8K

    uint8_t nr[256];                                                                // The NextREGs that just keep a value
    uint8_t selected;                                                               // By $243B
    uint8_t mmu[8];
    uint8_t port7FFD,portDFFD,port1FFD,portEFF7,portE3,portFE,portFF,port123B;
    uint8_t layer2Offset;                                                           // $123B, with bit 4 set
    uint8_t clip[4][4],clipIndex[4];                                                // $18 to $1B

    uint8_t ulaPlusMode,ulaPlusIndex;                                               // $BF3B
    uint8_t paletteIndex,paletteStored;                                             // $40 ; $44's first byte
    bool paletteSecond;                                                             // $44's next is the second
    uint16_t palette[8][256];                                                       // As $43 numbers them : 9 bits, priority

    bool bootROM,config;                                                            // It is there ; in configuration mode
    bool timingLock;
    uint8_t machine,timing,resetType;
    bool hz60;

    bool automap,driveButton;                                                       // The divMMC
    bool mfActive,mfVisible,mfMapped;                                               // The Multiface
    enum { NMI_NONE,NMI_MULTIFACE,NMI_DIVMMC } nmiCause;                            // One at a time
    bool nmiFetched;

    //
    //      Time, in ticks of 28MHz from the start of the frame, which is 32 lines before the 192.
    //
    int now;                                                                        // When the Z80 was last started
    int shift;                                                                      // Ticks in a T-state, as a power of 2
    const NXTIMING *frame;                                                          // What this frame is
    uint32_t frameCount;
    bool softReset,hardReset;                                                       // Do one, after this instruction

    uint32_t requested;                                                             // Interrupts wanted : a bit each
    uint32_t serviced;                                                              // being dealt with, until a RETI
    uint32_t status;                                                                // and that have happened
    int pulseEnd;                                                                   // The end of the usual kind, 0 if there is none
} NXMACHINE;

extern NXMACHINE nx;

//
//      Memory (next_memory.c)
//
bool NXMemoryInitialise(void);
void NXMapAll(void);                                                                // Work out what the Z80 sees again
void NXMapSlot(int slot);
void NXMapLow(void);                                                                // $0000-$3FFF of it
bool NXIsROM3(void);                                                                // Is ROM 3 (or its like) at $0000 ?
void NXPagingChanged(bool changeRAM,bool wasSpecial);                               // One of the paging ports was written
bool NXPagingLocked(void);
void NXResetPaging(void);
void NXPagingRegister(uint8_t data);                                                // NextREG $8E

//
//      divMMC, Multiface and NMI (next_nmi.c)
//
extern uint8_t nxTraps[];
int NXTapeRead(uint8_t rows);                                                       // Port $FE is read (next_tape.c)
void NXTapeEndFrame(int ticks);
uint8_t NXTrapFetch(uint16_t address);                                              // Fetch an opcode that might be one
void NXTrapsChanged(void);
void NXReturnedFromNMI(void);                                                       // RETN
void NXResetNMI(void);
bool NXMultifaceRead(uint16_t port,uint8_t *data);
void NXMultifaceWrite(uint16_t port);

//
//      Registers, ports, interrupts
//
uint8_t NXRegisterRead(uint8_t reg);
void NXRegisterWrite(uint8_t reg,uint8_t data);
void NXRegisterReset(bool hard);
uint8_t NXPortRead(uint16_t port);
void NXPortWrite(uint16_t port,uint8_t data);
void NXPortReset(void);
void NXSetTesting(bool on);                                                         // A test program's ports are there

void NXInterrupt(int source,bool unqualified);                                      // One has happened (unqualified : even if off)
void NXInterruptUpdate(void);                                                       // Does the Z80 see one ?
uint8_t NXInterruptAcknowledge(void);
void NXInterruptReturn(void);                                                       // RETI
void NXInterruptReset(void);

int NXTime(void);                                                                   // Now, during an instruction too
void NXRasterPosition(int *line,int *pixel);                                        // As the Copper counts them
void NXSpeedChanged(void);
int NXExecuteContended(int cycles);                                                 // The Z80, at 3.5MHz (next_contended.c)

void NXCountCycles(int cycles);                                                     // For the statistics
