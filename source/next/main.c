// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      main.c
//      Purpose :   The ZX Spectrum Next.
//      Date :      23rd December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      Runs the Next in real time. Print Screen or F12 opens its menu. Scroll Lock stops it, in the debugger (the runtime's -debug
//      starts it stopped).
//
//      In the runtime, these options can be given too (help.txt) :
//
//          -speed <n>          Run at n times the speed, 1-16 ; 0 is flat out
//          -frames <n>         Run for n frames, then close
//          -screenshot <file>  Save the display (a PPM file on the PC) when it closes
//          -test <file>        Run a test program (a file on the PC) instead of the ROMs, at $8000. It
//                              prints a character by port $D3, and ends with an exit code by $D7
//          -rom <file>         Load ROMs (a file in the storage), and be the machine they are for
//          -load <file>        Load a .nex, .sna or .snx (a file in the storage), and start it
//          -sd <file>          The SD card : an image file in the storage (else the menu's, or next.img)
//          -sd2 <file>         A second
//          -sound <file>       Save the sound (a WAV file on the PC)
//          -type <text>        Type this once NextZXOS has started. \n is ENTER
//          -dump <file>        Save memory from $C000 up, as the Z80 sees it, when it closes
//

#include "specnext.h"
#include "input.h"
#include "menu.h"
#include <string.h>
#include <stdlib.h>
#ifdef CPU_DEBUGGER
#include "z80_debugger.h"
#endif

static ROMFILE rom[] = { { "bootrom.bin",0x2000 },{ NULL } };                       // The rest are on the Next's card
static int speed = -1;                                                              // -speed
static uint32_t framesWanted = 0;                                                   // -frames, 0 for no limit
static const char *pictureFile = NULL;                                              // -screenshot
static const char *testFile = NULL;                                                 // -test
static char *romFile = NULL,*loadFile = NULL,*tapeFile = NULL;                        // -rom, -load, -tape
static char *cardFile[2] = { NULL,NULL };                                           // -sd, -sd2
static FILE *soundFile = NULL;                                                      // -sound
static const char *dumpFile = NULL,*typeText = NULL;                                // -dump, -type

#define READY_FRAMES    (600)                                                   // NextZXOS's menu is there by then

/**
 * @brief      Read the command line (the runtime's ; the board has none).
 */
static void _Options(void) {
    for (int i = 0;i < COMArgumentCount();i++) {
        char *option = COMArgument(i),*value = COMArgument(i + 1);
        if (value == NULL) continue;
        if (strcmp(option,"-speed") == 0) speed = atoi(value);
        if (strcmp(option,"-frames") == 0) framesWanted = atoi(value);
        if (strcmp(option,"-screenshot") == 0) pictureFile = value;
        if (strcmp(option,"-test") == 0) testFile = value;
        if (strcmp(option,"-rom") == 0) romFile = value;
        if (strcmp(option,"-load") == 0) loadFile = value;
        if (strcmp(option,"-tape") == 0) tapeFile = value;
        if (strcmp(option,"-dump") == 0) dumpFile = value;
        if (strcmp(option,"-type") == 0) typeText = value;
        if (strcmp(option,"-sound") == 0) soundFile = fopen(value,"wb");
        if (strcmp(option,"-sd") == 0) cardFile[0] = value;
        if (strcmp(option,"-sd2") == 0) cardFile[1] = value;
    }
}

/**
 * @brief      Save the display, for -screenshot : a PPM file, red, green and blue bytes (the
 *             frame buffer is blue, green, red).
 *
 * @return     false if it can't be.
 */
static bool _SavePicture(void) {
    FILE *f = fopen(pictureFile,"wb");
    if (f == NULL) { LOG("Can't write %s",pictureFile);return false; }
    NXDrawNextFrame();                                                              // (It may not have been drawn.)
    NXRunFrame(true);
    fprintf(f,"P6\n%d %d\n255\n",DSP_WIDTH,DSP_HEIGHT);
    const uint8_t *p = DSPGetFrameBuffer();
    for (int i = 0;i < DSP_WIDTH * DSP_HEIGHT;i++,p += 3) { fputc(p[2],f);fputc(p[1],f);fputc(p[0],f); }
    return fclose(f) == 0;
}

/**
 * @brief      Save the sound, for -sound : a sample, and what goes before them all, which has their size.
 */
static void _SaveSample(int16_t left,int16_t right) {
    const uint8_t b[4] = { left,left >> 8,right,right >> 8 };
    fwrite(b,1,4,soundFile);
}

static void _SoundHeader(int rate) {
    const uint32_t size = ftell(soundFile);
    const uint32_t data = (size > 44) ? size - 44 : 0,h[11] = {
        0x46464952,data + 36,0x45564157,0x20746D66,16,0x00020001,rate,rate * 4,0x00100004,0x61746164,data
    };
    rewind(soundFile);
    for (int i = 0;i < 44;i++) fputc(h[i / 4] >> (i % 4 * 8),soundFile);
}

/**
 * @brief      Run -test's program.
 *
 * @return     false if it can't be read.
 */
static bool _StartTest(void) {
    FILE *f = fopen(testFile,"rb");
    if (f == NULL) return false;
    uint8_t *program = malloc(NX_TEST_SIZE);
    int size = (program == NULL) ? 0 : fread(program,1,NX_TEST_SIZE,f);
    fclose(f);
    if (size > 0) NXStartTest(program,size);
    free(program);
    return size > 0;
}

/**
 * @brief      Save memory, for -dump.
 *
 * @return     false if it can't be.
 */
static bool _SaveMemory(void) {
    FILE *f = fopen(dumpFile,"wb");
    if (f == NULL) { LOG("Can't write %s",dumpFile);return false; }
    for (int a = 0xC000;a < 0x10000;a++) fputc(NXReadMemory(a),f);
    return fclose(f) == 0;
}

/**
 * @brief      Type -type's text, in which \\n is ENTER.
 */
static void _Type(void) {
    char *text = strdup(typeText),*to = text;
    for (const char *p = typeText;*p != '\0';p++) if (p[0] == '\\' && p[1] == 'n') { *to++ = '\n';p++; } else *to++ = *p;
    *to = '\0';
    NXType(text);
    free(text);typeText = NULL;
}

/**
 * @brief      Run the Next.
 *
 * @return     Never returns on the board.
 */
int MAINPROGRAM(void) {
    DSPInitialise();
    HIDInitialise();
    SNDInitialise();
    STGInitialise();
    NETInitialise();
    if (!NXInitialise()) return 1;                                                  // (Before the ROM, while there is room.)
    CTLSetWaiting(true);
    if (!ROMLoad("spectrum-next",rom,CTLUpdate)) return 1;
    CTLSetWaiting(false);
    NXSetBootROM(rom[0].data);NXReset(true);
    _Options();
    #ifdef CPU_DEBUGGER
    DBGSetIdle(CTLUpdate);                                                          // Commands work in the debugger too.
    #endif
    static const CTLMENU menu = { MEN_ROWS,MEN_COLUMNS,MENIsOpen,MENGetSelected,MENGetText };
    CTLSetMenu(&menu);INPInitialise();
    SETLoad(cardFile);
    if (speed >= 0) NXSetSpeed(speed);
    if (romFile != NULL && !NXLoadROM(romFile,true)) { LOG("Can't load %s",romFile);return 1; }
    if (loadFile != NULL && !NXLoadProgram(loadFile)) { LOG("Can't load %s",loadFile);return 1; }
    if (testFile != NULL && !_StartTest()) { LOG("Can't run %s",testFile);return 1; }
    if (tapeFile != NULL && !NXInsertTape(tapeFile)) LOG("%s isn't a tape",tapeFile);
    int rate = 0;
    if (soundFile != NULL) { rate = NXSoundCapture(_SaveSample);_SoundHeader(rate); }
    LOG("Spectrum Next started");
    while (COMAppRunning()) {
        CTLUpdate();                                                                // Commands from the PC
        if (MENUpdate()) { COMUpdate();continue; }                                  // It is open : the Next is stopped
        INPUpdate();
        bool frame = NXUpdate();
        if (typeText != NULL && NXGetFrameCount() >= READY_FRAMES) _Type();
        if (frame && framesWanted != 0 && NXGetFrameCount() >= framesWanted) break;
        COMUpdate();
    }
    if (soundFile != NULL) { NXSoundCapture(NULL);_SoundHeader(rate);fclose(soundFile); }
    if (pictureFile != NULL && !_SavePicture()) return 1;
    if (dumpFile != NULL && !_SaveMemory()) return 1;
    return 0;
}
