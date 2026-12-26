// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      next_machine.c
//      Purpose :   The ZX Spectrum Next : running a frame.
//      Date :      23rd December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      Time is in ticks of 28MHz from the start of the frame. That is taken as the first of the 256
//      lines of the picture, 32 before the 192 of the ULA's screen, and in a line where the Copper's
//      horizontal count is 0, which is 12 pixels before the screen.
//

#include <string.h>
#include <stdlib.h>
#include <stdio.h>
#include "next_module_local.h"
#include "next_devices.h"
#include "keyboard_module.h"
#include "z80_module.h"
#ifdef CPU_DEBUGGER
#include "z80_debugger.h"
#endif

#define FIRST_LINE      (32)                                                        // Lines before the ULA's screen
#define LINE_INT_PIXEL  (256)                                                       // Where the line interrupt is

NXMACHINE nx;

//
//      By timing (from 1), and 50 or 60Hz.
//
static const NXTIMING timings[5][2] = {
    { { 448 * 4,312,248,0 },{ 448 * 4,264,224,0 } },                                // (There is no 0.)
    { { 448 * 4,312,248,0 },{ 448 * 4,264,224,0 } },                                // 48K
    { { 456 * 4,311,248,4 },{ 456 * 4,264,224,4 } },                                // 128K
    { { 456 * 4,311,248,2 },{ 456 * 4,264,224,2 } },                                // +3
    { { 448 * 4,320,239,323 },{ 448 * 4,320,239,323 } },                            // Pentagon
};

#define Z80_NAME            _Plain
#include "next_cpu.h"

uint8_t NXReadMemory(uint16_t address) { return _Read(address); }
void NXWriteMemory(uint16_t address,uint8_t data) { _Write(address,data); }
uint8_t NXReadPort(int port) { return NXPortRead(port); }
void NXWritePort(int port,uint8_t data) { NXPortWrite(port,data); }
uint8_t NXReadRegister(uint8_t reg) { return NXRegisterRead(reg); }
void NXWriteRegister(uint8_t reg,uint8_t data) { NXRegisterWrite(reg,data); }

/**
 * @brief      Run the Z80, with contention if there is any : that is another copy of it, as it is slower.
 */
int KEEPINRAM(Z80ExecuteInstructions)(int cycles) {
    return nx.contention ? NXExecuteContended(cycles) : _Plain(cycles);
}

#ifdef CPU_DEBUGGER
int Z80Execute(int cycles) { return DBGExecute(cycles); }

static void _DebugReset(void) { NXReset(false); }

//
//      The debugger's lines : the slots, the paging ports, and where the picture has got to.
//
static void _DebugInfo(int line,char *buffer) {
    int row,pixel;
    buffer[0] = '\0';
    switch (line) {
        case 0:
            for (int i = 0;i < 8;i++) buffer += sprintf(buffer,"%02X ",nx.mmu[i]);
            break;
        case 1:
            sprintf(buffer,"7FFD %02X 1FFD %02X DFFD %02X",nx.port7FFD,nx.port1FFD,nx.portDFFD);
            break;
        case 2:
            sprintf(buffer,"123B %02X E3 %02X %s%s%s",nx.port123B,nx.portE3,nx.automap ? "DIV " : "",
                                                      nx.mfMapped ? "MF " : "",nx.config ? "CFG" : "");
            break;
        case 3:
            NXRasterPosition(&row,&pixel);
            sprintf(buffer,"LINE %d,%d FRAME %u",row,pixel,(unsigned)nx.frameCount);
            break;
        case 4:
            sprintf(buffer,"REG %02X %02X INT %X %X",nx.selected,NXRegisterRead(nx.selected),
                                                     (unsigned)nx.requested,(unsigned)nx.serviced);
            break;
    }
}
#else
int Z80Execute(int cycles) { return Z80ExecuteInstructions(cycles); }
#endif

// *******************************************************************************************
//
//                                      Starting and resetting
//
// *******************************************************************************************

/**
 * @brief      Set up the machine, and turn it on.
 *
 * @return     false if there is no memory.
 */
bool NXInitialise(void) {
    if (!NXMemoryInitialise()) { LOG("No memory for the RAM");return false; }
    if (!NXVideoInitialise()) { LOG("No memory for the video");return false; }
    #ifdef CPU_DEBUGGER
    DBGSetMachine(NXReadMemory,_DebugInfo,_DebugReset);
    #endif
    NXReset(true);
    KBDSetKeyHandler(NXKeyChanged);
    NXSoundInitialise();NXJoystickInitialise();
    return true;
}

/**
 * @brief      Reset.
 *
 * @param[in]  hard  true to do what turning it off and on does. The memory is left, as the Next's is.
 */
void NXReset(bool hard) {
    nx.softReset = nx.hardReset = false;
    NXVideoSync();
    NXRegisterReset(hard);
    NXPortReset();
    NXResetPaging();
    NXResetNMI();
    NXInterruptReset();
    NXResetDevices(hard);
    Z80Reset();
    NXSpeedChanged();
    nx.shift = 3;
    nx.frame = &timings[nx.timing][nx.hz60];
    if (nx.now > nx.frame->lineTicks * nx.frame->lines) nx.now = 0;
    NXMapAll();
    NXRedrawAll();
}

/**
 * @brief      Run a test program : it is put at NX_TEST_START, and started there, with the memory as it
 *             is after a reset, and a ROM that is all RSTs.
 *
 * @param[in]  data  The program
 * @param[in]  size  Its size in bytes
 */
void NXStartTest(const uint8_t *data,int size) {
    NXSetTesting(true);
    nx.config = nx.bootROM = false;
    NXMapAll();
    for (int i = 0;i < size && i < NX_TEST_SIZE;i++) NXWriteMemory(NX_TEST_START + i,data[i]);
    z80.pc = NX_TEST_START;
}

// *******************************************************************************************
//
//                                          Time
//
// *******************************************************************************************

int NXFrameTicks(void) {
    const NXTIMING *t = &timings[nx.timing][nx.hz60];
    return t->lineTicks * t->lines;
}

uint32_t NXGetFrameCount(void) { return nx.frameCount; }

/**
 * @brief      The time now, in ticks from the start of the frame. It is good while an instruction is
 *             running (but it is the time that started).
 */
int KEEPINRAM(NXTime)(void) { return nx.now + (z80.elapsed << nx.shift); }

/**
 * @brief      Where the picture has got to.
 *
 * @param      line   As programs see it : 0 is the first of the 192, plus NextREG $64
 * @param      pixel  The Copper's horizontal count, 0 being 12 before the screen
 */
void KEEPINRAM(NXRasterPosition)(int *line,int *pixel) {
    int time = NXTime(),row = time / nx.frame->lineTicks;
    *pixel = (time - row * nx.frame->lineTicks) / NX_TICKS_PER_PIXEL;
    *line = (row + nx.frame->lines * 2 - FIRST_LINE + nx.nr[0x64]) % nx.frame->lines;
}

/**
 * @brief      NextREG $07 was written : it is from the next instruction.
 */
void NXSpeedChanged(void) { z80.stop = true; }

// *******************************************************************************************
//
//                                          Running
//
// *******************************************************************************************

/**
 * @brief      Do what has been asked for since it was last run : resets, and changes of speed.
 */
static void KEEPINRAM(_Settle)(void) {
    if (nx.hardReset || nx.softReset) NXReset(nx.hardReset);
    nx.shift = 3 - (nx.nr[0x07] & 3);
    z80.waits = nx.shift == 0;
    NXContentionChanged();
}

/**
 * @brief      Run the Z80 until a time, or something changes that might be sooner.
 */
static void KEEPINRAM(_RunZ80)(int until) {
    int cycles = (until - nx.now + (1 << nx.shift) - 1) >> nx.shift;
    int done = Z80Execute(cycles);
    if (done == 0) done = cycles;                                                   // (The debugger : closing.)
    nx.now += done << nx.shift;
    z80.elapsed = 0;
    NXCountCycles(done);
    _Settle();
}

/**
 * @brief      Run a line.
 *
 * @param[in]  row    0 is the first of the frame
 * @param[in]  start  When it starts
 */
static void KEEPINRAM(_RunLine)(int row,int start) {
    const NXTIMING *t = nx.frame;
    const int end = start + t->lineTicks;
    const int screenLine = (row + t->lines - FIRST_LINE) % t->lines;                // From the first of the 192
    const int line = (screenLine + nx.nr[0x64]) % t->lines;                         // As programs see it
    const int lineTime = start + LINE_INT_PIXEL * NX_TICKS_PER_PIXEL;
    const int ulaTime = (screenLine == t->interruptLine) ? start + t->interruptPixel * NX_TICKS_PER_PIXEL : -1;
    NXCopperLine(line,start);
    int from = start;                                                               // What is from here has yet to happen
    while (from < end) {
        int next = end;
        int wanted = ((nx.nr[0x22] & 1) << 8) | nx.nr[0x23];
        bool lineDue = lineTime >= from && (nx.nr[0x22] & 2) && line == (wanted == 0 ? t->lines : wanted) - 1;
        bool ulaDue = ulaTime >= from && (nx.portFF & 0x40) == 0;
        if (lineDue) next = lineTime;
        if (ulaDue && ulaTime < next) next = ulaTime;
        bool pulse = nx.pulseEnd != 0 && nx.pulseEnd < next;
        if (pulse) next = nx.pulseEnd;
        const int copperTime = NXCopperNext(line,start,end),timerTime = NXCTCNext(),dmaTime = NXDMANext();
        if (copperTime < next) next = copperTime;
        if (timerTime < next) next = timerTime;
        if (nx.now < next) {
            if (dmaTime <= nx.now) { NXDMARun(next);_Settle(); }
            else { if (dmaTime < next) next = dmaTime;_RunZ80(next); }
        }
        if (nx.pulseEnd != 0 && nx.now >= nx.pulseEnd) { nx.pulseEnd = 0;NXInterruptUpdate(); }
        if (nx.now < next) { from = nx.now;continue; }                              // It stopped early.
        if (next > from) from = next;
        if (copperTime <= nx.now) { NXCopperRun(line,start,end);_Settle(); }
        if (timerTime <= nx.now) NXCTCUpdate(nx.now);
        if (ulaDue && next == ulaTime) { NXInterrupt(INT_ULA,false);from = next + 1; }
        if (lineDue && next == lineTime) { NXInterrupt(INT_LINE,false);from = next + 1; }
    }
}

/**
 * @brief      Run a frame.
 *
 * @param[in]  draw  false not to draw it
 */
void KEEPINRAM(NXRunFrame)(bool draw) {
    NXTypeFrame();
    nx.frame = &timings[nx.timing][nx.hz60];
    NXContentionChanged();
    const int lineTicks = nx.frame->lineTicks,lines = nx.frame->lines;
    NXStartFrame(draw);
    for (int row = 0,start = 0;row < lines;row++,start += lineTicks) {
        _RunLine(row,start);
        NXEndLine(row);NXUARTLine(nx.now);
    }
    nx.now -= lines * lineTicks;
    if (nx.pulseEnd != 0) nx.pulseEnd = (nx.pulseEnd > lines * lineTicks) ? nx.pulseEnd - lines * lineTicks : 1;
    NXSoundEndFrame(lines * lineTicks);NXTapeEndFrame(lines * lineTicks);NXUARTEndFrame(lines * lineTicks);
    NXCopperEndFrame(lines * lineTicks);NXDMAEndFrame(lines * lineTicks);NXCTCEndFrame(lines * lineTicks);
    NXEndFrame();NXCardEndFrame();NXJoystickEndFrame();
    nx.frameCount++;
}
