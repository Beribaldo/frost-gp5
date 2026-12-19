#ifndef FROST_NASTY_H
#define FROST_NASTY_H
#include <stdint.h>
/* NASTY ("NASTY PITCH"): a port of Airwindows PitchNasty (Chris Johnson, MIT
 * license; see THIRD_PARTY_NOTICES.md and the header of nasty.c) to the GP-5:
 * a pitch shifter that sounds like an old sampler, with the loop's seam left in
 * on purpose.
 *
 * The original, kept: one loop of WIDTH samples is written at normal speed and
 * read back at 2^(semitones / 12); when the read head laps the write head the
 * output jumps to the sample at the write head (a whole loop old) and slides back
 * to the shifted signal only as fast as the two agree (the original's switchAmount). GRIND sets the loop length in
 * whole semitones around middle C (short = buzzy, long = smoother but echoey),
 * and FEEDBACK sends the shifted signal back into the loop, so the interval
 * climbs or falls with each pass.
 *
 * Changed for the pedal:
 *  - the loop lives in the first 2,048 words of the modulation ring as 16-bit
 *    samples (+/-4.0); the longest loop (GRIND 0) is 1,348 samples, so it fits.
 *    Stored values are cut toward zero, so a fed-back tail dies out instead of
 *    sticking at the last bit.
 *  - the loop length is a whole number of samples (the original's is fractional).
 *  - FEEDBACK stops at 0.98: the original's 1.0 never dies away.
 *  - with FEEDBACK, the fed-back value goes through a soft knee above 0.5 and stays under 1.0, so feedback no longer
 *    overloads the output (the original only scales it down above 1.0).
 *  - |feedback| > 1 scaling uses a reciprocal from the float's bits and two Newton
 *    steps instead of a division.
 *  - LEVEL (50 = unity) on the whole output instead of the original's trim on the
 *    shifted signal; mono; without the original's floating-point dither.
 *
 * p: INTERVAL -12..12 semitones (whole), BEND -100..100 (+/-12 semitones, smooth),
 * GRIND 0..100 (25: about 477 samples, 11 ms), FEEDBACK 0..100, MIX 0..100,
 * LEVEL 0..100 (50 = unity). Workspace: the modulation ring, through buf; a null
 * buf passes the input through. */
typedef struct {
    int16_t *buf;        /* first member: the workspace's 16-bit ring */
    unsigned in;         /* write position, 0..width-1 */
    float out;           /* read position, 0..width */
    float sw;            /* the original's switchAmount: 1 = the sample at the write head, 0 = shifted */
    float fb;            /* last shifted sample, for FEEDBACK */
    int transition;      /* the read head wrapped and has yet to pass the write head */
    unsigned count;      /* samples processed: the flush */
} FrostNasty;
void frost_nasty_reset(FrostNasty *s);
float frost_nasty_sample(FrostNasty *s,float x,const float *p);
void frost_nasty_block(void *state,const float *x,float *y,unsigned n,const float *p,const float *p_start);
#endif
