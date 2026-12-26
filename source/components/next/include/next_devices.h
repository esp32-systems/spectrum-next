// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      next_devices.h
//      Purpose :   What the machine's other parts do for its registers and ports.
//      Date :      23rd December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************

#pragma once

#include <stdint.h>
#include <stdbool.h>

//
//      The picture
//
bool NXVideoInitialise(void);
bool NXVideoReady(void);                                                            // It has finished the last frame
void NXStartFrame(bool draw);
void NXEndLine(int row);                                                            // Of the frame : 0 is 32 before the 192
void NXEndFrame(void);
void NXVideoSync(void);                                                             // Draw up to now, before a change
void NXVideoRegister(uint8_t reg);                                                  // This has changed
void NXSetColour(int palette,int index,int value);                                  // 9 bits, and priority above them
void NXSetBorder(uint8_t colour);
uint8_t NXFloatingBus(void);
void NXContentionChanged(void);

//
//      Sprites
//
void NXSpriteRegister(uint8_t reg,uint8_t data);                                    // $34 to $39, $75 to $79
uint8_t NXSpriteSelected(void);
void NXSpriteReset(void);
void NXSpriteSelect(uint8_t data);                                                  // Port $303B
uint8_t NXSpriteStatus(void);
void NXSpriteAttribute(uint8_t data);                                               // $57
void NXSpritePattern(uint8_t data);                                                 // $5B

//
//      Copper, DMA and CTC
//
//      Each says when it next has something to do, in the frame's time.
//
#define NX_NEVER        (0x7FFFFFFF)

void NXCopperRegister(uint8_t reg,uint8_t data);
int NXCopperAddress(void);
void NXCopperReset(void);
void NXCopperLine(int line,int start);
int NXCopperNext(int line,int start,int end);
void NXCopperRun(int line,int start,int end);
void NXCopperEndFrame(int ticks);
void NXDMAReset(void);
int NXDMANext(void);
void NXDMAWake(void);
void NXDMARun(int until);
void NXDMAEndFrame(int ticks);
void NXCTCReset(void);
int NXCTCNext(void);
void NXCTCUpdate(int now);
void NXCTCEndFrame(int ticks);
void NXDMAWrite(uint8_t data,bool zilog);
uint8_t NXDMARead(bool zilog);
void NXCTCWrite(int channel,uint8_t data);
uint8_t NXCTCRead(int channel);
void NXCTCEnable(uint8_t data);
uint8_t NXCTCInterrupts(void);

//
//      Sound. A set of DACs has bit 0 for A, to bit 3 for D.
//
void NXBeeper(uint8_t data);                                                        // Port $FE's bits 4 (speaker) and 3 (MIC)
void NXSoundInitialise(void);
void NXSoundReset(void);
void NXSoundEndFrame(int ticks);
void NXSoundSelect(uint8_t data);                                                   // $FFFD
void NXSoundWrite(uint8_t data);                                                    // $BFFD
uint8_t NXSoundRead(bool which);                                                    // which : $BFF5, the chip and register
void NXSoundDAC(int dacs,uint8_t data);
void NXSoundChanged(void);                                                          // One of its NextREGs has

//
//      Keys, joysticks and mouse
//
uint8_t NXKeyboardRead(uint8_t rows);                                               // 5 bits, 0 for down
void NXKeyChanged(uint8_t usbCode,uint8_t modifiers,bool isDown);
uint8_t NXExtendedKeys(int n);                                                      // NextREGs $B0 to $B2
void NXKeysChanged(void);                                                           // Work them out again.
void NXTypeFrame(void);                                                             // Once a frame : NXType()
bool NXKeyIsDown(uint8_t usbCode);
void NXKeymapWrite(uint8_t reg,uint8_t data);
uint8_t NXJoystickRead(int n);                                                      // Port $1F (0) or $37 (1)
bool NXJoystickThere(int n);                                                        // Is one in a mode that has that port ?
void NXJoystickInitialise(void);
void NXJoystickEndFrame(void);
void NXJoystickKeys(void (*press)(int row,int bit));
uint8_t NXJoystickMore(void);                                                       // NextREG $B2
uint8_t NXMouseRead(int n);                                                         // Buttons, X, Y
int NXButtons(void);                                                                // Drive and NMI, held down

//
//      The rest
//
void NXSPISelect(uint8_t data);
void NXSPIWrite(uint8_t data);
uint8_t NXSPIRead(void);
void NXSPIReset(void);
void NXCardEndFrame(void);
void NXI2CWrite(bool isData,uint8_t data);
uint8_t NXI2CRead(bool isData);
void NXI2CReset(void);
void NXUARTWrite(int port,uint8_t data);                                            // 0 to 3 : $133B to $163B
uint8_t NXUARTRead(int port);
void NXUARTReset(bool hard);
void NXUARTLine(int now);                                                           // Each line
void NXUARTEndFrame(int ticks);

//
//      The WiFi (next_wifi.c), which is at the other end of the first.
//
void NXWiFiReset(void);
void NXWiFiGive(uint8_t byte);                                                      // Sent to it
int NXWiFiTake(void);                                                               // The next that it has sent, or -1
bool NXWiFiHasMore(void);
void NXWiFiUpdate(void);                                                            // Each frame

void NXResetDevices(bool hard);                                                     // All of the above

uint8_t NXULAPlusRead(void);
void NXULAPlusWrite(uint8_t data);
