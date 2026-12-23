// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      next_video.c
//      Purpose :   The picture : the ULA's screens and border, and the palettes.
//      Date :      23rd December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      The picture is 320 x 256, the ULA's 256 x 192 in the middle. 240 lines of it fill the display,
//      each pixel 3 x 3. A line is made as 640 half pixels, as some modes have those.
//
//      It is drawn as the beam gets there : anything about to change what is seen calls NXVideoSync()
//      first, which draws up to now. The rules are zxula.vhd's.
//

#include <string.h>
#include "next_module_local.h"
#include "next_devices.h"
#include "display_module.h"

#define WIDTH           (320)
#define LINES           (256)
#define BORDER          (32)                                                        // On each side of the ULA's screen
#define FIRST_SHOWN     (8)                                                         // The display has 240 of the 256
#define SHOWN           (240)
#define LEAD            (20)                                                        // The left of the picture is this many
                                                                                    // pixels before a line's time starts.
static uint16_t half[WIDTH * 2];                                                    // The line : 9 bit colours
static uint32_t rgb[512];                                                           // As the display has them, $RRGGBB
static int row = 0,done = 0;                                                        // Drawn up to here
static bool drawing = false;                                                        // This frame is being drawn
static bool redraw = true;

void NXRedrawAll(void) { redraw = true; }

/**
 * @brief      The rest of an 8 bit colour is the OR of its blue bits.
 */
static inline int _Nine(int v) { return (v << 1) | ((v & 3) ? 1 : 0); }

void NXSetColour(int palette,int index,int value) {
    NXVideoSync();
    nx.palette[palette][index] = value;
}

void NXSetBorder(uint8_t colour) { }                                                // (nx.portFE has it.)
void NXVideoRegister(uint8_t reg) { }                                               // (All are looked at as it draws.)

// *******************************************************************************************
//
//                                          The ULA
//
// *******************************************************************************************

/**
 * @brief      Which of the palette's entries a pixel is.
 *
 * @param[in]  attribute  Its attribute
 * @param[in]  ink        It is set
 * @param[in]  border     It is in the border
 * @param[in]  hires      In the 512 mode
 *
 * @return     0-255, or -1 for the fallback colour (ULANext, in some formats)
 */
static inline int _Entry(int attribute,bool ink,bool border,bool hires) {
    if (nx.nr[0x43] & 1) {                                                          // ULANext
        int format = nx.nr[0x42];
        if (border) return (format == 0xFF) ? -1 : 0x80 | ((attribute >> 3) & 7);
        if (ink) return attribute & format;
        if (format == 0xFF || (format & (format + 1)) != 0 || format == 0) return -1;
        return 0x80 | (attribute >> __builtin_popcount(format));
    }
    int colour = ink ? attribute & 7 : (attribute >> 3) & 7;
    if (nx.nr[0x68] & 8) return 0xC0 | ((attribute & 0xC0) >> 2) | ((hires || !ink) ? 8 : 0) | colour;
    return (ink ? 0 : 16) | ((attribute & 0x40) >> 3) | colour;
}

/**
 * @brief      Draw some of a line of the ULA.
 *
 * @param[in]  y     The line, 0-255
 * @param[in]  from  The first pixel, 0-319
 * @param[in]  to    and the one after the last
 */
static void KEEPINRAM(_DrawULA)(int y,int from,int to) {
    const uint16_t *palette = nx.palette[(nx.nr[0x43] & 2) ? 4 : 0];
    const uint16_t fallback = _Nine(nx.nr[0x4A]);
    const bool shadow = (nx.port7FFD & 8) != 0;
    const int mode = shadow ? 0 : nx.portFF & 7;                                    // The Timex modes
    const bool hires = (mode & 4) != 0,flash = (nx.frameCount & 16) != 0;
    const bool noFlash = (nx.nr[0x43] & 1) || (nx.nr[0x68] & 8);
    const uint8_t *memory = shadow ? nx.bank7 : nx.bank5;
    const int screenY = y - BORDER;
    const bool isBorder = screenY < 0 || screenY >= 192;
    const int borderAttribute = hires ? 0x40 | ((~nx.portFF & 0x38)) | ((nx.portFF >> 3) & 7) : (nx.portFE & 7) * 9;

    int line = (screenY & 0xFF) + nx.nr[0x27];                                      // Scrolled, in 192 lines
    if (line >= 384) line -= 384; else if (line >= 192) line -= 192;
    const int rowAddress = ((line & 0xC0) << 5) | ((line & 7) << 8) | ((line & 0x38) << 2);
    const int pixels = rowAddress + ((mode & 1) ? 0x2000 : 0);
    const int attributes = (mode & 2) ? 0x2000 + rowAddress : ((mode & 1) ? 0x2000 : 0) + 0x1800 + ((line >> 3) << 5);
    const int scroll = nx.nr[0x26] * 2 + ((nx.nr[0x68] & 4) ? 1 : 0);               // In half pixels
    const uint8_t *clip = nx.clip[2];
    const bool off = (nx.nr[0x68] & 0x80) != 0;

    for (int x = from * 2;x < to * 2;x++) {
        const int sx = x - BORDER * 2;
        int entry;
        if (isBorder || sx < 0 || sx >= 512) entry = _Entry(borderAttribute,false,true,hires);
        else {
            const int pixel = sx >> 1;
            if (pixel < clip[0] || pixel > clip[1] || screenY < clip[2] || screenY > clip[3]) { half[x] = fallback;continue; }
            const int at = (sx + scroll) & 511,column = at >> 4;
            int attribute = borderAttribute;
            bool ink;
            if (hires) {                                                            // Bytes from each half in turn
                int bits = memory[((at & 8) ? attributes : pixels) + column];
                ink = (bits >> (7 - (at & 7))) & 1;
            } else {
                attribute = memory[attributes + column];
                ink = (memory[pixels + column] >> (7 - ((at >> 1) & 7))) & 1;
                if (flash && !noFlash && (attribute & 0x80)) ink = !ink;
            }
            entry = _Entry(attribute,ink,false,hires);
        }
        const int colour = (entry < 0) ? -1 : palette[entry] & 0x1FF;
        half[x] = (off || colour < 0 || (colour >> 1) == nx.nr[0x14]) ? fallback : colour;
    }
}

// *******************************************************************************************
//
//                                          The display
//
// *******************************************************************************************

/**
 * @brief      Put the line on the display, if it has changed.
 */
static void KEEPINRAM(_ShowLine)(int line) {
    static uint32_t shown[SHOWN];                                                   // A hash of each
    if (line < 0 || line >= SHOWN || DSPGetFrameBuffer() == NULL) return;
    uint32_t hash = 2166136261u;
    for (int i = 0;i < WIDTH * 2;i++) hash = (hash ^ half[i]) * 16777619u;
    hash |= 1;
    if (!redraw && shown[line] == hash) return;
    shown[line] = hash;
    uint8_t *buffer = DSPRowBuffer(),*p = buffer + (DSP_WIDTH - WIDTH * 3) / 2 * DSP_BYTES_PER_PIXEL;
    memset(buffer,0,DSP_STRIDE);
    for (int i = 0;i < WIDTH * 2;i += 2) {                                          // Two halves are three : the middle is both
        const uint32_t a = rgb[half[i]],b = rgb[half[i + 1]];
        const uint32_t middle = (a == b) ? a : ((a & 0xFEFEFE) >> 1) + ((b & 0xFEFEFE) >> 1);
        p[0] = a;p[1] = a >> 8;p[2] = a >> 16;
        p[3] = middle;p[4] = middle >> 8;p[5] = middle >> 16;
        p[6] = b;p[7] = b >> 8;p[8] = b >> 16;
        p += 9;
    }
    DSPRowOutput(buffer,0,DSP_STRIDE,line * 3,3);
}

/**
 * @brief      Draw up to where the beam is, as something is about to change.
 */
void KEEPINRAM(NXVideoSync)(void) {
    if (!drawing) return;
    const int width = nx.frame->lineTicks / NX_TICKS_PER_PIXEL;
    const int now = NXTime() / NX_TICKS_PER_PIXEL + LEAD;
    const int nowRow = now / width,nowX = now % width;
    while (row < LINES && (row < nowRow || (row == nowRow && done < nowX))) {
        const int to = (row < nowRow || nowX > WIDTH) ? WIDTH : nowX;
        if (done < to) _DrawULA(row,done,to);
        done = to;
        if (row == nowRow) break;
        _ShowLine(row - FIRST_SHOWN);
        row++;done = 0;
    }
}

void NXStartFrame(bool draw) {
    if (rgb[511] == 0) {
        for (int i = 0;i < 512;i++) rgb[i] = ((i >> 6) * 255 / 7) << 16 | (((i >> 3) & 7) * 255 / 7) << 8 | ((i & 7) * 255 / 7);
    }
    drawing = draw;row = done = 0;
}

void KEEPINRAM(NXEndLine)(int line) { NXVideoSync(); }

void NXEndFrame(void) {
    if (drawing) redraw = false;
    drawing = false;
}

/**
 * @brief      What a port that isn't there reads on a 48K or 128K : what the ULA is fetching.
 */
uint8_t KEEPINRAM(NXFloatingBus)(void) {
    int line,pixel,row;
    const int time = NXTime() / NX_TICKS_PER_PIXEL,width = nx.frame->lineTicks / NX_TICKS_PER_PIXEL;
    line = time / width - BORDER;pixel = time % width;
    if (line < 0 || line >= 192 || pixel >= 256 || (pixel & 15) < 9) return 0xFF;
    row = ((line & 0xC0) << 5) | ((line & 7) << 8) | ((line & 0x38) << 2);
    const int column = ((pixel >> 3) & 30) + ((pixel & 15) >= 13 ? 1 : 0);
    const int offset = (((pixel & 15) - 9) >> 1) & 1;                               // Pixels, then their attribute
    const uint8_t *memory = (nx.port7FFD & 8) ? nx.bank7 : nx.bank5;
    return memory[(offset ? 0x1800 + ((line >> 3) << 5) : row) + column];
}
