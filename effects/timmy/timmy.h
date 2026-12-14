#ifndef FROST_TIMMY_H
#define FROST_TIMMY_H
/* CLEARDRV ("TRANSPARENT OD"): a transparent overdrive. The dry guitar is
 * summed with a soft-clipped, gained copy of itself, so the clean part never
 * goes away; only the highs are rolled off above the clipper and the lows
 * are kept tight by a 180 Hz shelf mix (BASS mixes the 180 Hz low-pass back
 * in). GAIN 0..100 sets the clipper drive (1.5 .. 46.5), TREBLE is a
 * low-pass from 1.2 kHz to 14 kHz, LEVEL 50 = unity.
 *
 * MODE (stepped): 0 CLEAR symmetric soft clip at 0.85, 1 ASYM the same
 * clipper biased by 0.25 (even harmonics; the clipper's static output at
 * the bias is subtracted, so silence stays silence), 2 RAY a 0.80 clip with
 * 1.25x drive, 1.19x bass mix and a 10 kHz treble top. The per-mode output
 * compensation keeps the three modes within 0.5 dB of each other. State is
 * the drives' FrostDrive (z0 bass shelf, z1 pre low-pass, z2 treble
 * low-pass, z3 20 Hz DC blocker, z6..7 the clipper's ADAA1 history);
 * no workspace, no libm in the audio path. */
#include "../drives/drives.h"
typedef FrostDrive FrostTimmy;
void frost_timmy_reset(FrostTimmy *s);
float frost_timmy_sample(FrostTimmy *s,float x,const float *p);
void frost_timmy_block(void *state,const float *x,float *y,unsigned n,const float *p,const float *p_start);   /* settled block entry */
#endif
