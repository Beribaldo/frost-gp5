#ifndef FROST_POWERSAG_H
#define FROST_POWERSAG_H
/* POWERSAG ("POWER SAG"): a port of Airwindows PowerSag2 (Chris Johnson, MIT
 * license; see THIRD_PARTY_NOTICES.md and the header of powersag.c) to the GP-5:
 * a power supply running out of current, so loud playing sinks and turns gritty.
 *
 * The original, kept: the average level over a window sets how much current is
 * left; past 1 / sqrt(window) the gain drops as sqrt(window) / sum, sample by
 * sample, so a short window (low RANGE) chews the waveform and a long one (high
 * RANGE) sags slowly and from a lower level. SAG is the original's INV/WET: above 0
 * a dry/sag mix, below 0 the part the sag took away (an inverted, upward version).
 *
 * Changed for the pedal:
 *  - the window's running sum (up to 16,384 samples per side) becomes a one-pole
 *    average with the same centre of mass (coefficient 2 / (window + 1)), so it
 *    needs no ring; the ceiling of the sum (the window, an average of 1) is kept.
 *  - sqrt(window) / sum without a division: a reciprocal from the float's bits and
 *    two Newton steps (the average is at least 1 / sqrt(window) there, so the guess
 *    is always in range); sqrt(window) once a block.
 *  - LEVEL added; mono; without the original's floating-point dither.
 *
 * p: RANGE 0..100 (30: window 133 samples, 3 ms; 100: 16,384, 0.37 s), SAG -100..100
 * (100: full sag; 0: dry; -100: only what the sag took away), LEVEL 0..100
 * (50 = unity). No workspace. */
typedef struct {
    float avg;        /* one-pole average of |x|, 0..1 */
    unsigned count;   /* samples processed: the flush */
} FrostPowersag;
void frost_powersag_reset(FrostPowersag *s);
float frost_powersag_sample(FrostPowersag *s,float x,const float *p);
void frost_powersag_block(void *state,const float *x,float *y,unsigned n,const float *p,const float *p_start);   /* settled block entry */
#endif
