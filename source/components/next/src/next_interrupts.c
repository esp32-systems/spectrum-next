// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      next_interrupts.c
//      Purpose :   Interrupts : the usual kind, and the Next's hardware IM 2.
//      Date :      23rd December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      Usually whatever interrupts holds the Z80's INT line on for 32 T-states (36 with the 128K's or
//      the Pentagon's timing), and if the Z80 doesn't want it by then it is lost. With NextREG $C0
//      bit 0 set, each source has its own vector, waits until it is taken, and holds up those after it
//      until there is a RETI. It only works in IM 2 : in the other modes the ULA alone still
//      interrupts, the usual way.
//

#include "next_module_local.h"
#include "next_devices.h"
#include "z80_module.h"

#define HARDWARE        (nx.nr[0xC0] & 1)

/**
 * @brief      The bit of the source the Z80 should be interrupted by, 0 if none. One that is being
 *             dealt with holds up itself and those after it.
 */
static uint32_t KEEPINRAM(_Next)(void) {
    if (!HARDWARE || z80.im != 2 || nx.requested == 0) return 0;
    uint32_t first = nx.requested & -nx.requested;
    uint32_t busy = nx.serviced & -nx.serviced;
    return (busy == 0 || first < busy) ? first : 0;
}

/**
 * @brief      Set the INT line. Call it when anything here changes, or the Z80's mode does.
 */
void KEEPINRAM(NXInterruptUpdate)(void) {
    z80.irq = nx.pulseEnd != 0 || _Next() != 0;
}

/**
 * @brief      Is a source turned on ?
 */
static bool _IsEnabled(int source) {
    switch (source) {
        case INT_LINE: return (nx.nr[0x22] & 2) != 0;
        case INT_ULA: return (nx.portFF & 0x40) == 0;
        case INT_UART0_RX: return (nx.nr[0xC6] & 3) != 0;
        case INT_UART1_RX: return (nx.nr[0xC6] & 0x30) != 0;
        case INT_UART0_TX: return (nx.nr[0xC6] & 4) != 0;
        case INT_UART1_TX: return (nx.nr[0xC6] & 0x40) != 0;
    }
    return ((NXCTCInterrupts() >> (source - INT_CTC)) & 1) != 0;
}

/**
 * @brief      Something has happened that can interrupt.
 *
 * @param[in]  source       What (INT_)
 * @param[in]  unqualified  Interrupt even if it is turned off (NextREG $20)
 */
void KEEPINRAM(NXInterrupt)(int source,bool unqualified) {
    nx.status |= 1 << source;
    if (!unqualified && !_IsEnabled(source)) return;
    if (HARDWARE) nx.requested |= 1 << source;
    if ((!HARDWARE || (source == INT_ULA && z80.im != 2)) && nx.pulseEnd == 0) {
        bool longer = nx.timing == MACHINE_128 || nx.timing == MACHINE_PENTAGON;
        nx.pulseEnd = NXTime() + ((longer ? 36 : 32) << nx.shift);
        if (nx.pulseEnd == 0) nx.pulseEnd = 1;                                      // (0 is none.)
    }
    NXInterruptUpdate();
}

/**
 * @brief      The Z80 is taking an interrupt.
 *
 * @return     What is on the bus, for IM 2.
 */
uint8_t KEEPINRAM(NXInterruptAcknowledge)(void) {
    uint32_t source = _Next();
    if (source == 0) return 0xFF;
    nx.requested &= ~source;nx.serviced |= source;
    NXInterruptUpdate();
    return (nx.nr[0xC0] & 0xE0) | (__builtin_ctz(source) << 1);
}

/**
 * @brief      A RETI : the most important of those being dealt with has been.
 */
void KEEPINRAM(NXInterruptReturn)(void) {
    if (z80.im == 2) nx.serviced &= nx.serviced - 1;
    NXInterruptUpdate();
    NXDMAWake();
}

void NXInterruptReset(void) {
    nx.requested = nx.serviced = nx.status = 0;nx.pulseEnd = 0;
    z80.irq = false;
}
