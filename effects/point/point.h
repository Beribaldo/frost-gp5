#ifndef FROST_POINT_H
#define FROST_POINT_H
/* POINT ("PICK SHAPER"): a port of Airwindows Point (Chris Johnson, MIT license;
 * see THIRD_PARTY_NOTICES.md and the header of point.c) to the GP-5: a transient
 * shaper that adds or takes away the attack of the pick without compressing.
 *
 * The original, kept: two envelope followers of the rectified input, a fast one
 * (nib) and a slow one (nob), and the output is the input times nib / nob. On a
 * steady note the two agree and the gain is 1; on an attack the fast one leads,
 * so with POINT above 0 (the slow one slower) the attack jumps out, and below 0
 * (the slow one faster) the attack is held back and the tail comes up. The
 * followers run in the original's two banks that take turns sample by sample.
 *
 * Changed for the pedal:
 *  - the original's INPUT TRIM is left out (nib / nob does not depend on the
 *    level, so the trim was only an output gain); LEVEL takes its place.
 *  - nib / nob without a division: a reciprocal from the float's bits and two
 *    Newton steps (within 2e-4, 0.002 dB), and the gain is held to 8 (+18 dB),
 *    where the original lets an attack out of silence through at up to 1000x.
 *  - without the original's floating-point dither; tiny follower states go to
 *    exact zero every 64 samples, so silence stays silence.
 *
 * p: POINT -100..100 (40, about +3 dB on the first 10 ms; 0 = flat), SPEED 0..100
 * (30: how fast the fast follower reacts, the original's REACTION SPEED; past
 * about 40 it follows the wave itself and adds grit, low values make POINT
 * reach further), LEVEL 0..100 (50 = unity).
 * No workspace. */
typedef struct {
    float nib[2],nob[2];   /* fast and slow followers, one per bank */
    unsigned count;        /* samples processed: the bank and the flush */
} FrostPoint;
void frost_point_reset(FrostPoint *s);
float frost_point_sample(FrostPoint *s,float x,const float *p);
void frost_point_block(void *state,const float *x,float *y,unsigned n,const float *p,const float *p_start);   /* settled block entry */
#endif
