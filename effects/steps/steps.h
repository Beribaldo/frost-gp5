#ifndef FROST_STEPS_H
#define FROST_STEPS_H
/* STEPS ("STEP FILTER"): a resonant filter whose cutoff moves in a pattern of steps, in time with
 * the tempo. Written for the Frost GP-5; it copies no code from any product.
 *
 * The clock is SLICER's: one bar of sixteen sixteenth notes, RATE in beats (quarter notes) a second,
 * so tap tempo and MIDI clock set it like every modulation rate (2.00 HZ = 120 BPM). STEPS picks how
 * many sixteenths the pattern has (4, 8 or 16) before it starts again: a rhythm pattern plays its first
 * 4 or 8 steps, a contour (RAMP UP, RAMP DN, TRIANGLE, STAIRS) is read at every fourth or second step so
 * the whole shape fits. Each step has a level 0..15: the cutoff is FREQ at 0 and
 * DEPTH octaves above it at 15. GLIDE smooths the move from one step to the next (in octaves, so a
 * glide sounds even), and the filter is a Chamberlin state-variable filter run twice per sample
 * (88.2 kHz, as FILTRAMP and FORMANT). Its coefficient is refreshed every 8 samples from the glided
 * level, with an inline 2^x (no call out of the overlay module per sample).
 *
 * Parameters:
 *  0 STEPS   4 / 8 / 16 (stepped)
 *  1 PATTERN 0..11 (st_patterns in steps.c; 10 RANDOM: a new level at every step, sample and hold;
 *            11 RND LOOP: random levels drawn once, then repeated until the pattern changes)
 *  2 RATE    0.50..5.00 beats a second (tap tempo and MIDI clock)
 *  3 FREQ    0..100   the cutoff at level 0, 100 Hz .. 4 kHz (exponential)
 *  4 DEPTH   0..100   how far the steps reach above FREQ, 0..5 octaves
 *  5 RESO    0..100   Q 0.7 .. 16
 *  6 GLIDE   0..100   1 .. 200 ms from step to step
 *  7 TYPE    LOWPASS / BANDPASS (stepped; band-pass has a fixed +4 dB make-up)
 *  8 MIX     0..100   (100 filter only)
 * No buffer, no workspace. Mono. */
#include <stdint.h>
typedef struct {
    uint32_t loop[2];       /* RND LOOP: sixteen 4-bit levels, low word first (no 64-bit member: it would align
                             * the slot union to 8 and move frost_chain, a pinned LARGE address) */
    uint32_t phase;         /* position in the bar; the top four bits are the sixteenth */
    uint32_t rng;           /* random generator (RANDOM, RND LOOP) */
    unsigned last;          /* the sixteenth of the last sample, 16 before the first */
    unsigned held;          /* RANDOM: the level drawn at the last step */
    unsigned pattern;       /* the pattern of the last call (RND LOOP draws again when it changes) */
    unsigned tick;          /* samples: the coefficient refresh and the 64-sample flush */
    float low,band;         /* the state-variable filter */
    float lev;              /* the glided level, in octaves above FREQ */
    float f;                /* filter coefficient */
    /* knob-derived values, recomputed only when their knob moves (as FORMANT: the sample entry is
     * called 64 times a block while a knob moves, with the same parameters) */
    float k_freq,k_reso,k_glide;    /* p[3], p[5], p[6] the values below were made from */
    float k_base,k_q,k_a;
    unsigned k_valid;
} FrostSteps;
void frost_steps_reset(FrostSteps *s);
float frost_steps_sample(FrostSteps *s,float x,const float *p);
void frost_steps_block(void *state,const float *x,float *y,unsigned n,const float *p,const float *p_start);   /* settled block entry */
#endif
