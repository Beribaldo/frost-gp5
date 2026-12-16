#ifndef FROST_GATELOPE_H
#define FROST_GATELOPE_H
/* GATELOPE ("FILTER GATE"): a port of Airwindows Gatelope (Chris Johnson, MIT
 * license; see THIRD_PARTY_NOTICES.md and the header of gatelope.c) to the GP-5:
 * a gate that closes by filtering instead of cutting, the top rolling off and
 * the bottom thinning out until nothing is left.
 *
 * The original, kept: above THRESH the band opens (TREBLE, the low-pass corner,
 * climbs at the attack speed and BASS, the high-pass corner, falls twice as fast;
 * the attack slows on louder notes to soften the click). Below it the two corners
 * drift towards each other, TREBLE setting how long the top holds and BASS how long
 * the bottom; the output is the low-pass minus the high-pass, and silence once
 * the corners meet. The filters run in the original's two banks that take turns
 * sample by sample. Then dry/wet.
 *
 * Changed for the pedal:
 *  - THRESH is cubed (the original squares it) so the low end of the knob, where
 *    a guitar's level sits, is finer: 10 is -60 dB, 20 -42 dB, 50 -18 dB.
 *  - the per-sample divisions by the decay constants become multiplications by
 *    their reciprocals, taken once a block.
 *  - the corners are kept as BASS and the gap up to TREBLE, so in float the gap
 *    keeps shrinking (with the two corners themselves, near 0.9 the steps fall
 *    under float rounding and the band stalls open, 1e-3 wide); the band shuts
 *    once the gap is under 1e-4 (the original waits for it to close).
 *  - mono (the original keys on the louder side of a stereo pair).
 *  - without the original's floating-point dither; tiny filter states go to exact
 *    zero every 64 samples, so silence stays silence.
 *
 * p: THRESH 0..100 (15), TREBLE 0..100 (60: how long the top holds), BASS 0..100
 * (50: how long the bottom holds), ATTACK 0..100 (0 fastest), MIX 0..100 (100).
 * No workspace. */
typedef struct {
    float lp[2],hp[2];   /* low-pass and high-pass states, one per bank */
    float bass,gap;      /* the high-pass corner (0..1) and the low-pass corner's lead over it */
    unsigned count;      /* samples processed: the bank and the flush */
} FrostGatelope;
void frost_gatelope_reset(FrostGatelope *s);
float frost_gatelope_sample(FrostGatelope *s,float x,const float *p);
void frost_gatelope_block(void *state,const float *x,float *y,unsigned n,const float *p,const float *p_start);   /* settled block entry */
#endif
