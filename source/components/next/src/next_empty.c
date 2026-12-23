// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      next_empty.c
//      Purpose :   A picture for the empty machine : the Spectrum's colours, in a border.
//      Date :      23rd December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      It shows where the picture goes on the display : 320 x 240 of the Next's 320 x 256, each
//      pixel 3 x 3, with the ULA's 256 x 192 in the middle. The video replaces it in phase 4.
//

#include "next_module_local.h"
#include "display_module.h"

#define SCALE       (3)
#define WIDTH       (320 * SCALE)
#define LEFT        ((DSP_WIDTH - WIDTH) / 2)
#define ULA_WIDTH   (256 * SCALE)
#define ULA_HEIGHT  (192 * SCALE)

static bool isDrawn = false;

/**
 * @brief      Draw it again at the next frame, as something else has been on the display.
 */
void NXRedrawAll(void) { isDrawn = false; }

/**
 * @brief      Draw the picture, if it isn't there already.
 */
void NXDrawEmpty(void) {
    if (isDrawn || DSPGetFrameBuffer() == NULL) return;
    isDrawn = true;
    const int left = (DSP_WIDTH - ULA_WIDTH) / 2,top = (DSP_HEIGHT - ULA_HEIGHT) / 2;
    DSPFillRect(0,0,DSP_WIDTH,DSP_HEIGHT,0x000000);
    DSPFillRect(LEFT,0,WIDTH,DSP_HEIGHT,0xB6B6B6);                                  // The border
    for (int i = 0;i < 16;i++) {                                                    // Dark colours over bright
        uint32_t level = (i < 8) ? 0xB6 : 0xFF;
        uint32_t rgb = ((i & 2) ? level << 16 : 0) | ((i & 4) ? level << 8 : 0) | ((i & 1) ? level : 0);
        DSPFillRect(left + (i & 7) * ULA_WIDTH / 8,top + (i / 8) * ULA_HEIGHT / 2,ULA_WIDTH / 8,ULA_HEIGHT / 2,rgb);
    }
    DSPFlush(0,DSP_HEIGHT);
}

// *******************************************************************************************
//
//      The parts there aren't yet : each goes when its phase of documents/plan.md is done.
//
// *******************************************************************************************

#include "next_devices.h"

void NXStartFrame(bool draw) { if (draw) NXDrawEmpty(); }
void NXEndLine(int row) { }
void NXEndFrame(void) { }
void NXVideoSync(void) { }
void NXVideoRegister(uint8_t reg) { }
void NXSetColour(int palette,int index,int value) { nx.palette[palette][index] = value; }
void NXSetBorder(uint8_t colour) { }
uint8_t NXFloatingBus(void) { return 0xFF; }
void NXContentionChanged(void) { }
void NXSpriteRegister(uint8_t reg,uint8_t data) { }
uint8_t NXSpriteSelected(void) { return 0; }
void NXSpriteSelect(uint8_t data) { }
uint8_t NXSpriteStatus(void) { return 0; }
void NXSpriteAttribute(uint8_t data) { }
void NXSpritePattern(uint8_t data) { }
void NXCopperRegister(uint8_t reg,uint8_t data) { }
int NXCopperAddress(void) { return 0; }
void NXDMAWrite(uint8_t data,bool zilog) { }
uint8_t NXDMARead(bool zilog) { return 0; }
void NXCTCWrite(int channel,uint8_t data) { }
uint8_t NXCTCRead(int channel) { return 0; }
void NXCTCEnable(uint8_t data) { }
uint8_t NXCTCInterrupts(void) { return 0; }
void NXBeeper(uint8_t data) { }
void NXSoundSelect(uint8_t data) { }
void NXSoundWrite(uint8_t data) { }
uint8_t NXSoundRead(bool which) { return 0; }
void NXSoundDAC(int dacs,uint8_t data) { }
void NXSoundChanged(void) { }
uint8_t NXKeyboardRead(uint8_t rows) { return 0xBF; }
uint8_t NXExtendedKeys(int n) { return 0; }
void NXKeymapWrite(uint8_t reg,uint8_t data) { }
uint8_t NXJoystickRead(int n) { return 0; }
bool NXJoystickThere(int n) { return false; }
uint8_t NXMouseRead(int n) { return 0; }
int NXButtons(void) { return 0; }
void NXSPISelect(uint8_t data) { }
void NXSPIWrite(uint8_t data) { }
uint8_t NXSPIRead(void) { return 0xFF; }
void NXI2CWrite(bool isData,uint8_t data) { }
uint8_t NXI2CRead(bool isData) { return 0xFF; }
void NXUARTWrite(int port,uint8_t data) { }
uint8_t NXUARTRead(int port) { return (port == 0) ? 0x10 : 0; }
void NXResetDevices(bool hard) { }
