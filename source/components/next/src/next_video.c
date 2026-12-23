// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      next_video.c
//      Purpose :   The picture : queueing it as the machine runs, and putting it on the display.
//      Date :      23rd December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      The picture is 320 x 256, the ULA's 256 x 192 in the middle. 240 lines of it fill the display,
//      each pixel 3 x 3. A line is made (next_layers.c) as 640 half pixels, as some modes have those.
//
//      It is drawn as the beam gets there : anything about to change what is seen calls NXVideoSync()
//      first, which queues a part of a line up to now, with a copy of the registers and of the bytes
//      the ULA would have read. On the board core 1 draws from that, while the Z80 carries on. The PC
//      draws it at once. Changes to colours and sprites are queued too, to be done between the same
//      two parts.
//

#include <string.h>
#include <stdlib.h>
#include "next_video.h"
#include "display_module.h"
#ifndef RUNTIME
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_heap_caps.h"
#endif

#define WIDTH           PICTURE_WIDTH
#define LINES           PICTURE_LINES
#define BORDER          PICTURE_BORDER
#define FIRST_SHOWN     (8)                                                         // The display has 240 of the 256
#define SHOWN           (240)
#define LEAD            (20)                                                        // The left of the picture is this many
                                                                                    // pixels before a line's time starts.
static int row = 0,done = 0;                                                        // Queued up to here
static bool drawing = false;                                                        // This frame is being drawn
static bool redraw = true,redrawFrame = false;

static uint32_t rgb[512];                                                           // As the display has them, $RRGGBB
static uint16_t half[WIDTH * 2] __attribute__((aligned(4)));                        // The line : 9 bit colours

void NXRedrawAll(void) { redraw = true; }

void NXSetBorder(uint8_t colour) { }                                                // (nx.portFE has it.)
void NXVideoRegister(uint8_t reg) { }                                               // (All are copied as it draws.)

// *******************************************************************************************
//
//                                          The display
//
// *******************************************************************************************

static bool wide = false;                                                           // Fill the display, not in proportion

bool NXGetWide(void) { return wide; }
void NXSetWide(bool on) { wide = on;NXRedrawAll(); }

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
    if (wide) {                                                                     // Each half is two
        p = buffer;
        for (int i = 0;i < WIDTH * 2;i++,p += 6) {
            const uint32_t c = rgb[half[i]];
            p[0] = p[3] = c;p[1] = p[4] = c >> 8;p[2] = p[5] = c >> 16;
        }
        DSPRowOutput(buffer,0,DSP_STRIDE,line * 3,3);
        return;
    }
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
    if (!j->draw) return;
    if (j->to > j->from) NXDrawPart(j,half);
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
bool NXVideoReady(void) { return true; }

void NXVideoWrite(int what,int where,int value) {
    NXVideoSync();
    NXDrawWrite(((uint32_t)what << 30) | (where << 16) | (value & 0xFFFF));
}

#else

#define JOBS            (256)                                                       // (A power of 2)
#define VIDEO_CORE      (1)
#define VIDEO_PRIORITY  (3)                                                         // Below the sound's and USB's

#define WRITES          (4096)

static VIDEOJOB *jobs = NULL;
static uint32_t *writes = NULL;                                                     // Done in order, before the jobs after them
static uint32_t written = 0,applied = 0;                                            // Ever
static uint32_t added = 0,taken = 0;                                                // Ever
static bool sleeping = false;
static TaskHandle_t task = NULL;

#define GET(v)      __atomic_load_n(&(v),__ATOMIC_SEQ_CST)
#define SET(v,n)    __atomic_store_n(&(v),n,__ATOMIC_SEQ_CST)

static void KEEPINRAM(_Task)(void *arg) {
    while (true) {
        while (taken != GET(added)) {
            const VIDEOJOB *j = &jobs[taken % JOBS];
            while (applied != j->writesTo) { NXDrawWrite(writes[applied % WRITES]);SET(applied,applied + 1); }
            _Do(j);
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
    jobs[added % JOBS].writesTo = written;
    SET(added,added + 1);
    if (GET(sleeping)) xTaskNotifyGive(task);
}

/**
 * @brief      Queue a change to the colours or sprites.
 */
void KEEPINRAM(NXVideoWrite)(int what,int where,int value) {
    NXVideoSync();
    if (written - GET(applied) >= WRITES) {                                         // Full : have some done
        _NextJob()->draw = false;_Queue();
        while (written - GET(applied) >= WRITES) { }
    }
    writes[written++ % WRITES] = ((uint32_t)what << 30) | (where << 16) | (value & 0xFFFF);
}

bool KEEPINRAM(NXVideoReady)(void) { return GET(taken) == GET(added); }

/**
 * @brief      Wait until everything queued is drawn : the frame buffer is wanted.
 */
static void _WaitForAll(void) {
    if (xTaskGetCurrentTaskHandle() == task) return;                                // (It is the drawing that wants it.)
    while (GET(taken) != GET(added)) vTaskDelay(1);
}

static bool _QueueInitialise(void) {
    jobs = heap_caps_calloc(JOBS,sizeof(VIDEOJOB),MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
    writes = heap_caps_malloc(WRITES * sizeof(uint32_t),MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
    if (jobs == NULL || writes == NULL) return false;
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
    return NXLayersInitialise() && _QueueInitialise();
}

void KEEPINRAM(NXSetColour)(int palette,int index,int value) {
    if (nx.palette[palette][index] == value) return;
    nx.palette[palette][index] = value;
    NXVideoWrite(WRITE_COLOUR,palette * 256 + index,value);
}

/**
 * @brief      Queue part of a line.
 */
static void KEEPINRAM(_QueuePart)(int line,int from,int to,bool last) {
    VIDEOJOB *j = _NextJob();
    const bool shadow = (nx.port7FFD & 8) != 0;
    const int screenY = line - BORDER;
    j->draw = true;j->line = line;j->from = from;j->to = to;j->last = last;
    memcpy(j->nr,nx.nr + FIRST_REG,sizeof(j->nr));
    memcpy(j->clip,nx.clip,sizeof(j->clip));
    j->layer2 = (nx.port123B & 2) != 0;j->lineTicks = nx.frame->lineTicks;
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
