#ifndef FROST_EXCITER_H
#define FROST_EXCITER_H
/* EXCITER: harmonics of the band over TUNE added to the dry signal. It shares the overlay module of DEESS (the voice
 * family). p: TUNE, DRIVE, MIX (0..100), MODE (0 AIR, 1 CRISP). */
typedef struct {float z[8];} FrostExciter;   /* z0..1 the band, z2 DC blocker, z3 ceiling, z6..7 the clipper's ADAA pair */
void frost_exciter_reset(FrostExciter *s);
float frost_exciter_sample(FrostExciter *s,float x,const float *p);
void frost_exciter_block(void *state,const float *x,float *y,unsigned n,const float *p,const float *p_start);
#endif
