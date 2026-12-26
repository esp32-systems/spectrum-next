// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      next_keys.c
//      Purpose :   The keyboard : 40 keys, and the Next's extra ones.
//      Date :      23rd December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      A Next's extra keys (arrows, DELETE, EDIT ...) each press one or two of the 40 as well, unless
//      NextREG $68 bit 4 is set, and can be read alone in NextREGs $B0 and $B1. A PC's punctuation
//      presses SYMBOL SHIFT and a key : another if SHIFT is held too, to be what the PC's key shows. (But
//      ' is always ", as on a Next.)
//

#include <string.h>
#include "next_module_local.h"
#include "next_devices.h"
#include "keyboard_module.h"

#define KEY(row,bit)    ((row) * 5 + (bit) + 1)                                     // 0 is none
#define CAPS            KEY(0,0)
#define SYMBOL          KEY(7,1)
#define EXTRA(n)        ((n) + 1)                                                   // Bit 0-7 of $B0, 8-15 of $B1

typedef struct _KEYMAP {
    uint8_t usb,key,with,extra;
    uint8_t shifted;                                                                // With SYMBOL SHIFT, when SHIFT is held
} KEYMAP;

//
//      Rows are CAPS-V, A-G, Q-T, 1-5, 0-6, P-Y, ENTER-H, SPACE-B, from the outside in.
//
static const KEYMAP keymap[] = {
    { 0x04,KEY(1,0) },{ 0x05,KEY(7,4) },{ 0x06,KEY(0,3) },{ 0x07,KEY(1,2) },{ 0x08,KEY(2,2) },{ 0x09,KEY(1,3) },    // A-F
    { 0x0A,KEY(1,4) },{ 0x0B,KEY(6,4) },{ 0x0C,KEY(5,2) },{ 0x0D,KEY(6,3) },{ 0x0E,KEY(6,2) },{ 0x0F,KEY(6,1) },    // G-L
    { 0x10,KEY(7,2) },{ 0x11,KEY(7,3) },{ 0x12,KEY(5,1) },{ 0x13,KEY(5,0) },{ 0x14,KEY(2,0) },{ 0x15,KEY(2,3) },    // M-R
    { 0x16,KEY(1,1) },{ 0x17,KEY(2,4) },{ 0x18,KEY(5,3) },{ 0x19,KEY(0,4) },{ 0x1A,KEY(2,1) },{ 0x1B,KEY(0,2) },    // S-X
    { 0x1C,KEY(5,4) },{ 0x1D,KEY(0,1) },                                                                            // Y Z
    { 0x1E,KEY(3,0) },{ 0x1F,KEY(3,1) },{ 0x20,KEY(3,2) },{ 0x21,KEY(3,3) },{ 0x22,KEY(3,4) },                      // 1-5
    { 0x23,KEY(4,4) },{ 0x24,KEY(4,3) },{ 0x25,KEY(4,2) },{ 0x26,KEY(4,1) },{ 0x27,KEY(4,0) },                      // 6-0
    { 0x28,KEY(6,0) },{ 0x58,KEY(6,0) },{ 0x2C,KEY(7,0) },                                                          // ENTER, SPACE
    { 0xE1,CAPS },{ 0xE5,CAPS },{ 0xE0,SYMBOL },{ 0xE4,SYMBOL },                                                    // SHIFT, CTRL
    { 0x4F,KEY(4,2),CAPS,EXTRA(0) },{ 0x50,KEY(3,4),CAPS,EXTRA(1) },                                                // Right, left
    { 0x51,KEY(4,4),CAPS,EXTRA(2) },{ 0x52,KEY(4,3),CAPS,EXTRA(3) },                                                // Down, up
    { 0x37,KEY(7,2),SYMBOL,EXTRA(4),KEY(2,4) },{ 0x36,KEY(7,3),SYMBOL,EXTRA(5),KEY(2,3) },                          // . , > <
    { 0x34,KEY(5,0),SYMBOL,EXTRA(6),KEY(5,0) },{ 0x33,KEY(5,1),SYMBOL,EXTRA(7),KEY(0,1) },                          // " ; :
    { 0xE2,SYMBOL,CAPS,EXTRA(8) },{ 0xE6,SYMBOL,CAPS,EXTRA(8) },                                                    // ALT : EXTEND
    { 0x39,KEY(3,1),CAPS,EXTRA(9) },{ 0x2B,KEY(4,1),CAPS,EXTRA(10) },                                               // CAPS LOCK, GRAPH
    { 0x4B,KEY(3,2),CAPS,EXTRA(11) },{ 0x4E,KEY(3,3),CAPS,EXTRA(12) },                                              // TRUE, INV VIDEO
    { 0x29,KEY(7,0),CAPS,EXTRA(13) },{ 0x35,KEY(3,0),CAPS,EXTRA(14) },                                              // BREAK, EDIT
    { 0x2A,KEY(4,0),CAPS,EXTRA(15) },{ 0x4C,KEY(4,0),CAPS,EXTRA(15) },                                              // DELETE
    { 0x2D,KEY(6,3),SYMBOL,0,KEY(4,0) },{ 0x2E,KEY(6,1),SYMBOL,0,KEY(6,2) },{ 0x38,KEY(0,4),SYMBOL,0,KEY(0,3) },    // - = / _ + ?
};

static const uint8_t extraKeys[8][2] = {                                            // Those on bits 5 and 6 of the Next's rows
    { EXTRA(8),EXTRA(3) },{ EXTRA(9),EXTRA(10) },{ EXTRA(11),EXTRA(12) },{ EXTRA(13),EXTRA(14) },
    { EXTRA(7),EXTRA(6) },{ EXTRA(5),EXTRA(4) },{ EXTRA(15),EXTRA(0) },{ EXTRA(1),EXTRA(2) }
};

#define KEYS            ((int)(sizeof(keymap) / sizeof(keymap[0])))

static bool down[256];                                                              // By USB code
static bool changed = true;                                                         // Since these were worked out :
static uint8_t held[8];                                                             // The rows, 1 for down
static uint16_t extras;                                                             // $B0 and $B1

static bool (*keyFilter)(uint8_t usbCode,uint8_t modifiers) = NULL;                 // The application's
void NXSetKeyFilter(bool (*filter)(uint8_t usbCode,uint8_t modifiers)) { keyFilter = filter; }

/**
 * @brief      A key has gone down or up.
 */
void NXKeyChanged(uint8_t usbCode,uint8_t modifiers,bool isDown) {
    if (isDown && keyFilter != NULL && keyFilter(usbCode,modifiers)) return;
    down[usbCode] = isDown;NXKeysChanged();
}

void NXKeysChanged(void) { __atomic_store_n(&changed,true,__ATOMIC_RELEASE); }
bool NXKeyIsDown(uint8_t usbCode) { return down[usbCode]; }

static void _Press(int key) { if (key != 0) held[(key - 1) / 5] |= 1 << ((key - 1) % 5); }

/**
 * @brief      Press one of the extra keys, which press others unless that is turned off.
 */
static void _PressExtra(const KEYMAP *k) {
    extras |= 1 << (k->extra - 1);
    if ((nx.nr[0x68] & 0x10) == 0) { _Press(k->key);_Press(k->with); }
}

/**
 * @brief      A joystick is pressing a key.
 */
static void _PressByJoystick(int row,int bit) {
    if (bit < 5) { _Press(KEY(row,bit));return; }
    for (int i = 0;i < KEYS;i++) if (keymap[i].extra == extraKeys[row][bit - 5]) { _PressExtra(&keymap[i]);return; }
}

/**
 * @brief      Work out what is held down.
 */
static void _FindHeld(void) {
    const bool shift = down[0xE1] || down[0xE5];
    bool punctuation = false;
    __atomic_store_n(&changed,false,__ATOMIC_RELEASE);                              // (First, so one going down now isn't missed)
    memset(held,0,sizeof(held));extras = 0;
    for (int i = 0;i < KEYS;i++) {
        const KEYMAP *k = &keymap[i];
        if (!down[k->usb]) continue;
        if (k->shifted != 0 && shift) {
            if (k->extra != 0) extras |= 1 << (k->extra - 1);
            if (k->extra != 0 && (nx.nr[0x68] & 0x10)) continue;
            punctuation = true;
            _Press(k->shifted);_Press(k->with);
        } else if (k->extra != 0) _PressExtra(k);
        else { _Press(k->key);_Press(k->with); }
    }
    if (punctuation) held[0] &= ~1;                                                 // Not CAPS SHIFT as well
    NXJoystickKeys(_PressByJoystick);
}

/**
 * @brief      Read port $FE.
 *
 * @param[in]  rows  The port's top half : a 0 for each row wanted
 */
uint8_t NXKeyboardRead(uint8_t rows) {
    uint8_t keys = 0;
    if (__atomic_load_n(&changed,__ATOMIC_ACQUIRE)) _FindHeld();
    for (int i = 0;i < 8;i++) if ((rows & (1 << i)) == 0) keys |= held[i];
    const int tape = NXTapeRead(rows);                                              // Bit 6 is EAR : a tape, or it hears the speaker
    return 0xA0 | (~keys & 0x1F) | ((tape >= 0) ? tape << 6 : (nx.portFE & 0x10) << 2);
}

/**
 * @brief      The extra keys : NextREG $B0 (0) and $B1 (1). $B2 is the Mega Drive pads' buttons.
 */
uint8_t NXExtendedKeys(int n) {
    if (__atomic_load_n(&changed,__ATOMIC_ACQUIRE)) _FindHeld();
    return (n == 0) ? extras : (n == 1) ? extras >> 8 : NXJoystickMore();
}

// *******************************************************************************************
//
//                                       Typing by itself
//
// *******************************************************************************************

#define TYPE_SIZE       (1024)                                                      // The most that can be waiting
#define TYPE_DOWN       (4)                                                         // Frames a key is held for,
#define TYPE_FRAMES     (8)                                                         // of these for each

static char typing[TYPE_SIZE];
static int typeStart = 0,typeLength = 0,typeFrame = 0;

/**
 * @brief      Hold down, or let go of, the keys for a character. Symbols are SYMBOL SHIFT and a key, as on a Next.
 */
static void _TypeKey(char c,bool isDown) {
    static const char symbols[] = "!@#$%&'()_<>;\"^-+=:?/*,.",keys[] = "1234567890rtophjklzcvbnm";
    const char *symbol = strchr(symbols,c);
    if (c == '\0') return;
    if (symbol != NULL) { down[0xE0] = isDown;c = keys[symbol - symbols]; }
    if (c >= 'A' && c <= 'Z') { down[0xE1] = isDown;c += 32; }
    if (c >= 'a' && c <= 'z') down[0x04 + c - 'a'] = isDown;
    if (c >= '1' && c <= '9') down[0x1E + c - '1'] = isDown;
    if (c == '0') down[0x27] = isDown;
    if (c == '\n') down[0x28] = isDown;
    if (c == ' ') down[0x2C] = isDown;
    NXKeysChanged();
}

/**
 * @brief      Type some text, after any that is waiting. What there is no room for is lost.
 */
void NXType(const char *text) {
    if (typeStart == typeLength) typeStart = typeLength = 0;
    while (*text != '\0' && typeLength < TYPE_SIZE) typing[typeLength++] = *text++;
}

/**
 * @brief      Once a frame : the next step of it.
 */
void NXTypeFrame(void) {
    if (typeStart == typeLength) return;
    if (typeFrame == 0) _TypeKey(typing[typeStart],true);
    if (typeFrame == TYPE_DOWN) _TypeKey(typing[typeStart],false);
    if (++typeFrame == TYPE_FRAMES) { typeFrame = 0;typeStart++; }
}
