// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      next_tape.c
//      Purpose :   Tapes in the tape socket : .tzx, and .tap
//      Date :      26th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      A .tzx is blocks, which say how long each half of each wave is, in cycles of 3.5MHz. A .tap is made into one as it is
//      put in. This is the Amstrad CPC emulator's.
//
//      A Spectrum can't start or stop a tape : someone presses the keys. Here it moves while a program listens, which is when
//      it reads port $FE some hundreds of times in a frame. One that waits for any key does that too, but it reads all of the
//      rows at once, and what loads doesn't.
//
//      Time is in ticks of the 28MHz clock.
//
#include <string.h>
#include <stdlib.h>
#include "common_module.h"
#include "storage_module.h"
#include "next_module.h"
#include "next_module_local.h"
#ifndef RUNTIME
#include "esp_heap_caps.h"
#endif

#define MOST_TAPE       (4 * 1024 * 1024)
#define HEADER          (10)                                                        // A .tzx's
#define CYCLE           (8)                                                         // Ticks, at 3.5MHz
#define MILLISECOND     (NX_CLOCK_MHZ * 1000)
#define LISTENING       (200)                                                       // Reads in a frame. The ROM does about 1100
#define QUIET_FRAMES    (2)                                                         // Then it stops, between blocks
#define QUIET_INSIDE    (120)                                                       // In one. (The ROM waits a second when it hears a leader.)
#define STOP_FRAMES     (50)                                                        // A stop, if something is still listening
#define BLANK           (200 * MILLISECOND)                                         // At the start
#define PAUSE_MS        (1000)                                                      // After each block of a .tap

typedef enum { AT_BLOCK,AT_LEADER,AT_LENGTHS,AT_DATA,AT_SAMPLES,AT_RUNS,AT_SYMBOLS,AT_PAUSE } STAGE;

static uint8_t *tape = NULL;                                                        // The whole file
static int size = 0;
static char where[FS_MAXFILENAMESIZE+1] = "";
static bool isFast = true,isMoving = false,isHalted = false,level = false;
static int reads = 0,quiet = 0,stopped = 0;                                         // In this frame ; frames without enough ; since a stop
static int64_t moved = 0,edge = 0;                                                  // Where the tape is, and when the level next changes
static int seen = 0;                                                                // The time in the frame that moved is for

static struct {
    STAGE stage;
    int block,next;                                                                 // Where they are in the file
    int leader,leaderLength,sync[2],syncs;                                          // Pulses still to go
    int zero,one,bits,bitsLeft,at,half;                                             // The data : at is a byte
    int pause;                                                                      // Milliseconds after it
    int sampleLength;
    int loopTo,loops,returnTo,call;
    int tables,symbolsLeft,repeat,symbol,part;                                      // A generalized block
} t;

static inline int _Word(int p) { return (p + 2 <= size) ? tape[p] | (tape[p + 1] << 8) : 0; }
static inline int _Three(int p) { return (p + 3 <= size) ? tape[p] | (tape[p + 1] << 8) | (tape[p + 2] << 16) : 0; }
static inline int _Long(int p) { return (p + 4 <= size) ? (_Three(p) | (tape[p + 3] << 24)) & 0x7FFFFFFF : 0; }

// *******************************************************************************************
//
//                                          Blocks
//
// *******************************************************************************************

static void _SetData(int at,int bytes,int usedOfLast,int zero,int one) {
    t.at = at;t.half = 0;t.zero = zero;t.one = one;
    if (at + bytes > size) bytes = size - at;
    t.bitsLeft = (bytes <= 0) ? 0 : bytes * 8 - ((usedOfLast >= 1 && usedOfLast <= 8) ? 8 - usedOfLast : 0);
    t.bits = 0;
}

static void _SetLeader(int count,int length,int sync1,int sync2) {
    t.leader = count;t.leaderLength = length;t.sync[0] = sync1;t.sync[1] = sync2;t.syncs = 0;t.stage = AT_LEADER;
}

/**
 * @brief      A generalized block has a table of symbols, each being a few lengths, for its leader, and one for its data.
 */
static bool _Generalized(int p) {
    const int leaders = _Long(p + 6),most = (p + 18 <= size) ? tape[p + 10] : 0,kinds = (p + 18 <= size) ? (tape[p + 11] ? tape[p + 11] : 256) : 0;
    t.pause = _Word(p + 4);
    t.tables = p + 18;t.part = 0;t.symbol = -1;t.repeat = 0;
    t.symbolsLeft = leaders;
    t.at = t.tables + ((leaders > 0) ? kinds * (most * 2 + 1) : 0);
    t.stage = AT_SYMBOLS;t.half = 0;
    return true;
}

/**
 * @brief      Start the next block that makes a sound.
 *
 * @return     false if there isn't one : it is the end.
 */
static bool _StartBlock(void) {
    if (isHalted) return false;
    for (int tries = 0;tries < 4096;tries++) {
        const int p = t.block = t.next;
        if (p >= size) return false;
        const int d = p + 1;
        int n;
        switch (tape[p]) {
            case 0x10:                                                              // The Spectrum's own
                n = _Word(d + 2);t.pause = _Word(d);t.next = d + 4 + n;
                _SetLeader((d + 4 < size && tape[d + 4] < 128) ? 8063 : 3223,2168,667,735);_SetData(d + 4,n,8,855,1710);
                return true;
            case 0x11:                                                              // Data, at any speed
                n = _Three(d + 15);t.pause = _Word(d + 13);t.next = d + 18 + n;
                _SetLeader(_Word(d + 10),_Word(d),_Word(d + 2),_Word(d + 4));
                _SetData(d + 18,n,(d + 12 < size) ? tape[d + 12] : 8,_Word(d + 6),_Word(d + 8));
                return true;
            case 0x12:                                                              // A leader
                t.next = d + 4;t.pause = 0;_SetLeader(_Word(d + 2),_Word(d),0,0);_SetData(d,0,8,0,0);
                return true;
            case 0x13:                                                              // Lengths
                if (d >= size) return false;
                t.symbolsLeft = tape[d];t.at = d + 1;t.next = d + 1 + t.symbolsLeft * 2;t.pause = 0;t.stage = AT_LENGTHS;
                return true;
            case 0x14:                                                              // Data without a leader
                n = _Three(d + 7);t.pause = _Word(d + 5);t.next = d + 10 + n;
                _SetLeader(0,0,0,0);_SetData(d + 10,n,(d + 4 < size) ? tape[d + 4] : 8,_Word(d),_Word(d + 2));
                return true;
            case 0x15:                                                              // Samples
                n = _Three(d + 5);t.pause = _Word(d + 2);t.next = d + 8 + n;t.sampleLength = _Word(d);
                _SetData(d + 8,n,(d + 4 < size) ? tape[d + 4] : 8,0,0);t.stage = AT_SAMPLES;
                return true;
            case 0x18:                                                              // How long each part is, in samples
                n = _Long(d);t.next = d + 4 + n;t.pause = _Word(d + 4);
                if (d + 14 > size || tape[d + 9] != 1 || _Three(d + 6) == 0) { LOG("A part of the tape is of a kind that can't be read");break; }
                t.sampleLength = NX_CLOCK_MHZ * 1000000 / _Three(d + 6);t.at = d + 14;t.stage = AT_RUNS;
                return true;
            case 0x19:
                t.next = d + 4 + _Long(d);
                if (_Generalized(d)) return true;
                break;
            case 0x20:                                                              // Silence. 0 is to stop the tape
                t.next = d + 2;t.pause = _Word(d);
                if (t.pause == 0) { isHalted = true;return false; }
                t.stage = AT_PAUSE;t.half = 0;
                return true;
            case 0x16: case 0x17:   t.next = d + _Long(d);break;
            case 0x21: case 0x30:   t.next = d + 1 + ((d < size) ? tape[d] : 0);break;
            case 0x22: case 0x27:   t.next = d;if (tape[p] == 0x27 && t.call > 0) t.next = t.returnTo;break;
            case 0x23:   case 0x26:   case 0x28:   case 0x32:                       // (A jump, calls and choices aren't followed.)
                t.next = d + ((tape[p] == 0x26) ? 2 + _Word(d) * 2 : 2 + ((tape[p] == 0x23) ? 0 : _Word(d)));break;
            case 0x24:   t.next = d + 2;t.loops = _Word(d);t.loopTo = t.next;break;
            case 0x25:   t.next = (--t.loops > 0) ? t.loopTo : d;break;
            case 0x2A:   t.next = d + 4;break;
            case 0x2B:   t.next = d + 5;if (d + 4 < size) level = !(tape[d + 4] & 1);break;     // (It changes as the next one starts.)
            case 0x31:   t.next = d + 2 + ((d + 1 < size) ? tape[d + 1] : 0);break;
            case 0x33:   t.next = d + 1 + ((d < size) ? tape[d] * 3 : 0);break;
            case 0x34:   t.next = d + 8;break;
            case 0x35:   t.next = d + 20 + _Long(d + 16);break;
            case 0x5A:   t.next = d + 9;break;                                      // Two files that were joined
            default:     t.next = d + 4 + _Long(d);break;
        }
        if (t.next <= p && tape[p] != 0x25) return false;
    }
    return false;
}

static inline int _Bit(void) {                                                      // The next, without taking it
    return (tape[t.at] >> (7 - t.bits)) & 1;
}
static inline void _TakeBit(void) { t.bitsLeft--;if (++t.bits == 8) { t.bits = 0;t.at++; } }

/**
 * @brief      The next length of a generalized block, or 0 when there are no more.
 */
static int _Symbols(bool *changes) {
    const int p = t.block + 1,mostLeader = tape[p + 10],most = tape[p + 16],kinds = tape[p + 17] ? tape[p + 17] : 256;
    while (true) {
        const int width = (t.part == 0) ? mostLeader : most;
        if (t.symbol >= 0) {
            const int table = t.tables + t.symbol * (width * 2 + 1);
            const int length = (t.half < width) ? _Word(table + 1 + t.half * 2) : 0;
            if (length > 0) {
                *changes = true;
                if (t.half == 0 && table < size) {                                  // Which way the first one goes
                    const int way = tape[table] & 3;
                    if (way == 1) *changes = false; else if (way == 2) level = true; else if (way == 3) level = false;
                }
                t.half++;
                return length;
            }
            t.symbol = -1;t.half = 0;
        }
        if (t.part == 0) {
            if (t.repeat > 0) { t.repeat--;t.symbol = t.zero;continue; }
            if (t.symbolsLeft > 0) {
                if (t.at + 3 > size) return 0;
                t.symbolsLeft--;t.zero = tape[t.at];t.repeat = _Word(t.at + 1);t.at += 3;
                continue;
            }
            t.part = 1;t.tables = t.at;t.at = t.tables + ((_Long(p + 12) > 0) ? kinds * (most * 2 + 1) : 0);t.bits = 0;t.symbolsLeft = _Long(p + 12);
            continue;
        }
        if (t.symbolsLeft == 0) return 0;
        t.symbolsLeft--;
        int wide = 0;
        while ((1 << wide) < kinds) wide++;
        t.symbol = 0;
        for (int i = 0;i < wide;i++) {
            if (t.at >= size) return 0;
            t.symbol = (t.symbol << 1) | _Bit();
            if (++t.bits == 8) { t.bits = 0;t.at++; }
        }
    }
}

/**
 * @brief      What comes next on the tape. The level is changed.
 *
 * @return     How long it lasts, in ticks. 0 at the end.
 */
static int _Next(void) {
    while (true) {
        int length = 0;
        bool changes = true;
        switch (t.stage) {
            case AT_BLOCK:
                if (!_StartBlock()) return 0;
                continue;
            case AT_LEADER:
                if (t.leader > 0) { t.leader--;length = t.leaderLength;break; }
                if (t.syncs < 2) { length = t.sync[t.syncs++];if (length == 0) continue;break; }
                t.stage = AT_DATA;
                continue;
            case AT_DATA:
                if (t.bitsLeft <= 0) { t.stage = AT_PAUSE;t.half = 0;continue; }
                length = _Bit() ? t.one : t.zero;
                if (t.half ^= 1) break;
                _TakeBit();
                break;
            case AT_LENGTHS:
                if (t.symbolsLeft == 0 || t.at + 2 > size) { t.stage = AT_BLOCK;continue; }
                t.symbolsLeft--;length = _Word(t.at);t.at += 2;
                break;
            case AT_SAMPLES: {
                if (t.bitsLeft <= 0) { t.stage = AT_PAUSE;t.half = 0;continue; }
                const int is = _Bit();
                while (t.bitsLeft > 0 && _Bit() == is && length < 0x100000) { length += t.sampleLength;_TakeBit(); }
                level = !is;
                break;
            }
            case AT_RUNS: {
                if (t.at >= t.next || t.at >= size) { t.stage = AT_PAUSE;t.half = 0;continue; }
                int n = tape[t.at++];
                if (n == 0) { n = _Long(t.at);t.at += 4; }
                level = !level;
                return (n > 0x10000000 / t.sampleLength) ? 0x10000000 : n * t.sampleLength;
            }
            case AT_SYMBOLS:
                length = _Symbols(&changes);
                if (length == 0) { t.stage = AT_PAUSE;t.half = 0;continue; }
                break;
            case AT_PAUSE:                                                          // The last half wave has to end, and then it is low.
                if (t.pause == 0) { t.stage = AT_BLOCK;continue; }
                if (t.half == 0) { t.half = 1;level = !level;return MILLISECOND; }
                t.stage = AT_BLOCK;level = false;
                return t.pause * MILLISECOND;
        }
        if (length == 0) continue;
        if (changes) level = !level;
        return length * CYCLE;
    }
}

// *******************************************************************************************
//
//                                         Listening
//
// *******************************************************************************************

static void KEEPINRAM(_Run)(int now) {
    if (now > seen) { moved += now - seen;seen = now; }
    while (edge <= moved) {
        const int length = _Next();
        if (length == 0) { edge = moved + MILLISECOND;return; }                     // The end, or a stop
        edge += length;
    }
}

/**
 * @brief      Port $FE is being read.
 *
 * @param[in]  rows  The keyboard's rows, a 0 for each
 *
 * @return     1 or 0, what is on the tape, or -1 if it isn't moving.
 */
int KEEPINRAM(NXTapeRead)(uint8_t rows) {
    if (tape == NULL) return -1;
    if (rows != 0) reads++;
    if (!isMoving) return -1;
    _Run(NXTime());
    return level;
}

/**
 * @brief      A frame has ended.
 */
void NXTapeEndFrame(int ticks) {
    if (tape == NULL) return;
    if (isMoving) { _Run(ticks);seen -= ticks; }
    quiet = (reads >= LISTENING) ? 0 : quiet + 1;reads = 0;
    if (!isMoving && quiet == 0) { isMoving = true;seen = nx.now; }
    const bool isBetween = t.stage == AT_BLOCK || t.stage == AT_PAUSE;
    stopped = isHalted ? stopped + 1 : 0;
    if (stopped > STOP_FRAMES) isHalted = false;                                    // Someone presses PLAY again
    if (isMoving && quiet >= (isBetween ? QUIET_FRAMES : QUIET_INSIDE)) isMoving = isHalted = false;
}

bool NXTapeIsLoading(void) { return isMoving && !(t.stage == AT_BLOCK && (t.next >= size || isHalted)); }
bool NXTapeIsFast(void) { return isFast; }
void NXTapeSetFast(bool on) { isFast = on; }

// *******************************************************************************************
//
//                                         The files
//
// *******************************************************************************************

const char *NXTapeName(void) { return where; }
int NXTapePercent(void) { return (tape == NULL || size <= HEADER) ? 0 : (int)((int64_t)((t.stage == AT_BLOCK) ? t.next : t.block) * 100 / size); }

void NXTapeRewind(void) {
    memset(&t,0,sizeof(t));t.block = t.next = HEADER;
    moved = 0;edge = BLANK;level = isHalted = isMoving = false;quiet = QUIET_FRAMES;reads = 0;
}

static void *_Allocate(int bytes) {
    #ifdef RUNTIME
    return malloc(bytes);
    #else
    return heap_caps_malloc(bytes,MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    #endif
}

/**
 * @brief      Make a .tap, which is each block's length and then its bytes, into a .tzx.
 *
 * @param      to    Where to, or NULL to only look
 *
 * @return     How long it is, or 0 if it isn't one.
 */
static int _FromTap(const uint8_t *data,int bytes,uint8_t *to) {
    static const uint8_t start[HEADER] = { 'Z','X','T','a','p','e','!',0x1A,1,20 };
    int n = HEADER;
    if (to != NULL) memcpy(to,start,HEADER);
    for (int p = 0;p < bytes;) {
        const int length = (p + 2 <= bytes) ? data[p] | (data[p + 1] << 8) : 0;
        if (length == 0 || p + 2 + length > bytes) return (n > HEADER && p > bytes / 2) ? n : 0;    // (Some have rubbish at the end.)
        if (to != NULL) { to[n] = 0x10;to[n + 1] = PAUSE_MS & 0xFF;to[n + 2] = PAUSE_MS >> 8;memcpy(to + n + 3,data + p,length + 2); }
        n += length + 5;p += length + 2;
    }
    return (n > HEADER) ? n : 0;
}

/**
 * @brief      Put a tape in.
 *
 * @param[in]  name  A .tzx or .tap, or NULL for none
 *
 * @return     false if it isn't one : then what was in is still there.
 */
bool NXInsertTape(const char *name) {
    uint8_t *data = NULL;
    int bytes = 0;
    if (name != NULL && name[0] != '\0') {
        const int32_t h = STGIsAvailable() ? FSOpenMode((char *)name,FSMODE_READ) : -1;
        if (h < 0) return false;
        bytes = FSSize(h);
        data = (bytes > HEADER && bytes <= MOST_TAPE) ? _Allocate(bytes) : NULL;
        const bool ok = data != NULL && FSRead(h,data,bytes) == bytes;
        FSClose(h);
        if (ok && memcmp(data,"ZXTape!\x1A",8) != 0) {
            const int length = _FromTap(data,bytes,NULL);
            uint8_t *new = (length > 0) ? _Allocate(length) : NULL;
            if (new != NULL) _FromTap(data,bytes,new);
            free(data);
            data = new;bytes = length;
        } else if (!ok) { free(data);data = NULL; }
        if (data == NULL) return false;
    } else name = "";
    free(tape);
    tape = data;size = bytes;
    snprintf(where,sizeof(where),"%s",name);
    NXTapeRewind();
    return true;
}
