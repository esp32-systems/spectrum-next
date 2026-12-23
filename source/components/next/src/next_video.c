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
//      first, which queues a part of a line up to now, with a copy of the registers and of the bytes
//      the ULA would have read. On the board core 1 draws from that, while the Z80 carries on. The PC
//      draws it at once. The rules are zxula.vhd's.
//

#include <string.h>
#include <stdlib.h>
#include "next_module_local.h"
#include "next_devices.h"
#include "display_module.h"
#ifndef RUNTIME
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_heap_caps.h"
#endif

#define WIDTH           (320)
#define LINES           (256)
#define BORDER          (32)                                                        // On each side of the ULA's screen
#define FIRST_SHOWN     (8)                                                         // The display has 240 of the 256
#define SHOWN           (240)
#define LEAD            (20)                                                        // The left of the picture is this many
                                                                                    // pixels before a line's time starts.

//
//      What is queued : part of a line to draw, or a colour to change.
//
typedef struct _VIDEOJOB {
    uint8_t type;                                                                   // JOB_
    uint8_t line;                                                                   // 0-255
    uint16_t from,to;                                                               // Pixels, 0-319, the last not drawn
    uint16_t entry,value;                                                           // Or the colour (palette x 256 + entry)
    uint8_t control,format,ulaControl;                                              // NextREGs $43, $42, $68
    uint8_t transparent,fallback;                                                   // $14, $4A
    uint8_t scroll,clip[4];                                                         // $26, $1A
    uint8_t mode,border;                                                            // Port $FF, or 0 ; the border's attribute
    bool flash,redraw,last;                                                         // last : the line is finished
    uint8_t pixels[32],attributes[32];
} VIDEOJOB;

enum { JOB_DRAW,JOB_COLOUR };

static int row = 0,done = 0;                                                        // Queued up to here
static bool drawing = false;                                                        // This frame is being drawn
static bool redraw = true,redrawFrame = false;

static uint16_t *colours = NULL;                                                    // The palettes, as the drawing has them
static uint32_t rgb[512];                                                           // As the display has them, $RRGGBB
static uint16_t half[WIDTH * 2];                                                    // The line : 9 bit colours

void NXRedrawAll(void) { redraw = true; }

/**
 * @brief      The rest of an 8 bit colour is the OR of its blue bits.
 */
static inline int _Nine(int v) { return (v << 1) | ((v & 3) ? 1 : 0); }

void NXSetBorder(uint8_t colour) { }                                                // (nx.portFE has it.)
void NXVideoRegister(uint8_t reg) { }                                               // (All are copied as it draws.)

// *******************************************************************************************
//
//                                          The ULA
//
// *******************************************************************************************

/**
 * @brief      Which of the palette's entries a pixel is.
 *
 * @param[in]  j          The registers
 * @param[in]  attribute  Its attribute
 * @param[in]  ink        It is set
 * @param[in]  border     It is in the border
 *
 * @return     0-255, or -1 for the fallback colour (ULANext, in some formats)
 */
static inline int _Entry(const VIDEOJOB *j,int attribute,bool ink,bool border) {
    if (j->control & 1) {                                                           // ULANext
        int format = j->format;
        if (border) return (format == 0xFF) ? -1 : 0x80 | ((attribute >> 3) & 7);
        if (ink) return attribute & format;
        if (format == 0xFF || (format & (format + 1)) != 0 || format == 0) return -1;
        return 0x80 | (attribute >> __builtin_popcount(format));
    }
    int colour = ink ? attribute & 7 : (attribute >> 3) & 7;
    if (j->ulaControl & 8) return 0xC0 | ((attribute & 0xC0) >> 2) | (((j->mode & 4) || !ink) ? 8 : 0) | colour;
    return (ink ? 0 : 16) | ((attribute & 0x40) >> 3) | colour;
}

/**
 * @brief      The colour of a pixel, with the fallback colour if it is transparent.
 */
static inline uint16_t _Colour(const VIDEOJOB *j,int attribute,bool ink,bool border) {
    const int entry = _Entry(j,attribute,ink,border),fallback = _Nine(j->fallback);
    if (entry < 0 || (j->ulaControl & 0x80)) return fallback;
    const int colour = colours[((j->control & 2) ? 0x400 : 0) + entry] & 0x1FF;
    return ((colour >> 1) == j->transparent) ? fallback : colour;
}

/**
 * @brief      Draw some of a line of the ULA.
 */
static void KEEPINRAM(_DrawULA)(const VIDEOJOB *j) {
    const int from = j->from * 2,to = j->to * 2,screenY = j->line - BORDER;
    const uint16_t border = _Colour(j,j->border,false,true);
    if (screenY < 0 || screenY >= 192) {
        for (int x = from;x < to;x++) half[x] = border;
        return;
    }
    const int left = BORDER * 2,right = left + 512;
    for (int x = from;x < to && x < left;x++) half[x] = border;
    for (int x = (from > right) ? from : right;x < to;x++) half[x] = border;

    const bool hires = (j->mode & 4) != 0;
    const bool flash = j->flash && !(j->control & 1) && !(j->ulaControl & 8);
    const int scroll = j->scroll * 2 + ((j->ulaControl & 4) ? 1 : 0);               // In half pixels
    int x = (from > left) ? from : left;
    const int end = (to < right) ? to : right,first = x;
    while (x < end) {                                                               // A byte at a time, or what is wanted of it
        const int at = (x - left + scroll) & 511,column = at >> 4;
        int bits,attribute,n;
        if (hires) {                                                                // Bytes from each half in turn
            bits = ((at & 8) ? j->attributes : j->pixels)[column] << (at & 7);
            attribute = j->border;n = 8 - (at & 7);
        } else {
            bits = j->pixels[column];attribute = j->attributes[column];n = 16 - (at & 15);
            if (flash && (attribute & 0x80)) bits ^= 0xFF;
        }
        const uint16_t ink = _Colour(j,attribute,true,false),paper = _Colour(j,attribute,false,false);
        if (n > end - x) n = end - x;
        uint16_t *p = half + x;
        x += n;
        if (hires) { for (;n > 0;n--,bits <<= 1) *p++ = (bits & 0x80) ? ink : paper;continue; }
        if (n == 16) {
            uint32_t *w = (uint32_t *)p;                                            // Two halves at once
            const uint32_t ink2 = ink * 0x10001u,paper2 = paper * 0x10001u;
            for (int i = 0;i < 8;i++) w[i] = (bits & (0x80 >> i)) ? ink2 : paper2;
            continue;
        }
        for (int i = at & 15;n > 0;n--,i++) *p++ = (bits & (0x80 >> (i >> 1))) ? ink : paper;
    }
    const uint8_t *clip = j->clip;
    if (clip[0] == 0 && clip[1] == 255 && screenY >= clip[2] && screenY <= clip[3]) return;
    const uint16_t fallback = _Nine(j->fallback);
    const bool all = screenY < clip[2] || screenY > clip[3];
    for (int x = first;x < end;x++) {
        const int pixel = (x - left) >> 1;
        if (all || pixel < clip[0] || pixel > clip[1]) half[x] = fallback;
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
static void KEEPINRAM(_ShowLine)(int line,bool always) {
    static uint32_t shown[SHOWN];                                                   // A hash of each
    if (line < 0 || line >= SHOWN) return;
    const uint32_t *w = (const uint32_t *)half;
    uint32_t h1 = 2166136261u,h2 = 0x811C9DC5u ^ 0x5A5A;                            // In two halves, so the multiplies overlap
    for (int i = 0;i < WIDTH;i += 2) {
        h1 = (h1 ^ w[i]) * 16777619u;h1 ^= h1 >> 15;
        h2 = (h2 ^ w[i + 1]) * 16777619u;h2 ^= h2 >> 15;
    }
    const uint32_t hash = (h1 ^ (h2 * 0x9E3779B1u)) | 1;
    if (!always && shown[line] == hash) return;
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
 * @brief      Do a job from the queue.
 */
static void KEEPINRAM(_Do)(const VIDEOJOB *j) {
    if (j->type == JOB_COLOUR) { colours[j->entry] = j->value;return; }
    if (j->to > j->from) _DrawULA(j);
    if (j->last) _ShowLine(j->line - FIRST_SHOWN,j->redraw);
}

// *******************************************************************************************
//
//                                          The queue
//
// *******************************************************************************************

#ifdef RUNTIME

static VIDEOJOB only;
static VIDEOJOB *_NextJob(void) { return &only; }
static void _Queue(void) { _Do(&only); }
static bool _QueueInitialise(void) { return true; }

#else

#define JOBS            (512)                                                       // (A power of 2)
#define VIDEO_CORE      (1)
#define VIDEO_PRIORITY  (3)                                                         // Below the sound's and USB's

static VIDEOJOB *jobs = NULL;
static uint32_t added = 0,taken = 0;                                                // Ever
static bool sleeping = false;
static TaskHandle_t task = NULL;

#define GET(v)      __atomic_load_n(&(v),__ATOMIC_SEQ_CST)
#define SET(v,n)    __atomic_store_n(&(v),n,__ATOMIC_SEQ_CST)

static void KEEPINRAM(_Task)(void *arg) {
    while (true) {
        while (taken != GET(added)) {
            _Do(&jobs[taken % JOBS]);
            SET(taken,taken + 1);
        }
        SET(sleeping,true);                                                         // None : sleep, unless one came just now
        if (taken == GET(added)) ulTaskNotifyTake(pdTRUE,portMAX_DELAY);
        SET(sleeping,false);
    }
}

/**
 * @brief      The next job to fill in : waits for room.
 */
static VIDEOJOB *KEEPINRAM(_NextJob)(void) {
    while (added - GET(taken) >= JOBS) { }
    return &jobs[added % JOBS];
}

static void KEEPINRAM(_Queue)(void) {
    SET(added,added + 1);
    if (GET(sleeping)) xTaskNotifyGive(task);
}

/**
 * @brief      Wait until everything queued is drawn : the frame buffer is wanted.
 */
static void _WaitForAll(void) {
    if (xTaskGetCurrentTaskHandle() == task) return;                                // (It is the drawing that wants it.)
    while (GET(taken) != GET(added)) vTaskDelay(1);
}

static bool _QueueInitialise(void) {
    jobs = heap_caps_calloc(JOBS,sizeof(VIDEOJOB),MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
    if (jobs == NULL) return false;
    xTaskCreatePinnedToCore(_Task,"video",4096,NULL,VIDEO_PRIORITY,&task,VIDEO_CORE);
    DSPSetWait(_WaitForAll);
    return true;
}

#endif

/**
 * @brief      Start the video.
 *
 * @return     false if there is no memory.
 */
bool NXVideoInitialise(void) {
    for (int i = 0;i < 512;i++) rgb[i] = ((i >> 6) * 255 / 7) << 16 | (((i >> 3) & 7) * 255 / 7) << 8 | ((i & 7) * 255 / 7);
    colours = calloc(8 * 256,sizeof(uint16_t));
    return colours != NULL && _QueueInitialise();
}

void KEEPINRAM(NXSetColour)(int palette,int index,int value) {
    if (nx.palette[palette][index] == value) return;
    NXVideoSync();
    nx.palette[palette][index] = value;
    VIDEOJOB *j = _NextJob();
    j->type = JOB_COLOUR;j->entry = palette * 256 + index;j->value = value;
    _Queue();
}

/**
 * @brief      Queue part of a line.
 */
static void KEEPINRAM(_QueuePart)(int line,int from,int to,bool last) {
    VIDEOJOB *j = _NextJob();
    const bool shadow = (nx.port7FFD & 8) != 0;
    const int screenY = line - BORDER;
    j->type = JOB_DRAW;j->line = line;j->from = from;j->to = to;j->last = last;
    j->control = nx.nr[0x43];j->format = nx.nr[0x42];j->ulaControl = nx.nr[0x68];
    j->transparent = nx.nr[0x14];j->fallback = nx.nr[0x4A];j->scroll = nx.nr[0x26];
    memcpy(j->clip,nx.clip[2],4);
    j->mode = shadow ? 0 : nx.portFF & 7;                                           // The Timex modes
    j->border = (j->mode & 4) ? 0x40 | (~nx.portFF & 0x38) | ((nx.portFF >> 3) & 7) : (nx.portFE & 7) * 9;
    j->flash = (nx.frameCount & 16) != 0;j->redraw = redrawFrame;
    if (screenY >= 0 && screenY < 192 && to > from) {
        const uint8_t *memory = shadow ? nx.bank7 : nx.bank5;
        int y = screenY + nx.nr[0x27];                                              // Scrolled, in 192 lines
        if (y >= 384) y -= 384; else if (y >= 192) y -= 192;
        const int address = ((y & 0xC0) << 5) | ((y & 7) << 8) | ((y & 0x38) << 2),second = (j->mode & 1) ? 0x2000 : 0;
        memcpy(j->pixels,memory + second + address,32);
        memcpy(j->attributes,memory + ((j->mode & 2) ? 0x2000 + address : second + 0x1800 + ((y >> 3) << 5)),32);
    }
    _Queue();
}

/**
 * @brief      Draw up to where the beam is, as something is about to change.
 */
void KEEPINRAM(NXVideoSync)(void) {
    if (!drawing) return;
    const int width = nx.frame->lineTicks / NX_TICKS_PER_PIXEL;
    const int now = NXTime() / NX_TICKS_PER_PIXEL + LEAD;
    const int nowRow = now / width,nowX = now % width;
    while (row < LINES && row <= nowRow) {
        const bool last = row < nowRow;
        const int to = (last || nowX > WIDTH) ? WIDTH : nowX;
        if (last || to > done) _QueuePart(row,done,to,last);
        if (!last) { if (to > done) done = to;break; }
        row++;done = 0;
    }
}

void NXStartFrame(bool draw) {
    static bool looked = false,there = false;                                       // (Asked for once : it waits, and
    if (!looked) { looked = true;there = DSPGetFrameBuffer() != NULL; }             // empties the cache, on the board.)
    drawing = draw && there;row = done = 0;
    redrawFrame = redraw;
    if (drawing) redraw = false;
}

void KEEPINRAM(NXEndLine)(int line) { if (row <= line) NXVideoSync(); }

void NXEndFrame(void) { drawing = false; }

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
