#ifndef FROST_WHAMMY_H
#define FROST_WHAMMY_H
#include "../modulation/modulation.h"
#include "../common/pitch_shift.h"
/* WHAMMY ("PEDAL PITCH"): pitch shift set by a pedal, in the manner of the classic pitch-bend pedals.
 * Written for the Frost GP-5; it copies no code from any product.
 *
 * One read head (effects/common/pitch_shift.h splicer, this module's own copy) moves through the slot's
 * exclusive history at the ratio the pedal asks for: below 1 it falls behind and jumps forward (as DROP),
 * above 1 it approaches the input and jumps back (as OCTAVE's up voice, with its 10 kHz anti-alias on the
 * way in). The ratio glides (about 10 ms) so a 7-bit expression pedal sweeps instead of stepping, and it
 * is computed once a call with an inline 2^x. With the pedal at the heel (no shift) the guitar passes dry
 * and the head waits at its shortest delay, so the next press starts with the least latency; within half
 * a semitone of the heel the dry and shifted sounds crossfade.
 *
 * Parameters:
 *  0 INTERVAL OCT DN / 5TH DN / 4TH UP / 5TH UP / OCT UP / 2OCT UP / DIVE (-24) (stepped): the shift at the toe
 *  1 PEDAL    0..100   heel (no shift) .. toe (INTERVAL); followed when EXP is OFF or no pedal has moved
 *  2 EXP      OFF / ON  ON: the expression pedal (MIDI CC 102, as WAH) sets PEDAL once one has moved
 *  3 MODE     WHAMMY / DETUNE: DETUNE ignores INTERVAL and raises by up to 25 cents (with MIX 50: a doubler)
 *  4 MIX      0..100   (100 shifted only)
 *  5 LEVEL    0..100   50 = unity
 * Uses one modulation workspace (the history). Mono. */
typedef struct {
    FrostModulation *ring;   /* history: FrostPsHistory, layout-compatible (first: the engine binds it) */
    FrostPsInput in;
    FrostPsSplicer head;
    float ratio;             /* glided read speed */
    float wet;               /* glided shifted-sound weight (0 at the heel) */
} FrostWhammy;
void frost_whammy_reset(FrostWhammy *s);
float frost_whammy_sample(FrostWhammy *s,float x,const float *p);
void frost_whammy_block(void *state,const float *x,float *y,unsigned count,const float *p,const float *p_start);   /* settled block entry */
#endif
