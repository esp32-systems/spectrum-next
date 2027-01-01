// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      settings.c
//      Purpose :   The settings, and keeping them in a file on the storage.
//      Date :      23rd December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      The file is next.cfg : a line for each, its name and value. A line that
//      isn't known, or a value that can't be, is ignored. It is written when the menu closes, if
//      something was changed. The command line's options are used after it is read.
//

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "menu.h"
#include "next_module.h"
#include "network_module.h"
#include "sound_module.h"
#include "storage_module.h"

#ifdef RUNTIME
#define FILE_NAME       "/next.cfg"
#else
#define FILE_NAME       "/software/spectrum-next/next.cfg"                          // The rest of the card is for other things.
#endif
#define OLD_NAME        "/specnext.cfg"                                             // What it was, until 25th December 2026
#define FILE_SIZE       (1024)                                                      // The most that is read
#ifdef RUNTIME
#define USUAL_CARD      "next.img"
#else
#define USUAL_CARD      STG_ROMS "spectrum-next/next.img"
#endif
#define USUAL_VOLUME    (70)

static int volume = USUAL_VOLUME;

int SETGetVolume(void) { return volume; }
void SETSetVolume(int percent) { volume = percent;SNDSetVolume(percent); }

static int _GetSpeed(void) { return NXGetSpeed() == 0; }
static void _SetSpeed(int n) { NXSetSpeed(n ? 0 : 1); }
static int _GetWide(void) { return NXGetWide(); }
static void _SetWide(int n) { NXSetWide(n != 0); }
static int _GetLeft(void) { return NXGetJoystick(0); }
static void _SetLeft(int n) { NXSetJoystick(0,n); }
static int _GetRight(void) { return NXGetJoystick(1); }
static void _SetRight(int n) { NXSetJoystick(1,n); }
static int _GetNetwork(void) { return NETIsOn(); }
static void _SetNetwork(int n) { NETSetOn(n != 0); }

static int _GetTape(void) { return NXTapeIsFast(); }
static void _SetTape(int n) { NXTapeSetFast(n != 0); }

static const struct {
    const char *name;
    int low,high;                                                                   // What it can be
    int (*get)(void);
    void (*set)(int value);
} settings[] = {
    { "flatout",0,1,_GetSpeed,_SetSpeed },
    { "frames",0,2,NXGetFrameRate,NXSetFrameRate },                                 // The program's, 50Hz, 60Hz
    { "wide",0,1,_GetWide,_SetWide },
    { "volume",0,100,SETGetVolume,SETSetVolume },
    { "left",0,NX_JOYSTICK_TYPES - 1,_GetLeft,_SetLeft },                           // The program's, or NextREG $05's types + 1
    { "right",0,NX_JOYSTICK_TYPES - 1,_GetRight,_SetRight },
    { "mouse",1,NX_MOUSE_SPEEDS,NXGetMouseDivisor,NXSetMouseDivisor },              // Its movement is divided by this
    { "tapefast",0,1,_GetTape,_SetTape },                                           // The Next is flat out as it loads
    { "network",0,1,_GetNetwork,_SetNetwork },                                      // On
    { "zone",0,NET_ZONES - 1,NETGetZone,NETSetZone }                                // Its number, in clock.c
};

#define SETTINGS        ((int)(sizeof(settings) / sizeof(settings[0])))

/**
 * @brief      Use a line of the file.
 */
static void _UseLine(char *line,char cards[2][FS_MAXFILENAMESIZE+1]) {
    char *value = strchr(line,' ');
    if (value == NULL) return;
    *value++ = '\0';
    for (int n = 0;n < 2;n++) if (strcmp(line,n ? "card2" : "card1") == 0) snprintf(cards[n],FS_MAXFILENAMESIZE + 1,"%s",value);
    if (strcmp(line,"tape") == 0) NXInsertTape(value);
    const int number = atoi(value);
    for (int i = 0;i < SETTINGS;i++)
        if (strcmp(line,settings[i].name) == 0 && number >= settings[i].low && number <= settings[i].high) settings[i].set(number);
}

/**
 * @brief      Read the settings, if there are any, and put in the cards. The storage must have been started.
 *
 * @param      wanted  Cards to put in instead, or NULLs
 */
void SETLoad(char *wanted[2]) {
    char data[FILE_SIZE+1],cards[2][FS_MAXFILENAMESIZE+1] = { USUAL_CARD,"" };
    int32_t h = STGIsAvailable() ? FSOpenMode(FILE_NAME,FSMODE_READ) : -1;
    if (h < 0 && STGIsAvailable()) h = FSOpenMode(OLD_NAME,FSMODE_READ);
    if (h >= 0) {
        int32_t size = FSRead(h,data,FILE_SIZE);
        FSClose(h);
        data[size < 0 ? 0 : size] = '\0';
        for (char *line = strtok(data,"\r\n");line != NULL;line = strtok(NULL,"\r\n")) _UseLine(line,cards);
    }
    for (int n = 0;n < 2;n++) {
        char *name = (wanted[n] != NULL) ? wanted[n] : cards[n];
        if (name[0] != '\0' && !NXInsertCard(n,name)) LOG("There is no card %s",name);
    }
}

/**
 * @brief      Write the settings.
 *
 * @return     false if they can't be.
 */
bool SETSave(void) {
    char data[FILE_SIZE];
    int size = 0;
    for (int i = 0;i < SETTINGS;i++) size += snprintf(data + size,sizeof(data) - size,"%s %d\n",settings[i].name,settings[i].get());
    for (int n = 0;n < 2;n++) size += snprintf(data + size,sizeof(data) - size,"card%d %s\n",n + 1,NXCardName(n));
    if (NXTapeName()[0] != '\0') size += snprintf(data + size,sizeof(data) - size,"tape %s\n",NXTapeName());
    #ifndef RUNTIME
    if (STGIsAvailable()) FSCreateDirectory("/software"),FSCreateDirectory("/software/spectrum-next");
    #endif
    int32_t h = STGIsAvailable() ? FSOpenMode(FILE_NAME,FSMODE_WRITE | FSMODE_CREATE) : -1;
    if (h < 0) return false;
    bool ok = FSWrite(h,data,size) == size;
    return FSClose(h) >= 0 && ok;
}
