// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      next_sound.c
//      Purpose :   Sound : the beeper.
//      Date :      23rd December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      What is heard is worked out as the machine runs : a change fills in the samples up to when it
//      happened, and each is the average level over its time. The sound task takes them from a queue.
//

#include "next_module_local.h"
#include "next_devices.h"
#include "sound_module.h"

#define QUEUE_SIZE      (8192)                                                      // Pairs of samples, a power of 2
#define SPEAKER         (8000)
#define MIC             (1500)

static int16_t queue[QUEUE_SIZE][2];
static uint32_t added = 0,taken = 0;                                                // Ever
static int level = 0;                                                               // Of it all now
static int heardTo = 0;                                                             // Ticks in this frame
static int64_t sum = 0;                                                             // Of the sample being made : level x time
static int timeIn = 0;                                                              // Its time so far, ticks x the frequency
static int frequency = 0;

/**
 * @brief      Make the samples up to a time.
 */
static void KEEPINRAM(_HearUntil)(int time) {
    const int whole = NX_CLOCK_MHZ * 1000000;
    if (frequency == 0) frequency = SNDGetSampleFrequency();
    if (frequency <= 0) { heardTo = time;return; }
    int64_t left = (int64_t)(time - heardTo) * frequency;                           // Scaled, a sample is a second's ticks.
    heardTo = time;
    while (left > 0) {
        int part = (left < whole - timeIn) ? left : whole - timeIn;
        sum += (int64_t)level * part;timeIn += part;left -= part;
        if (timeIn < whole) break;
        if (added - __atomic_load_n(&taken,__ATOMIC_ACQUIRE) < QUEUE_SIZE) {        // (Full, when faster than real : dropped)
            int16_t *s = queue[added % QUEUE_SIZE];
            s[0] = s[1] = sum / whole;
            __atomic_store_n(&added,added + 1,__ATOMIC_RELEASE);
        }
        sum = 0;timeIn = 0;
    }
}

/**
 * @brief      Port $FE has been written.
 */
void KEEPINRAM(NXBeeper)(uint8_t data) {
    int now = ((nx.nr[0x08] & 0x10) && (data & 0x10)) ? SPEAKER : 0;
    if (data & 8) now += MIC;
    if (now == level) return;
    _HearUntil(NXTime());
    level = now;
}

/**
 * @brief      The frame is over.
 *
 * @param[in]  ticks  How long it was
 */
void NXSoundEndFrame(int ticks) { _HearUntil(ticks);heardTo = 0; }

/**
 * @brief      Give the sound task some samples. If there aren't enough the last goes on, and it waits
 *             for a few, so that it isn't always running out.
 */
static void _Source(int16_t *stereo,int frames) {
    static int16_t last[2];
    static bool waiting = true;
    uint32_t ready = __atomic_load_n(&added,__ATOMIC_ACQUIRE) - taken;
    if (waiting && ready >= (uint32_t)frames + 1024) waiting = false;
    for (int i = 0;i < frames;i++) {
        if (!waiting && ready == 0) waiting = true;
        if (!waiting) {
            last[0] = queue[taken % QUEUE_SIZE][0];last[1] = queue[taken % QUEUE_SIZE][1];
            __atomic_store_n(&taken,taken + 1,__ATOMIC_RELEASE);
            ready--;
        }
        stereo[i * 2] = last[0];stereo[i * 2 + 1] = last[1];
    }
}

void NXSoundInitialise(void) { SNDSetSource(_Source); }
void NXSoundChanged(void) { }
