// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      next_load.c
//      Purpose :   Load a program straight into memory : .nex, .sna and .snx, and ROMs.
//      Date :      23rd December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      NextZXOS loads these itself, from its card. This is for running one without it. What the
//      registers are for a .nex is from the distribution's own loader (src/asm/nexload on the card).
//      A program that then uses NextZXOS, to load more, won't work. Most need the ROMs loaded first.
//

#include <string.h>
#include <stdlib.h>
#include "next_module_local.h"
#include "next_devices.h"
#include "storage_module.h"
#include "z80_module.h"

#define BANK_SIZE       (0x4000)
#define SNA_HEADER      (27)
#define SNA_SIZE        (SNA_HEADER + 0xC000)                                       // A 48K one, or an .snx

static uint8_t *buffer = NULL;                                                      // 8K

/**
 * @brief      Read from a file into a page of memory.
 *
 * @param[in]  handle  The file
 * @param[in]  page    0-223
 * @param[in]  offset  Where in it
 * @param[in]  size    Bytes, no further than its end
 *
 * @return     false if they weren't all there.
 */
static bool _ReadPage(int32_t handle,int page,int offset,int size) {
    uint8_t *memory = NXGetPage(page);
    if (memory == NULL || FSRead(handle,buffer,size) != size) return false;         // (By a buffer, as the card can't
    memcpy(memory + offset,buffer,size);                                            // read into any memory.)
    return true;
}

static bool _ReadBank(int32_t handle,int bank) {
    return _ReadPage(handle,bank * 2,0,PAGE_SIZE) && _ReadPage(handle,bank * 2 + 1,0,PAGE_SIZE);
}

/**
 * @brief      The palettes : the ULA's as they always are, Layer 2's and the sprites' the index itself.
 */
static void _Palettes(void) {
    NXRegisterWrite(0x43,0);
    NXRegisterWrite(0x40,0);
    for (int i = 0;i < 256;i++) {
        int level = (i & 8) ? 7 : 5;
        int c = (i & 2 ? level << 6 : 0) | (i & 4 ? level << 3 : 0) | (i & 1 ? level : 0);
        NXRegisterWrite(0x41,((i & 15) == 11) ? 0xE7 : c >> 1);                     // (Bright magenta isn't transparent.)
    }
    for (int p = 0x10;p <= 0x20;p += 0x10) {
        NXRegisterWrite(0x43,p);
        for (int i = 0;i < 256;i++) NXRegisterWrite(0x41,i);
    }
    NXRegisterWrite(0x43,0);
}

/**
 * @brief      A machine to load a program into : as after a reset, out of configuration mode, with
 *             what the firmware has done by then.
 */
static void _Prepare(int machine) {
    bool hz60 = nx.hz60;
    NXReset(true);
    nx.config = nx.bootROM = false;
    nx.machine = nx.timing = machine;nx.hz60 = hz60;
    nx.nr[0x05] |= hz60 ? 4 : 0;
    NXMapAll();
    memset(nx.bank5,0,0x1B00);
    _Palettes();                                                                    // (The firmware sets these.)
}

/**
 * @brief      Have the +3's ROM 3, 48K BASIC, there, as it is when NextZXOS starts a program. (The ROMs
 *             have to have been loaded.)
 */
static void _BasicROM(void) {
    NXPortWrite(0x1FFD,4);
    NXPortWrite(0x7FFD,0x10);
}

// *******************************************************************************************
//
//                                          .nex files
//
// *******************************************************************************************

//
//      What the loader sets. A program can ask for this not to be done.
//
static const uint8_t nexRegisters[][2] = {
    { 0x62,0 },{ 0x61,0 },{ 0x06,0xA8 },{ 0x08,0xDE },{ 0x07,3 },{ 0x12,9 },{ 0x13,12 },{ 0x14,0xE3 },{ 0x15,1 },
    { 0x16,0 },{ 0x17,0 },{ 0x1C,15 },{ 0x18,0 },{ 0x18,255 },{ 0x18,0 },{ 0x18,191 },{ 0x19,0 },{ 0x19,255 },{ 0x19,0 },
    { 0x19,191 },{ 0x1A,0 },{ 0x1A,255 },{ 0x1A,0 },{ 0x1A,191 },{ 0x1B,0 },{ 0x1B,159 },{ 0x1B,0 },{ 0x1B,255 },
    { 0x32,0 },{ 0x33,0 },{ 0x42,15 },{ 0x4A,0 },{ 0x4B,0xE3 }
};

/**
 * @brief      The loading screen, which many programs leave there, or use.
 *
 * @return     false if the file is too short.
 */
static bool _NexScreen(int32_t handle,const uint8_t *header) {
    int screen = header[10],more = (screen & 0x40) ? header[152] : 0;
    bool ok = true;
    if (screen == 0) return true;
    if ((screen & 0x80) == 0 && (screen & 0x1A) == 0 && more != 3) {                // A palette
        if (FSRead(handle,buffer,512) != 512) return false;
        NXRegisterWrite(0x43,(screen & 4) ? 0x01 : (more == 4) ? 0x30 : 0x10);
        NXRegisterWrite(0x40,0);
        for (int i = 0;i < 512;i++) NXRegisterWrite(0x44,buffer[i]);
        NXRegisterWrite(0x43,(screen & 4) ? 1 : 0);
    }
    if (screen & 1) {
        for (int i = 0;i < 6 && ok;i++) ok = _ReadPage(handle,18 + i,0,PAGE_SIZE);
        NXPortWrite(0x123B,2);
    }
    if (screen & 2) { ok = ok && _ReadPage(handle,10,0,0x1B00);NXPortWrite(0x123B,0); }
    if (screen & 0x1C) {                                                            // LoRes, HiRes and HiColour
        ok = ok && _ReadPage(handle,10,0,0x1800) && _ReadPage(handle,11,0,0x1800);
        NXPortWrite(0x123B,0);
        if (screen & 4) NXRegisterWrite(0x15,0x81);
        NXPortWrite(0xFF,(screen & 4) ? 3 : (screen & 8) ? (header[138] & 0x38) | 6 : 2);
    }
    if (more == 1 || more == 2) {                                                   // Layer 2, at 320 or 640
        for (int i = 0;i < 10 && ok;i++) ok = _ReadPage(handle,18 + i,0,PAGE_SIZE);
        NXRegisterWrite(0x70,(more << 4) | (header[138] & 15));
        NXRegisterWrite(0x1C,1);
        NXRegisterWrite(0x18,0);NXRegisterWrite(0x18,159);
        NXRegisterWrite(0x18,0);NXRegisterWrite(0x18,255);
        NXPortWrite(0x123B,2);
    }
    if (more == 4) for (int i = 0;i < 4;i++) NXRegisterWrite("\x6B\x6C\x6E\x6F"[i],header[154 + i]);
    if (screen != 0) NXPortWrite(0xFE,header[11] & 7);
    return ok;
}

/**
 * @brief      Load a .nex file.
 */
static bool _LoadNex(int32_t handle) {
    static const uint8_t first[8] = { 5,2,0,1,3,4,6,7 };                            // The order banks are in
    uint8_t header[512];
    if (FSRead(handle,header,512) != 512) return false;
    if (memcmp(header,"NextV",5) != 0) return false;
    _Prepare(MACHINE_PLUS3);
    NXRegisterWrite(0x7F,0xFF);
    if (header[134] == 0) {
        for (unsigned i = 0;i < sizeof(nexRegisters) / 2;i++) NXRegisterWrite(nexRegisters[i][0],nexRegisters[i][1]);
        NXSoundDAC(1 | 8,0);
        _Palettes();
    }
    if (!_NexScreen(handle,header)) return false;
    if (header[153]) {                                                              // A Copper program
        if (FSRead(handle,buffer,2048) != 2048) return false;
        for (int i = 0;i < 2048;i++) NXRegisterWrite(0x60,buffer[i]);
        NXRegisterWrite(0x62,0xC0);
    }
    for (int i = 0;i < 112;i++) {
        int bank = (i < 8) ? first[i] : i;
        if (header[18 + bank] && !_ReadBank(handle,bank)) return false;
    }
    _BasicROM();
    NXRegisterWrite(0x56,header[139] * 2);
    NXRegisterWrite(0x57,header[139] * 2 + 1);
    z80.sp.w = header[12] | (header[13] << 8);
    z80.pc = header[14] | (header[15] << 8);
    z80.bc.w = 0;z80.im = 1;z80.i = 0x3F;
    if (z80.pc == 0) return false;                                                  // (Only something to look at)
    return true;
}

// *******************************************************************************************
//
//                                          .sna files
//
// *******************************************************************************************

/**
 * @brief      Load a .sna, of a 48K or 128K, or an .snx, which is the 48K kind for a Next.
 *
 * @param[in]  size  The file's
 * @param[in]  next  It is an .snx
 */
static bool _LoadSna(int32_t handle,int size,bool next) {
    uint8_t h[SNA_HEADER],more[4] = { 0,0,0,0 };
    if (size < SNA_SIZE || FSRead(handle,h,SNA_HEADER) != SNA_HEADER) return false;
    bool big = size > SNA_SIZE;
    _Prepare(next ? MACHINE_PLUS3 : big ? MACHINE_128 : MACHINE_48);
    if (next) for (unsigned i = 0;i < sizeof(nexRegisters) / 2;i++) NXRegisterWrite(nexRegisters[i][0],nexRegisters[i][1]);
    if (big) {                                                                      // The bank at $C000 is in the first
        if (FSSeek(handle,SNA_SIZE) < 0 || FSRead(handle,more,4) != 4) return false; // part, and the paging after it.
        FSSeek(handle,SNA_HEADER);
    }
    if (next) _BasicROM();
    else if (!big && nx.sram[SRAM_ROM + 1] != 0xAF) {                               // The first ROM isn't 48K BASIC, so this is
        nx.machine = MACHINE_PLUS3;NXMapAll();_BasicROM();                          // the +3's.
    }
    int top = more[2] & 7;
    if (!_ReadBank(handle,5) || !_ReadBank(handle,2) || !_ReadBank(handle,top)) return false;
    if (big) {
        FSSeek(handle,SNA_SIZE + 4);
        for (int bank = 0;bank < 8;bank++) {
            if (bank != 5 && bank != 2 && bank != top && !_ReadBank(handle,bank)) return false;
        }
        NXPortWrite(0x7FFD,more[2]);
    }
    #define WORD(n) (h[n] | (h[(n) + 1] << 8))
    z80.i = h[0];z80.hl_.w = WORD(1);z80.de_.w = WORD(3);z80.bc_.w = WORD(5);z80.af_.w = WORD(7);
    z80.hl.w = WORD(9);z80.de.w = WORD(11);z80.bc.w = WORD(13);z80.iy.w = WORD(15);z80.ix.w = WORD(17);
    z80.iff1 = z80.iff2 = (h[19] & 4) != 0;
    z80.r = h[20];z80.r7 = h[20] & 0x80;z80.af.w = WORD(21);z80.sp.w = WORD(23);z80.im = h[25] & 3;
    NXPortWrite(0xFE,h[26] & 7);
    if (big) z80.pc = more[0] | (more[1] << 8);
    else {                                                                          // The 48K kind has it on the stack.
        z80.pc = NXReadMemory(z80.sp.w) | (NXReadMemory(z80.sp.w + 1) << 8);
        z80.sp.w += 2;
    }
    return true;
}

// *******************************************************************************************
//
//                                          Any of them
//
// *******************************************************************************************

static bool _EndsWith(const char *name,const char *end) {
    size_t n = strlen(name),e = strlen(end);
    return n >= e && strcasecmp(name + n - e,end) == 0;
}

/**
 * @brief      Load a program, by its extension, and start it.
 *
 * @return     false if it can't be. The machine is reset, or partly loaded.
 */
bool NXLoadProgram(char *fileName) {
    if (buffer == NULL) buffer = malloc(PAGE_SIZE);
    int32_t handle = (buffer == NULL) ? -1 : FSOpenMode(fileName,FSMODE_READ);
    if (handle < 0) return false;
    bool ok = false,snx = _EndsWith(fileName,".snx");
    if (_EndsWith(fileName,".nex")) ok = _LoadNex(handle);
    if (_EndsWith(fileName,".sna") || snx) ok = _LoadSna(handle,FSSize(handle),snx);
    FSClose(handle);
    NXMapAll();
    NXRedrawAll();
    return ok;
}

/**
 * @brief      Load the ROMs, as the firmware does from the card.
 *
 * @param[in]  fileName  16K (a 48K's), 32K (a 128K's) or 64K (a +3's or the Next's)
 * @param[in]  machine   true to make the machine the one they are for, and start it
 *
 * @return     false if it can't be read.
 */
bool NXLoadROM(char *fileName,bool machine) {
    if (buffer == NULL) buffer = malloc(PAGE_SIZE);
    int32_t handle = (buffer == NULL) ? -1 : FSOpenMode(fileName,FSMODE_READ);
    if (handle < 0) return false;
    int size = FSSize(handle),done = 0;
    if (size > 4 * BANK_SIZE) size = 4 * BANK_SIZE;
    while (done < size && FSRead(handle,buffer,PAGE_SIZE) == PAGE_SIZE) {
        memcpy(nx.sram + SRAM_ROM + done,buffer,PAGE_SIZE);
        done += PAGE_SIZE;
    }
    FSClose(handle);
    if (done < BANK_SIZE) return false;
    if (machine) _Prepare(size <= BANK_SIZE ? MACHINE_48 : size <= 2 * BANK_SIZE ? MACHINE_128 : MACHINE_PLUS3);
    return true;
}
