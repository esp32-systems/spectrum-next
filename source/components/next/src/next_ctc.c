// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      next_ctc.c
//      Purpose :   The CTC : four counters or timers.
//      Date :      23rd December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      The rules are ctc_chan.vhd's. A timer counts 28MHz divided by 16 or 256. A counter counts how
//      often the channel before it reaches zero (the first is after the last). They are only worked out
//      when something asks, or an interrupt is due.
//

#include "next_module_local.h"
#include "next_devices.h"
#include "z80_module.h"

#define CHANNELS        (4)
#define BEFORE(n)       (((n) + CHANNELS - 1) % CHANNELS)

//
//      The control byte
//
#define INTERRUPTS      (0x80)
#define COUNTER         (0x40)
#define SLOW            (0x20)                                                      // Divided by 256, not 16
#define RISING          (0x10)
#define TRIGGERED       (0x08)                                                      // A timer waits for the channel before
#define CONSTANT        (0x04)                                                      // The next byte is what to count
#define RESET           (0x02)

typedef struct _CHANNEL {
    enum { STOPPED,WAITING,RUNNING } state;
    bool constantNext;
    uint8_t control;
    int constant;                                                                   // 1 to 256
    int count;                                                                      // To go, for a counter
    int next;                                                                       // When it is zero, for a timer
    int started;                                                                    // When its divider was 0
} CHANNEL;

static CHANNEL channels[CHANNELS];

static inline int _Divider(const CHANNEL *c) { return (c->control & SLOW) ? 256 : 16; }

/**
 * @brief      Set when a timer is next zero, from what is left to count.
 */
static void _SetNext(CHANNEL *c,int now) {
    const int d = _Divider(c);
    c->next = now + d - ((now - c->started) & (d - 1)) + (c->count - 1) * d;
}

static int _Left(const CHANNEL *c,int now) {
    if (c->state != RUNNING) return c->constant;
    return (c->control & COUNTER) ? c->count : (c->next - now + _Divider(c) - 1) / _Divider(c);
}

static void _Start(CHANNEL *c,int now) {
    c->state = RUNNING;c->started = now;c->count = c->constant;
    _SetNext(c,now);
}

/**
 * @brief      Bring them up to date.
 */
void KEEPINRAM(NXCTCUpdate)(int now) {
    int first = 0;
    while (first < CHANNELS && (channels[first].state != RUNNING || (channels[first].control & COUNTER))) first++;
    if (first == CHANNELS) return;                                                  // No timers, so nothing changes.
    int zeros = 0,when = 0;                                                         // Of the channel before
    for (int i = 0;i < CHANNELS;i++) {
        const int n = (first + i) % CHANNELS;
        CHANNEL *c = &channels[n];
        int fed = zeros;
        zeros = 0;
        if (c->state == WAITING && fed > 0) _Start(c,when);
        if (c->state != RUNNING) continue;
        if (c->control & COUNTER) {
            if (fed < c->count) { c->count -= fed;continue; }
            fed -= c->count;
            zeros = 1 + fed / c->constant;c->count = c->constant - fed % c->constant;
            when = now;
        } else if (c->next <= now) {
            const int period = c->constant * _Divider(c);
            when = c->next;
            zeros = 1 + (now - c->next) / period;c->next += zeros * period;
        }
        if (zeros > 0) NXInterrupt(INT_CTC + n,false);
    }
}

/**
 * @brief      When a channel will have been zero so many more times.
 */
static int64_t _When(int n,int64_t times,int depth) {
    const CHANNEL *c = &channels[n];
    if (c->state == STOPPED || depth == CHANNELS) return NX_NEVER;
    const int64_t period = (int64_t)c->constant * _Divider(c);
    if (c->state == WAITING) return _When(BEFORE(n),1,depth + 1) + times * period;
    if (c->control & COUNTER) return _When(BEFORE(n),c->count + (times - 1) * c->constant,depth + 1);
    return c->next + (times - 1) * period;
}

/**
 * @brief      When is the next interrupt ?
 */
int KEEPINRAM(NXCTCNext)(void) {
    int64_t soonest = NX_NEVER;
    for (int n = 0;n < CHANNELS;n++) {
        if ((channels[n].control & INTERRUPTS) == 0 || channels[n].state == STOPPED) continue;
        const int64_t when = _When(n,1,0);
        if (when < soonest) soonest = when;
    }
    return soonest;
}

/**
 * @brief      Write to a channel.
 */
void NXCTCWrite(int channel,uint8_t data) {
    if (channel >= CHANNELS) return;
    CHANNEL *c = &channels[channel];
    const int now = NXTime();
    NXCTCUpdate(now);
    z80.stop = true;
    if (c->constantNext) {
        c->constantNext = false;c->constant = (data == 0) ? 256 : data;
        if (c->state != STOPPED) return;                                            // From when it is next zero
        if ((c->control & (COUNTER | TRIGGERED)) == TRIGGERED) c->state = WAITING; else _Start(c,now);
        return;
    }
    if ((data & 1) == 0) return;                                                    // (A vector : there are others for that.)
    const bool edge = ((c->control ^ data) & RISING) != 0,counted = (c->control & COUNTER) != 0;
    c->count = _Left(c,now);
    c->control = data;c->constantNext = (data & CONSTANT) != 0;
    if ((data & RESET) || (c->state == WAITING && (data & CONSTANT))) c->state = STOPPED;
    if (c->state == WAITING && (edge || (data & (COUNTER | TRIGGERED)) != TRIGGERED)) _Start(c,now);
    else if (c->state == RUNNING) {
        if (edge && counted && --c->count == 0) { c->count = c->constant;NXInterrupt(INT_CTC + channel,false); }
        if (!(data & COUNTER)) _SetNext(c,now);
    }
}

uint8_t NXCTCRead(int channel) {
    if (channel >= CHANNELS) return 0;
    NXCTCUpdate(NXTime());
    return _Left(&channels[channel],NXTime());
}

/**
 * @brief      NextREG $C5 : which interrupt.
 */
void NXCTCEnable(uint8_t data) {
    NXCTCUpdate(NXTime());
    for (int n = 0;n < CHANNELS;n++) {
        channels[n].control = (channels[n].control & ~INTERRUPTS) | (((data >> n) & 1) ? INTERRUPTS : 0);
    }
    z80.stop = true;
}

uint8_t NXCTCInterrupts(void) {
    uint8_t enabled = 0;
    for (int n = 0;n < CHANNELS;n++) if (channels[n].control & INTERRUPTS) enabled |= 1 << n;
    return enabled;
}

void NXCTCReset(void) {
    for (int n = 0;n < CHANNELS;n++) channels[n] = (CHANNEL) { .state = STOPPED,.constant = 256 };
}

void NXCTCEndFrame(int ticks) {
    NXCTCUpdate(ticks);
    for (int n = 0;n < CHANNELS;n++) {
        channels[n].next -= ticks;channels[n].started = (channels[n].started - ticks) & 255;
    }
}
