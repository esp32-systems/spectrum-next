// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      next_module.h
//      Purpose :   The ZX Spectrum Next : the machine, interface.
//      Date :      23rd December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************

#pragma once

#include <stdint.h>
#include <stdbool.h>

#include "common_module.h"

//
//      Time is counted in ticks of the 28MHz master clock, as the Z80's speed can change at any
//      moment. A T-state is 8 ticks at 3.5MHz, and 1 at 28MHz.
//
#define NX_CLOCK_MHZ        (28)
#define NX_TICKS_PER_PIXEL  (4)                                                     // Of 256 across

void NXSetBootROM(const uint8_t *data);                                             // Before NXInitialise(). It has to stay
bool NXInitialise(void);                                                            // Set up and reset. false : no memory
void NXReset(bool hard);                                                            // hard : as if turned off and on
void NXRunFrame(bool draw);
int NXFrameTicks(void);                                                             // How long a frame is, now
uint32_t NXGetFrameCount(void);

uint8_t NXReadMemory(uint16_t address);                                             // Memory, as the Z80 sees it now
void NXWriteMemory(uint16_t address,uint8_t data);
uint8_t NXReadPort(int port);                                                       // 16 bits, as the Z80 does
void NXWritePort(int port,uint8_t data);

uint8_t *NXGetPage(int page);                                                       // 8K of the programs' pages, 0-223
uint8_t *NXGetChip(void);                                                           // All 2MB of the memory chip
uint8_t NXReadRegister(uint8_t reg);                                                // The NextREGs
void NXWriteRegister(uint8_t reg,uint8_t data);
bool NXPressNMI(bool drive);                                                        // The NMI button, or the Drive button

bool NXLoadProgram(char *fileName);                                                 // .nex, .sna or .snx, and start it
int NXSoundCapture(void (*function)(int16_t left,int16_t right));                    // For tests. Samples a second
bool NXInsertCard(int n,char *fileName);                                            // 0 or 1, an image file, or NULL
bool NXCardInserted(int n);
const char *NXCardName(int n);                                                      // "" for none. (It may not be there.)
bool NXLoadROM(char *fileName,bool machine);                                        // machine : be what they are for, and start

//
//      A tape in the socket (next_tape.c). It moves while a program listens to it.
//
bool NXInsertTape(const char *name);                                                // .tzx or .tap, or NULL for none
const char *NXTapeName(void);                                                       // "" for none
void NXTapeRewind(void);
int NXTapePercent(void);                                                            // Where it is
bool NXTapeIsLoading(void);
bool NXTapeIsFast(void);                                                            // The Next runs flat out as it loads
void NXTapeSetFast(bool on);

//
//      Test programs. They can print a character, and end with an exit code, by ports the Next doesn't
//      have. (Interrupts are off when one starts.)
//
#define NX_TEST_START       (0x8000)
#define NX_TEST_SIZE        (0x8000)
#define NX_TEST_PRINT       (0xD3)
#define NX_TEST_EXIT        (0xD7)

void NXStartTest(const uint8_t *data,int size);

//
//      What the application sets, by its menu. It is given each key first : true if it has used it, and the
//      Next shouldn't have it.
//
#define NX_JOYSTICK_TYPES   (9)
#define NX_MOUSE_SPEEDS     (8)

void NXType(const char *text);                                                      // Type it. \n is ENTER
void NXSetKeyFilter(bool (*filter)(uint8_t usbCode,uint8_t modifiers));
const char *NXBuildCommit(void);                                                    // The git commit it was built from
int NXGetFrameRate(void);                                                           // 0 the program's, 1 50Hz, 2 60Hz
void NXSetFrameRate(int rate);
bool NXGetWide(void);                                                               // The picture fills the display
void NXSetWide(bool wide);
int NXGetJoystick(int n);                                                           // 0 the program's, or a type + 1
void NXSetJoystick(int n,int type);
int NXGetMouseDivisor(void);                                                        // 1-8
void NXSetMouseDivisor(int divisor);

//
//      Running in real time (next_run.c)
//
#define NX_MAX_SPEED        (16)

typedef struct _NXSTATISTICS {                                                      // Since it started
    uint64_t cycles;                                                                // T-states run
    uint64_t busy;                                                                  // Microseconds running the machine
    uint32_t frames,drawn;
} NXSTATISTICS;

bool NXUpdate(void);                                                                // Run a frame, if it is time to
void NXSetSpeed(int times);                                                         // Times real speed, 0 for flat out
int NXGetSpeed(void);
void NXPause(bool on);
bool NXIsPaused(void);
void NXRunFrames(uint32_t frames);                                                  // Run these, then pause.
uint32_t NXFramesLeft(void);
void NXDrawNextFrame(void);
void NXRedrawAll(void);                                                             // Lines that haven't changed too
const NXSTATISTICS *NXGetStatistics(void);
