// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      next_module_local.h
//      Purpose :   The ZX Spectrum Next : the machine's internals.
//      Date :      23rd December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************

#pragma once

#include "next_module.h"

void NXCountCycles(int cycles);                                                     // For the statistics
void NXDrawEmpty(void);                                                             // The picture, until there is a video
void NXRedrawAll(void);
