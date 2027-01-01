// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      menu.c
//      Purpose :   The menu : resetting, cards, programs, and the emulator's settings.
//      Date :      23rd December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      Print Screen or F12 opens it, over the Next's display, and the Next stops (and is silent) while
//      it is open.
//
//          Up, down                        Move
//          Return                          Do what is chosen, or change it
//          Left, right                     Change it
//          Print Screen, F12 or Escape     Close it
//
//      When it is closed, some keys are the Next's own function keys : F1 is a hard reset, F3 changes 50
//      or 60Hz, F4 is a soft reset, F8 changes the Z80's speed, F9 is the NMI button and F10 is Drive.
//
//      The keyboard's handler only puts keys in a queue. They are used by the task that runs the Next, so
//      nothing changes in the middle of a frame.
//

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include "menu.h"
#include "next_module.h"
#include "display_module.h"
#include "network_module.h"
#include "sound_module.h"
#include "storage_module.h"
#include "usb_keycodes.h"
#ifdef CPU_DEBUGGER
#include "z80_debugger.h"
#endif

#define COLUMNS         (MEN_COLUMNS)                                           // Characters across
#define ROWS            (MEN_ROWS)                                              // and down
#define FIRST_ROW       (2)                                                         // Of the items
#define VALUE_COLUMN    (24)                                                        // Where their values are
#define LIST_ROWS       (ROWS - FIRST_ROW - 2)                                      // Of the list of files
#define MAX_ENTRIES     (512)
#define SCALE           (3)                                                         // Pixel size
#define CELL_WIDTH      (6 * SCALE)                                                 // A character's size
#define CELL_HEIGHT     (8 * SCALE)
#define BOX_WIDTH       ((COLUMNS + 2) * CELL_WIDTH)                                // With a character's border
#define BOX_HEIGHT      ((ROWS + 2) * CELL_HEIGHT)
#define BOX_X           ((DSP_WIDTH - BOX_WIDTH) / 2)
#define BOX_Y           ((DSP_HEIGHT - BOX_HEIGHT) / 2)
#define KEYS            (16)                                                        // In the queue, a power of 2

#define COLOUR_BORDER   (0x404040)
#define COLOUR_PAPER    (0x101018)
#define COLOUR_INK      (0xFFFFFF)
#define COLOUR_TITLE    (0xFFD800)
#define COLOUR_OTHER    (0x808080)

typedef struct {
    const char *name;                                                               // NULL for a gap
    void (*value)(char *buffer,int size);                                           // What it is now, or NULL
    void (*change)(int direction);                                                  // Left (-1) or right (1), or NULL
    void (*choose)(void);                                                           // Return, or NULL : the same as right
} ITEM;

typedef struct {
    char name[FS_MAXFILENAMESIZE+1];
    bool isDirectory;
    bool isOther;                                                                   // Not one that this can use
} ENTRY;

enum { PROGRAM = 2,TAPE };                                                          // What a list is for : card 0 or 1, or these

static bool open = false;
static bool changed = false;                                                        // It needs drawing.
static bool settingsChanged = false;                                                // They need saving.
static NETSTATE networkState;                                                       // When it was last drawn
static int selected = 0;
static uint8_t keyQueue[KEYS];                                                      // From the keyboard's handler
static uint32_t keysIn = 0,keysOut = 0;
static bool browsing = false;                                                       // Choosing a file
static int browsingFor = PROGRAM;
static ENTRY *entries = NULL;                                                       // What is in the directory
static int entryCount,entry,top;                                                    // How many, the one chosen, the first shown
static char directory[FS_MAXFILENAMESIZE+1] = "/";
static char message[COLUMNS+1] = "";                                                // Said until the next key
static char text[ROWS][COLUMNS+1];                                                  // What is shown
static char shown[ROWS][COLUMNS];                                                   // What is on the display already
static uint8_t shownLit[ROWS];                                                         // and the row that is chosen
static bool drawBox = true;                                                         // None of it is

/**
 * @brief      A list that would start at the top of the storage starts in the computer's own directory, if there is one.
 */
static void _StartAtHome(void) {
    FSOBJECTINFO info;
    if (strcmp(directory,"/") == 0 && FSStatus("/software/spectrum-next",&info) >= 0 && info.isDirectory) strcpy(directory,"/software/spectrum-next");
}

// *******************************************************************************************
//
//                                      What it can do
//
// *******************************************************************************************

static void _Say(const char *format,...) {
    va_list args;
    va_start(args,format);
    vsnprintf(message,sizeof(message),format,args);
    va_end(args);
}

static void _HardReset(void) { MENClose();NXReset(true); }
static void _SoftReset(void) { MENClose();NXReset(false); }

static void _Button(bool drive) {
    if (NXPressNMI(drive)) MENClose(); else _Say("The Next isn't allowing it now");
}

static void _NMI(void) { _Button(false); }
static void _Drive(void) { _Button(true); }

static void _Speed(char *buffer,int size) {
    const int speed = NXGetSpeed();
    if (speed > 1) snprintf(buffer,size,"%d times",speed);                          // (-speed or control.py)
    else snprintf(buffer,size,"%s",(speed == 0) ? "Flat out" : "Normal");
}

static void _ChangeSpeed(int direction) { NXSetSpeed(NXGetSpeed() == 1 ? 0 : 1); }

static void _Rate(char *buffer,int size) {
    static const char *names[] = { "The program's","50Hz","60Hz" };
    snprintf(buffer,size,"%s",names[NXGetFrameRate()]);
}

static void _ChangeRate(int direction) { NXSetFrameRate((NXGetFrameRate() + direction + 3) % 3); }

static void _Picture(char *buffer,int size) { snprintf(buffer,size,"%s",NXGetWide() ? "Wide (1280)" : "Normal (960)"); }
static void _ChangePicture(int direction) { NXSetWide(!NXGetWide()); }

static void _Volume(char *buffer,int size) { snprintf(buffer,size,"%d%%",SETGetVolume()); }
static void _ChangeVolume(int direction) { SETSetVolume((SETGetVolume() / 10 * 10 + direction * 10 + 110) % 110); }

//
//      The joysticks : what the program (or the card's CONFIG.INI) says, or always one type.
//
static void _Joystick(int n,char *buffer,int size) {
    static const char *names[] = {
        "The program's","Sinclair 2","Kempston 1","Cursor","Sinclair 1","Kempston 2","Mega Drive 1","Mega Drive 2","Chosen keys"
    };
    snprintf(buffer,size,"%s",names[NXGetJoystick(n)]);
}

static void _ChangeJoystick(int n,int direction) {
    NXSetJoystick(n,(NXGetJoystick(n) + direction + NX_JOYSTICK_TYPES) % NX_JOYSTICK_TYPES);
}

static void _Left(char *buffer,int size) { _Joystick(0,buffer,size); }
static void _ChangeLeft(int direction) { _ChangeJoystick(0,direction); }
static void _Right(char *buffer,int size) { _Joystick(1,buffer,size); }
static void _ChangeRight(int direction) { _ChangeJoystick(1,direction); }

//
//      The mouse's speed : its movement is divided by 1 to 8.
//
static void _Mouse(char *buffer,int size) { snprintf(buffer,size,"1/%d",NXGetMouseDivisor()); }

static void _ChangeMouse(int direction) {
    NXSetMouseDivisor((NXGetMouseDivisor() - 1 - direction + NX_MOUSE_SPEEDS) % NX_MOUSE_SPEEDS + 1);
}

//
//      The network : off, its address, or why it hasn't one. (It is redrawn if that changes.)
//
static void _Network(char *buffer,int size) {
    static const char *states[] = { "Off","Not working","No cable","No address yet" };
    networkState = NETGetState();
    snprintf(buffer,size,"%s",(networkState == NET_READY) ? NETGetAddress() : states[networkState]);
}

static void _ChangeNetwork(int direction) { NETSetOn(!NETIsOn()); }

static void _Zone(char *buffer,int size) { snprintf(buffer,size,"%s",NETGetZoneName()); }
static void _ChangeZone(int direction) { NETSetZone((NETGetZone() + direction + NET_ZONES) % NET_ZONES); }

static void _Card(int n,char *buffer,int size) {
    const char *name = NXCardName(n),*slash = strrchr(name,'/');
    snprintf(buffer,size,"%s%s",name[0] == '\0' ? "None" : slash == NULL ? name : slash + 1,
                                                                    name[0] == '\0' || NXCardInserted(n) ? "" : " (not there)");
}

static void _Card1(char *buffer,int size) { _Card(0,buffer,size); }
static void _Card2(char *buffer,int size) { _Card(1,buffer,size); }

static void _Browse(int what);
static void _BrowseCard1(void) { _Browse(0); }
static void _BrowseCard2(void) { _Browse(1); }
static void _BrowseProgram(void) { _Browse(PROGRAM); }
static void _BrowseTape(void) { _Browse(TAPE); }

static void _Tape(char *buffer,int size) {
    const char *name = NXTapeName(),*slash = strrchr(name,'/');
    snprintf(buffer,size,"%s",name[0] == '\0' ? "None" : slash == NULL ? name : slash + 1);
}
static void _TapeAt(char *buffer,int size) { snprintf(buffer,size,"%d%%",NXTapePercent()); }
static void _Rewind(void) { NXTapeRewind(); }
static void _TapeSpeed(char *buffer,int size) { snprintf(buffer,size,"%s",NXTapeIsFast() ? "Flat out" : "As a real one"); }
static void _ChangeTapeSpeed(int direction) { NXTapeSetFast(!NXTapeIsFast()); }

static const ITEM items[] = {
    { "Reset",NULL,NULL,_HardReset },
    { "Soft reset",NULL,NULL,_SoftReset },
    { "NMI button",NULL,NULL,_NMI },
    { "Drive button",NULL,NULL,_Drive },
    { NULL,NULL,NULL,NULL },
    { "Load a program",NULL,NULL,_BrowseProgram },
    { "SD card 1",_Card1,NULL,_BrowseCard1 },
    { "SD card 2",_Card2,NULL,_BrowseCard2 },
    { "Tape",_Tape,NULL,_BrowseTape },
    { "Rewind it",_TapeAt,NULL,_Rewind },
    { "Tapes load",_TapeSpeed,_ChangeTapeSpeed,NULL },
    { NULL,NULL,NULL,NULL },
    { "Speed",_Speed,_ChangeSpeed,NULL },
    { "Frames",_Rate,_ChangeRate,NULL },
    { "Picture",_Picture,_ChangePicture,NULL },
    { "Volume",_Volume,_ChangeVolume,NULL },
    { "Left joystick",_Left,_ChangeLeft,NULL },
    { "Right joystick",_Right,_ChangeRight,NULL },
    { "Mouse speed",_Mouse,_ChangeMouse,NULL },
    { "Network",_Network,_ChangeNetwork,NULL },
    { "Time zone",_Zone,_ChangeZone,NULL },
    { NULL,NULL,NULL,NULL },
    { "Close",NULL,NULL,MENClose }
};

#define ITEMS           ((int)(sizeof(items) / sizeof(ITEM)))

// *******************************************************************************************
//
//                                       Choosing a file
//
// *******************************************************************************************

//
//      It lists the directories, and the files of the right types ; for a card, "(none)" as well.
//      Choosing the first card resets the Next, to start from it.
//
static int _Compare(const void *a,const void *b) {
    const ENTRY *ea = a,*eb = b;
    if (ea->isDirectory != eb->isDirectory) return ea->isDirectory ? -1 : 1;
    if (ea->isOther != eb->isOther) return ea->isOther ? 1 : -1;
    return strcasecmp(ea->name,eb->name);
}

static bool _IsWanted(const char *name) {
    static const char *types[3][4] = { { ".img",".mmc",NULL },{ ".nex",".sna",".snx",NULL },{ ".tzx",".tap",NULL } };
    const char *type = strrchr(name,'.');
    if (type == NULL) return false;
    for (const char **t = types[browsingFor < PROGRAM ? 0 : browsingFor - PROGRAM + 1];*t != NULL;t++) if (strcasecmp(type,*t) == 0) return true;
    return false;
}

static void _AddEntry(const char *name,bool isDirectory) {
    strcpy(entries[entryCount].name,name);
    entries[entryCount].isOther = false;entries[entryCount++].isDirectory = isDirectory;
}

/**
 * @brief      Add what is in the directory. All of it is shown, so that one with nothing for this in it doesn't look
 *             empty. What can't be used is grey, after the rest, and doesn't take the last quarter of the room.
 */
static void _AddFound(const char *name,bool isDirectory,bool isWanted) {
    if (!isDirectory && !isWanted && entryCount >= MAX_ENTRIES * 3 / 4) return;
    _AddEntry(name,isDirectory);
    entries[entryCount - 1].isOther = !isDirectory && !isWanted;
}

static void _ReadDirectory(void) {
    entryCount = entry = top = 0;
    if (browsingFor != PROGRAM) _AddEntry("(none)",false);
    if (strcmp(directory,"/") != 0) _AddEntry("..",true);
    int first = entryCount;
    int32_t h = FSOpenDirectory(directory);
    if (h < 0) return;
    FSOBJECTINFO info;
    int32_t e;
    while (entryCount < MAX_ENTRIES && ((e = FSReadDirectory(h,&info)) == 0 || e == FSERR_BADNAME)) {
        if (e != 0 || info.name[0] == '.' || info.isHidden) continue;
        _AddFound(info.name,info.isDirectory,_IsWanted(info.name));
    }
    FSCloseDirectory(h);
    qsort(entries + first,entryCount - first,sizeof(ENTRY),_Compare);
}

static void _Browse(int what) {
    if (!STGIsAvailable()) { _Say("There is no storage");return; }
    if (entries == NULL) entries = malloc(sizeof(ENTRY) * MAX_ENTRIES);
    if (entries == NULL) { _Say("There is no memory for it");return; }
    _StartAtHome();
    browsing = true;browsingFor = what;
    _ReadDirectory();
}

/**
 * @brief      Return, on the list.
 */
static void _ChooseEntry(void) {
    if (entryCount == 0) return;
    ENTRY *e = &entries[entry];
    if (e->isOther) { _Say("That file can't be used here");return; }
    char name[FS_MAXFILENAMESIZE+1];
    if (e->isDirectory && strcmp(e->name,"..") == 0) {                              // Up a directory
        char *slash = strrchr(directory,'/');
        slash[slash == directory ? 1 : 0] = '\0';
        _ReadDirectory();
        return;
    }
    if (strlen(directory) + strlen(e->name) + 1 > FS_MAXFILENAMESIZE) { _Say("The name is too long");return; }
    strcpy(name,directory);
    if (name[1] != '\0') strcat(name,"/");
    strcat(name,e->name);
    if (e->isDirectory) { strcpy(directory,name);_ReadDirectory();return; }         // Into one
    if (browsingFor == PROGRAM) {
        if (NXLoadProgram(name)) MENClose(); else _Say("It can't be loaded");
        return;
    }
    const bool none = strcmp(e->name,"(none)") == 0;
    if (browsingFor == TAPE) {
        if (!NXInsertTape(none ? NULL : name)) { _Say("It isn't a tape");return; }
        settingsChanged = true;browsing = false;
        return;
    }
    if (!NXInsertCard(browsingFor,none ? NULL : name)) { _Say("It can't be opened");return; }
    settingsChanged = true;browsing = false;
    if (browsingFor == 0) _HardReset();
}

// *******************************************************************************************
//
//                                         Drawing
//
// *******************************************************************************************

static void _Print(int row,int column,const char *s) {
    for (;*s != '\0' && column < COLUMNS;column++) text[row][column] = *s++;
}

/**
 * @brief      Draw a character on the frame buffer.
 */
static void _DrawCharacter(uint8_t *fb,int column,int row,uint8_t c,uint32_t ink,uint32_t paper) {
    uint8_t *start = fb + (BOX_Y + (row + 1) * CELL_HEIGHT) * DSP_STRIDE + (BOX_X + (column + 1) * CELL_WIDTH) * DSP_BYTES_PER_PIXEL;
    const uint8_t *glyph = commonFont + ((c < 0x20 || c > 0x7E ? '?' : c) - 0x20) * 5;
    for (int line = 0;line < CELL_HEIGHT;line++) {
        uint8_t *p = start + line * DSP_STRIDE;
        for (int i = 0;i < CELL_WIDTH;i++) {
            const bool on = i / SCALE < 5 && (glyph[i / SCALE] & (1 << (line / SCALE)));
            const uint32_t colour = on ? ink : paper;
            *p++ = colour;*p++ = colour >> 8;*p++ = colour >> 16;
        }
    }
}

/**
 * @brief      Is a row of the list a file that can't be used ?
 */
static bool _IsOther(int row) {
    const int i = top + row - FIRST_ROW;
    return browsing && row >= FIRST_ROW && row < FIRST_ROW + LIST_ROWS && i < entryCount && entries[i].isOther;
}

/**
 * @brief      Work out what is shown, and draw it.
 */
static void _Draw(void) {
    static const char *titles[] = { "SD card 1","SD card 2","Load a program" };
    const char *title = browsing ? titles[browsingFor] : "ZX Spectrum Next";
    memset(text,' ',sizeof(text));
    for (int row = 0;row < ROWS;row++) text[row][COLUMNS] = '\0';
    _Print(0,(COLUMNS - (int)strlen(title)) / 2,title);
    if (browsing) {
        _Print(1,0,directory);
        if (entry < top) top = entry;
        if (entry >= top + LIST_ROWS) top = entry - LIST_ROWS + 1;
        for (int i = 0;i < LIST_ROWS && top + i < entryCount;i++) {
            _Print(FIRST_ROW + i,1,entries[top + i].name);
            int length = strlen(entries[top + i].name);
            if (entries[top + i].isDirectory) _Print(FIRST_ROW + i,length + 1,"/");
        }
        if (entryCount == 0) _Print(FIRST_ROW,1,"Nothing here");
    }
    for (int i = 0;i < ITEMS && !browsing;i++) {
        if (items[i].name == NULL) continue;
        _Print(FIRST_ROW + i,1,items[i].name);
        if (items[i].value != NULL) {
            char value[COLUMNS+1];
            items[i].value(value,sizeof(value));
            int column = COLUMNS - (int)strlen(value),first = strlen(items[i].name) + 2;
            if (column > VALUE_COLUMN) column = VALUE_COLUMN;                       // A long one starts further left
            _Print(FIRST_ROW + i,column < first ? first : column,value);
        }
    }
    _Print(ROWS - 2,(COLUMNS - (int)strlen(message)) / 2,message);
    _Print(ROWS - 1,0,browsing ? "RETURN chooses, ESC goes back" : "RETURN or arrows change, ESC closes");

    uint8_t *fb = DSPGetFrameBuffer();
    if (fb == NULL) return;
    if (drawBox) DSPFillRect(BOX_X,BOX_Y,BOX_WIDTH,BOX_HEIGHT,COLOUR_BORDER);
    for (int row = 0;row < ROWS;row++) {                                            // Only what has changed, or it flashes
        const bool lit = row == MENGetSelected();
        const bool isOther = _IsOther(row);
        const uint8_t look = lit | (isOther << 1);
        if (!drawBox && look == shownLit[row] && memcmp(shown[row],text[row],COLUMNS) == 0) continue;
        memcpy(shown[row],text[row],COLUMNS);shownLit[row] = look;
        const uint32_t colour = isOther ? COLOUR_OTHER : (row == 0) ? COLOUR_TITLE : COLOUR_INK,ink = lit ? COLOUR_PAPER : colour,paper = lit ? colour : COLOUR_PAPER;
        for (int column = 0;column < COLUMNS;column++) _DrawCharacter(fb,column,row,text[row][column],ink,paper);
        if (!drawBox) DSPFlush(BOX_Y + (row + 1) * CELL_HEIGHT,CELL_HEIGHT);
    }
    if (!drawBox) return;
    const char *commit = NXBuildCommit();                                           // In the frame's bottom edge, on the right
    int start = COLUMNS + 1 - (int)strlen(commit);
    for (int i = 0;commit[i] != '\0';i++) _DrawCharacter(fb,start + i,ROWS,commit[i],COLOUR_INK,COLOUR_BORDER);
    DSPFlush(BOX_Y,BOX_HEIGHT);
    drawBox = false;
}

// *******************************************************************************************
//
//                              Opening, closing, and its keys
//
// *******************************************************************************************

bool MENIsOpen(void) { return open; }

void MENOpen(void) {
    if (open) return;
    open = changed = drawBox = true;browsing = false;selected = 0;message[0] = '\0';
    SNDMute(true);
}

void MENClose(void) {
    if (!open) return;
    open = browsing = false;
    if (settingsChanged && !SETSave()) LOG("Can't save the settings");
    settingsChanged = false;
    SNDMute(NXIsPaused());
    NXSetSpeed(NXGetSpeed());                                                       // (Time starts again from now.)
    NXRedrawAll();
}

/**
 * @brief      What it is showing, for control.py.
 *
 * @return     A row of COLUMNS characters.
 */
const char *MENGetText(int row) { return text[row]; }

int MENGetSelected(void) { return FIRST_ROW + (browsing ? entry - top : selected); }

/**
 * @brief      A key, when the list of files is shown.
 */
static void _BrowseKey(uint8_t code) {
    switch (code) {
        case KEY_UP:        entry--;break;
        case KEY_DOWN:      entry++;break;
        case KEY_PAGEUP:    entry -= LIST_ROWS;break;
        case KEY_PAGEDOWN:  entry += LIST_ROWS;break;
        case KEY_ENTER: case KEY_KPENTER: _ChooseEntry();break;
        case KEY_ESC:       browsing = false;break;
        default:
            if (code >= KEY_A && code <= KEY_Z) for (int i = 1;i <= entryCount;i++) { // The first name with that letter, or the next
                const int e = (entry + i) % entryCount;
                if ((entries[e].name[0] | 0x20) == code - KEY_A + 'a') { entry = e;break; }
            }
    }
    if (entry >= entryCount) entry = entryCount - 1;
    if (entry < 0) entry = 0;
}

/**
 * @brief      A key, when the menu is.
 */
static void _MenuKey(uint8_t code) {
    const ITEM *item = &items[selected];
    int direction = (code == KEY_LEFT) ? -1 : 1;
    switch (code) {
        case KEY_UP: case KEY_DOWN:                                                 // Past any gap, and round
            direction = (code == KEY_UP) ? ITEMS - 1 : 1;
            do { selected = (selected + direction) % ITEMS; } while (items[selected].name == NULL);
            break;
        case KEY_ENTER: case KEY_KPENTER:
            if (item->choose != NULL) { item->choose();break; }
            // Fall through : the same as right
            __attribute__((fallthrough));
        case KEY_LEFT: case KEY_RIGHT:
            if (item->change != NULL) { item->change(direction);settingsChanged = true; }
            break;
        case KEY_ESC:
            MENClose();break;
    }
}

/**
 * @brief      A function key, when it is closed. Two of them can be turned off by the program, as on a Next.
 */
static void _FunctionKey(uint8_t code) {
    switch (code) {
        case KEY_F1:  NXReset(true);break;
        case KEY_F3:  if (NXReadRegister(0x06) & 0x20) NXWriteRegister(0x05,NXReadRegister(0x05) ^ 4);break;
        case KEY_F4:  NXReset(false);break;
        case KEY_F8:  if (NXReadRegister(0x06) & 0x80) NXWriteRegister(0x07,(NXReadRegister(0x07) + 1) & 3);break;
        case KEY_F9:  NXPressNMI(false);break;
        case KEY_F10: NXPressNMI(true);break;
    }
}

/**
 * @brief      Use any keys pressed, and draw it if it has changed. Call it all the time.
 *
 * @return     true if it is open, so the Next is stopped.
 */
bool MENUpdate(void) {
    while (keysOut != __atomic_load_n(&keysIn,__ATOMIC_ACQUIRE)) {
        const uint8_t code = keyQueue[keysOut++ % KEYS];
        if (code == KEY_SYSRQ || code == KEY_F12) { if (open) MENClose(); else MENOpen(); }
        else if (!open) _FunctionKey(code);
        else {
            changed = true;message[0] = '\0';
            if (browsing) _BrowseKey(code); else _MenuKey(code);
        }
    }
    if (open && !browsing && NETGetState() != networkState) changed = true;
    if (open && changed) { changed = false;_Draw(); }
    return open;
}

/**
 * @brief      A key has been pressed (in the keyboard's handler).
 *
 * @param[in]  code  Its USB code
 *
 * @return     true if it is for the menu, and the Next shouldn't have it.
 */
bool MENKey(uint8_t code) {
    #ifdef CPU_DEBUGGER
    if (DBGIsShowing()) return false;
    #endif
    if (!open && code != KEY_SYSRQ && code != KEY_F12 && !(code >= KEY_F1 && code <= KEY_F10)) return false;
    keyQueue[keysIn % KEYS] = code;
    __atomic_store_n(&keysIn,keysIn + 1,__ATOMIC_RELEASE);
    return true;
}
