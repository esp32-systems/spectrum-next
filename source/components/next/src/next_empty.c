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
