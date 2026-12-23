// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      next_layers.c
//      Purpose :   Drawing a line : the ULA, LoRes, Layer 2, the tilemap, and mixing them.
//      Date :      23rd December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      Each layer that is on makes a line of colours, then they are mixed. That is done in pixels if it
//      can be, or half pixels if any layer has them. The rules are the FPGA's (layer2.vhd, tilemap.vhd,
//      lores.vhd, zxula.vhd, and the end of zxnext.vhd).
//
//      Layer 2 and the tilemap are read from memory as they are drawn, which on the board can be a few
//      lines later than a Next would.
//

#include <string.h>
#include <stdlib.h>
#include "next_video.h"
#ifndef RUNTIME
#include "esp_heap_caps.h"
#endif

//
//      What the layers have for each pixel : 9 bits of colour, and these.
//
#define CLEAR           (0x8000)                                                    // Nothing here
#define ON_TOP          (0x0400)                                                    // Layer 2's priority (the palette has it)
#define IN_BORDER       (0x2000)                                                    // The ULA's
#define BELOW           (0x4000)                                                    // The tilemap, under the ULA
#define COLOUR          (0x01FF)

#define WIDEST          (PICTURE_WIDTH * 2)

static uint16_t *colours = NULL;                                                    // 8 palettes, as NextREG $43 numbers them
static uint16_t *ulaLine,*tileLine,*layer2Line,*spriteLine;                         // Being drawn
static uint16_t spriteFor = 0xFFFF;                                                 // Which line's sprites are in the last
static bool spritesThere = false;

static inline int _Nine(int v) { return (v << 1) | ((v & 3) ? 1 : 0); }             // The rest is the OR of the blue bits

/**
 * @brief      Get the memory it needs : on the chip, on the board.
 */
bool NXLayersInitialise(void) {
    const int size = 8 * 256 * 2 + 4 * WIDEST * 2;
    #ifdef RUNTIME
    uint8_t *memory = calloc(1,size);
    nxPatterns = calloc(1,0x4000);
    #else
    uint8_t *memory = heap_caps_calloc(1,size,MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
    nxPatterns = heap_caps_calloc(1,0x4000,MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
    #endif
    if (memory == NULL || nxPatterns == NULL) return false;
    colours = (uint16_t *)memory;
    ulaLine = colours + 8 * 256;tileLine = ulaLine + WIDEST;layer2Line = tileLine + WIDEST;spriteLine = layer2Line + WIDEST;
    return true;
}

/**
 * @brief      Change a colour, or part of a sprite.
 */
void KEEPINRAM(NXDrawWrite)(uint32_t write) {
    const int where = (write >> 16) & 0x3FFF;
    switch (write >> 30) {
        case WRITE_COLOUR: colours[where & 0x7FF] = write;break;
        case WRITE_SPRITE: nxSprites[where >> 3][where & 7] = write;break;
        case WRITE_PATTERN: nxPatterns[where] = write;break;
    }
}

// *******************************************************************************************
//
//                                          The ULA
//
// *******************************************************************************************

/**
 * @brief      The colour of a pixel of the ULA's.
 *
 * @param[in]  j          The registers
 * @param[in]  attribute  Its attribute
 * @param[in]  ink        It is set
 * @param[in]  border     It is in the border
 */
static uint16_t KEEPINRAM(_ULAColour)(const VIDEOJOB *j,int attribute,bool ink,bool border) {
    int entry;
    if (REG(0x43) & 1) {                                                            // ULANext
        const int format = REG(0x42);
        if (border) entry = (format == 0xFF) ? -1 : 0x80 | ((attribute >> 3) & 7);
        else if (ink) entry = attribute & format;
        else if (format == 0xFF || (format & (format + 1)) != 0 || format == 0) entry = -1;
        else entry = 0x80 | (attribute >> __builtin_popcount(format));
    } else {
        const int colour = ink ? attribute & 7 : (attribute >> 3) & 7;
        if (REG(0x68) & 8) entry = 0xC0 | ((attribute & 0xC0) >> 2) | (((j->mode & 4) || !ink) ? 8 : 0) | colour;
        else entry = (ink ? 0 : 16) | ((attribute & 0x40) >> 3) | colour;
    }
    const int colour = (entry < 0) ? _Nine(REG(0x4A)) : colours[((REG(0x43) & 2) ? 0x400 : 0) + entry] & COLOUR;
    return colour | (((colour >> 1) == REG(0x14)) ? CLEAR : 0) | (border ? IN_BORDER : 0);
}

/**
 * @brief      Draw some of a line of the ULA.
 *
 * @param[in]  j      The registers, and the bytes
 * @param[in]  shift  1 for half pixels, 0 for whole
 */
static void KEEPINRAM(_DrawULA)(const VIDEOJOB *j,int shift) {
    const int from = j->from << shift,to = j->to << shift,screenY = j->line - PICTURE_BORDER;
    const uint16_t border = _ULAColour(j,j->border,false,true);
    if (screenY < 0 || screenY >= 192) {
        for (int x = from;x < to;x++) ulaLine[x] = border;
        return;
    }
    const int left = PICTURE_BORDER << shift,right = left + (256 << shift);
    for (int x = from;x < to && x < left;x++) ulaLine[x] = border;
    for (int x = (from > right) ? from : right;x < to;x++) ulaLine[x] = border;

    const bool hires = (j->mode & 4) != 0;
    const bool flash = j->flash && !(REG(0x43) & 1) && !(REG(0x68) & 8);
    const int scroll = (REG(0x26) << shift) + ((shift && (REG(0x68) & 4)) ? 1 : 0);
    const int cell = 8 << shift,mask = (256 << shift) - 1;
    int x = (from > left) ? from : left;
    const int end = (to < right) ? to : right,first = x;
    while (x < end) {                                                               // A byte at a time, or what is wanted of it
        const int at = (x - left + scroll) & mask,column = at >> (3 + shift);
        int bits,attribute,n;
        if (hires) {                                                                // Bytes from each half in turn
            bits = ((at & 8) ? j->attributes : j->pixels)[column] << (at & 7);
            attribute = j->border;n = 8 - (at & 7);
        } else {
            bits = j->pixels[column];attribute = j->attributes[column];n = cell - (at & (cell - 1));
            if (flash && (attribute & 0x80)) bits ^= 0xFF;
        }
        static int cached = -1;                                                     // Most are the same as the last
        static uint16_t ink,paper;
        if (x == first) cached = -1;
        if (attribute != cached) {
            cached = attribute;
            ink = _ULAColour(j,attribute,true,false);paper = _ULAColour(j,attribute,false,false);
        }
        if (n > end - x) n = end - x;
        uint16_t *p = ulaLine + x;
        x += n;
        if (hires) { for (;n > 0;n--,bits <<= 1) *p++ = (bits & 0x80) ? ink : paper;continue; }
        for (int i = at & (cell - 1);n > 0;n--,i++) *p++ = (bits & (0x80 >> (i >> shift))) ? ink : paper;
    }
    const uint8_t *clip = j->clip[2];
    if (clip[0] == 0 && clip[1] == 255 && screenY >= clip[2] && screenY <= clip[3]) return;
    const bool all = screenY < clip[2] || screenY > clip[3];
    for (int x = first;x < end;x++) {
        const int pixel = (x - left) >> shift;
        if (all || pixel < clip[0] || pixel > clip[1]) ulaLine[x] |= CLEAR;
    }
}

/**
 * @brief      Draw LoRes over the ULA, where its clip window lets it : 128 x 96 in 256 colours, or 16
 *             (Radastan).
 */
static void KEEPINRAM(_DrawLoRes)(const VIDEOJOB *j,int shift) {
    const uint8_t *clip = j->clip[2];
    const int screenY = j->line - PICTURE_BORDER,control = REG(0x6A);
    if (screenY < clip[2] || screenY > clip[3] || screenY < 0) return;
    int from = j->from,to = j->to;
    if (from < PICTURE_BORDER + clip[0]) from = PICTURE_BORDER + clip[0];
    if (to > PICTURE_BORDER + clip[1] + 1) to = PICTURE_BORDER + clip[1] + 1;
    int y = screenY + REG(0x33);
    if (y >= 192) y = (y + 64) & 255;
    const uint16_t *palette = colours + ((REG(0x43) & 2) ? 0x400 : 0);
    const bool radastan = (control & 0x20) != 0,ulaPlus = (REG(0x68) & 8) && !(REG(0x43) & 1);
    const int offset = control & 15;
    int row = radastan ? ((((j->mode & 1) ^ ((control >> 4) & 1)) << 13) | ((y >> 1) << 6)) : (y >> 1) << 7;
    if (!radastan && y >= 96) row += 0x800;                                         // The second half is at $2000.
    for (int x = from;x < to;x++) {
        const int at = (x - PICTURE_BORDER + REG(0x32)) & 255;
        int entry;
        if (radastan) {
            const int two = nx.bank5[(row + (at >> 2)) & 0x3FFF];
            entry = ((at & 2) ? two & 15 : two >> 4) | ((ulaPlus ? 0xC0 | ((offset & 3) << 4) : offset << 4));
        } else entry = (nx.bank5[(row + (at >> 1)) & 0x3FFF] + (offset << 4)) & 0xFF;
        const int colour = palette[entry] & COLOUR;
        const uint16_t c = colour | (((colour >> 1) == REG(0x14)) ? CLEAR : 0);
        if (shift) ulaLine[x * 2] = ulaLine[x * 2 + 1] = c; else ulaLine[x] = c;
    }
}

// *******************************************************************************************
//
//                                          Layer 2
//
// *******************************************************************************************

static void KEEPINRAM(_DrawLayer2)(const VIDEOJOB *j,int shift) {
    const int from = j->from,to = j->to,resolution = (REG(0x70) >> 4) & 3;
    for (int x = from << shift;x < to << shift;x++) layer2Line[x] = CLEAR;
    const uint8_t *clip = j->clip[0];
    const uint16_t *palette = colours + ((REG(0x43) & 4) ? 0x500 : 0x100);
    const int transparent = REG(0x14),offset = (REG(0x70) & 15) << 4;
    const int scrollX = REG(0x16) | ((REG(0x71) & 1) << 8),base = SRAM_PAGES + REG(0x12) * 0x4000;
    #define FETCH(a)    ({ int _a = base + (a);(_a < SRAM_SIZE) ? nx.sram[_a] : -1; })
    #define COLOURED(e) ({ int _c = palette[(e) & 0xFF];((_c & COLOUR) >> 1) == transparent ? CLEAR : _c & (COLOUR | ON_TOP); })
    if (resolution == 0) {                                                          // 256 x 192, in rows
        const int y = j->line - PICTURE_BORDER;
        if (y < 0 || y >= 192 || y < clip[2] || y > clip[3]) return;
        int row = y + REG(0x17);
        if (row >= 256 || (row & 0xC0) == 0xC0) row = (row + 64) & 255;
        int first = PICTURE_BORDER + clip[0],last = PICTURE_BORDER + clip[1];
        if (first < from) first = from;
        if (last >= to) last = to - 1;
        for (int x = first;x <= last;x++) {
            const int v = FETCH(row * 256 + ((x - PICTURE_BORDER + scrollX) & 255));
            if (v < 0) continue;
            const uint16_t c = COLOURED(v + offset);
            if (shift) layer2Line[x * 2] = layer2Line[x * 2 + 1] = c; else layer2Line[x] = c;
        }
        return;
    }
    if (j->line < clip[2] || j->line > clip[3]) return;                             // 320 or 640 x 256, in columns
    const int y = (j->line + REG(0x17)) & 255;
    int first = clip[0] * 2,last = clip[1] * 2 + 1;
    if (first < from) first = from;
    if (last >= to) last = to - 1;
    for (int x = first;x <= last;x++) {
        int column = x + scrollX;
        if (column >= 320) column = (column + 192) & 511;
        const int v = FETCH(column * 256 + y);
        if (v < 0) continue;
        if (resolution == 1) {
            const uint16_t c = COLOURED(v + offset);
            if (shift) layer2Line[x * 2] = layer2Line[x * 2 + 1] = c; else layer2Line[x] = c;
        } else {
            layer2Line[x * 2] = COLOURED((v >> 4) + offset);
            layer2Line[x * 2 + 1] = COLOURED((v & 15) + offset);
        }
    }
}

// *******************************************************************************************
//
//                                          The tilemap
//
// *******************************************************************************************

/**
 * @brief      Where in the ULA's memory a base register and an offset are.
 */
static inline int _TileByte(int base,int offset) {
    const int address = (((base & 0x3F) << 8) + offset) & 0x3FFF;
    if (base & 0x80) return (address < PAGE_SIZE) ? nx.bank7[address] : 0;          // (Only half of bank 7 is there.)
    return nx.bank5[address];
}

static void KEEPINRAM(_DrawTilemap)(const VIDEOJOB *j,int shift) {
    const int control = REG(0x6B),mapBase = REG(0x6E),tileBase = REG(0x6F),from = j->from << shift,to = j->to << shift;
    for (int x = from;x < to;x++) tileLine[x] = CLEAR;
    const uint8_t *clip = j->clip[3];
    int first = (clip[0] * 2) << shift,last = ((clip[1] * 2 + 2) << shift) - 1;
    const int clipFirst = first,clipLast = (j->line < clip[2] || j->line > clip[3]) ? -1 : last;
    const bool all = ((REG(0x15) >> 2) & 7) >= 6;                                   // When blending, a tile that is clipped still
    if (all) { first = from;last = to - 1; }                                        // says if the ULA is in front.
    else if (clipLast < 0) return;
    if (first < from) first = from;
    if (last >= to) last = to - 1;
    const bool wide = (control & 0x40) != 0,noFlags = (control & 0x20) != 0,text = (control & 8) != 0,many = (control & 2) != 0;
    const int width = wide ? 640 : 320,scale = wide ? 0 : shift;                    // (80 columns are only drawn in halves)
    const int y = (j->line + REG(0x31)) & 255,scroll = ((REG(0x2F) & 3) << 8) | REG(0x30);
    const int row = (y >> 3) * (wide ? 80 : 40),transparent = REG(0x4C) & 15;
    const uint16_t *palette = colours + ((control & 0x10) ? 0x700 : 0x300);
    for (int x = first;x <= last;) {
        const int at = ((x >> scale) + scroll) % width,entry = row + (at >> 3);
        int tile,flags;
        if (noFlags) { tile = _TileByte(mapBase,entry);flags = REG(0x6C); }
        else { tile = _TileByte(mapBase,entry * 2);flags = _TileByte(mapBase,entry * 2 + 1); }
        if (many) tile |= (flags & 1) << 8;
        const uint16_t below = ((flags & 1) || many) && !(control & 1) ? BELOW : 0;
        int pixel = at & 7;
        uint8_t eight[8];                                                           // The palette entries, 0-15 if not text
        if (text) {
            const int bits = _TileByte(tileBase,tile * 8 + (y & 7));
            for (int i = pixel;i < 8;i++) eight[i] = (flags & 0xFE) | ((bits >> (7 - i)) & 1);
        } else {
            const bool rotate = (flags & 2) != 0,xMirror = ((flags >> 3) & 1) != rotate;
            const int down = (flags & 4) ? 7 - (y & 7) : y & 7;
            for (int i = pixel;i < 8;i++) {
                const int across = xMirror ? 7 - i : i,tx = rotate ? down : across,ty = rotate ? across : down;
                const int two = _TileByte(tileBase,tile * 32 + ty * 4 + (tx >> 1));
                eight[i] = (tx & 1) ? two & 15 : two >> 4;
            }
        }
        for (;pixel < 8 && x <= last;pixel++) {
            uint16_t c;
            if (text) {
                c = palette[eight[pixel]] & COLOUR;
                if ((c >> 1) == REG(0x14)) c = CLEAR;
            } else c = (eight[pixel] == transparent) ? CLEAR : palette[(flags & 0xF0) | eight[pixel]] & COLOUR;
            if (all && (x < clipFirst || x > clipLast)) c = CLEAR;
            do { tileLine[x++] = c | below; } while (scale && (x & 1) && x <= last);
        }
    }
}

// *******************************************************************************************
//
//                                          Mixing them
//
// *******************************************************************************************

//
//      Layer 2 added to another, limited to 7 for each of red, green and blue ; or 5 less than that.
//
static uint16_t _Blend(int a,int b,bool less) {
    int out = 0;
    for (int s = 6;s >= 0;s -= 3) {
        int v = ((a >> s) & 7) + ((b >> s) & 7);
        if (less) v = (v <= 4) ? 0 : (v >= 12) ? 7 : v - 5;
        out |= ((v > 7) ? 7 : v) << s;
    }
    return out;
}

/**
 * @brief      The two orders that blend : 6 adds Layer 2 and the ULA or tilemap, 7 is 5 less.
 */
static uint16_t KEEPINRAM(_MixBlend)(const VIDEOJOB *j,int ula,int tile,int joined,int layer2,int sprite) {
    const int how = (REG(0x68) >> 5) & 3;
    const int seenULA = (REG(0x68) & 0x80) ? CLEAR : ula;
    const bool below = (tile & BELOW) != 0;
    int with,top = CLEAR,bottom = CLEAR;
    switch (how) {
        case 0: with = ula;if (below) bottom = tile; else top = tile;break;
        case 2: with = joined;break;
        case 3: with = tile;if (below) top = seenULA; else bottom = seenULA;break;
        default:
            with = CLEAR;
            top = below ? seenULA : tile;bottom = below ? tile : seenULA;
            break;
    }
    const int l = (layer2 & CLEAR) ? 0 : layer2 & COLOUR,w = (with & CLEAR) ? 0 : with & COLOUR;
    const bool less = (REG(0x15) & 4) != 0;
    #define BLENDED ((less && (with & CLEAR)) ? l : _Blend(l,w,less))
    if (!(layer2 & CLEAR) && (layer2 & ON_TOP)) return BLENDED;
    if (!(top & CLEAR)) return top & COLOUR;
    if (!(sprite & CLEAR)) return sprite;
    if (!(bottom & CLEAR)) return bottom & COLOUR;
    if (!(layer2 & CLEAR)) return BLENDED;
    return _Nine(REG(0x4A));
}

/**
 * @brief      Draw part of a line.
 *
 * @param[in]  j     What
 * @param      line  640 half pixels, of 9 bit colours
 */
void KEEPINRAM(NXDrawPart)(const VIDEOJOB *j,uint16_t *line) {
    const int order = (REG(0x15) >> 2) & 7;
    const bool blends = order >= 6;
    const bool ulaOn = !(REG(0x68) & 0x80),tilesOn = (REG(0x6B) & 0x80) != 0,layer2On = j->layer2;
    const bool spritesOn = (REG(0x15) & 1) != 0,loRes = (REG(0x15) & 0x80) != 0;
    const bool halves = (tilesOn && (REG(0x6B) & 0x40)) || (layer2On && (REG(0x70) & 0x20)) ||
                        (j->mode & 4) || (REG(0x68) & 4);
    const int shift = halves ? 1 : 0,from = j->from << shift,to = j->to << shift;
    const uint16_t fallback = _Nine(REG(0x4A));

    if (ulaOn || blends) { _DrawULA(j,shift);if (loRes) _DrawLoRes(j,shift); }
    if (tilesOn) _DrawTilemap(j,shift);
    if (layer2On) _DrawLayer2(j,shift);
    if (j->from == 0) spriteFor = 0xFFFF;                                           // A new line : its sprites aren't drawn yet
    if (spritesOn && spriteFor != j->line) { spriteFor = j->line;spritesThere = NXDrawSprites(j,spriteLine); }

    int left = 0,right = -1;                                                        // Where sprites are seen
    if (spritesOn && spritesThere) {
        const uint8_t *c = j->clip[1];
        const bool over = (REG(0x15) & 2) != 0;
        int top = 0,bottom = 255;
        left = 0;right = 319;
        if (!over) { left = c[0] + 32;right = c[1] + 32;top = c[2] + 32;bottom = c[3] + 32;if (bottom > 223) bottom = 223; }
        else if (REG(0x15) & 0x20) { left = c[0] * 2;right = c[1] * 2 + 1;top = c[2];bottom = c[3]; }
        if (j->line < top || j->line > bottom) right = -1;
        if (right > 319) right = 319;
    }
    const uint16_t *spritePalette = colours + ((REG(0x43) & 8) ? 0x600 : 0x200);
    const bool stencil = (REG(0x68) & 1) && ulaOn && tilesOn,sprites = right >= left;

    if (!tilesOn && !layer2On && !sprites && !blends) {                             // Just the ULA
        for (int x = from;x < to;x++) {
            const uint16_t c = (!ulaOn || (ulaLine[x] & CLEAR)) ? fallback : ulaLine[x] & COLOUR;
            if (shift) line[x] = c; else line[x * 2] = line[x * 2 + 1] = c;
        }
        return;
    }
    const int noTile = CLEAR | ((REG(0x6B) & 1) ? 0 : BELOW);
    for (int x = from;x < to;x++) {
        const int pixel = x >> shift;
        const int rawULA = (ulaOn || blends) ? ulaLine[x] : CLEAR,ula = ulaOn ? rawULA : CLEAR;
        const int tile = tilesOn ? tileLine[x] : noTile,layer2 = layer2On ? layer2Line[x] : CLEAR;
        int sprite = CLEAR,joined;
        if (sprites && pixel >= left && pixel <= right && spriteLine[pixel] != 0)
            sprite = spritePalette[spriteLine[pixel] & 0xFF] & COLOUR;
        if (stencil) joined = ((ula | tile) & CLEAR) ? CLEAR : (ula & tile & COLOUR);
        else if (!(tile & CLEAR) && (!(tile & BELOW) || (ula & CLEAR))) joined = tile & COLOUR;
        else joined = ula;
        uint16_t c = fallback;
        #define SEEN(v) (!((v) & CLEAR))
        if (blends) c = _MixBlend(j,rawULA,tile,joined,layer2,sprite);
        else {
            //
            //      The three layers, first in front. The ULA's border lets sprites through when they are
            //      behind it.
            //
            const bool u = SEEN(joined) && !(order >= 3 && (rawULA & IN_BORDER) && !SEEN(tile) && SEEN(sprite));
            if (SEEN(layer2) && (layer2 & ON_TOP)) c = layer2 & COLOUR;
            else switch (order) {
                case 0: c = SEEN(sprite) ? sprite : SEEN(layer2) ? layer2 : u ? joined : fallback;break;
                case 1: c = SEEN(layer2) ? layer2 : SEEN(sprite) ? sprite : u ? joined : fallback;break;
                case 2: c = SEEN(sprite) ? sprite : u ? joined : SEEN(layer2) ? layer2 : fallback;break;
                case 3: c = SEEN(layer2) ? layer2 : u ? joined : SEEN(sprite) ? sprite : fallback;break;
                case 4: c = u ? joined : SEEN(sprite) ? sprite : SEEN(layer2) ? layer2 : fallback;break;
                case 5: c = u ? joined : SEEN(layer2) ? layer2 : SEEN(sprite) ? sprite : fallback;break;
            }
            c &= COLOUR;
        }
        if (shift) line[x] = c; else line[x * 2] = line[x * 2 + 1] = c;
    }
}
