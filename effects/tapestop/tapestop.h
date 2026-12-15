#ifndef FROST_TAPESTOP_H
#define FROST_TAPESTOP_H
/* TAPESTOP ("TAPE STOP"): a momentary tape / turntable brake. The input is always recorded, at half rate, into
 * the chain's delay workspace (int16, one second). While HOLD is on the output reads that recording at a speed
 * falling from 1 to 0 in STOP ms (40..1200), with linear interpolation; TONE closes a one-pole low-pass with the
 * speed, and under speed 0.15 it fades to silence. CURVE VINYL brakes like a platter (speed = (1-t)^2), LINEAR
 * evenly. On release the speed climbs back in START ms (40..1000; from a full stop it starts at the live input)
 * and crossfades to the live guitar; START under 40 crossfades at once (5 ms). Idle, the output is the input,
 * bit for bit.
 * Parameters: HOLD OFF/ON, STOP ms, START ms, TONE 0..100, CURVE VINYL/LINEAR, FOOT (used by the controller only).
 * As FREEZE, a preset loaded with HOLD already ON does nothing until HOLD goes OFF and ON again. */
#include "../delay/delay.h"
typedef struct {
    FrostDelay *ring;      /* the delay workspace (first member: engine/effect.c sets it like TAPE's) */
    float x1;              /* the first sample of the pair being recorded */
    float lag;             /* how far the read head is behind, samples */
    float u;               /* braking: 0 full speed .. 1 stopped */
    float g,z;             /* the effect's crossfade and TONE's low-pass */
    unsigned w,ph,count;   /* write position, half of the pair, samples recorded */
    unsigned armed;        /* HOLD has been seen off since the reset */
} FrostTapeStop;
void frost_tapestop_reset(FrostTapeStop *s);
float frost_tapestop_sample(FrostTapeStop *s,float x,const float *p);
void frost_tapestop_block(void *state,const float *x,float *y,unsigned n,const float *p,const float *p_start);   /* settled block entry */
#endif
