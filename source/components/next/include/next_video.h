// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      next_video.h
//      Purpose :   The video's insides : what the machine queues, and the drawing does.
//      Date :      23rd December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************

#pragma once

#include "next_module_local.h"
#include "next_devices.h"

#define PICTURE_WIDTH   (320)
#define PICTURE_LINES   (256)
#define PICTURE_BORDER  (32)                                                        // Around the ULA's screen

//
//      Part of a line to draw, with the registers as they were.
//
#define FIRST_REG       (0x12)
#define LAST_REG        (0x71)

typedef struct _VIDEOSTATE {                                                        // The registers. (A multiple of 4 bytes)
    uint8_t clip[4][4];                                                             // Layer 2, sprites, ULA, tilemap
    uint8_t nr[LAST_REG - FIRST_REG + 1];
    uint16_t lineTicks;
    uint8_t mode,border;                                                            // Port $FF, 0 if shadow ; the border's attribute
    bool layer2;                                                                    // On
    bool flash;
    uint16_t spare;
} VIDEOSTATE;

typedef struct _VIDEOJOB {
    const VIDEOSTATE *state;                                                        // Most lines have the same as the last.
    uint32_t stateNumber;                                                           // Which that is, ever
    uint32_t writesTo;                                                              // Do this many of the writes first (ever)
    bool draw,last;                                                                 // Draw it ; it finishes the line
    bool redraw;                                                                    // Show the line even if it's the same
    uint8_t line;                                                                   // 0-255
    uint16_t from,to;                                                               // Pixels, 0-319, the last not drawn
    uint8_t pixels[32],attributes[32];                                              // What the ULA reads for this line
} VIDEOJOB;

#define REG(n)          (j->state->nr[(n) - FIRST_REG])

//
//      Colours, sprites and patterns are the drawing's own, and changed by these : what << 30, where
//      << 16, and the value.
//
enum { WRITE_COLOUR,WRITE_SPRITE,WRITE_PATTERN };

void NXVideoWrite(int what,int where,int value);                                    // Queue one

//
//      The drawing (next_layers.c). On the board core 1 does these.
//
bool NXLayersInitialise(void);
void NXDrawWrite(uint32_t write);
bool NXDrawNeedsHalves(const VIDEOJOB *j);
void NXDrawPart(const VIDEOJOB *j,uint16_t *line,int shift);                        // line is 320 pixels or (shift 1) 640 halves
uint16_t NXULAColour(const VIDEOJOB *j,int attribute,bool ink,bool border);
void NXPaintColour(int where,uint16_t old);                                         // (next_paint.c)
bool NXPaintPart(const VIDEOJOB *j,uint16_t *line,int shift,const uint16_t *sprites,int first,int last);

extern uint16_t *nxColours;                                                         // 8 palettes, as NextREG $43 numbers them

static inline int _Nine(int v) { return (v << 1) | ((v & 3) ? 1 : 0); }             // The rest is the OR of the blue bits

//
//      What the layers have for each pixel : 9 bits of colour, and these.
//
#define CLEAR           (0x8000)                                                    // Nothing here
#define ON_TOP          (0x0400)                                                    // Layer 2's priority (the palette has it)
#define IN_BORDER       (0x2000)                                                    // The ULA's
#define BELOW           (0x4000)                                                    // The tilemap, under the ULA
#define COLOUR          (0x01FF)

//
//      Sprites (next_sprites.c), into a line of 320 : 0 for none, or SPRITE_THERE and the palette entry.
//
#define SPRITE_THERE    (0x100)
extern uint8_t nxSprites[128][8];                                                   // Attributes
extern bool nxSpritesChanged;                                                       // An attribute has been
extern uint8_t *nxPatterns;                                                         // 16K
bool NXDrawSprites(const VIDEOJOB *j,uint16_t *line);                               // false if there are none
