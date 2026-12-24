// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      next_paint.c
//      Purpose :   Drawing a line quickly, by painting each layer over the last.
//      Date :      23rd December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      Most lines need no more than this : the layer at the back first, then each over it where it can be
//      seen. Blending, the stencil and LoRes need to see all the layers at once, so next_layers.c does
//      those, pixel by pixel, to the same rules.
//
//      A line is in whole pixels, or in halves : shift is 0 or 1. Clear pixels have the top bit set, so
//      two can be tested at once.
//

#include <string.h>
#include "next_video.h"

#define TWO(c)          ((uint32_t)(c) * 0x10001)                                   // Two pixels the same
#define BOTH_CLEAR      TWO(CLEAR)
#define MOST_TILES      (82)

static uint16_t seen[8][256];                                                       // The palettes, CLEAR if transparent
static int16_t seenFor[8] = { -1,-1,-1,-1,-1,-1,-1,-1 };                            // by this colour
static int onTop[8];                                                                // How many have Layer 2's priority

static uint32_t work[(PICTURE_WIDTH * 2 + 32) / 2];                                 // Part of a layer. (Aligned for pairs)

static uint8_t tiles[MOST_TILES],tileFlags[MOST_TILES];                             // This line's

/**
 * @brief      A colour has changed.
 */
void KEEPINRAM(NXPaintColour)(int where,uint16_t old) {
    const int palette = where >> 8,now = nxColours[where];
    onTop[palette] += ((now & ON_TOP) ? 1 : 0) - ((old & ON_TOP) ? 1 : 0);
    if (seenFor[palette] >= 0) seen[palette][where & 255] = ((now & COLOUR) >> 1) == seenFor[palette] ? CLEAR : now & (COLOUR | ON_TOP);
}

static const uint16_t *KEEPINRAM(_Seen)(int palette,int transparent) {
    if (seenFor[palette] != transparent) {
        seenFor[palette] = transparent;
        const uint16_t *from = nxColours + palette * 256;
        for (int i = 0;i < 256;i++) seen[palette][i] = ((from[i] & COLOUR) >> 1) == transparent ? CLEAR : from[i] & (COLOUR | ON_TOP);
    }
    return seen[palette];
}

/**
 * @brief      Fill with a colour.
 */
static inline void _Fill(uint16_t *p,int n,uint16_t colour) {
    if (n > 0 && ((uintptr_t)p & 2)) { *p++ = colour;n--; }
    uint32_t *w = (uint32_t *)p;
    const uint32_t two = TWO(colour);
    for (;n >= 8;n -= 8,w += 4) { w[0] = two;w[1] = two;w[2] = two;w[3] = two; }
    p = (uint16_t *)w;
    for (;n > 0;n--) *p++ = colour;
}

/**
 * @brief      Paint over a line, where it isn't clear.
 */
static void KEEPINRAM(_Over)(uint16_t *line,const uint16_t *layer,int n) {
    if ((((uintptr_t)line | (uintptr_t)layer) & 2) == 0) {
        for (;n >= 2;n -= 2,line += 2,layer += 2) {
            const uint32_t two = *(const uint32_t *)layer,clear = two & BOTH_CLEAR;
            if (clear == 0) *(uint32_t *)line = two & TWO(COLOUR);
            else if (clear != BOTH_CLEAR) line[(clear >> 31) ? 0 : 1] = ((clear >> 31) ? two : two >> 16) & COLOUR;
        }
    }
    for (;n > 0;n--,line++,layer++) if (!(*layer & CLEAR)) *line = *layer & COLOUR;
}

// *******************************************************************************************
//
//                                          The ULA
//
// *******************************************************************************************

/**
 * @brief      Make some of the ULA's bytes into pixels.
 *
 * @param[in]  j        The registers and bytes
 * @param      out      Aligned for pairs
 * @param[in]  shift    1 for half pixels
 * @param[in]  column   The first of the 32
 * @param[in]  count    How many (they go round)
 * @param[in]  instead  What clear pixels are : CLEAR, or a colour
 */
static void KEEPINRAM(_ULABytes)(const VIDEOJOB *j,uint32_t *out,int shift,int column,int count,int instead) {
    const bool hires = (j->state->mode & 4) != 0;
    const bool flash = j->state->flash && !(REG(0x43) & 1) && !(REG(0x68) & 8);
    int cached = -1;
    uint32_t pairs[4] = { 0,0,0,0 };                                                // Two pixels, by two bits (the first is low)
    for (;count > 0;count--,column = (column + 1) & 31) {
        int bits = j->pixels[column],attribute = hires ? j->state->border : j->attributes[column];
        if (attribute != cached) {                                                  // Most are the same as the last
            cached = attribute;
            uint32_t ink = NXULAColour(j,attribute,true,false),paper = NXULAColour(j,attribute,false,false);
            if (ink & CLEAR) ink = instead;
            if (paper & CLEAR) paper = instead;
            pairs[0] = TWO(paper);pairs[1] = paper | (ink << 16);pairs[2] = ink | (paper << 16);pairs[3] = TWO(ink);
        }
        if (hires) {
            for (int half = 0;half < 2;half++,bits = j->attributes[column],out += 4) {
                out[0] = pairs[(bits >> 6) & 3];out[1] = pairs[(bits >> 4) & 3];
                out[2] = pairs[(bits >> 2) & 3];out[3] = pairs[bits & 3];
            }
            continue;
        }
        if (flash && (attribute & 0x80)) bits ^= 0xFF;
        if (shift == 0) {
            out[0] = pairs[(bits >> 6) & 3];out[1] = pairs[(bits >> 4) & 3];
            out[2] = pairs[(bits >> 2) & 3];out[3] = pairs[bits & 3];
            out += 4;
        } else for (int b = 0x80;b != 0;b >>= 1) *out++ = pairs[(bits & b) ? 3 : 0];
    }
}

/**
 * @brief      Paint LoRes : 128 x 96 in 256 colours, or 16 (Radastan).
 *
 * @param[in]  j      The registers
 * @param      line   Where
 * @param[in]  shift  1 for half pixels
 * @param[in]  first  From this pixel, which is seen
 * @param[in]  end    to before this one
 */
static void KEEPINRAM(_PaintLoRes)(const VIDEOJOB *j,uint16_t *line,int shift,int first,int end) {
    const int control = REG(0x6A),offset = control & 15;
    const bool radastan = (control & 0x20) != 0,ulaPlus = (REG(0x68) & 8) && !(REG(0x43) & 1);
    int y = j->line - PICTURE_BORDER + REG(0x33);
    if (y >= 192) y = (y + 64) & 255;
    const uint16_t *palette = _Seen((REG(0x43) & 2) ? 4 : 0,REG(0x14));
    int row = radastan ? ((((j->state->mode & 1) ^ ((control >> 4) & 1)) << 13) | ((y >> 1) << 6)) : (y >> 1) << 7;
    if (!radastan && y >= 96) row += 0x800;                                         // The second half is at $2000.
    const uint8_t *memory = nx.bank5 + (row & 0x3FFF);
    const int high = ulaPlus ? 0xC0 | ((offset & 3) << 4) : offset << 4;
    int at = (first - PICTURE_BORDER + REG(0x32)) & 255;
    uint16_t *p = line + (first << shift);
    for (int x = first;x < end;) {
        const int entry = radastan ? high | ((at & 2) ? memory[at >> 2] & 15 : memory[at >> 2] >> 4)
                                   : (memory[at >> 1] + (offset << 4)) & 0xFF;
        const uint16_t c = palette[entry];
        int n = 2 - (at & 1);                                                       // Each is two pixels.
        if (n > end - x) n = end - x;
        x += n;at = (at + n) & 255;n <<= shift;
        if (c & CLEAR) p += n; else for (;n > 0;n--) *p++ = c & COLOUR;
    }
}

/**
 * @brief      Paint the ULA.
 *
 * @param[in]  j         The registers
 * @param      line      Where
 * @param[in]  shift     1 for half pixels
 * @param[in]  back      It is at the back : its clear pixels are the fallback colour. (If not, the line has something in.)
 * @param[in]  sprites   NULL, or sprites which the border can't cover
 * @param[in]  seenFrom  from this pixel
 * @param[in]  seenTo    to this
 * @param[in]  fallback  That colour
 */
static void KEEPINRAM(_PaintULA)(const VIDEOJOB *j,uint16_t *line,int shift,bool back,const uint16_t *sprites,
                                                                                    int seenFrom,int seenTo,uint16_t fallback) {
    const int screenY = j->line - PICTURE_BORDER,from = j->from,to = j->to;
    const uint16_t border = NXULAColour(j,j->state->border,false,true) & (CLEAR | COLOUR);
    const bool inside = screenY >= 0 && screenY < 192;
    const int left = !inside ? to : (to < PICTURE_BORDER) ? to : PICTURE_BORDER;    // The border's two parts
    const int right = !inside ? to : (from > PICTURE_BORDER + 256) ? from : PICTURE_BORDER + 256;
    if (!(border & CLEAR) || back) {
        const uint16_t colour = (border & CLEAR) ? fallback : border;
        if (sprites == NULL) {
            _Fill(line + (from << shift),(left - from) << shift,colour);
            _Fill(line + (right << shift),(to - right) << shift,colour);
        } else {
            for (int x = from;x < left;x++) if (sprites[x] == 0 || x < seenFrom || x > seenTo) {
                line[x << shift] = colour;if (shift) line[x * 2 + 1] = colour;
            }
            for (int x = right;x < to;x++) if (sprites[x] == 0 || x < seenFrom || x > seenTo) {
                line[x << shift] = colour;if (shift) line[x * 2 + 1] = colour;
            }
        }
    }
    if (!inside) return;

    const uint8_t *clip = j->state->clip[2];
    int first = (from > PICTURE_BORDER) ? from : PICTURE_BORDER,end = (to < PICTURE_BORDER + 256) ? to : PICTURE_BORDER + 256;
    if (first >= end) return;
    const int scroll = (REG(0x26) << shift) + ((shift && (REG(0x68) & 4)) ? 1 : 0),fine = scroll & ((8 << shift) - 1);
    const bool clipped = clip[0] != 0 || clip[1] != 255 || screenY < clip[2] || screenY > clip[3];
    const int column = (scroll >> (3 + shift)) & 31;
    if (back && fine == 0 && !clipped && end - first == 256 && !(REG(0x15) & 0x80)) {
        _ULABytes(j,(uint32_t *)(line + (PICTURE_BORDER << shift)),shift,column,32,fallback);
        return;
    }
    if (back) _Fill(line + (first << shift),(end - first) << shift,fallback);
    if (screenY < clip[2] || screenY > clip[3]) return;
    if (first < PICTURE_BORDER + clip[0]) first = PICTURE_BORDER + clip[0];
    if (end > PICTURE_BORDER + clip[1] + 1) end = PICTURE_BORDER + clip[1] + 1;
    if (first >= end) return;
    if (REG(0x15) & 0x80) { _PaintLoRes(j,line,shift,first,end);return; }
    _ULABytes(j,work,shift,column,fine ? 33 : 32,CLEAR);
    _Over(line + (first << shift),(uint16_t *)work + ((first - PICTURE_BORDER) << shift) + fine,(end - first) << shift);
}

// *******************************************************************************************
//
//                                          The tilemap
//
// *******************************************************************************************

typedef struct _TILELINE {                                                          // What the tiles of a line share
    int first,last,start;                                                           // Where they go, and where the first would start
    int count,row,scale;                                                            // How many, the line of each, 1 for doubled
    int control,transparent;
    const uint8_t *bank;                                                            // Where the tiles are
    int limit,base;
    const uint16_t *palette;
} TILELINE;

/**
 * @brief      Read a line of the map.
 *
 * @return     Bit 0 if any are in front of the ULA, bit 1 if any are behind. 0 for nothing to draw.
 */
static int KEEPINRAM(_ReadTiles)(const VIDEOJOB *j,TILELINE *t,int shift) {
    const uint8_t *clip = j->state->clip[3];
    const int control = REG(0x6B);
    if (j->line < clip[2] || j->line > clip[3]) return 0;
    int first = clip[0] * 2,last = clip[1] * 2 + 1;
    if (first < j->from) first = j->from;
    if (last >= j->to) last = j->to - 1;
    if (last < first) return 0;
    const bool wide = (control & 0x40) != 0,noFlags = (control & 0x20) != 0,many = (control & 2) != 0;
    const int columns = wide ? 80 : 40,scroll = ((REG(0x2F) & 3) << 8) | REG(0x30),y = (j->line + REG(0x31)) & 255;
    t->first = first << shift;t->last = (last << shift) + shift;t->scale = wide ? 0 : shift;t->row = y & 7;
    const int at = ((t->first >> t->scale) + scroll) % (columns * 8);
    t->start = t->first - ((at & 7) << t->scale);
    t->count = (t->last - t->start) / (8 << t->scale) + 1;
    t->control = control;t->transparent = REG(0x4C) & 15;
    const int mapBase = REG(0x6E),tileBase = REG(0x6F);
    t->bank = (tileBase & 0x80) ? nx.bank7 : nx.bank5;t->limit = (tileBase & 0x80) ? PAGE_SIZE : 0x4000;
    t->base = (tileBase & 0x3F) << 8;
    t->palette = (control & 8) ? _Seen((control & 0x10) ? 7 : 3,REG(0x14)) : nxColours + ((control & 0x10) ? 0x700 : 0x300);

    const uint8_t *map = (mapBase & 0x80) ? nx.bank7 : nx.bank5;
    const int limit = (mapBase & 0x80) ? PAGE_SIZE : 0x4000,size = noFlags ? 1 : 2;
    const int row = ((mapBase & 0x3F) << 8) + (y >> 3) * columns * size;
    int column = at >> 3,with = 0,without = 0;
    for (int i = 0;i < t->count;i++) {
        const int address = (row + column * size) & 0x3FFF;
        tiles[i] = (address < limit) ? map[address] : 0;
        const int flags = noFlags ? REG(0x6C) : ((address ^ 1) < limit) ? map[(address + 1) & 0x3FFF] : 0;
        tileFlags[i] = flags;with |= flags;without |= ~flags;
        if (++column == columns) column = 0;
    }
    if (control & 1) return 1;
    if (many) return 2;
    return ((without & 1) ? 1 : 0) | ((with & 1) ? 2 : 0);
}

/**
 * @brief      Paint the 8 pixels of a tile.
 *
 * @param[in]  t      The line's
 * @param      p      Where
 * @param[in]  tile   Its number
 * @param[in]  flags  Its flags
 */
static inline void _PaintTile(const TILELINE *t,uint16_t *p,int tile,int flags) {
    if (t->control & 8) {                                                           // Text : 1 bit a pixel
        const int address = (t->base + tile * 8 + t->row) & 0x3FFF;
        const int bits = (address < t->limit) ? t->bank[address] : 0;
        const uint16_t *palette = t->palette + (flags & 0xFE);
        const uint16_t off = palette[0],on = palette[1];
        for (int i = 0,b = 0x80;i < 8;i++,b >>= 1) {
            const uint16_t c = (bits & b) ? on : off;
            if (c & CLEAR) continue;
            if (t->scale) p[i * 2] = p[i * 2 + 1] = c & COLOUR; else p[i] = c & COLOUR;
        }
        return;
    }
    const bool rotate = (flags & 2) != 0,xMirror = ((flags >> 3) & 1) != rotate;
    const int down = (flags & 4) ? 7 - t->row : t->row;
    uint32_t eight;                                                                 // 4 bits for each, the first lowest
    if (!rotate) {
        const int address = (t->base + tile * 32 + down * 4) & 0x3FFF;
        eight = (address < t->limit) ? *(const uint32_t *)(t->bank + address) : 0;
        eight = xMirror ? __builtin_bswap32(eight) : ((eight & 0x0F0F0F0F) << 4) | ((eight >> 4) & 0x0F0F0F0F);
    } else {
        eight = 0;
        for (int i = 0;i < 8;i++) {
            const int address = (t->base + tile * 32 + (xMirror ? 7 - i : i) * 4 + (down >> 1)) & 0x3FFF;
            const int two = (address < t->limit) ? t->bank[address] : 0;
            eight |= (uint32_t)((down & 1) ? two & 15 : two >> 4) << (i * 4);
        }
    }
    const uint32_t clear = eight ^ (t->transparent * 0x11111111u);                  // 0 where it is transparent
    if (clear == 0) return;
    const uint16_t *palette = t->palette + (flags & 0xF0);
    if (((clear - 0x11111111u) & ~clear & 0x88888888u) == 0 && t->scale == 0) {     // None are
        for (int i = 0;i < 8;i++,eight >>= 4) p[i] = palette[eight & 15] & COLOUR;
        return;
    }
    for (int i = 0;i < 8;i++,eight >>= 4) {
        const int n = eight & 15;
        if (n == t->transparent) continue;
        const uint16_t c = palette[n] & COLOUR;
        if (t->scale) p[i * 2] = p[i * 2 + 1] = c; else p[i] = c;
    }
}

/**
 * @brief      Paint the tiles in front of the ULA, or those behind it.
 */
static void KEEPINRAM(_PaintTiles)(const TILELINE *t,uint16_t *line,bool behind) {
    const int size = 8 << t->scale;
    const bool many = (t->control & 2) != 0,front = (t->control & 1) != 0;
    int x = t->start;
    for (int i = 0;i < t->count;i++,x += size) {
        const int flags = tileFlags[i];
        if ((!front && ((flags & 1) || many)) != behind) continue;
        const int tile = tiles[i] | (many ? (flags & 1) << 8 : 0);
        if (x >= t->first && x + size - 1 <= t->last) { _PaintTile(t,line + x,tile,flags);continue; }
        uint16_t part[16];                                                          // Only some of it shows
        for (int n = 0;n < 16;n++) part[n] = CLEAR;
        _PaintTile(t,part,tile,flags);
        for (int n = 0;n < size;n++) if (!(part[n] & CLEAR) && x + n >= t->first && x + n <= t->last) line[x + n] = part[n];
    }
}

// *******************************************************************************************
//
//                                          Layer 2
//
// *******************************************************************************************

//
//      At 320 or 640 across, the next byte of a line is 256 further on, so each comes from another line
//      of the cache. Four of the display's lines are read at once, as that takes no longer than one.
//
#define COLUMNS     (320)

static const uint8_t *columnsFrom = NULL;                                           // What is there, forgotten each frame

static const uint8_t *KEEPINRAM(_Columns)(const uint8_t *memory,int y) {
    static uint8_t rows[4][COLUMNS] __attribute__((aligned(4)));
    memory += y & ~3;
    if (columnsFrom != memory) {
        columnsFrom = memory;
        for (int x = 0;x < COLUMNS;x += 4) {
            const uint32_t a = *(const uint32_t *)(memory + x * 256),b = *(const uint32_t *)(memory + x * 256 + 256);
            const uint32_t c = *(const uint32_t *)(memory + x * 256 + 512),d = *(const uint32_t *)(memory + x * 256 + 768);
            const uint32_t ab = (a & 0x00FF00FF) | ((b & 0x00FF00FF) << 8),AB = ((a >> 8) & 0x00FF00FF) | (b & 0xFF00FF00);
            const uint32_t cd = (c & 0x00FF00FF) | ((d & 0x00FF00FF) << 8),CD = ((c >> 8) & 0x00FF00FF) | (d & 0xFF00FF00);
            *(uint32_t *)(rows[0] + x) = (ab & 0xFFFF) | (cd << 16);
            *(uint32_t *)(rows[1] + x) = (AB & 0xFFFF) | (CD << 16);
            *(uint32_t *)(rows[2] + x) = (ab >> 16) | (cd & 0xFFFF0000);
            *(uint32_t *)(rows[3] + x) = (AB >> 16) | (CD & 0xFFFF0000);
        }
    }
    return rows[y & 3];
}

/**
 * @brief      Paint Layer 2.
 *
 * @param      line  Where. (Its pixels in front of everything keep that flag, for the caller.)
 */
static void KEEPINRAM(_PaintLayer2)(const VIDEOJOB *j,uint16_t *line,int shift) {
    const int resolution = (REG(0x70) >> 4) & 3,offset = (REG(0x70) & 15) << 4,scrollX = REG(0x16) | ((REG(0x71) & 1) << 8);
    const uint8_t *clip = j->state->clip[0],*memory = nx.sram + SRAM_PAGES + REG(0x12) * 0x4000;
    const uint16_t *palette = _Seen((REG(0x43) & 4) ? 5 : 1,REG(0x14));
    if (resolution == 0) {                                                          // 256 x 192, in rows
        const int y = j->line - PICTURE_BORDER;
        if (y < 0 || y >= 192 || y < clip[2] || y > clip[3]) return;
        int row = y + REG(0x17);
        if (row >= 256 || (row & 0xC0) == 0xC0) row = (row + 64) & 255;
        int first = PICTURE_BORDER + clip[0],last = PICTURE_BORDER + clip[1];
        if (first < j->from) first = j->from;
        if (last >= j->to) last = j->to - 1;
        memory += row * 256;
        while (first <= last) {                                                     // Up to where it goes round
            const int at = (first - PICTURE_BORDER + scrollX) & 255;
            int n = last - first + 1;
            if (n > 256 - at) n = 256 - at;
            const uint8_t *from = memory + at;
            uint16_t *p = line + (first << shift);
            first += n;
            if (shift) {
                for (;n > 0;n--,p += 2) { const uint16_t c = palette[(*from++ + offset) & 255];if (!(c & CLEAR)) p[0] = p[1] = c; }
            } else if (offset == 0) {
                for (;n > 0;n--,p++) { const uint16_t c = palette[*from++];if (!(c & CLEAR)) *p = c; }
            } else for (;n > 0;n--,p++) { const uint16_t c = palette[(*from++ + offset) & 255];if (!(c & CLEAR)) *p = c; }
        }
        return;
    }
    if (j->line < clip[2] || j->line > clip[3]) return;                             // 320 or 640 x 256, in columns
    int first = clip[0] * 2,last = clip[1] * 2 + 1;
    if (first < j->from) first = j->from;
    if (last >= j->to) last = j->to - 1;
    memory = _Columns(memory,(j->line + REG(0x17)) & 255);
    while (first <= last) {
        int column = first + scrollX;
        if (column >= 320) column = (column + 192) & 511;
        int n = last - first + 1;                                                   // Up to where it goes round. (From some scrolls
        const int run = (column < 320) ? 320 - column : 1;                          // that is odd, and done one at a time.)
        if (n > run) n = run;
        const uint8_t *from = memory + column;
        uint16_t *p = line + (first << shift);
        first += n;
        if (resolution == 1) {
            if (shift) {
                for (;n > 0;n--,p += 2,from++) { const uint16_t c = palette[(*from + offset) & 255];if (!(c & CLEAR)) p[0] = p[1] = c; }
            } else for (;n > 0;n--,p++,from++) { const uint16_t c = palette[(*from + offset) & 255];if (!(c & CLEAR)) *p = c; }
        } else for (;n > 0;n--,p += 2,from++) {
            const int two = *from;
            const uint16_t a = palette[(two >> 4) + offset],b = palette[(two & 15) + offset];
            if (!(a & CLEAR)) p[0] = a;
            if (!(b & CLEAR)) p[1] = b;
        }
    }
}

// *******************************************************************************************
//
//                                          A line
//
// *******************************************************************************************

static void KEEPINRAM(_PaintSprites)(const VIDEOJOB *j,uint16_t *line,int shift,const uint16_t *sprites,int first,int last) {
    const uint16_t *palette = nxColours + ((REG(0x43) & 8) ? 0x600 : 0x200);
    for (int x = first;x <= last;x++) {
        const int s = sprites[x];
        if (s == 0) continue;
        const uint16_t c = palette[s & 0xFF] & COLOUR;
        if (shift) line[x * 2] = line[x * 2 + 1] = c; else line[x] = c;
    }
}

enum { U,L,S,NONE };                                                                     // The layers. (U has the tilemap too.)

static inline bool _LaterLayers(const uint8_t *layers,bool ula,bool sprites) {      // Is there one that is on ?
    for (const uint8_t *l = layers;*l != NONE;l++) if ((*l == U && ula) || (*l == S && sprites)) return true;
    return false;
}

/**
 * @brief      Paint part of a line.
 *
 * @param[in]  j        What
 * @param      line     In pixels, or halves
 * @param[in]  shift    1 for halves
 * @param[in]  sprites  320 pixels of them, or NULL
 * @param[in]  first    The first of them that can be seen
 * @param[in]  last     and the last
 *
 * @return     false if it can't : nothing has been drawn.
 */
bool KEEPINRAM(NXPaintPart)(const VIDEOJOB *j,uint16_t *line,int shift,const uint16_t *sprites,int first,int last) {
    static const uint8_t orders[6][4] = {                                              // The back first
        { U,L,S,NONE },{ U,S,L,NONE },{ L,U,S,NONE },{ S,U,L,NONE },{ L,S,U,NONE },{ S,L,U,NONE }
    };
    const int order = (REG(0x15) >> 2) & 7;
    if (j->line == 0) columnsFrom = NULL;
    const bool ulaOn = !(REG(0x68) & 0x80),tilesOn = (REG(0x6B) & 0x80) != 0;
    const bool layer2On = j->state->layer2;
    if (order >= 6 || ((REG(0x68) & 1) && ulaOn && tilesOn)) return false;
    if (layer2On && SRAM_PAGES + REG(0x12) * 0x4000 + 0x14000 > SRAM_SIZE) return false;
    if (first < j->from) first = j->from;
    if (last >= j->to) last = j->to - 1;
    if (last < first) sprites = NULL;
    TILELINE t;
    const int with = tilesOn ? _ReadTiles(j,&t,shift) : 0;
    const uint16_t *avoid = (order >= 3) ? sprites : NULL;                          // The border doesn't cover sprites
    if (avoid != NULL && (with & 2) && ulaOn) return false;                         // (unless there's a tile.)

    const uint16_t fallback = _Nine(REG(0x4A));
    const uint8_t *layers = orders[order];
    const bool ulaBack = layers[0] == U && ulaOn && !(with & 2);
    const int from = j->from << shift,count = (j->to - j->from) << shift;
    if (!ulaBack) _Fill(line + from,count,fallback);
    uint16_t *top = NULL;
    for (int i = 0;i < 3;i++) {
        if (layers[i] == U) {
            if (with & 2) _PaintTiles(&t,line,true);
            if (ulaOn) _PaintULA(j,line,shift,ulaBack,avoid,first,last,fallback);
            if (with & 1) _PaintTiles(&t,line,false);
        } else if (layers[i] == S) {
            if (sprites != NULL) _PaintSprites(j,line,shift,sprites,first,last);
        } else if (layer2On && onTop[(REG(0x43) & 4) ? 5 : 1] == 0) _PaintLayer2(j,line,shift);
        else if (layer2On && !_LaterLayers(layers + i + 1,ulaOn || tilesOn,sprites != NULL)) {
            _PaintLayer2(j,line,shift);                                             // Nothing can cover it
            for (int x = from;x < from + count;x++) line[x] &= COLOUR;
        } else if (layer2On) {                                                      // Some may be in front of everything
            static uint32_t layer2[PICTURE_WIDTH];
            top = (uint16_t *)layer2;
            _Fill(top + from,count,CLEAR);
            _PaintLayer2(j,top,shift);
            _Over(line + from,top + from,count);
        }
    }
    if (top != NULL) for (int x = from;x < from + count;x++) if (top[x] & ON_TOP) line[x] = top[x] & COLOUR;
    return true;
}
