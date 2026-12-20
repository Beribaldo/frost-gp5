#ifndef FROST_DELAYS_H
#define FROST_DELAYS_H
#include "../delay/delay.h"
#include "../common/block.h"
/* DD-3- and DM-2-inspired delays sharing the single exclusive delay-class
 * workspace (FrostDelay). DD-3 style stores int16 samples (800 ms maximum, half rate);
 * DM-2 style stores binary16 (20..300 ms, half rate).
 * Per-instance filter/hold state lives in the slot. */
/* v: the ring view when the block runs as a tail delay beside a ring owner (delay.h, 2026-12-20). */
typedef struct { FrostDelay *ring; float distance,lp[2],hold_length,hold_position;unsigned holding; FrostRingView v; } FrostDD3;
typedef struct { FrostDelay *ring; float distance,lp[2],hp,phase,pole,wob,dwob; FrostRingView v; } FrostDM2;
void frost_dd3_reset(FrostDD3 *s);
float frost_dd3_sample(FrostDD3 *s,float x,const float *p);
/* Settled block entry (loaded copy: frost_ovl_block, firmware frost_ovl_load). */
void frost_dd3_block(void *state,const float *x,float *y,unsigned n,const float *p,const float *p_start);
extern FrostBlockFn frost_dd3_block_kernel;   /* layout placeholder */
void frost_dm2_reset(FrostDM2 *s);
void frost_dm2_block(void *state,const float *x,float *y,unsigned n,const float *p,const float *p_start);   /* settled block entry */
float frost_dm2_sample(FrostDM2 *s,float x,const float *p);
float frost_dm2_ring_sample(FrostDM2 *s,float x,const float *p);   /* the pedal's kernel with the tail path (delay.h FROST_RING_PARTS) */
void frost_dm2_ring_block(void *state,const float *x,float *y,unsigned n,const float *p,const float *p_start);
#endif
