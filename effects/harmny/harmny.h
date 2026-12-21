#ifndef FROST_HARMNY_H
#define FROST_HARMNY_H
#include "../modulation/modulation.h"
#include "../common/pitch_shift.h"
/* HARMNY ("HARMONIZER"): a diatonic harmony voice for single notes. Written for the Frost GP-5; it copies no
 * code from any product.
 *
 *  - The note: the two-detector tracker of SYNTH (effects/common/note_track.h: 180 Hz and 700 Hz comparators,
 *    fractional period, median of three), here with 16-bit periods (1/16 sample) to fit the slot. Every 64
 *    samples the chosen period becomes a MIDI note (inline log2); it changes only when the new value is more
 *    than 0.6 semitone away, so vibrato does not flip it.
 *  - The interval: the note's place in KEY and SCALE (a note outside the scale takes the interval of the scale
 *    note below it) and VOICE give the shift in semitones, -12 .. +12, then the ratio (inline 2^x).
 *  - The voice: WHAMMY's splicer (effects/common/pitch_shift.h, this module's own copy) reads the slot's history
 *    at that ratio; the ratio glides (TRACK: 40 ms .. 2 ms). Until the first note the output is dry.
 *  - Checked offline first, as NOD's plan asks (frost/new-effects/harmny).
 *
 * Parameters:
 *  0 KEY    C .. B (stepped)
 *  1 SCALE  MAJ / MIN / DORIAN / MIXO / PENTA (major pentatonic) (stepped)
 *  2 VOICE  3RD UP / 5TH UP / 6TH UP / OCT UP / 3RD DN / OCT DN (stepped)
 *  3 TRACK  0..100   how fast the harmony follows a new note (40 ms .. 2 ms)
 *  4 MIX    0..100   0 dry, 50 guitar and harmony, 100 harmony only
 *  5 LEVEL  0..100   50 = unity
 * Uses one modulation workspace (the history). Single notes; chords confuse the tracking. Mono. */
typedef struct {            /* note_track.h's detector, compact: 36 bytes */
    float z[4];             /* the two low-pass biquads */
    float fe;               /* detector level */
    float dl;               /* previous detector sample */
    uint16_t per[3];        /* the last three periods, 1/16 sample */
    uint16_t frac;          /* how far past the last crossing its sample was, 1/65536 */
    uint16_t count;         /* whole samples since the last rising crossing */
    int16_t sq;             /* comparator, +1 / -1 */
} FrostHarmnyTrack;
typedef struct {
    FrostModulation *ring;  /* history: FrostPsHistory, layout-compatible (first: the engine binds it) */
    FrostPsInput in;
    FrostPsSplicer head;
    float ratio;            /* glided read speed */
    FrostHarmnyTrack lo,hi; /* the 180 Hz and 700 Hz detectors */
    float hp;               /* tracker high-pass */
    uint8_t note;           /* current MIDI note, 0 = none yet */
    uint8_t tick;           /* samples, for the note every 64 */
    uint16_t fade;          /* samples since the first note, up to 882: the harmony fades in over 20 ms */
} FrostHarmny;
void frost_harmny_reset(FrostHarmny *s);
float frost_harmny_sample(FrostHarmny *s,float x,const float *p);
void frost_harmny_block(void *state,const float *x,float *y,unsigned count,const float *p,const float *p_start);
#endif
