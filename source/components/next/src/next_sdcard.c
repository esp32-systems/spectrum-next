// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      next_sdcard.c
//      Purpose :   The two SD cards : image files, by the SPI port.
//      Date :      23rd December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      Each byte written to a card gives one back. What port $EB reads is from the exchange before,
//      and reading it starts another, of $FF. The cards are SDHC : addresses are in sectors.
//

#include <string.h>
#include "next_module_local.h"
#include "next_devices.h"
#include "storage_module.h"

#define CARDS           (2)
#define SECTOR          (512)
#define SAVE_FRAMES     (25)                                                        // After the last write
#define FLASH           (2)                                                         // Not a card, but it can be selected

//
//      The first byte of an answer
//
#define IS_IDLE         (0x01)
#define IS_ILLEGAL      (0x04)
#define IS_OUTSIDE      (0x20)

#define TOKEN_BLOCK     (0xFE)
#define TOKEN_MORE      (0xFC)                                                      // One of several being written
#define TOKEN_STOP      (0xFD)

typedef struct _SDCARD {
    int32_t handle;                                                                 // The file, -ve for no card
    uint32_t sectors;
    bool writable;
    int unsaved;                                                                    // Frames until what is written is made safe
    bool idle,application;                                                          // Not started ; the last was CMD55
    uint8_t command[6];
    int commandSize;
    uint8_t out[SECTOR + 24];                                                       // What it is sending
    int outSize,outDone;
    uint32_t sector;                                                                // For reading or writing several
    bool reading;
    enum { NOT_WRITING,WRITE_ONE,WRITE_MANY } writing;
    bool inBlock;
    uint8_t block[SECTOR + 2];                                                      // Being written
    int blockSize;
} SDCARD;

static SDCARD cards[CARDS] = { { .handle = -1 },{ .handle = -1 } };
static char names[CARDS][FS_MAXFILENAMESIZE+1];                                     // Kept even if one isn't there
static int selected = -1;
static uint8_t latch = 0xFF;                                                        // From the last exchange

/**
 * @brief      Put a card in.
 *
 * @param[in]  n         0 or 1
 * @param[in]  fileName  An image of it, in the storage. NULL to take it out
 *
 * @return     false if it can't be opened.
 */
bool NXInsertCard(int n,char *fileName) {
    if (n < 0 || n >= CARDS) return false;
    SDCARD *c = &cards[n];
    if (c->handle >= 0) FSClose(c->handle);
    memset(c,0,sizeof(SDCARD));
    snprintf(names[n],sizeof(names[n]),"%s",fileName == NULL ? "" : fileName);
    c->handle = -1;c->idle = true;
    if (fileName == NULL) return true;
    c->handle = FSOpenMode(fileName,FSMODE_READ | FSMODE_WRITE);
    c->writable = c->handle >= 0;
    if (c->handle < 0) c->handle = FSOpenMode(fileName,FSMODE_READ);
    if (c->handle < 0) return false;
    c->sectors = (uint32_t)FSSize(c->handle) / SECTOR;
    if (FSFastSeek(c->handle) < 0) LOG("%s is in many pieces, so it may be slow",fileName);
    return true;
}

const char *NXCardName(int n) { return names[n]; }
bool NXCardInserted(int n) { return n >= 0 && n < CARDS && cards[n].handle >= 0; }

// *******************************************************************************************
//
//                                          Its answers
//
// *******************************************************************************************

static void _Send(SDCARD *c,const uint8_t *data,int size) {
    memcpy(c->out + c->outSize,data,size);
    c->outSize += size;
}

static void _SendByte(SDCARD *c,uint8_t data) { _Send(c,&data,1); }

/**
 * @brief      Send a block of data. The CRCs are never checked, so aren't worked out.
 */
static void _SendBlock(SDCARD *c,const uint8_t *data,int size) {
    static const uint8_t before[2] = { 0xFF,TOKEN_BLOCK },after[2] = { 0xFF,0xFF };
    _Send(c,before,2);_Send(c,data,size);_Send(c,after,2);
}

static void _SendSector(SDCARD *c) {
    static uint8_t data[SECTOR];
    if (c->sector >= c->sectors || FSSeek(c->handle,c->sector * SECTOR) < 0 || FSRead(c->handle,data,SECTOR) != SECTOR) {
        _SendByte(c,0x08);                                                          // Out of range
        c->reading = false;
        return;
    }
    c->sector++;
    _SendBlock(c,data,SECTOR);
}

/**
 * @brief      Do a command.
 */
static void _Command(SDCARD *c) {
    const int n = c->command[0] & 63;
    const uint32_t value = (c->command[1] << 24) | (c->command[2] << 16) | (c->command[3] << 8) | c->command[4];
    const uint8_t ok = c->idle ? IS_IDLE : 0;
    const bool application = c->application;
    c->application = false;c->reading = false;c->writing = NOT_WRITING;c->inBlock = false;
    c->outSize = c->outDone = 0;
    _SendByte(c,0xFF);                                                              // (It takes a byte to think.)
    if (application && (n == 41 || n == 23 || n == 51 || n == 13)) {
        static const uint8_t configuration[8] = { 0x02,0xB5,0x80,0x00,0,0,0,0 };
        static const uint8_t status[64];
        if (n == 41) c->idle = false;
        _SendByte(c,(n == 41) ? 0 : ok);
        if (n == 51) _SendBlock(c,configuration,8);
        if (n == 13) { _SendByte(c,0);_SendBlock(c,status,64); }
        return;
    }
    switch (n) {
        case 0: c->idle = true;_SendByte(c,IS_IDLE);break;                          // Reset
        case 1: c->idle = false;_SendByte(c,0);break;                               // Start
        case 8:                                                                     // Can it use this voltage ?
            _SendByte(c,ok);
            _SendByte(c,0);_SendByte(c,0);_SendByte(c,c->command[3] & 15);_SendByte(c,c->command[4]);
            break;
        case 9: {                                                                   // Its size, and what it can do
            const uint32_t size = c->sectors / 1024 - 1;
            const uint8_t csd[16] = { 0x40,0x0E,0x00,0x32,0x5B,0x59,0x00,(size >> 16) & 0x3F,size >> 8,size,
                                      0x7F,0x80,0x0A,0x40,0x00,0x01 };
            _SendByte(c,ok);_SendBlock(c,csd,16);
            break;
        }
        case 10: {                                                                  // Its name
            static const uint8_t cid[16] = { 0x03,'S','D','I','M','A','G','E',0x10,0,0,0,1,0x01,0xAC,0x01 };
            _SendByte(c,ok);_SendBlock(c,cid,16);
            break;
        }
        case 12: _SendByte(c,0xFF);_SendByte(c,ok);break;                           // Stop reading
        case 13: _SendByte(c,ok);_SendByte(c,0);break;                              // Status
        case 16: case 59: _SendByte(c,ok);break;                                    // Block size, CRCs on
        case 17: case 18:                                                           // Read one, or until it is stopped
            if (value >= c->sectors) { _SendByte(c,IS_OUTSIDE);break; }
            _SendByte(c,ok);
            c->sector = value;c->reading = n == 18;
            _SendSector(c);
            break;
        case 24: case 25:                                                           // Write them
            if (value >= c->sectors) { _SendByte(c,IS_OUTSIDE);break; }
            _SendByte(c,ok);
            c->sector = value;c->writing = (n == 25) ? WRITE_MANY : WRITE_ONE;
            break;
        case 55: c->application = true;_SendByte(c,ok);break;                       // The next is an "application" one
        case 58: _SendByte(c,ok);_SendByte(c,c->idle ? 0x40 : 0xC0);_SendByte(c,0xFF);_SendByte(c,0x80);_SendByte(c,0);break;
        default: _SendByte(c,ok | IS_ILLEGAL);break;
    }
}

/**
 * @brief      A block has been written.
 */
static void _WriteSector(SDCARD *c) {
    bool ok = c->writable && c->sector < c->sectors && FSSeek(c->handle,c->sector * SECTOR) >= 0 &&
              FSWrite(c->handle,c->block,SECTOR) == SECTOR;
    c->sector++;c->unsaved = SAVE_FRAMES;
    c->inBlock = false;
    if (c->writing == WRITE_ONE) c->writing = NOT_WRITING;
    c->outSize = c->outDone = 0;
    _SendByte(c,ok ? 0xE5 : 0xED);                                                  // It was taken, or not ; then busy
    _SendByte(c,0);_SendByte(c,0);
}

/**
 * @brief      Give a card a byte, and get one.
 */
static uint8_t KEEPINRAM(_Exchange)(SDCARD *c,uint8_t data) {
    uint8_t answer = 0xFF;
    if (c->outDone == c->outSize && c->reading) { c->outSize = c->outDone = 0;_SendSector(c); }
    if (c->outDone < c->outSize) answer = c->out[c->outDone++];
    if (c->inBlock) {
        c->block[c->blockSize++] = data;
        if (c->blockSize == SECTOR + 2) _WriteSector(c);
        return answer;
    }
    if (c->commandSize == 0) {
        if (c->writing != NOT_WRITING) {
            if (data == ((c->writing == WRITE_ONE) ? TOKEN_BLOCK : TOKEN_MORE)) { c->inBlock = true;c->blockSize = 0;return answer; }
            if (data == TOKEN_STOP && c->writing == WRITE_MANY) {
                static const uint8_t busy[3] = { 0xFF,0,0 };
                c->writing = NOT_WRITING;c->outSize = c->outDone = 0;
                _Send(c,busy,3);
                return answer;
            }
        }
        if ((data & 0xC0) != 0x40) return answer;                                   // Not a command
    }
    c->command[c->commandSize++] = data;
    if (c->commandSize == 6) { c->commandSize = 0;_Command(c); }
    return answer;
}

// *******************************************************************************************
//
//                                          The ports
//
// *******************************************************************************************

/**
 * @brief      Port $E7 : choose one.
 */
void NXSPISelect(uint8_t data) {
    const int swap = (nx.nr[0x0A] >> 5) & 1,was = selected;
    selected = ((data & 3) == 2) ? swap : ((data & 3) == 1) ? 1 - swap : -1;
    if (data == 0x7F && nx.config) selected = FLASH;                                // (There is nothing in it here.)
    if (was != selected && was >= 0 && was < CARDS) {
        cards[was].commandSize = 0;cards[was].inBlock = false;
    }
}

static uint8_t KEEPINRAM(_Transfer)(uint8_t data) {
    if (selected < 0 || selected >= CARDS || cards[selected].handle < 0) return 0xFF;
    return _Exchange(&cards[selected],data);
}

void KEEPINRAM(NXSPIWrite)(uint8_t data) { latch = _Transfer(data); }

uint8_t KEEPINRAM(NXSPIRead)(void) {
    const uint8_t was = latch;
    latch = _Transfer(0xFF);
    return was;
}

/**
 * @brief      A frame has gone : save what has been written, if there has been no more for a while.
 */
void NXCardEndFrame(void) {
    for (int n = 0;n < CARDS;n++) if (cards[n].unsaved > 0 && --cards[n].unsaved == 0) FSSync(cards[n].handle);
}

void NXSPIReset(void) { selected = -1; }
