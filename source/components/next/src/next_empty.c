// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      next_empty.c
//      Purpose :   The parts there aren't yet : each goes when its phase of plans.md is done.
//      Date :      23rd December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************

#include "next_module_local.h"
#include "next_devices.h"

int NXButtons(void) { return 0; }
void NXUARTWrite(int port,uint8_t data) { }
uint8_t NXUARTRead(int port) { return (port == 0) ? 0x10 : 0; }
void NXResetDevices(bool hard) { NXSpriteReset();NXCopperReset();NXDMAReset();NXCTCReset();NXSPIReset();NXI2CReset();NXSoundReset(); }
