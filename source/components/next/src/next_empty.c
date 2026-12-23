// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      next_empty.c
//      Purpose :   The parts there aren't yet : each goes when its phase of plan.md is done.
//      Date :      23rd December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************

#include "next_module_local.h"
#include "next_devices.h"

void NXContentionChanged(void) { }
void NXSpriteRegister(uint8_t reg,uint8_t data) { }
uint8_t NXSpriteSelected(void) { return 0; }
void NXSpriteSelect(uint8_t data) { }
uint8_t NXSpriteStatus(void) { return 0; }
void NXSpriteAttribute(uint8_t data) { }
void NXSpritePattern(uint8_t data) { }
void NXCopperRegister(uint8_t reg,uint8_t data) { }
int NXCopperAddress(void) { return 0; }
void NXDMAWrite(uint8_t data,bool zilog) { }
uint8_t NXDMARead(bool zilog) { return 0; }
void NXCTCWrite(int channel,uint8_t data) { }
uint8_t NXCTCRead(int channel) { return 0; }
void NXCTCEnable(uint8_t data) { }
uint8_t NXCTCInterrupts(void) { return 0; }
void NXSoundSelect(uint8_t data) { }
void NXSoundWrite(uint8_t data) { }
uint8_t NXSoundRead(bool which) { return 0; }
void NXSoundDAC(int dacs,uint8_t data) { }
uint8_t NXJoystickRead(int n) { return 0; }
bool NXJoystickThere(int n) { return false; }
uint8_t NXMouseRead(int n) { return 0; }
int NXButtons(void) { return 0; }
void NXSPISelect(uint8_t data) { }
void NXSPIWrite(uint8_t data) { }
uint8_t NXSPIRead(void) { return 0xFF; }
void NXI2CWrite(bool isData,uint8_t data) { }
uint8_t NXI2CRead(bool isData) { return 0xFF; }
void NXUARTWrite(int port,uint8_t data) { }
uint8_t NXUARTRead(int port) { return (port == 0) ? 0x10 : 0; }
void NXResetDevices(bool hard) { }
