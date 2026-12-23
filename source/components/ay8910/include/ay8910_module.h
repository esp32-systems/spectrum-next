// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      ay8910_module.h
//      Purpose :   The AY-3-8910 sound chip : three tones, noise and an envelope.
//      Date :      23rd December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      It is the Aquarius+'s, in its FPGA, which isn't quite a real one : half a wave is the
//      period + 1 counts, so a period of 0 is the fastest, not the slowest. See
//      documents/hardware.md. The machine has the two I/O ports, not this.
//

#pragma once

#include <stdint.h>
#include <stdbool.h>

#include "common_module.h"

typedef struct {
    uint8_t registers[16];
    int toneCount[3],toneOutput[3];
    int noiseCount;
    bool noiseHalf;                                                                 // The noise shifts every second time.
    uint32_t noiseShift;                                                            // 17 bits
    int envelopeCount;
    int envelopeStep;                                                               // 15 down to 0
    bool envelopeUp,envelopeStopped;
    bool envelopeRestart;                                                           // The shape was written.
    bool envelopeLast;                                                              // It has stopped, but its volume has a step to go.
    int envelopeVolume;
    int left,right;                                                                 // The sound now,
    int quiet;                                                                      // counts until it changes,
    int waiting;                                                                    // and those not yet counted
} AYCHIP;

void AYReset(AYCHIP *chip);
void AYWrite(AYCHIP *chip,int reg,uint8_t data);
uint8_t AYRegisterMask(int reg);                                                    // The bits a register has
void AYRun(AYCHIP *chip,int counts,int32_t *left,int32_t *right);                   // A count is 3.579545MHz / 16.
