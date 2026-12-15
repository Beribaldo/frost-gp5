#ifndef FROST_HAVOC_H
#define FROST_HAVOC_H
#include <stdint.h>
/* HAVOC: momentary runaway-feedback wash. p[0] TIME ms (20..90),
 * p[1] CHAOS 0..100 (feedback 1.03..1.18 held), p[2] TONE 0..100
 * (loop low-pass 900..6500 Hz, plus 140 Hz high-pass in the loop),
 * p[3] TAIL 0..100 (release feedback 0.25..0.92), p[4] HOLD.
 * buf (4096 int16, caller supplied) is held by pointer only. */
typedef struct {
    int16_t *buf;
    unsigned wr;
    float hp_z, lp_z;
    float aa;
    float env;
    int armed;   /* HOLD has been seen off since the reset */
} FrostHavoc;
void frost_havoc_reset(FrostHavoc *s);
float frost_havoc_sample(FrostHavoc *s, float x, const float *p);
void frost_havoc_block(void *state, const float *x, float *y, unsigned n, const float *p, const float *p_start);
#endif
