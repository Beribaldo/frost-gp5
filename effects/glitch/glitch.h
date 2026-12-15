#ifndef FROST_GLITCH_H
#define FROST_GLITCH_H
/* GLITCH ("MICRO LOOP"): a momentary micro-looper / granular hold. The input is recorded at half rate into a
 * modulation workspace (int16, 104 ms). While HOLD is on the recording stops and the last SIZE ms (8..90) play
 * over and over under a trapezoid window (3 ms edges). PITCH 0..100 reads the loop at 0.5x..2x, 48..52 = 1x.
 * SLIP 0..100 moves the loop through the recording a step at every pass, back and forth (up to a quarter of
 * SIZE a step; a long SIZE leaves less room). MIX 100 replaces the guitar with the loop. Idle, the output is the
 * input, bit for bit. A HOLD right after a release waits (dry) until SIZE ms are recorded again.
 * Parameters: HOLD OFF/ON, SIZE ms, PITCH, SLIP, MIX 0..100, FOOT (used by the controller only).
 * As FREEZE, a preset loaded with HOLD already ON does nothing until HOLD goes OFF and ON again. */
#include "../modulation/modulation.h"
typedef struct {
    FrostModulation *ring;  /* a modulation workspace (first member, as the modulators') */
    float x1;               /* the first sample of the pair being recorded */
    float pos,g;            /* place in the loop (half-rate samples) and the effect's crossfade */
    int off,dir;            /* SLIP: the loop's distance back from the newest sample, and its direction */
    unsigned w,ph,fill,end; /* write position, half of the pair, samples recorded, the frozen write position */
    unsigned frozen,armed;  /* looping; HOLD has been seen off since the reset */
} FrostGlitch;
void frost_glitch_reset(FrostGlitch *s);
float frost_glitch_sample(FrostGlitch *s,float x,const float *p);
void frost_glitch_block(void *state,const float *x,float *y,unsigned n,const float *p,const float *p_start);   /* settled block entry */
#endif
