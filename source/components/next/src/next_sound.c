// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      next_sound.c
//      Purpose :   Sound : three AY/YMs, four DACs and the beeper.
//      Date :      23rd December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      What is heard is worked out as the machine runs : a change fills in the samples up to when it
//      happened, and each is the average level over its time. The sound task takes them from a queue.
//
//      The chips are as ym2149.vhd has them, and the mixing as turbosound.vhd and audio_mixer.vhd. They
//      count at 1.75MHz / 8. Rather than do each count, it is worked out how many go by before anything
//      that can be heard changes.
//

#include <string.h>
#include "next_module_local.h"
#include "next_devices.h"
#include "sound_module.h"

#define QUEUE_SIZE      (8192)                                                      // Pairs of samples, a power of 2
#define COUNT_TICKS     (128)                                                       // Of 28MHz, in each of the chips' counts
#define HIGHEST         (5)                                                         // A tone of up to this can't be heard (over 21kHz) :
                                                                                    // it is its average.
#define MOST_COUNTS     (1024)                                                      // Looked ahead
#define SCALE           (5)                                                         // The mixer's 0-5998 to 16 bits
#define SPEAKER         (512)
#define MIC             (128)

typedef struct _PSG {
    uint8_t r[16];
    uint8_t address;                                                                // 5 bits
    uint8_t pan;                                                                    // Bit 1 left, 0 right
    int tone[3],noise,envelope;                                                     // The counters
    bool high[3],noiseHalf;                                                         // (The noise counts every second one.)
    uint32_t shift;                                                                 // The noise, 17 bits
    int volume;                                                                     // The envelope's, 0-31
    bool up,held;
    int left,right;                                                                 // What it sounds like now,
    int same;                                                                       // for this many counts,
    int waiting;                                                                    // of which these have gone, but aren't done
} PSG;

static PSG psg[3];
static int selectedChip = 0;
static uint8_t dac[4] = { 0x80,0x80,0x80,0x80 };                                    // A and B are left, C and D right

static int16_t queue[QUEUE_SIZE][2];
static uint32_t added = 0,taken = 0;                                                // Ever
static int levels[2];                                                               // Of it all now
static bool levelsKnown = false;
static int heardTo = 0;                                                             // Ticks in this frame
static int countedTo = 0;                                                           // The chips' last count that has been done
static int quiet = 0;                                                               // and how many there are to the next change
static int64_t sums[2];                                                             // Of the sample being made : level x time
static int timeIn = 0;                                                              // Its time so far, ticks x the frequency
static int frequency = 0;
static void (*capture)(int16_t left,int16_t right) = NULL;

// *******************************************************************************************
//
//                                          The chips
//
// *******************************************************************************************

static const uint8_t volumesAY[16] = {
    0x00,0x03,0x04,0x06,0x0A,0x0F,0x15,0x22,0x28,0x41,0x5B,0x72,0x90,0xB5,0xD7,0xFF
};
static const uint8_t volumesYM[32] = {
    0x00,0x01,0x01,0x02,0x02,0x03,0x03,0x04,0x06,0x07,0x09,0x0A,0x0C,0x0E,0x11,0x13,
    0x17,0x1B,0x20,0x25,0x2C,0x35,0x3E,0x47,0x54,0x66,0x77,0x88,0xA1,0xC0,0xE0,0xFF
};

//
//      The counts in half a wave, and so on. 0 is the same as 1.
//
static inline int _Period(int n) { return n < 2 ? 1 : n; }
#define TONE(p,c)       _Period((p)->r[(c) * 2] | (((p)->r[(c) * 2 + 1] & 15) << 8))
#define NOISE(p)        _Period((p)->r[6] & 31)
#define ENVELOPE(p)     _Period((p)->r[11] | ((p)->r[12] << 8))
#define ENDED(p)        ((p)->held && ((p)->r[13] & 11) != 10)                      // The envelope won't change again.

/**
 * @brief      The envelope's next step.
 */
static void KEEPINRAM(_EnvelopeStep)(PSG *p) {
    const int shape = p->r[13],was = p->volume;
    if (!p->held) p->volume = (was + (p->up ? 1 : 31)) & 31;
    if ((shape & 8) == 0) {                                                         // Once, and stop at 0
        if (was == (p->up ? 31 : 1)) p->held = true;
    } else if (shape & 1) {                                                         // Once, and stay there
        if (was == ((shape & 2) ? (p->up ? 31 : 0) : (p->up ? 30 : 1))) p->held = true;
    } else if (shape & 2) {                                                         // Up and down. The ends are two long.
        if (was == (p->up ? 30 : 1)) p->held = true;
        if (was == (p->up ? 31 : 0)) { p->held = false;p->up = !p->up; }
    }
}

/**
 * @brief      Move a counter on.
 *
 * @return     How many times it got to the end
 */
static inline int _Count(int *count,int period,int counts) {
    const int n = (*count >= period ? period - 1 : *count) + counts;                // (It may just have been made shorter.)
    if (n < period) { *count = n;return 0; }
    const int times = n / period;
    *count = n - times * period;
    return times;
}

static void KEEPINRAM(_Advance)(PSG *p,int counts) {
    for (int c = 0;c < 3;c++) if (_Count(&p->tone[c],TONE(p,c),counts) & 1) p->high[c] = !p->high[c];
    const int halves = counts + (p->noiseHalf ? 1 : 0);
    p->noiseHalf = (halves & 1) != 0;
    int n = _Count(&p->noise,NOISE(p),halves >> 1);
    if (n > 0 && p->shift == 0) { p->shift = 0x10000;n--; }                         // (As it is after a reset.)
    for (;n >= 15;n -= 15) p->shift = (p->shift >> 15) | (((p->shift ^ (p->shift >> 2)) & 0x7FFF) << 2);
    if (n > 0) p->shift = (p->shift >> n) | (((p->shift ^ (p->shift >> 2)) & ((1 << n) - 1)) << (17 - n));
    n = _Count(&p->envelope,ENVELOPE(p),counts);
    if (ENDED(p)) return;
    if (n > 128) n = 64 + (n & 63);                                                 // (It repeats every 32 or 64.)
    for (;n > 0;n--) _EnvelopeStep(p);
}

/**
 * @brief      What a chip sounds like now.
 *
 * @param      p     The chip
 * @param[in]  n     Which it is
 *
 * @return     How many counts it will be the same for
 */
static int KEEPINRAM(_Listen)(PSG *p,int n) {
    int same = MOST_COUNTS,out[3];
    const bool ay = (nx.nr[0x06] & 1) != 0;
    bool noise = false,envelope = false;
    for (int c = 0;c < 3;c++) {
        const int v = p->r[8 + c],off = p->r[7] >> c;
        const bool on = (p->high[c] || (off & 1)) && ((p->shift & 1) || (off & 8));
        const int volume = (v & 16) ? p->volume : (v & 15) ? (v & 15) * 2 + 1 : 0;
        const int level = ay ? volumesAY[volume >> 1] : volumesYM[volume];
        const bool tone = (off & 1) == 0,tooHigh = tone && (off & 8) && TONE(p,c) <= HIGHEST;
        out[c] = tooHigh ? level >> 1 : on ? level : 0;
        if ((v & 31) == 0) continue;                                                // Silent, whatever it does
        if (v & 16) envelope = true;
        if ((off & 8) == 0) noise = true;
        if (tone && !tooHigh) { const int left = TONE(p,c) - p->tone[c];if (left < same) same = left; }
    }
    if (noise) {
        const int left = (NOISE(p) - p->noise) * 2 - (p->noiseHalf ? 1 : 0);
        if (left < same) same = left;
    }
    if (envelope && !ENDED(p)) {
        const int left = ENVELOPE(p) - p->envelope;
        if (left < same) same = left;
    }
    const bool mono = (nx.nr[0x09] & (0x20 << n)) != 0,acb = (nx.nr[0x08] & 0x20) != 0;
    const int all = out[0] + out[1] + out[2];
    p->left = !(p->pan & 2) ? 0 : mono ? all : out[0] + out[acb ? 2 : 1];
    p->right = !(p->pan & 1) ? 0 : mono ? all : out[2] + out[1];
    return same < 1 ? 1 : same;
}

static inline bool _IsUsed(int n) { return (nx.nr[0x08] & 2) != 0 || n == selectedChip; }

/**
 * @brief      Bring a chip up to now, and see how long it will be the same for.
 */
static void KEEPINRAM(_CatchUp)(int n) {
    PSG *p = &psg[n];
    if (p->waiting > 0) _Advance(p,p->waiting);
    p->waiting = 0;
    p->same = _IsUsed(n) ? _Listen(p,n) : MOST_COUNTS;
}

/**
 * @brief      Add up what everything sounds like now, and for how long.
 */
static void KEEPINRAM(_AddUp)(void) {
    int common = 0,left = (dac[0] + dac[1]) * 4,right = (dac[2] + dac[3]) * 4;
    if ((nx.nr[0x06] & 0x40) == 0 || (nx.nr[0x08] & 0x10) == 0) {                   // (Or it's only in the Next's own speaker.)
        if (nx.portFE & 0x10) common += SPEAKER;
        if ((nx.portFE & 8) && (nx.nr[0x08] & 1) == 0) common += MIC;
    }
    quiet = MOST_COUNTS;
    for (int n = 0;n < 3;n++) {
        const PSG *p = &psg[n];
        if (p->same - p->waiting < quiet) quiet = p->same - p->waiting;
        if (_IsUsed(n)) { left += p->left;right += p->right; }
    }
    levels[0] = left + common;levels[1] = right + common;
}

/**
 * @brief      The same, after anything has changed.
 */
static void KEEPINRAM(_ListenToAll)(void) {
    for (int n = 0;n < 3;n++) _CatchUp(n);
    _AddUp();
    levelsKnown = true;
}

// *******************************************************************************************
//
//                                          Making samples
//
// *******************************************************************************************

#define PER_SAMPLE  ((uint32_t)((((uint64_t)SCALE << 40) + NX_CLOCK_MHZ * 500000) / (NX_CLOCK_MHZ * 1000000)))

/**
 * @brief      A sample is finished.
 */
static void KEEPINRAM(_AddSample)(void) {
    static int average[2] = { 1024 * SCALE * 256,1024 * SCALE * 256 };              // (It is centred on this, slowly.)
    int16_t out[2];
    for (int i = 0;i < 2;i++) {
        const int now = ((uint64_t)(uint32_t)(sums[i] >> 8) * PER_SAMPLE) >> 32;    // sums * SCALE / a second's ticks
        average[i] += ((now << 8) - average[i]) >> 11;
        const int centred = now - (average[i] >> 8);
        out[i] = (centred > 32767) ? 32767 : (centred < -32768) ? -32768 : centred;
        sums[i] = 0;
    }
    if (capture != NULL) capture(out[0],out[1]);
    if (added - __atomic_load_n(&taken,__ATOMIC_ACQUIRE) >= QUEUE_SIZE) return;     // (Full, when faster than real : dropped)
    int16_t *s = queue[added % QUEUE_SIZE];
    s[0] = out[0];s[1] = out[1];
    __atomic_store_n(&added,added + 1,__ATOMIC_RELEASE);
}

/**
 * @brief      The same levels, for some ticks.
 */
static void KEEPINRAM(_Hold)(int ticks) {
    const int whole = NX_CLOCK_MHZ * 1000000;                                       // Scaled, a sample is a second's ticks.
    int64_t left = (int64_t)ticks * frequency;
    while (left > 0) {
        const int part = (left < whole - timeIn) ? left : whole - timeIn;
        sums[0] += (int64_t)levels[0] * part;sums[1] += (int64_t)levels[1] * part;
        timeIn += part;left -= part;
        if (timeIn < whole) break;
        timeIn = 0;
        _AddSample();
    }
}

/**
 * @brief      Make the samples up to a time.
 */
static void KEEPINRAM(_HearUntil)(int time) {
    if (frequency <= 0) frequency = SNDGetSampleFrequency();
    if (frequency <= 0) frequency = 48000;
    while (heardTo < time) {
        if (!levelsKnown) _ListenToAll();
        const int change = countedTo + quiet * COUNT_TICKS,until = (change < time) ? change : time;
        if (until > heardTo) { _Hold(until - heardTo);heardTo = until; }
        const int counts = (heardTo - countedTo) / COUNT_TICKS;
        if (counts < quiet) continue;                                               // (That is the end.)
        for (int n = 0;n < 3;n++) {
            psg[n].waiting += counts;
            if (psg[n].waiting >= psg[n].same) _CatchUp(n);                         // (Mostly it is only one of them.)
        }
        countedTo += counts * COUNT_TICKS;
        _AddUp();
    }
}

/**
 * @brief      Something is about to change. The chips are brought up to now as well.
 */
static void KEEPINRAM(_Changing)(void) {
    _HearUntil(NXTime());
    const int counts = (heardTo - countedTo) / COUNT_TICKS;
    if (counts > 0) {
        for (int n = 0;n < 3;n++) psg[n].waiting += counts;
        countedTo += counts * COUNT_TICKS;
    }
    for (int n = 0;n < 3;n++) if (psg[n].waiting > 0) { _Advance(&psg[n],psg[n].waiting);psg[n].waiting = 0; }
    levelsKnown = false;
}

// *******************************************************************************************
//
//                                          The machine's side
//
// *******************************************************************************************

/**
 * @brief      Port $FE is being written, and nx.portFE has been.
 */
void KEEPINRAM(NXBeeper)(uint8_t data) {
    static uint8_t was = 0;
    if (((was ^ data) & 0x18) == 0) return;
    const uint8_t now = nx.portFE;
    nx.portFE = was;_Changing();nx.portFE = now;                                    // As it was, up to now
    was = data;
}

/**
 * @brief      Port $FFFD : choose a register, or a chip and which sides it is on.
 */
void NXSoundSelect(uint8_t data) {
    if ((nx.nr[0x08] & 2) && (data & 0x9C) == 0x9C) {
        _Changing();
        selectedChip = ((data & 3) == 2) ? 1 : ((data & 3) == 1) ? 2 : 0;
        psg[selectedChip].pan = (data >> 5) & 3;
    } else if ((data & 0xE0) == 0) psg[selectedChip].address = data;
}

/**
 * @brief      Port $BFFD : write the register.
 */
void KEEPINRAM(NXSoundWrite)(uint8_t data) {
    PSG *p = &psg[selectedChip];
    if (p->address >= 16 || (nx.nr[0x06] & 3) == 3) return;
    if (p->r[p->address] == data && p->address != 13) return;
    _Changing();
    p->r[p->address] = data;
    if (p->address == 13) {                                                         // The envelope starts again.
        p->envelope = 0;p->held = false;p->up = (data & 4) != 0;p->volume = p->up ? 0 : 31;
        _EnvelopeStep(p);
    }
}

/**
 * @brief      Read it.
 *
 * @param[in]  which  true for which chip and register it is, port $BFF5
 */
uint8_t NXSoundRead(bool which) {
    static const uint8_t masks[16] = { 0xFF,0x0F,0xFF,0x0F,0xFF,0x0F,0x1F,0xFF,0x1F,0x1F,0x1F,0xFF,0xFF,0x0F,0xFF,0xFF };
    const PSG *p = &psg[selectedChip];
    const bool ay = (nx.nr[0x06] & 1) != 0;
    if (which) return ((3 - selectedChip) << 6) | p->address;
    if (p->address >= 16 && !ay) return 0xFF;
    const int n = p->address & 15;
    if (n >= 14 && (p->r[7] & (0x40 << (n - 14))) == 0) return 0xFF;                // Its ports, with nothing on them
    return ay ? p->r[n] & masks[n] : p->r[n];
}

/**
 * @brief      Write to some of the DACs : bit 0 is A, to 3 for D.
 */
void KEEPINRAM(NXSoundDAC)(int dacs,uint8_t data) {
    _Changing();
    for (int n = 0;n < 4;n++) if (dacs & (1 << n)) dac[n] = data;
}

static void _ResetChips(void) {
    for (int n = 0;n < 3;n++) { memset(psg[n].r,0,16);psg[n].r[7] = 0xFF;psg[n].address = 0;psg[n].pan = 3; }
    selectedChip = 0;
}

/**
 * @brief      One of NextREGs $06, $08 and $09 has been written. (So the change is heard a little early.)
 */
void NXSoundChanged(void) {
    _Changing();
    if ((nx.nr[0x06] & 3) == 3) _ResetChips();
    if ((nx.nr[0x08] & 8) == 0) memset(dac,0x80,4);
}

void NXSoundReset(void) {
    _Changing();
    _ResetChips();memset(dac,0x80,4);
}

/**
 * @brief      The frame is over.
 *
 * @param[in]  ticks  How long it was
 */
void NXSoundEndFrame(int ticks) {
    _HearUntil(ticks);
    heardTo -= ticks;countedTo -= ticks;
}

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

/**
 * @brief      Have each sample given to a function too, for tests.
 *
 * @return     How many there are in a second
 */
int NXSoundCapture(void (*function)(int16_t left,int16_t right)) {
    capture = function;
    if (frequency <= 0) frequency = SNDGetSampleFrequency();
    if (frequency <= 0) frequency = 48000;
    return frequency;
}
