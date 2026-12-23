// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      next_sprites.c
//      Purpose :   Sprites : their ports, and drawing them.
//      Date :      23rd December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      The rules are sprites.vhd's. A line's sprites are drawn in the time of the line before, in order,
//      one tick for each looked at and one for each pixel, until that runs out.
//

#include <string.h>
#include "next_video.h"

uint8_t nxSprites[128][8];
uint8_t *nxPatterns;

static int attributeIndex = 0;                                                      // Sprite x 8 + which, for port $57
static int patternIndex = 0;                                                        // For $5B
static int mirror = 0;                                                              // NextREG $34 : bit 7 is half a pattern
static uint8_t status = 0;                                                          // Bit 0 collision, 1 ran out of time

#define TIED            (nx.nr[0x09] & 0x10)                                        // $34 and port $303B are one

// *******************************************************************************************
//
//                                          Registers and ports
//
// *******************************************************************************************

static void _MirrorChanged(void) {
    if (!TIED) return;
    attributeIndex = (mirror & 127) << 3;
    patternIndex = ((mirror & 63) << 8) | (mirror & 0x80);
}

static void _AttributeChanged(void) {
    if (TIED) mirror = (attributeIndex >> 3) | (patternIndex & 0x80);
}

/**
 * @brief      Port $303B : which sprite and pattern are written next.
 */
void NXSpriteSelect(uint8_t data) {
    attributeIndex = (data & 127) << 3;
    patternIndex = ((data & 63) << 8) | (data & 0x80);
    _AttributeChanged();
}

/**
 * @brief      Read port $303B, which clears it.
 */
uint8_t NXSpriteStatus(void) { return __atomic_exchange_n(&status,0,__ATOMIC_RELAXED); }

/**
 * @brief      Port $57 : the next attribute. A sprite has 5, or 4 if the fourth says so.
 */
void KEEPINRAM(NXSpriteAttribute)(uint8_t data) {
    int which = attributeIndex & 7;
    if (which < 5) NXVideoWrite(WRITE_SPRITE,attributeIndex,data);
    if (which >= 4 || (which == 3 && (data & 0x40) == 0)) {
        attributeIndex = ((attributeIndex & ~7) + 8) & 0x3FF;
        _AttributeChanged();
    } else attributeIndex++;
}

/**
 * @brief      Port $5B : the next byte of the patterns.
 */
void KEEPINRAM(NXSpritePattern)(uint8_t data) {
    NXVideoWrite(WRITE_PATTERN,patternIndex,data);
    patternIndex = (patternIndex + 1) & 0x3FFF;
}

/**
 * @brief      NextREGs $34, $35-$39, and $75-$79, which go on to the next sprite.
 */
void NXSpriteRegister(uint8_t reg,uint8_t data) {
    if (reg == 0x34) { mirror = data;_MirrorChanged();return; }
    NXVideoWrite(WRITE_SPRITE,((mirror & 127) << 3) + ((reg & 0x0F) - 5),data);
    if (reg >= 0x75) {
        mirror = ((mirror + 1) & 127) | (patternIndex & 0x80);
        _MirrorChanged();
    }
}

uint8_t NXSpriteSelected(void) { return mirror & 127; }

void NXSpriteReset(void) { attributeIndex = patternIndex = mirror = 0;status = 0; }

// *******************************************************************************************
//
//                                          Drawing
//
// *******************************************************************************************

//
//      A sprite's attributes are only looked at when some have changed. This is what they come to, for
//      those which can be seen.
//
typedef struct _RESOLVED {
    int16_t x,top;                                                                  // 9 bits, the top signed
    uint8_t number,xScale,yScale,rows;                                              // Lines high
    int16_t start,step,down;                                                        // In a pattern : the first pixel, to the
    uint16_t pattern;                                                               // next, and to the next row
    uint8_t offset;
    bool half,second;                                                               // 4 bits a pixel ; the second 128 bytes
} RESOLVED;

typedef struct _ANCHOR {                                                            // What relative sprites are relative to
    bool unified,half,visible,rotate,xMirror,yMirror;
    int x,y,pattern,offset,xScale,yScale;
} ANCHOR;

bool nxSpritesChanged = true;
static RESOLVED resolved[128];
static int resolvedCount = 0;

static inline int _Signed(int v,int bits) { return (int32_t)((uint32_t)v << (32 - bits)) >> (32 - bits); }

/**
 * @brief      Work out where all the sprites are.
 */
static void KEEPINRAM(_Resolve)(void) {
    ANCHOR a;
    memset(&a,0,sizeof(a));
    nxSpritesChanged = false;resolvedCount = 0;
    for (int n = 0;n < 128;n++) {
        const uint8_t *s = nxSprites[n];
        const bool extended = (s[3] & 0x40) != 0,relative = extended && (s[4] & 0xC0) == 0x40;
        if (!relative && (s[3] & 0x80) == 0) { a.visible = false;continue; }        // (Its relatives aren't seen either.)
        int x,top,offset = s[2] >> 4,xScale = 0,yScale = 0,pattern = (s[3] & 63) << 1;
        bool visible = (s[3] & 0x80) != 0,xMirror = s[2] & 8,yMirror = s[2] & 4,rotate = s[2] & 2,half = false;
        if (!relative) {
            x = s[0] | ((s[2] & 1) << 8);top = s[1];
            if (extended) {
                top |= (s[4] & 1) << 8;
                xScale = (s[4] >> 3) & 3;yScale = (s[4] >> 1) & 3;
                half = (s[4] & 0x80) != 0;
                if (half) pattern |= (s[4] >> 6) & 1;
            }
            a.visible = true;a.half = half;a.x = x;a.y = top;a.pattern = pattern;a.offset = offset;
            a.unified = extended && (s[4] & 0x20);
            a.rotate = a.unified && rotate;a.xMirror = a.unified && xMirror;a.yMirror = a.unified && yMirror;
            a.xScale = a.unified ? xScale : 0;a.yScale = a.unified ? yScale : 0;
        } else {
            if (!a.visible || !visible) continue;
            int dx = _Signed(s[a.rotate ? 1 : 0],8),dy = _Signed(s[a.rotate ? 0 : 1],8);
            if (a.rotate != a.xMirror) dx = _Signed(-dx,8);
            if (a.yMirror) dy = _Signed(-dy,8);
            x = (a.x + dx * (1 << a.xScale)) & 511;top = (a.y + dy * (1 << a.yScale)) & 511;
            if (s[2] & 1) offset = (offset + a.offset) & 15;
            half = a.half;
            if (half) pattern |= (s[4] >> 5) & 1;
            if (s[4] & 1) pattern = (pattern + a.pattern) & 127;
            if (a.unified) {
                bool xm = a.rotate ? (yMirror != rotate) : xMirror,ym = a.rotate ? (xMirror != rotate) : yMirror;
                xMirror = a.xMirror != xm;yMirror = a.yMirror != ym;rotate = a.rotate != rotate;
                xScale = a.xScale;yScale = a.yScale;
            } else { xScale = (s[4] >> 3) & 3;yScale = (s[4] >> 1) & 3; }
        }
        RESOLVED *r = &resolved[resolvedCount++];
        const bool backwards = xMirror != rotate;                                   // Rotating turns it over too
        r->number = n;r->x = x;r->top = top;r->xScale = xScale;r->yScale = yScale;r->rows = 16 << yScale;
        r->pattern = (pattern >> 1) << 8;r->second = (pattern & 1) != 0;r->half = half;r->offset = offset << 4;
        r->down = (rotate ? 1 : 16) * (yMirror ? -1 : 1);r->step = (rotate ? 16 : 1) * (backwards ? -1 : 1);
        r->start = (yMirror ? 15 : 0) * (rotate ? 1 : 16) + (backwards ? 15 : 0) * (rotate ? 16 : 1);
    }
}

/**
 * @brief      Draw a line's sprites.
 *
 * @param[in]  j     The registers
 * @param      line  320, as SPRITE_THERE and a palette entry, or 0
 *
 * @return     false if there are none, and the line isn't written.
 */
bool KEEPINRAM(NXDrawSprites)(const VIDEOJOB *j,uint16_t *line) {
    if (nxSpritesChanged) _Resolve();
    const int transparent = REG(0x4B),y = j->line;
    const bool firstOnTop = (REG(0x15) & 0x40) != 0;
    const int most = j->state->lineTicks - 128;                                            // Its time : 1 for each of the 128,
    int used = 0;                                                                   // and 1 for each pixel
    uint8_t happened = 0;
    bool any = false;
    for (int n = 0;n < resolvedCount;n++) {
        const RESOLVED *r = &resolved[n];
        const int across = (y - r->top) & 511;                                      // Lines into it
        if (across >= r->rows) continue;
        int time = most - r->number - 1 - used;
        if (time < 0) { happened |= 2;break; }
        if (!any) { any = true;memset(line,0,PICTURE_WIDTH * sizeof(uint16_t)); }
        const int x = r->x;
        int at = r->start + (across >> r->yScale) * r->down;
        const uint8_t *pattern = nxPatterns + r->pattern;
        if (r->xScale == 0 && !r->half && x <= PICTURE_WIDTH - 16 && time >= 16) {  // Most are this simple.
            uint16_t *p = line + x;
            used += 16;
            for (int i = 0;i < 16;i++,at += r->step,p++) {
                const int colour = pattern[at];
                if (colour == transparent) continue;
                if (*p != 0) { happened |= 1;if (firstOnTop) continue; }
                *p = SPRITE_THERE | ((colour + r->offset) & 0xFF);
            }
            continue;
        }
        const int width = 16 << r->xScale,from = 0x1F & (0x1F << r->xScale);        // As it comes back on from the left
        for (int i = 0;i < width;i++) {
            const int where = (x + i) & 511;
            if (where >= PICTURE_WIDTH && ((where >> 4) & from) != from) break;     // Off the right
            used++;
            if (--time < 0) break;
            if (where < PICTURE_WIDTH) {
                int colour;
                bool seen;
                if (r->half) {                                                      // 4 bits a pixel, half the pattern
                    const int p = pattern[(r->second ? 128 : 0) | (at >> 1)];
                    colour = (at & 1) ? p & 15 : p >> 4;
                    seen = colour != (transparent & 15);
                    colour |= r->offset;
                } else {
                    colour = pattern[at];
                    seen = colour != transparent;
                    colour = (colour + r->offset) & 0xFF;
                }
                if (seen) {
                    const bool there = line[where] != 0;
                    if (there) happened |= 1;
                    if (!there || !firstOnTop) line[where] = SPRITE_THERE | colour;
                }
            }
            if (((i + 1) & ((1 << r->xScale) - 1)) == 0) at += r->step;
        }
        if (time < 0) { happened |= 2;break; }
    }
    if (most - 128 - used < 0) happened |= 2;                                       // (It looks at them all, seen or not.)
    if (happened) __atomic_fetch_or(&status,happened,__ATOMIC_RELAXED);
    return any;
}
