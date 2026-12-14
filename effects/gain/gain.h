#ifndef FROST_GAIN_H
#define FROST_GAIN_H
/* GAIN (type 0, "GAIN BOOST"): the merged input gain + clean boost. GAIN is
 * -24..+24 dB (0 = unity, the old INPUT GAIN multiplier and the old BOOST
 * 0..+20 dB both map here on preset load); BRIGHT adds the old BOOST's
 * gentle treble lift (+4 dB shelf above ~2.5 kHz, scaled by BRIGHT).
 * The linear gain is computed once per block and ramped across it. */
typedef struct { float bright; } FrostGainBoost;
void frost_gainboost_reset(FrostGainBoost *s);
float frost_gainboost_sample(FrostGainBoost *s,float x,const float *p);
void frost_gainboost_block(void *state,const float *x,float *y,unsigned n,const float *p,const float *p_start);   /* settled block entry */
#endif
