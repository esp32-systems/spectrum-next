// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      next_joystick.c
//      Purpose :   The two joystick ports, and the mouse.
//      Date :      23rd December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************

//
//      The first two USB pads are the left and right joysticks. Without a pad, the left is also the PC
//      keyboard's numeric pad : 8 4 6 2, with 0 and . to fire.
//
//      Each port has a type, in NextREG $05. Kempston and Mega Drive types are read on port $1F or $37 ;
//      the others press keys, as do the buttons a type doesn't use, if a key has been chosen for them.
//

#include <string.h>
#include "next_module_local.h"
#include "next_devices.h"
#include "hid_module.h"

#define NO_KEY          (7)                                                         // Row 0, bit 7
#define STICK_PUSHED    (64)                                                        // Of 127

//
//      The buttons, in the order the Next has them.
//
enum {
    JOY_RIGHT = 0x001,JOY_LEFT = 0x002,JOY_DOWN = 0x004,JOY_UP = 0x008,JOY_FIRE = 0x010,JOY_C = 0x020,
    JOY_A = 0x040,JOY_START = 0x080,JOY_Y = 0x100,JOY_Z = 0x200,JOY_X = 0x400,JOY_MODE = 0x800
};

enum { SINCLAIR_2 = 0,KEMPSTON_1F,CURSOR,SINCLAIR_1,KEMPSTON_37,PAD_1F,PAD_37,USER_KEYS };

static const struct { uint16_t button,joy; } padButtons[] = {
    { HIDPAD_A,JOY_FIRE },{ HIDPAD_B,JOY_C },{ HIDPAD_X,JOY_A },{ HIDPAD_Y,JOY_X },{ HIDPAD_LB,JOY_Y },
    { HIDPAD_RB,JOY_Z },{ HIDPAD_MENU,JOY_START },{ HIDPAD_VIEW,JOY_MODE },
    { HIDPAD_UP,JOY_UP },{ HIDPAD_DOWN,JOY_DOWN },{ HIDPAD_LEFT,JOY_LEFT },{ HIDPAD_RIGHT,JOY_RIGHT }
};

static const struct { uint8_t usb;uint16_t joy; } numberPad[] = {
    { 0x5C,JOY_LEFT },{ 0x5E,JOY_RIGHT },{ 0x60,JOY_UP },{ 0x5A,JOY_DOWN },{ 0x62,JOY_FIRE },{ 0x63,JOY_C },
    { 0x5F,JOY_LEFT | JOY_UP },{ 0x61,JOY_RIGHT | JOY_UP },{ 0x59,JOY_LEFT | JOY_DOWN },{ 0x5B,JOY_RIGHT | JOY_DOWN }
};

static const uint8_t fixedKeys[3][5] = {                                            // Right, left, down, up, fire : row x 8 + bit
    { 0x23,0x24,0x22,0x21,0x20 },                                                   // 7 6 8 9 0
    { 0x19,0x18,0x1A,0x1B,0x1C },                                                   // 2 1 3 4 5
    { 0x22,0x1C,0x24,0x23,0x20 }                                                    // 8 5 6 7 0
};

static uint8_t userKeys[2][16];                                                     // Chosen by the program
static int keyAddress = 0;                                                          // Where the next is put, 9 bits
static bool keysForPads = false;                                                    // and that it is to here
static int always[2] = { 0,0 };                                                     // The menu's : a type + 1, or 0
static int mouseDivisor = 3;                                                        // USB mice count finer than PS/2's.
static uint16_t state[2];                                                           // JOY_ values

#define TYPE(n)         (always[n] != 0 ? always[n] - 1 : (n) == 0 ? ((nx.nr[0x05] >> 6) & 3) | ((nx.nr[0x05] >> 1) & 4) : ((nx.nr[0x05] >> 4) & 3) | ((nx.nr[0x05] << 1) & 4))

// *******************************************************************************************
//
//                                          Joysticks
//
// *******************************************************************************************

/**
 * @brief      What a pad is doing.
 */
static uint16_t _ReadPad(int n) {
    uint16_t joy = 0;
    const HIDGAMEPAD *pad = HIDReadGamepad(n);
    if (pad != NULL && pad->connected) {                                            // (Not the letters standing in for one)
        for (unsigned i = 0;i < sizeof(padButtons) / sizeof(padButtons[0]);i++)
            if (pad->buttons & padButtons[i].button) joy |= padButtons[i].joy;
        if (pad->lx < -STICK_PUSHED) joy |= JOY_LEFT;
        if (pad->lx > STICK_PUSHED) joy |= JOY_RIGHT;
        if (pad->ly < -STICK_PUSHED) joy |= JOY_UP;
        if (pad->ly > STICK_PUSHED) joy |= JOY_DOWN;
    } else if (n == 0) {
        for (unsigned i = 0;i < sizeof(numberPad) / sizeof(numberPad[0]);i++)
            if (NXKeyIsDown(numberPad[i].usb)) joy |= numberPad[i].joy;
    }
    return joy;
}

/**
 * @brief      Read the pads, once a frame.
 */
void NXJoystickEndFrame(void) {
    for (int n = 0;n < 2;n++) {
        const uint16_t now = _ReadPad(n);
        if (now != state[n]) { state[n] = now;NXKeysChanged(); }
    }
}

/**
 * @brief      Press the keys that the joysticks do.
 *
 * @param[in]  press  Told each one : the row, and the bit (5 and 6 are the Next's extra keys)
 */
void NXJoystickKeys(void (*press)(int row,int bit)) {
    if (nx.nr[0x0B] & 0x80) return;                                                 // The ports are being used for something else.
    for (int n = 0;n < 2;n++) {
        const int type = TYPE(n);
        const uint8_t *fixed = (type == SINCLAIR_1) ? fixedKeys[0] : (type == SINCLAIR_2) ? fixedKeys[1] :
                                                                     (type == CURSOR) ? fixedKeys[2] : NULL;
        const int first = (type == USER_KEYS) ? 0 : (type == KEMPSTON_1F || type == KEMPSTON_37) ? 5 : 8;
        for (int b = 0;b < 12;b++) {
            if ((state[n] & (1 << b)) == 0) continue;
            const int key = (fixed == NULL) ? (b >= first ? userKeys[n][b] : NO_KEY) : (b < 5) ? fixed[b] : NO_KEY;
            if ((key & 7) != 7) press(key >> 3,key & 7);
        }
    }
}

/**
 * @brief      Is there a joystick of a type that has a port ?
 *
 * @param[in]  n     0 for $1F, 1 for $37
 */
bool NXJoystickThere(int n) {
    const int joystick = n ? KEMPSTON_37 : KEMPSTON_1F,pad = n ? PAD_37 : PAD_1F;
    return TYPE(0) == joystick || TYPE(0) == pad || TYPE(1) == joystick || TYPE(1) == pad;
}

/**
 * @brief      Read one of the ports.
 */
uint8_t NXJoystickRead(int n) {
    uint8_t data = 0;
    for (int j = 0;j < 2;j++) {
        if (TYPE(j) == (n ? KEMPSTON_37 : KEMPSTON_1F)) data |= state[j] & 0x3F;
        if (TYPE(j) == (n ? PAD_37 : PAD_1F)) data |= state[j] & 0xFF;
    }
    return data;
}

/**
 * @brief      NextREG $B2 : the rest of a Mega Drive pad's buttons. X Z Y MODE, the right's then the left's.
 */
uint8_t NXJoystickMore(void) {
    #define MORE(s) ((((s) >> 7) & 0x0E) | ((s) >> 11))
    return (MORE(state[1]) << 4) | MORE(state[0]);
}

/**
 * @brief      NextREGs $28 to $2B : choose a key for a button. (Or for a PS/2 keyboard : there isn't one.)
 */
void NXKeymapWrite(uint8_t reg,uint8_t data) {
    if (reg == 0x28) { keysForPads = (data & 0x80) != 0;keyAddress = (keyAddress & 0xFF) | ((data & 1) << 8); }
    if (reg == 0x29) keyAddress = (keyAddress & 0x100) | data;
    if (reg != 0x2B) return;
    if (keysForPads) { userKeys[(keyAddress >> 4) & 1][keyAddress & 15] = data & 0x3F;NXKeysChanged(); }
    keyAddress = (keyAddress + 1) & 0x1FF;
}

// *******************************************************************************************
//
//                                          The mouse
//
// *******************************************************************************************

/**
 * @brief      Read a mouse port.
 *
 * @param[in]  n     0 the buttons and wheel, 1 across, 2 up. (They only count, and go round.)
 */
uint8_t NXMouseRead(int n) {
    static int32_t last[2],over[2];                                                 // Where it was, and what hasn't been counted
    static uint8_t position[2];
    int32_t now[2],buttons;
    if (n == 0) {
        HIDGetMouseStatus(NULL,NULL,&buttons);
        bool left = (buttons & 1) != 0,middle = (buttons & 2) != 0,right = (buttons & 4) != 0;
        if (nx.nr[0x0A] & 8) { const bool was = left;left = right;right = was; }
        return ((-HIDGetMouseWheel() & 15) << 4) | 8 | (middle ? 0 : 4) | (left ? 0 : 2) | (right ? 0 : 1);
    }
    HIDGetMouseMovement(&now[0],&now[1]);
    for (int i = 0;i < 2;i++) {
        const int whole = mouseDivisor << (nx.nr[0x0A] & 3);                        // Twice as fast as normal, normal, half, quarter
        over[i] += (now[i] - last[i]) * 2;last[i] = now[i];
        const int moved = over[i] / whole;
        over[i] -= moved * whole;
        position[i] += (i == 0) ? moved : -moved;
    }
    return position[n - 1];
}

//
//      The menu's settings
//
int NXGetJoystick(int n) { return always[n]; }
void NXSetJoystick(int n,int type) { always[n] = type;NXKeysChanged(); }
int NXGetMouseDivisor(void) { return mouseDivisor; }
void NXSetMouseDivisor(int divisor) { mouseDivisor = divisor; }

void NXJoystickInitialise(void) { memset(userKeys,NO_KEY,sizeof(userKeys)); }
