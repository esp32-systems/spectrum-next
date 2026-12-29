// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      input.c
//      Purpose :   Keys that aren't the Next's.
//      Date :      25th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      Print Screen    The menu, and so is F12 alone
//      Ctrl-Escape     Restart
//      Ctrl-F12        Turbo, on or off : as fast as it will go
//
//      The machine's keyboard gives each key here first. The gamepads and mouse are the machine's.
//

#include "specnext.h"
#include "input.h"
#include "menu.h"
#include "usb_keycodes.h"
#ifdef CPU_DEBUGGER
#include "z80_debugger.h"
#endif

#define ANY_CTRL        (0x11)                                                      // Modifiers' bits

static volatile bool resetWanted = false,turboWanted = false;

/**
 * @brief      A key has gone down. (This is in the keyboard's handler.)
 *
 * @return     true if it is used here, and the Next shouldn't have it.
 */
static bool _KeyPressed(uint8_t code,uint8_t modifiers) {
    const bool ctrl = (modifiers & ANY_CTRL) != 0;
    if (!(ctrl && code == KEY_F12) && MENKey(code)) return true;
    if (MENIsOpen()) return true;                                                   // (Ctrl-F12 does nothing in it.)
    #ifdef CPU_DEBUGGER
    DBGKeyPressed(code);
    if (DBGIsStopped()) return false;                                               // They are the debugger's.
    #endif
    if (ctrl && code == KEY_ESC) { resetWanted = true;return true; }
    if (ctrl && code == KEY_F12) { turboWanted = true;return true; }
    return false;
}

void INPInitialise(void) { NXSetKeyFilter(_KeyPressed); }

void INPUpdate(void) {
    if (resetWanted) { resetWanted = false;NXReset(false); }
    if (turboWanted) { turboWanted = false;NXSetSpeed(NXGetSpeed() == 0 ? 1 : 0); }
}
