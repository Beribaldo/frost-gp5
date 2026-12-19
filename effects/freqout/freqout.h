#ifndef FROST_FREQOUT_H
#define FROST_FREQOUT_H
/* FREQOUT ("HARMONIC FEEDBACK"): controlled amp feedback after the DigiTech
 * FreqOut idea, on the GP-5. Hold a note and, after ONSET, a singing
 * harmonic of it swells in, as if the amp were feeding back.
 *
 * How:
 *  - the fundamental: the input band-passed (two poles at 520 Hz, one at
 *    65 Hz), zero crossings with hysteresis; a positive crossing whose period
 *    (42..640 samples, 69..1050 Hz) is within 1/7 of the one before updates
 *    f0 (smoothed). That is the only divide, once a cycle of the note.
 *  - the harmonic, k x f0 (TYPE): a Chamberlin state-variable band-pass at
 *    k f0 (Q about 12) rings the guitar's own harmonic, and a polynomial sine
 *    at k f0 keeps it going while the string dies; the sine's phase is pulled
 *    a little toward the fundamental's crossing every cycle (a soft PLL), so it
 *    sits with the real harmonic instead of beating against it.
 *  - the swell: while the note is on, a ramp climbs over ONSET and is shaped
 *    by smoothstep 3t^2 - 2t^3; a fresh pick restarts it; when the note stops
 *    it falls 2.5 x faster and a sustain envelope fades the harmonic out
 *    (about 300 ms).
 *  - a cubic soft clip (no divide; the harmonic is under 3.6 kHz, so its
 *    third harmonic stays under Nyquist: no aliasing, no ADAA needed),
 *    ceiling 0.5 x GAIN; with DRY ON also at most 0.98 - 2 x the input envelope, so guitar plus harmonic stays
 *    under full scale on hot pickups (it swells in as the note decays).
 * NAT LOW: 2ND on low notes (under 150 Hz), else 3RD when played hard, else
 * 1ST. NAT HI: 2ND while the swell starts, then 3RD, then 5TH on notes under
 * 320 Hz as it keeps sustaining.
 *
 * p: GAIN 0..100 (65; level and drive of the harmonic, 0 = the input bit for
 * bit), ONSET 0..100 (40; 40 ms .. 1.8 s, 40 is about 450 ms), TYPE 0..6 (2:
 * SUB, 1ST, 2ND, 3RD, 5TH, NAT LO, NAT HI), DRY 0..1 (0: ON, guitar plus
 * harmonic; 1: OFF, the harmonic alone, an EBow-like swell).
 * Mono, no workspace, 80 bytes of state. States under 1e-20 are zeroed every
 * 64 samples (by a counter in the state, so block == sample). */
#include <stdint.h>
typedef struct {
    float lp1,lp2,hp1;        /* detector band-pass */
    int32_t since_zc;         /* samples since the last positive crossing */
    int32_t last_period;      /* the period before (samples) */
    int32_t prev_pos;         /* detector above the hysteresis */
    float f0;                 /* smoothed fundamental, Hz */
    float harm;               /* current multiplier */
    float osc_phase,osc_inc;  /* harmonic sine, cycles */
    float svf_f,svf_bp,svf_lp;/* resonant band-pass at the harmonic */
    float env_fast,env_slow;  /* note and pick detectors */
    float onset;              /* swell ramp 0..1 */
    float sus;                /* sustain envelope 0..1 */
    uint32_t count;           /* samples, for the flush every 64 */
} FrostFreqout;
void frost_freqout_reset(FrostFreqout *s);
float frost_freqout_sample(FrostFreqout *s,float x,const float *p);
void frost_freqout_block(void *state,const float *x,float *y,unsigned n,const float *p,const float *p_start);   /* settled block entry */
#endif
