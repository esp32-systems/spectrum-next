// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      menu.h
//      Purpose :   The menu, and the settings it changes.
//      Date :      25th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************

#pragma once
#include <stdint.h>
#include <stdbool.h>

#define MEN_COLUMNS     (46)
#define MEN_ROWS        (24)

//      menu.c
void MENOpen(void);
void MENClose(void);
bool MENIsOpen(void);                                                               // The Next is stopped.
bool MENUpdate(void);                                                               // Call it all the time : true if it is open
bool MENKey(uint8_t code);                                                          // One has gone down : true if it is the menu's
const char *MENGetText(int row);                                                    // What it shows (control.py)
int MENGetSelected(void);                                                           // The row chosen

//      settings.c
void SETLoad(char *cards[2]);                                                       // And put in the cards : these, or those saved
bool SETSave(void);
int SETGetVolume(void);                                                             // 0-100
void SETSetVolume(int percent);
