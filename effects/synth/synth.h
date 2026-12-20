#ifndef FROST_SYNTH_H
#define FROST_SYNTH_H
/* SYNTH ("MONO SYNTH"): a guitar synth. The note you play drives an oscillator through a resonant
 * filter; the playing's envelope sets the volume and sweeps the filter. Written for the Frost GP-5; it
 * copies no code from any product.
 *
 * Tracking (SUBOCT's front end, set for guitar): a 25 Hz high-pass, then a 4-pole 400 Hz Butterworth
 * low-pass keeps the fundamental; a comparator squares it, with hysteresis that follows the detector's
 * level (15 % of it), and two flip-flops divide it by 2 and 4. The time between rising crossings is the
 * period, to a fraction of a sample (linear between the two samples around the crossing); the median of the last three (so one stray crossing does not jump an octave) sets the
 * oscillator's rate. The divide happens once a period, at the crossing, never per sample.
 *
 * Voices: SQR plays the comparator or a flip-flop itself (the note exactly, no lag, as the analog synth
 * pedals do; OCTAVE +1 uses the oscillator). SAW and PULSE (25 %) come from an oscillator with
 * PolyBLEP-smoothed edges; SINE (a corrected parabola) and TRI come from the same oscillator and have no
 * step to smooth. GLIDE slides the oscillator between notes.
 *
 * The voice takes the guitar's envelope (2 ms attack, DECAY release) as its volume, and the same envelope
 * opens the filter: a Chamberlin state-variable low-pass run twice per sample (88.2 kHz), its coefficient
 * refreshed every 8 samples with an inline 2^x. Quiet strings: the envelope closes and the voice goes silent.
 *
 * Parameters:
 *  0 WAVE    SQR / SAW / PULSE / SINE / TRI (stepped)
 *  1 OCTAVE  -2 / -1 / 0 / +1 (stepped)
 *  2 CUTOFF  0..100   filter at rest, 100 Hz .. 8 kHz
 *  3 RESO    0..100   Q 0.7 .. 16
 *  4 ENV     0..100   how far the playing opens the filter, 0..5 octaves
 *  5 DECAY   0..100   envelope release, 20 .. 2000 ms
 *  6 GLIDE   0..100   0 .. 300 ms between notes
 *  7 MIX     0..100   (100 synth only)
 *  8 LEVEL   0..100   50 = unity
 * Single notes; chords confuse the tracking. No buffer, no workspace. Mono. */
#include <stdint.h>
typedef struct {
    float hp,z[4];          /* detector high-pass and low-pass biquads */
    float fe;               /* detector level (sets the hysteresis) */
    float sq,ff1,ff2;       /* comparator and the two flip-flops (+1 / -1) */
    float dl;               /* the detector's previous sample (where between two samples it crossed) */
    uint32_t count;         /* whole samples since the last rising crossing */
    float frac;             /* how far past that crossing its sample was, 0..1 */
    float per[3];           /* the last three periods, samples (fractional) */
    float target;           /* oscillator step the median period asks for (cycles a sample, at OCTAVE 0) */
    float inc,inv;          /* glided oscillator step at OCTAVE 0, and 1 / target */
    float phase;            /* oscillator, 0..1 */
    float env;              /* guitar envelope */
    float low,band,f;       /* the state-variable filter and its coefficient */
    unsigned tick;          /* samples: the coefficient refresh and the 64-sample flush */
} FrostSynth;
void frost_synth_reset(FrostSynth *s);
float frost_synth_sample(FrostSynth *s,float x,const float *p);
void frost_synth_block(void *state,const float *x,float *y,unsigned n,const float *p,const float *p_start);   /* settled block entry */
#endif
