#ifndef FROST_EXCITER_H
#define FROST_EXCITER_H
/* EXCITER: harmonics of the band over TUNE added to the dry signal (air for voice, acoustic and electric guitar). It has its own overlay module (until 2026-12-17 it shared DEESS's). p: TUNE 0..100 (55; 2.5..10 kHz, two one-pole high-passes in series), DRIVE 0..100 (40; clipper gain 1..7), MIX 0..100 (35; wet 0..0.65 added to the dry signal, 0 = input bit for bit), MODE 0 AIR (default; clipper biased 0.15, even harmonics), 1 CRISP (symmetric clipper, 1.35x drive, odd harmonics). A 20 Hz DC blocker and a 14 kHz ceiling shape the wet path; both run in both modes. No workspace, no libm in the audio path. */
typedef struct {float z[8];} FrostExciter;   /* z0..1 the band, z2 DC blocker, z3 ceiling, z4 ADAA-primed flag (0 after reset), z5 unused, z6..7 the clipper's ADAA pair */
void frost_exciter_reset(FrostExciter *s);
float frost_exciter_sample(FrostExciter *s,float x,const float *p);
void frost_exciter_block(void *state,const float *x,float *y,unsigned n,const float *p,const float *p_start);
#endif
