// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      ay8910.c
//      Purpose :   The AY-3-8910 sound chip.
//      Date :      23rd December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      Registers :
//
//      0-5     Tone periods of A, B and C : low 8 bits, then high 4
//      6       Noise period (5 bits)
//      7       Bits 0-2 no tone, 3-5 no noise (A, B and C), 6-7 ports A and B are outputs
//      8-10    Volumes of A, B and C : bits 0-3, or bit 4 for the envelope's
//      11,12   Envelope period, low then high
//      13      Envelope shape : bit 0 hold, 1 alternate, 2 attack, 3 continue
//      14,15   Ports A and B
//

//      Counting everything 223,722 times a second is slow, so AYRun() works out how long it is
//      until something that can be heard changes, and adds up the same sound until then. The
//      counters are brought up to date only then, or when a register is written.
//

#include <string.h>
#include <sys/param.h>
#include "ay8910_module.h"

#define MOST_QUIET      (255)                                                       // Counts put off, at most

static const uint8_t masks[16] = {
    0xFF,0x0F,0xFF,0x0F,0xFF,0x0F,0x1F,0xFF,0x1F,0x1F,0x1F,0xFF,0xFF,0x0F,0xFF,0xFF
};
static const int16_t volumes[16] = {                                                // About 3dB a step
    0,6,9,13,19,27,39,56,80,116,166,239,344,495,712,1023
};

/**
 * @brief      Reset : silent, with every tone and noise off.
 */
void AYReset(AYCHIP *chip) {
    memset(chip,0,sizeof(AYCHIP));
    chip->registers[7] = 0x3F;
    chip->noiseShift = 1;
}

static void _Advance(AYCHIP *chip,int counts);

uint8_t AYRegisterMask(int reg) { return masks[reg & 15]; }

/**
 * @brief      Write a register.
 */
void AYWrite(AYCHIP *chip,int reg,uint8_t data) {
    _Advance(chip,chip->waiting);                                                   // As it was, until now
    chip->waiting = chip->quiet = 0;
    chip->registers[reg & 15] = data & masks[reg & 15];
    if (reg == 13) chip->envelopeRestart = true;                                    // (It does at the envelope's next step.)
}

/**
 * @brief      The envelope's next step.
 */
static void KEEPINRAM(_EnvelopeStep)(AYCHIP *chip) {
    chip->envelopeLast = !chip->envelopeStopped;                                    // (The volume is a step behind.)
    uint8_t shape = chip->registers[13];
    bool hold = (shape & 1) != 0,alternate = (shape & 2) != 0,attack = (shape & 4) != 0,go = (shape & 8) != 0;
    chip->envelopeVolume = chip->envelopeUp ? 15 - chip->envelopeStep : chip->envelopeStep;
    if (!chip->envelopeStopped) {
        if (chip->envelopeStep != 0) chip->envelopeStep--;
        else {                                                                      // The end of a cycle
            if (!go || hold) chip->envelopeStopped = true; else chip->envelopeStep = 15;
            if (go ? alternate : attack) chip->envelopeUp = !chip->envelopeUp;
        }
    }
    if (chip->envelopeRestart) {
        chip->envelopeRestart = false;
        chip->envelopeStep = 15;chip->envelopeUp = attack;chip->envelopeStopped = false;
    }
}

/**
 * @brief      Move a counter on.
 *
 * @param      count   The counter : 0 to its limit, then 0 again
 * @param[in]  limit   Its limit (which may just have been made less than it is)
 * @param[in]  counts  How far
 *
 * @return     How many times it went back to 0
 */
static inline int _Count(int *count,int limit,int counts) {
    int n = (*count > limit ? limit : *count) + counts;
    if (n <= limit) { *count = n;return 0; }
    int times = n / (limit + 1);
    *count = n - times * (limit + 1);
    return times;
}

#define TONE(r,c)       ((r)[(c)*2] | ((r)[(c)*2+1] << 8))                          // The counters' limits
#define ENVELOPE(r)     (((r)[11] | ((r)[12] << 8)) * 2)

/**
 * @brief      Move all the counters on.
 */
static void KEEPINRAM(_Advance)(AYCHIP *chip,int counts) {
    const uint8_t *r = chip->registers;
    if (counts == 0) return;
    for (int c = 0;c < 3;c++) chip->toneOutput[c] ^= _Count(&chip->toneCount[c],TONE(r,c),counts) & 1;
    for (int n = _Count(&chip->noiseCount,r[6],counts);n > 0;n--) {
        if (chip->noiseHalf) chip->noiseShift = (chip->noiseShift >> 1) | (((chip->noiseShift ^ (chip->noiseShift >> 3)) & 1) << 16);
        chip->noiseHalf = !chip->noiseHalf;
    }
    for (int n = _Count(&chip->envelopeCount,ENVELOPE(r),counts);n > 0;n--) _EnvelopeStep(chip);
}

/**
 * @brief      Work out the sound now, and how many counts it will be the same for. A counter
 *             which can't be heard doesn't matter.
 */
static void KEEPINRAM(_Level)(AYCHIP *chip) {
    const uint8_t *r = chip->registers;
    int level[3],noise = chip->noiseShift & 1;
    int quiet = MOST_QUIET;
    bool noiseHeard = false,envelopeHeard = false;
    for (int c = 0;c < 3;c++) {
        bool envelope = (r[8+c] & 0x10) != 0;
        int volume = envelope ? chip->envelopeVolume : r[8+c] & 15;
        int on = (chip->toneOutput[c] | (r[7] >> c)) & (noise | (r[7] >> (c + 3))) & 1;
        level[c] = on ? volumes[volume] : 0;
        if (envelope) envelopeHeard = true;
        if (envelope || volume != 0) {
            if (!(r[7] & (1 << c))) quiet = MIN(quiet,TONE(r,c) - chip->toneCount[c]);
            if (!(r[7] & (8 << c))) noiseHeard = true;
        }
    }
    if (noiseHeard) quiet = MIN(quiet,r[6] - chip->noiseCount);
    if (envelopeHeard && (!chip->envelopeStopped || chip->envelopeRestart || chip->envelopeLast))
        quiet = MIN(quiet,ENVELOPE(r) - chip->envelopeCount);
    chip->quiet = quiet < 0 ? 0 : quiet;
    chip->left = level[0] * 2 + level[1] * 2 + level[2];
    chip->right = level[0] + level[1] * 2 + level[2] * 2;
}

/**
 * @brief      Run the chip, adding its sound to a stereo mix : A is mostly on the left, C on
 *             the right.
 *
 * @param[in]  counts  How many counts, each adding up to 5115
 * @param      left    Added to
 * @param      right   The same
 */
void KEEPINRAM(AYRun)(AYCHIP *chip,int counts,int32_t *left,int32_t *right) {
    while (counts > chip->quiet) {                                                  // Up to the change,
        int n = chip->quiet;
        *left += chip->left * n;*right += chip->right * n;
        _Advance(chip,chip->waiting + n + 1);                                       // and the count that makes it
        chip->waiting = 0;
        _Level(chip);
        *left += chip->left;*right += chip->right;
        counts -= n + 1;
    }
    chip->quiet -= counts;chip->waiting += counts;
    *left += chip->left * counts;*right += chip->right * counts;
}
