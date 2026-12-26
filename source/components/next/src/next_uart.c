// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      next_uart.c
//      Purpose :   The two UARTs, $133B to $163B. The first has the WiFi, and the second nothing
//      Date :      26th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      From documents/development/hardware.md. Bytes arrive as often as the prescaler says, and wait in a queue of 512. If that
//      is full the WiFi waits, as if flow control were always on, so nothing is lost. What is sent goes at once.
//

#include "next_module_local.h"
#include "next_devices.h"

#define QUEUE           (512)
#define NEAR_FULL       (QUEUE * 3 / 4)
#define USUAL_PRESCALER (243)                                                       // 115200 a second

typedef struct {
    uint8_t queue[QUEUE];
    int first,count;
    int prescaler;
    uint8_t frame;
} UART;

static UART uarts[2];
static int selected = 0;
static int due = 0;                                                                 // When the next byte can arrive, in this frame

void NXUARTReset(bool hard) {
    selected = 0;
    for (int i = 0;i < 2;i++) {
        uarts[i].count = 0;uarts[i].prescaler = USUAL_PRESCALER;
        if (hard) uarts[i].frame = 0x18;
    }
    NXWiFiReset();
}

/**
 * @brief      Take what has arrived by now.
 */
static void KEEPINRAM(_Receive)(int now) {
    UART *u = &uarts[0];
    const int each = u->prescaler * 10;                                             // Ticks in a byte
    int byte;
    while (due <= now) {
        if (u->count == QUEUE || (byte = NXWiFiTake()) < 0) { due = now + 1;return; }
        u->queue[(u->first + u->count++) % QUEUE] = byte;
        due = ((due < now - each) ? now - each : due) + each;
        if ((nx.nr[0xC6] & 1) || ((nx.nr[0xC6] & 2) && u->count >= NEAR_FULL)) NXInterrupt(INT_UART0_RX,false);
    }
}

/**
 * @brief      Each line : something may be interrupted by a byte.
 */
void KEEPINRAM(NXUARTLine)(int now) { if (NXWiFiHasMore()) _Receive(now); }

void NXUARTEndFrame(int ticks) { due = (due > ticks) ? due - ticks : 0;NXWiFiUpdate(); }

void NXUARTWrite(int port,uint8_t data) {
    UART *u = &uarts[selected];
    switch (port) {
        case 0:
            if (selected == 0) NXWiFiGive(data);
            if (nx.nr[0xC6] & (selected ? 0x40 : 4)) NXInterrupt(selected ? INT_UART1_TX : INT_UART0_TX,false);
            break;
        case 1:
            if (data & 0x80) u->prescaler = (u->prescaler & 0x1C07F) | ((data & 0x7F) << 7);
            else u->prescaler = (u->prescaler & ~0x7F) | data;
            break;
        case 2:
            selected = (data >> 6) & 1;
            if (data & 0x10) uarts[selected].prescaler = (uarts[selected].prescaler & 0x3FFF) | ((data & 7) << 14);
            break;
        case 3:
            if (data & 0x80) u->count = 0;
            u->frame = data & 0x7F;
            break;
    }
}

uint8_t NXUARTRead(int port) {
    UART *u = &uarts[selected];
    if (selected == 0 && port < 2) _Receive(NXTime());
    switch (port) {
        case 0: return 0x10 | ((u->count >= NEAR_FULL) ? 8 : 0) | (u->count > 0);
        case 1: {
            if (u->count == 0) return 0;
            const uint8_t data = u->queue[u->first];
            u->first = (u->first + 1) % QUEUE;u->count--;
            return data;
        }
        case 2: return (selected << 6) | (u->prescaler >> 14);
    }
    return u->frame;
}
