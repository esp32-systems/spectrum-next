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
//      each pixel 3 x 3. A line is made (next_layers.c) as 320 pixels, or 640 halves if anything in it has those.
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
static void _DrawToBeam(bool whole);
static bool drawing = false;                                                        // This frame is being drawn
static bool redraw = true,redrawFrame = false;

static uint32_t rgb[512];                                                           // As the display has them, $RRGGBB
static uint16_t pixels[WIDTH * 2] __attribute__((aligned(4)));                      // The line : 9 bit colours
static int halves = 0;                                                              // 1 if it is in halves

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

#define MIDDLE(a,b)     ((a) == (b) ? (a) : (((a) & 0xFEFEFE) >> 1) + (((b) & 0xFEFEFE) >> 1))

/**
 * @brief      Put the line on the display's row : 960 of its pixels, 3 bytes each.
 *
 * @param      p     Where, a multiple of 4
 */
static void KEEPINRAM(_Convert)(uint8_t *p) {
    uint32_t *w = (uint32_t *)p;
    if (halves) {                                                                   // Two halves are three : the middle is both
        for (int i = 0;i < WIDTH * 2;i += 8,w += 9) {
            uint32_t a = rgb[pixels[i]],b = rgb[pixels[i + 1]],m = MIDDLE(a,b);     // 4 pixels, 12 of the display's
            uint32_t c = rgb[pixels[i + 2]],d = rgb[pixels[i + 3]];
            w[0] = a | (m << 24);w[1] = (m >> 8) | (b << 16);w[2] = (b >> 16) | (c << 8);
            m = MIDDLE(c,d);a = rgb[pixels[i + 4]];b = rgb[pixels[i + 5]];
            w[3] = m | (d << 24);w[4] = (d >> 8) | (a << 16);
            m = MIDDLE(a,b);c = rgb[pixels[i + 6]];d = rgb[pixels[i + 7]];
            w[5] = (a >> 16) | (m << 8);w[6] = b | (c << 24);
            m = MIDDLE(c,d);
            w[7] = (c >> 8) | (m << 16);w[8] = (m >> 16) | (d << 8);
        }
        return;
    }
    for (int i = 0;i < WIDTH;i += 4,w += 9) {                                       // 4 pixels, each three times
        const uint32_t a = rgb[pixels[i]],b = rgb[pixels[i + 1]],c = rgb[pixels[i + 2]],d = rgb[pixels[i + 3]];
        w[0] = a | (a << 24);w[1] = (a >> 8) | (a << 16);w[2] = (a >> 16) | (b << 8);
        w[3] = b | (b << 24);w[4] = (b >> 8) | (c << 16);w[5] = (c >> 16) | (c << 8);
        w[6] = c | (d << 24);w[7] = (d >> 8) | (d << 16);w[8] = (d >> 16) | (d << 8);
    }
}

/**
 * @brief      Show the line, if it is not what is already there.
 *
 * @param[in]  line    Which, of the display's 240
 * @param[in]  always  Even if it's the same
 */
static void KEEPINRAM(_ShowLine)(int line,bool always) {
    static uint32_t shown[SHOWN];                                                   // A hash of each
    if (line < 0 || line >= SHOWN) return;
    const uint32_t *w = (const uint32_t *)pixels;
    uint32_t h1 = 2166136261u + halves,h2 = 0x811C9DC5u ^ 0x5A5A;                   // In two halves, so the multiplies overlap
    for (int i = 0;i < (WIDTH / 2) << halves;i += 2) {
        h1 = (h1 ^ w[i]) * 16777619u;h1 ^= h1 >> 15;
        h2 = (h2 ^ w[i + 1]) * 16777619u;h2 ^= h2 >> 15;
    }
    const uint32_t hash = (h1 ^ (h2 * 0x9E3779B1u)) | 1;
    if (!always && shown[line] == hash) return;
    shown[line] = hash;
    uint8_t *buffer = DSPRowBuffer();
    const int edge = wide ? 0 : (DSP_WIDTH - WIDTH * 3) / 2 * DSP_BYTES_PER_PIXEL;  // (The edges are made black.)
    if (wide) {                                                                     // Each half is two
        uint32_t *w = (uint32_t *)buffer;                                           // (Words : it isn't cached.)
        for (int i = 0;i < WIDTH * 2;i += 2,w += 3) {
            const uint32_t a = rgb[pixels[halves ? i : i >> 1]],b = rgb[pixels[halves ? i + 1 : i >> 1]];
            w[0] = a | (a << 24);w[1] = (a >> 8) | (b << 16);w[2] = (b >> 16) | (b << 8);
        }
    } else {
        memset(buffer,0,edge);memset(buffer + DSP_STRIDE - edge,0,edge);
        _Convert(buffer + edge);
    }
    DSPRowOutput(buffer,0,DSP_STRIDE,line * 3,3);
}

/**
 * @brief      Do a job from the queue. A line is made of halves from the first part that needs them.
 */
static void KEEPINRAM(_Do)(const VIDEOJOB *j) {
    if (!j->draw) return;
    if (j->from == 0) halves = 0;
    if (j->to > j->from) {
        if (!halves && NXDrawNeedsHalves(j)) {
            halves = 1;
            for (int x = j->from - 1;x >= 0;x--) pixels[x * 2] = pixels[x * 2 + 1] = pixels[x];
        }
        NXDrawPart(j,pixels,halves);
    }
    if (j->last) _ShowLine(j->line - FIRST_SHOWN,j->redraw);
}

// *******************************************************************************************
//
//                                          The queue
//
// *******************************************************************************************

static uint32_t stateNow = 0;                                                       // The last copy of the registers, ever

#ifdef RUNTIME

static VIDEOJOB only;
static VIDEOJOB *_NextJob(void) { return &only; }
static void _Queue(void) { _Do(&only); }
#define STATES          (1)
#define _WaitForState(n) { }
static bool _QueueInitialise(void) { return true; }
bool NXVideoReady(void) { return true; }

void NXVideoWrite(int what,int where,int value) {
    _DrawToBeam(what != WRITE_COLOUR);                                              // (Sprites are done a line at a time.)
    NXDrawWrite(((uint32_t)what << 30) | (where << 16) | (value & 0xFFFF));
}

#else

#define JOBS            (1024)                                                      // (A power of 2.) More than a frame's, so the
                                                                                    // machine doesn't wait for a slow one.
#define STATES          (128)                                                       // Copies of the registers : most jobs share.
#define VIDEO_CORE      (1)
#define VIDEO_PRIORITY  (3)                                                         // Below the sound's and USB's

#define WRITES          (4096)
#define WAKE_AT         (12)                                                        // Waking the task costs more than queuing a job.

#define JOBS_IN_BLOCK   (256)                                                       // (There isn't one piece of memory for all.)
#define JOB(n)          (&jobs[((n) % JOBS) / JOBS_IN_BLOCK][(n) % JOBS_IN_BLOCK])

static VIDEOJOB *jobs[JOBS / JOBS_IN_BLOCK];
static uint32_t *writes = NULL;                                                     // Done in order, before the jobs after them
static uint32_t written = 0,applied = 0;                                            // Ever
static uint32_t added = 0,taken = 0;                                                // Ever
static uint32_t statesDone = 0;                                                     // Those before this one aren't needed.
static bool sleeping = false;
static TaskHandle_t task = NULL;

#define GET(v)      __atomic_load_n(&(v),__ATOMIC_SEQ_CST)
#define SET(v,n)    __atomic_store_n(&(v),n,__ATOMIC_SEQ_CST)

static void KEEPINRAM(_Task)(void *arg) {
    while (true) {
        while (taken != GET(added)) {
            const VIDEOJOB *j = JOB(taken);
            while (applied != j->writesTo) { NXDrawWrite(writes[applied % WRITES]);SET(applied,applied + 1); }
            _Do(j);
            SET(statesDone,j->stateNumber);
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
    return JOB(added);
}

static void KEEPINRAM(_Wake)(void) { if (GET(sleeping)) xTaskNotifyGive(task); }

static void KEEPINRAM(_WaitForState)(uint32_t number) {                             // Until its place is free
    if (number - GET(statesDone) < STATES) return;
    _Wake();
    while (number - GET(statesDone) >= STATES) { }
}

static void KEEPINRAM(_Queue)(void) {
    VIDEOJOB *j = JOB(added);
    const bool now = !j->draw || (j->line == LINES - 1 && j->last);
    j->writesTo = written;j->stateNumber = stateNow;
    SET(added,added + 1);
    if (now || added - GET(taken) >= WAKE_AT) _Wake();
}

/**
 * @brief      Queue a change to the colours or sprites.
 */
void KEEPINRAM(NXVideoWrite)(int what,int where,int value) {
    _DrawToBeam(what != WRITE_COLOUR);                                              // (Sprites are done a line at a time.)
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
    _Wake();
    while (GET(taken) != GET(added)) vTaskDelay(1);
}

static bool _QueueInitialise(void) {
    for (int i = 0;i < JOBS / JOBS_IN_BLOCK;i++) {
        jobs[i] = heap_caps_calloc(JOBS_IN_BLOCK,sizeof(VIDEOJOB),MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
        if (jobs[i] == NULL) return false;
    }
    writes = heap_caps_malloc(WRITES * sizeof(uint32_t),MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
    if (writes == NULL) return false;
    xTaskCreatePinnedToCore(_Task,"video",4096,NULL,VIDEO_PRIORITY,&task,VIDEO_CORE);
    DSPSetWait(_WaitForAll);
    return true;
}

#endif

//
//      The registers are only copied when something may have changed one. A job has to keep its copy
//      until it is done.
//

static VIDEOSTATE *states = NULL;
static bool stateChanged = true;
static int nextTime = 0;                                                            // There's nothing more to draw before this.

/**
 * @brief      Start the video.
 *
 * @return     false if there is no memory.
 */
bool NXVideoInitialise(void) {
    for (int i = 0;i < 512;i++) rgb[i] = ((i >> 6) * 255 / 7) << 16 | (((i >> 3) & 7) * 255 / 7) << 8 | ((i & 7) * 255 / 7);
    #ifdef RUNTIME
    states = calloc(STATES,sizeof(VIDEOSTATE));
    #else
    states = heap_caps_calloc(STATES,sizeof(VIDEOSTATE),MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
    #endif
    return states != NULL && NXLayersInitialise() && _QueueInitialise();
}

void KEEPINRAM(NXSetColour)(int palette,int index,int value) {
    if (nx.palette[palette][index] == value) return;
    nx.palette[palette][index] = value;
    NXVideoWrite(WRITE_COLOUR,palette * 256 + index,value);
}

static void KEEPINRAM(_CopyState)(void) {
    stateNow++;
    _WaitForState(stateNow);
    VIDEOSTATE *s = &states[stateNow % STATES];
    stateChanged = false;
    memcpy(s->nr,nx.nr + FIRST_REG,sizeof(s->nr));
    memcpy(s->clip,nx.clip,sizeof(s->clip));
    s->layer2 = (nx.port123B & 2) != 0;s->lineTicks = nx.frame->lineTicks;
    s->mode = (nx.port7FFD & 8) ? 0 : nx.portFF & 7;                                // The Timex modes
    s->border = (s->mode & 4) ? 0x40 | (~nx.portFF & 0x38) | ((nx.portFF >> 3) & 7) : (nx.portFE & 7) * 9;
    s->flash = (nx.frameCount & 16) != 0;
}

/**
 * @brief      Queue part of a line.
 */
static void KEEPINRAM(_QueuePart)(int line,int from,int to,bool last) {
    VIDEOJOB *j = _NextJob();
    const int screenY = line - BORDER;
    if (stateChanged) _CopyState();
    j->state = &states[stateNow % STATES];
    j->draw = true;j->line = line;j->from = from;j->to = to;j->last = last;j->redraw = redrawFrame;
    if (screenY >= 0 && screenY < 192 && to > from) {
        const uint8_t *memory = (nx.port7FFD & 8) ? nx.bank7 : nx.bank5;
        const int mode = j->state->mode;
        int y = screenY + nx.nr[0x27];                                              // Scrolled, in 192 lines
        if (y >= 384) y -= 384; else if (y >= 192) y -= 192;
        const int address = ((y & 0xC0) << 5) | ((y & 7) << 8) | ((y & 0x38) << 2),second = (mode & 1) ? 0x2000 : 0;
        memcpy(j->pixels,memory + second + address,32);
        memcpy(j->attributes,memory + ((mode & 2) ? 0x2000 + address : second + 0x1800 + ((y >> 3) << 5)),32);
    }
    _Queue();
}

/**
 * @brief      Draw up to where the beam is.
 *
 * @param[in]  whole  Whole lines only
 */
static void KEEPINRAM(_DrawToBeam)(bool whole) {
    if (!drawing || row >= LINES) return;
    const int time = NXTime();
    if (time < nextTime) return;
    const int width = nx.frame->lineTicks / NX_TICKS_PER_PIXEL;
    const int now = time / NX_TICKS_PER_PIXEL + LEAD;
    const int nowRow = now / width,nowX = now % width;
    if (whole && row >= nowRow) return;
    while (row < LINES && row <= nowRow) {
        const bool last = row < nowRow;
        if (whole && !last) break;
        const int to = (last || nowX > WIDTH) ? WIDTH : nowX;
        if (last || to > done) _QueuePart(row,done,to,last);
        if (!last) { if (to > done) done = to;break; }
        row++;done = 0;
    }
    nextTime = (row * width + (done == WIDTH ? width : done + 1) - LEAD) * NX_TICKS_PER_PIXEL;
}

/**
 * @brief      One of the registers is about to change.
 */
void KEEPINRAM(NXVideoSync)(void) {
    _DrawToBeam(false);
    stateChanged = true;
}

void NXStartFrame(bool draw) {
    static bool looked = false,there = false;                                       // (Asked for once : it waits, and
    if (!looked) { looked = true;there = DSPGetFrameBuffer() != NULL; }             // empties the cache, on the board.)
    drawing = draw && there;row = done = 0;nextTime = 0;stateChanged = true;
    redrawFrame = redraw;
    if (drawing) redraw = false;
}

void KEEPINRAM(NXEndLine)(int line) { if (row <= line) _DrawToBeam(false); }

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
