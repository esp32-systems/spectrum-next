// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      next_run.c
//      Purpose :   The Next in real time : its speed, pausing, and what it is doing.
//      Date :      23rd December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************

#include "next_module_local.h"
#include "next_devices.h"
#include "sound_module.h"
#include "commit.h"                                                                 // BUILD_COMMIT (made by the build)
#ifdef CPU_DEBUGGER
#include "z80_debugger.h"
#endif

#define SEEN_US         (16000)                                                     // Faster than real, a frame is only
                                                                                    // drawn this often.

#define LATE_US         (32000)                                                     // and this often when it is late

static int speed = 1;                                                               // Times real speed, 0 for flat out
static bool paused = false;
static uint32_t framesLeft = 0;                                                     // Paused, but run these first.
static bool drawNext = false;                                                       // Whatever else, draw the next.
static uint64_t startTime = 0,ticksSince = 0;                                       // The next frame is due at the start + these.
static NXSTATISTICS statistics;

/**
 * @brief      Start timing again from now, as the speed has changed or it was stopped.
 */
static void _StartAgain(void) {
    startTime = COMClockMicroseconds();ticksSince = 0;
}

/**
 * @brief      Set the speed.
 *
 * @param[in]  times  Times real speed, 0 for flat out
 */
void NXSetSpeed(int times) {
    speed = (times < 0) ? 0 : (times > NX_MAX_SPEED) ? NX_MAX_SPEED : times;
    _StartAgain();
}

int NXGetSpeed(void) { return speed; }

/**
 * @brief      Stop the machine and its sound, or start them again.
 */
void NXPause(bool on) {
    paused = on;framesLeft = 0;
    SNDMute(on);
    _StartAgain();
}

bool NXIsPaused(void) { return paused; }

/**
 * @brief      Run some frames, then pause.
 */
void NXRunFrames(uint32_t frames) {
    NXPause(true);
    framesLeft = frames;
}

uint32_t NXFramesLeft(void) { return framesLeft; }

/**
 * @brief      Draw the next frame, even if there isn't time (for a picture of it).
 */
void NXDrawNextFrame(void) { drawNext = true;NXRedrawAll(); }

const char *NXBuildCommit(void) { return BUILD_COMMIT; }
const NXSTATISTICS *NXGetStatistics(void) { return &statistics; }

/**
 * @brief      Run a frame if it is time for one. Call it all the time.
 *
 * @return     true if it did.
 */
bool KEEPINRAM(NXUpdate)(void) {
    static uint64_t lastDrawn = 0;
    if (paused && framesLeft == 0) return false;
    static bool wasLoading = false;
    const bool isLoading = NXTapeIsFast() && NXTapeIsLoading();                     // Then it is flat out
    if (wasLoading && !isLoading) _StartAgain();
    wasLoading = isLoading;
    const int times = isLoading ? 0 : speed;
    const int frameTicks = NXFrameTicks();                                          // (It can change : 50 or 60Hz.)
    const uint64_t frameTime = frameTicks / NX_CLOCK_MHZ;
    uint64_t now = COMClockMicroseconds();
    bool draw = true;
    if (times != 0) {
        uint64_t due = startTime + ticksSince / (NX_CLOCK_MHZ * times);
        if (now < due) return false;
        if (now - due > frameTime * 10) { _StartAgain();due = now; }                // Far too late : start again from here.
        draw = now - due < frameTime;                                               // A frame late : don't draw this one, but
        if (now - lastDrawn >= LATE_US) draw = true;                                // always show some.
    }
    if (times != 1) draw = now - lastDrawn >= SEEN_US;
    if (!NXVideoReady()) draw = false;                                              // The machine never waits for the picture
    if (drawNext) { drawNext = false;draw = true; }
    #ifdef CPU_DEBUGGER
    static bool wasShowing = false;                                                 // The debugger's screen is on the display :
    bool showing = DBGIsShowing();                                                  // don't draw over it, and draw everything
    if (showing) draw = false;                                                      // when it goes.
    if (wasShowing && !showing) NXRedrawAll();
    wasShowing = showing;
    #endif
    if (draw) {                                                                     // At other speeds count from when it was due,
        bool onTime = (times != 1 && now - lastDrawn < SEEN_US * 2);                // or long frames are shown too seldom.
        lastDrawn = onTime ? lastDrawn + SEEN_US : now;
        statistics.drawn++;
    }
    NXRunFrame(draw);
    ticksSince += frameTicks;
    statistics.frames++;
    int taken = COMClockMicroseconds() - now;
    statistics.busy += taken;
    if (framesLeft != 0) framesLeft--;
    return true;
}

/**
 * @brief      Count T-states run (the machine calls this).
 */
void KEEPINRAM(NXCountCycles)(int cycles) { statistics.cycles += cycles; }
