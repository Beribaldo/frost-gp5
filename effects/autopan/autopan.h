#ifndef FROST_AUTOPAN_H
#define FROST_AUTOPAN_H
/* AUTOPAN ("AUTO PANNER"): a port of Airwindows AutoPan (Chris Johnson, MIT
 * license; see THIRD_PARTY_NOTICES.md and the header of autopan.c) to the
 * GP-5: organic stereo movement, the guitar swept from side to side.
 *
 * The original, kept: one sine LFO whose speed is re-drawn at random every
 * cycle (0.43..0.69 of the nominal step, so no two sweeps take quite the same
 * time), left gain sin(r) + 1 and right gain sin(r + offset) + 1, so the
 * offset sets the motion: opposite phase is a plain left-right pan, in phase
 * a mono tremolo, between them a swirl that comes forward from one side,
 * crosses and fades back. Then dry/wet.
 *
 * Changed for the pedal:
 *  - RATE in HZ (0.05..10, tap tempo and MIDI clock set it like every
 *    modulation rate) instead of the original's 0..1 fourth-power knob; the
 *    random spread is kept and scaled by DRIFT around RATE (100 = the
 *    original's +/- 23 %, 0 = a steady LFO that stays on the tapped tempo).
 *  - the phasor is a 32-bit integer that wraps by itself (the original
 *    restarts at 0, a small jump), so a tapped tempo does not drift; sin is
 *    the frost_sin01 polynomial, inline.
 *  - level: the original's mid/side round trip halves the signal (-6 dB at
 *    rest); here left and right are x (1 + DEPTH s), so the mono sum is the
 *    guitar at unity. The original's pan-law knob (it only lowers the mid) is
 *    left out; its dry/wet becomes DEPTH.
 *  - mono chain, stereo by the side signal (engine/stereo.h): mid
 *    x (1 + DEPTH (sL + sR) / 2), side x DEPTH (sL - sR) / 2, so left + right
 *    is exactly twice the mono output. In MONO output mode, or with a block
 *    after it that folds the chain to mono, only the mid plays: steady at
 *    PHASE 0 (a pan sums to a constant), a tremolo towards PHASE 100.
 *  - without the original's floating-point dither.
 *
 * p: RATE 0.05..10 HZ (0.5), DEPTH 0..100 (100), PHASE 0..100 (0: opposite,
 * a left-right pan; 50: a quarter cycle apart, the swirl; 100: in phase, a
 * tremolo), DRIFT 0..100 (100). No workspace. */
#include <stdint.h>
typedef struct {
    uint32_t phase;  /* one cycle = 2^32, wraps by itself (exact tempo, as SLICER) */
    float speed;     /* this cycle's random speed factor, around 1 */
    uint32_t rng;    /* xorshift32 */
} FrostAutopan;
void frost_autopan_reset(FrostAutopan *s);
float frost_autopan_sample(FrostAutopan *s,float x,const float *p);
void frost_autopan_block(void *state,const float *x,float *y,unsigned n,const float *p,const float *p_start);   /* settled block entry */
#endif
