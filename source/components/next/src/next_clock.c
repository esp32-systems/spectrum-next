// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      next_clock.c
//      Purpose :   The clock chip (a DS1307), on the I2C bus.
//      Date :      23rd December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      A program does the bus itself, a wire at a time. Data changes when the clock is low : when it is
//      high, falling is the start of a message and rising the end. A message is the address, $D0 to write
//      or $D1 to read, and bytes, each followed by a bit that says it was taken (0).
//

#include <time.h>
#include <string.h>
#include "next_module_local.h"
#include "next_devices.h"

#define ADDRESS         (0x68)
#define REGISTERS       (64)
#define TIME_REGISTERS  (7)                                                         // Seconds to years, in BCD
#define SIGNATURE       (0x3E)                                                      // NextZXOS wants "ZX" here, if it's been set.

static bool clockLine = true,dataLine = true,ownData = true;                        // The program's two, and the chip's
static enum { BUS_IDLE,BUS_ADDRESS,BUS_REGISTER,BUS_WRITE,BUS_READ } state = BUS_IDLE;
static int bits = 0;                                                                // Of this byte ; the 9th is the answer.
static uint8_t shift = 0;
static uint8_t registers[REGISTERS] = { [0x07] = 0x03,[SIGNATURE] = 'Z',[SIGNATURE + 1] = 'X' };
static int which = 0;
static bool timeSet = false;
static time_t difference = 0;                                                       // Between it and the real time

static uint8_t _BCD(int n) { return ((n / 10) << 4) | (n % 10); }
static int _Binary(int n) { return (n >> 4) * 10 + (n & 15); }

/**
 * @brief      Get the time.
 */
static void _ReadTime(void) {
    time_t now = time(NULL) + difference;
    const struct tm *t = localtime(&now);
    const bool twelve = (registers[2] & 0x40) != 0;
    registers[0] = _BCD(t->tm_sec > 59 ? 59 : t->tm_sec);registers[1] = _BCD(t->tm_min);
    if (twelve) registers[2] = 0x40 | (t->tm_hour >= 12 ? 0x20 : 0) | _BCD((t->tm_hour + 11) % 12 + 1);
    else registers[2] = _BCD(t->tm_hour);
    registers[3] = t->tm_wday + 1;registers[4] = _BCD(t->tm_mday);
    registers[5] = _BCD(t->tm_mon + 1);registers[6] = _BCD(t->tm_year % 100);
}

/**
 * @brief      It has been set : the board's own clock is left alone.
 */
static void _SetTime(void) {
    struct tm t;
    memset(&t,0,sizeof(t));
    const int h = registers[2];
    t.tm_sec = _Binary(registers[0] & 0x7F);t.tm_min = _Binary(registers[1] & 0x7F);
    t.tm_hour = (h & 0x40) ? _Binary(h & 0x1F) % 12 + ((h & 0x20) ? 12 : 0) : _Binary(h & 0x3F);
    t.tm_mday = _Binary(registers[4] & 0x3F);t.tm_mon = _Binary(registers[5] & 0x1F) - 1;
    t.tm_year = 100 + _Binary(registers[6]);t.tm_isdst = -1;
    const time_t wanted = mktime(&t);
    if (wanted != (time_t)-1) difference = wanted - time(NULL);
}

/**
 * @brief      A byte has come.
 *
 * @return     true to say so.
 */
static bool _Received(void) {
    switch (state) {
        case BUS_ADDRESS:
            if ((shift >> 1) != ADDRESS) { state = BUS_IDLE;return false; }
            _ReadTime();
            state = (shift & 1) ? BUS_READ : BUS_REGISTER;
            return true;
        case BUS_REGISTER: which = shift & (REGISTERS - 1);state = BUS_WRITE;return true;
        case BUS_WRITE:
            if (which < TIME_REGISTERS) timeSet = true;
            registers[which] = shift;which = (which + 1) & (REGISTERS - 1);
            return true;
        default: return false;
    }
}

static void _Clock(bool high) {
    static bool sending = false;
    if (high == clockLine) return;
    clockLine = high;
    if (state == BUS_IDLE) return;
    if (high) {                                                                     // Going up : look at the data
        if (bits < 8 && !sending) shift = (shift << 1) | (dataLine ? 1 : 0);
        if (bits == 8 && sending && dataLine) state = BUS_IDLE;                     // It doesn't want any more.
        bits++;
        return;
    }
    ownData = true;                                                                 // Going down : change it
    if (bits == 0) sending = false;                                                 // (Just started)
    if (bits == 8 && !sending) ownData = !_Received();
    if (bits == 9) {
        bits = 0;sending = state == BUS_READ;
        if (sending) { shift = registers[which];which = (which + 1) & (REGISTERS - 1); }
    }
    if (sending && bits < 8) ownData = ((shift >> (7 - bits)) & 1) != 0;
}

/**
 * @brief      Port $103B (the clock) or $113B (the data).
 */
void NXI2CWrite(bool isData,uint8_t data) {
    const bool high = (data & 1) != 0;
    if (!isData) { _Clock(high);return; }
    if (high == dataLine) return;
    dataLine = high;
    if (!clockLine) return;
    if (!high) { state = BUS_ADDRESS;bits = 0;ownData = true; }
    else {
        state = BUS_IDLE;ownData = true;
        if (timeSet) { timeSet = false;_SetTime(); }
    }
}

uint8_t NXI2CRead(bool isData) { return 0xFE | ((isData ? dataLine && ownData : clockLine) ? 1 : 0); }

void NXI2CReset(void) { clockLine = dataLine = ownData = true;state = BUS_IDLE; }
