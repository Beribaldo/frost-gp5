#ifndef FROST_SYNTH_H
#define FROST_SYNTH_H
/* SYNTH ("MONO SYNTH"): a guitar synth. The note you play drives an oscillator through a resonant
 * filter; the playing's envelope sets the volume and sweeps the filter. Written for the Frost GP-5; it
 * copies no code from any product.
 *
 * Tracking (effects/common/note_track.h, SUBOCT's front end set for guitar): a 25 Hz high-pass, then two
 * comparator detectors, a 4-pole 180 Hz Butterworth for the low strings and a 700 Hz one for the high notes;
 * each measures the time between rising crossings to a fraction of a sample and takes the median of the
 * last three periods (so one stray crossing does not jump an octave). The low one sets the oscillator's
 * rate unless it is much weaker than the high one while that one hears a note above 330 Hz. Two flip-flops divide the low
 * comparator by 2 and 4. The divide happens once a period, at the crossing, never per sample.
 *
 * Voices: SQR plays the low comparator or a flip-flop itself (the note exactly, no lag, as the analog synth
 * pedals do; OCTAVE +1, and high notes the high detector names, use the oscillator). SAW and PULSE (25 %) come from an oscillator with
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
#include "../common/note_track.h"
typedef struct {
    FrostNoteTrack lo,hi;   /* the 180 Hz and 700 Hz detectors (lo also drives SQR's comparator) */
    float hp;               /* detector high-pass */
    float ff1,ff2;          /* the two flip-flops on lo's comparator (+1 / -1) */
    float inc;              /* glided oscillator step at OCTAVE 0 */
    float phase;            /* oscillator, 0..1 */
    float env;              /* guitar envelope */
    float low,band,f;       /* the state-variable filter and its coefficient */
    unsigned tick;          /* samples: the coefficient refresh and the 64-sample flush */
} FrostSynth;
void frost_synth_reset(FrostSynth *s);
float frost_synth_sample(FrostSynth *s,float x,const float *p);
void frost_synth_block(void *state,const float *x,float *y,unsigned n,const float *p,const float *p_start);   /* settled block entry */
#endif
