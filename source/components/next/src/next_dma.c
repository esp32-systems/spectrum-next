// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      next_dma.c
//      Purpose :   The DMA : the Next's, and near enough a Z80 DMA.
//      Date :      23rd December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      The rules are dma.vhd's. While it is moving bytes the Z80 is stopped. With a prescaler each byte
//      takes at least that many 875kHz ticks, and in burst mode the Z80 runs in between.
//

#include "next_module_local.h"
#include "next_devices.h"
#include "z80_module.h"

#define PRESCALER_TICKS (32)                                                        // Of 28MHz

typedef struct _DMASIDE {                                                           // Port A or B
    uint16_t start;                                                                 // Loaded from this
    bool io;
    uint8_t mode;                                                                   // 0 down, 1 up, or it stays
    uint8_t timing;                                                                 // 0 is 4 T-states, 1 is 3, 2 is 2.
} DMASIDE;

static DMASIDE side[2];
static bool fromA,burst,restart,zilog;
static uint16_t length,counter,source,target;
static uint8_t prescaler,readMask = 0x7F;
static bool ended,moved;                                                            // Status : a block is done ; something is

static enum { DMA_IDLE,DMA_START,DMA_MOVE,DMA_WAIT } state = DMA_IDLE;
static bool holds;                                                                  // It has the bus, so the Z80 is stopped
static int due;                                                                     // DMA_WAIT is until then

//
//      Programming it : a byte says which others follow, and those are taken one by one.
//
enum { NEXT_NONE,A_LOW,A_HIGH,LENGTH_LOW,LENGTH_HIGH,A_TIMING,B_TIMING,A_UNUSED,PRESCALE,MASK,MATCH,B_LOW,B_HIGH,
       UNUSED,STUCK };
static uint32_t following = 0;                                                      // A bit for each that is still to come
static int readNext = 0;                                                            // Which of the 7 is read next

static void _Load(void) {
    source = side[fromA ? 0 : 1].start;target = side[fromA ? 1 : 0].start;
}

static void _ResetCounter(void) { counter = zilog ? 0xFFFF : 0; }                   // (So a Z80 DMA moves one more.)

/**
 * @brief      The next in the mask, from this one round.
 */
static int _InMask(int n) {
    for (int i = 0;i < 7;i++) if (readMask & (1 << ((n + i) % 7))) return (n + i) % 7;
    return 0;
}

static void _Enable(void) { state = DMA_START;holds = false;z80.stop = true; }

/**
 * @brief      The commands.
 */
static void _Command(uint8_t data) {
    switch (data) {
        case 0xC3:                                                                  // Reset
            state = DMA_IDLE;holds = false;ended = moved = false;
            side[0].timing = side[1].timing = 1;prescaler = 0;restart = false;
            break;
        case 0xC7: side[0].timing = 1;break;
        case 0xCB: side[1].timing = 1;break;
        case 0xCF: ended = false;_Load();_ResetCounter();break;                     // Load
        case 0xD3: ended = false;_ResetCounter();break;                             // Continue
        case 0xBF: readNext = 0;break;                                              // Read the status
        case 0x8B: ended = moved = false;break;                                     // Clear it
        case 0xA7: readNext = _InMask(0);break;                                     // Read from the first
        case 0x87: _Enable();break;
        case 0x83: state = DMA_IDLE;holds = moved = false;break;
        case 0xBB: following = 1 << MASK;break;
    }
}

/**
 * @brief      Write to it, port $6B or $0B.
 */
void KEEPINRAM(NXDMAWrite)(uint8_t data,bool isZilog) {
    if (holds) return;                                                              // It can't write to itself.
    zilog = isZilog;
    if (following != 0) {
        const int what = __builtin_ctz(following);
        if (what == STUCK) return;                                                  // (So is the real one, until a reset.)
        following &= following - 1;
        switch (what) {
            case A_LOW: side[0].start = (side[0].start & 0xFF00) | data;break;
            case A_HIGH: side[0].start = (side[0].start & 0x00FF) | (data << 8);break;
            case LENGTH_LOW: length = (length & 0xFF00) | data;break;
            case LENGTH_HIGH: length = (length & 0x00FF) | (data << 8);break;
            case A_TIMING: side[0].timing = data & 3;if (data & 0x20) following = 1 << UNUSED;break;
            case B_TIMING: side[1].timing = data & 3;if (data & 0x20) following = 1 << PRESCALE;break;
            case PRESCALE: prescaler = data;break;
            case B_LOW: side[1].start = (side[1].start & 0xFF00) | data;break;
            case B_HIGH: side[1].start = (side[1].start & 0x00FF) | (data << 8);break;
            case MASK: readMask = data;readNext = _InMask(0);break;
        }
        return;
    }
    if ((data & 0x80) == 0) {
        if (data & 3) {                                                             // WR0 : direction, port A and length
            fromA = (data & 4) != 0;
            following = ((data >> 3) & 15) << A_LOW;
        } else {                                                                    // WR1 and WR2 : how A and B work
            const int n = (data & 4) ? 0 : 1;
            side[n].io = (data & 8) != 0;side[n].mode = (data >> 4) & 3;
            if (data & 0x40) following = 1 << (n == 0 ? A_TIMING : B_TIMING);
        }
    } else switch (data & 3) {
        case 0:                                                                     // WR3
            following = ((data & 8) ? 1 << MATCH : 0) | ((data & 16) ? 1 << UNUSED : 0);
            if (data & 0x40) _Enable();
            break;
        case 1:                                                                     // WR4 : the mode, and port B
            burst = (data & 0x60) == 0x40;
            following = ((data >> 2) & 3) << B_LOW;
            if ((data & 0x1C) == 0x10) following = 1 << STUCK;
            break;
        case 2: if ((data & 0x44) == 0) restart = (data & 0x20) != 0;break;         // WR5
        case 3: _Command(data);break;                                               // WR6
    }
}

/**
 * @brief      Read from it : those of 7 things that are in the mask, in turn.
 */
uint8_t NXDMARead(bool isZilog) {
    if (holds) return 0xFF;
    zilog = isZilog;
    const int what = readNext,a = fromA ? source : target,b = fromA ? target : source;
    readNext = _InMask(what + 1);
    switch (what) {
        case 0:
            if ((readMask & 0x7E) == 0) readNext = 0;
            return 0x1A | (ended ? 0 : 0x20) | (moved ? 1 : 0);
        case 1: return counter;
        case 2: return counter >> 8;
        case 3: return a;
        case 4: return a >> 8;
        case 5: return b;
    }
    return b >> 8;
}

void NXDMAReset(void) {
    state = DMA_IDLE;holds = ended = moved = zilog = burst = restart = false;
    side[0].timing = side[1].timing = 1;prescaler = 0;readMask = 0x7F;readNext = 0;following = 0;counter = 0;
}

// *******************************************************************************************
//
//                                          Moving bytes
//
// *******************************************************************************************

/**
 * @brief      Must it wait for an interrupt, by NextREGs $CC to $CE ?
 */
static bool KEEPINRAM(_IsDelayed)(void) {
    const int cc = nx.nr[0xCC],ce = nx.nr[0xCE];
    if ((cc & 0x80) && nx.nmiCause != NMI_NONE) return true;
    const uint32_t active = nx.requested | nx.serviced;
    if (active == 0) return false;
    uint32_t mask = (cc & 2) ? 1 << INT_LINE : 0;
    if (cc & 1) mask |= 1 << INT_ULA;
    if (ce & 3) mask |= 1 << INT_UART0_RX;
    if (ce & 0x30) mask |= 1 << INT_UART1_RX;
    if (ce & 4) mask |= 1 << INT_UART0_TX;
    if (ce & 0x40) mask |= 1 << INT_UART1_TX;
    return (active & (mask | (nx.nr[0xCD] << INT_CTC))) != 0;
}

/**
 * @brief      When does it want the bus ? 0 if it does now, or has it.
 */
int KEEPINRAM(NXDMANext)(void) {
    if (state == DMA_IDLE) return NX_NEVER;
    if (holds) return 0;
    if (state == DMA_WAIT) return due;
    return _IsDelayed() ? NX_NEVER : 0;
}

/**
 * @brief      An interrupt or NMI has finished, so it may be able to go on.
 */
void KEEPINRAM(NXDMAWake)(void) { if (state != DMA_IDLE) z80.stop = true; }

/**
 * @brief      Run it, instead of the Z80.
 *
 * @param[in]  until  Up to then, or it lets the Z80 run
 */
void KEEPINRAM(NXDMARun)(int until) {
    static const uint8_t cycles[4] = { 4,3,2,4 };
    while (nx.now < until && state != DMA_IDLE) {
        const DMASIDE *from = &side[fromA ? 0 : 1],*to = &side[fromA ? 1 : 0];
        const int shift = 3 - (nx.nr[0x07] & 3);
        if (state == DMA_START) {
            if (_IsDelayed()) { holds = false;return; }
            holds = true;state = DMA_MOVE;
            nx.now += 2 << shift;
        }
        if (state == DMA_MOVE) {
            const int began = nx.now;
            const int wait = (shift == 0 && !from->io) ? 1 : 0;                     // Reading memory at 28MHz
            uint8_t data = from->io ? NXPortRead(source) : NXReadMemory(source);
            nx.now += (cycles[from->timing] + wait) << shift;
            if (to->io) NXPortWrite(target,data); else NXWriteMemory(target,data);
            nx.now += cycles[to->timing] << shift;
            counter++;moved = true;
            if (from->mode < 2) source += (from->mode == 1) ? 1 : -1;
            if (to->mode < 2) target += (to->mode == 1) ? 1 : -1;
            due = began + prescaler * PRESCALER_TICKS;
            if (due > nx.now) {
                state = DMA_WAIT;
                if (burst) holds = false;
                due += (burst ? 1 : 3) << shift;                                    // To see that it's over, and begin
            }
        }
        if (state == DMA_WAIT) {
            if (nx.now < due) {
                if (!holds) return;                                                 // The Z80 can have it until then
                nx.now = (due < until) ? due : until;
                if (nx.now < due) return;
            }
            state = holds ? DMA_MOVE : DMA_START;
        }
        if (counter >= length) {                                                    // (Even 0 moves one.)
            ended = true;
            if (restart) {
                _Load();_ResetCounter();
                if (!holds) state = DMA_START;
            } else { state = DMA_IDLE;holds = moved = false; }
        } else if (state == DMA_MOVE && _IsDelayed()) state = DMA_START;            // Let the interrupt have it
    }
}

void NXDMAEndFrame(int ticks) { due -= ticks; }
