#ifndef FROST_RICOCHET_H
#define FROST_RICOCHET_H
#include <stdint.h>
/* RICOCHET: momentary pitch dive. p[0] INTERVAL 0..4 stepped
 * (-24,-12,-7,+12,+24 semitones), p[1] RISE ms, p[2] FALL ms,
 * p[3] MIX 0..100, p[4] HOLD 0/1 (last, read once per block).
 * buf (2048 int16, caller supplied) is not in the state by value: reset
 * zeroes it when non-null and never allocates. */
typedef struct {
    int16_t *buf;
    unsigned wr;
    float delay;
    float lr, ratio;
    float glide_start_lr, glide_end_lr, glide_end_ratio;
    unsigned glide_pos, glide_len;
    int glide_active;
    float wet;
    float xf_start, xf_target;
    unsigned xf_pos;
    int xf_active;
    int hold_prev;
    int pending_xf_out;
    int armed;               /* HOLD has been seen off since the reset */
} FrostRicochet;
void frost_ricochet_reset(FrostRicochet *s);
float frost_ricochet_sample(FrostRicochet *s, float x, const float *p);
void frost_ricochet_block(void *state, const float *x, float *y, unsigned n, const float *p, const float *p_start);
#endif
