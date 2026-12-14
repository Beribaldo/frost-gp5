#ifndef FROST_HLPF_H
#define FROST_HLPF_H
/* HLPF ("HLPF"): the merged high-pass + low-pass block (ex HPF/LPF, type 37;
 * type 38 presets map here on load). HP FREQ 20 Hz = OFF, LP FREQ 18 kHz =
 * OFF, so one filter alone costs one stage. HP Q / LP Q (0.71 = Butterworth),
 * HP SLOPE / LP SLOPE (6 or 12 dB/oct). Coefficients are computed once per
 * block; the filter state is cached in locals across the block loop. */
#include "../highpass/highpass.h"
#include "../lowpass/lowpass.h"
typedef struct { FrostHighpass hp; FrostLowpass lp; } FrostHlpf;
void frost_hlpf_reset(FrostHlpf *s);
float frost_hlpf_sample(FrostHlpf *s,float x,const float *p);
void frost_hlpf_block(void *state,const float *x,float *y,unsigned n,const float *p,const float *p_start);   /* settled block entry */
#endif
