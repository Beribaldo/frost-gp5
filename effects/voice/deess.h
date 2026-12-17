#ifndef FROST_DEESS_H
#define FROST_DEESS_H
/* DEESS ("DE-ESSER"): a de-esser for voice and guitar. The detector listens
 * to the band over FREQ (4..10 kHz); when that band, measured over the
 * threshold (THRESH 100 = most sensitive, -50 dBFS; 0 = -10 dBFS), gets
 * loud, DEPTH cuts it by up to 0.75 (6 dB over the threshold to a full cut).
 * MODE SPLIT cuts only the band over half of FREQ (a one-pole split at FREQ
 * alone would reach only about -3 dB there, so DEPTH goes further), WIDE
 * cuts the whole signal; the split filter runs in both modes, so switching
 * MODE does not click. With DEPTH 0 the output is the input, bit for bit.
 * It has its own overlay module (until 2026-12-17 it shared one with EXCITER); the attack is
 * 1.5 ms and the release 35 ms. No workspace, no libm in the audio path. */
typedef struct {float z0,z1,env;} FrostDeess;   /* z0 detector low-pass, z1 split low-pass, env band envelope */
void frost_deess_reset(FrostDeess *s);
float frost_deess_sample(FrostDeess *s,float x,const float *p);
void frost_deess_block(void *state,const float *x,float *y,unsigned n,const float *p,const float *p_start);   /* settled block entry */
#endif
