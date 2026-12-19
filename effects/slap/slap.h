#ifndef FROST_SLAP_H
#define FROST_SLAP_H
/* SLAP (prototype, no effect ID yet): a light slapback echo that lives in the TAIL of the
 * delay-class ring, the words a reverb on that ring leaves unused, so it can follow SHIMMER
 * (or FREEZE, REVERSE, LOFI, DUCKVERB, PITCHDLY) in the same chain. No new RAM: the delay ring
 * (44,224 B, LARGE) and the 152 B slot state already exist; LARGE has 12 B free and VARS 156 B,
 * so a ring of its own does not fit.
 *  - Ring: int16 words [FROST_SLAP_OFF, FROST_DELAY_WORDS) of FrostDelay.line.pcm, i.e. after
 *    SHIMMER's 18,432 words (two 8,192 rings + the 2,048-word diffuser ring). 3,656 words.
 *  - Rate: the echo path runs at 22,050 Hz like DD-3/TAPE/PING (frost_dr_*, delay.h), with its
 *    OWN FrostDelayRate in the slot state: the ring's rate (FrostDelay.rate) belongs to the
 *    partner (SHIMMER keeps its output interpolator there). Ring position and fill count are in
 *    the slot state too; FrostDelay.position/valid/distance are never touched.
 *  - TIME 40..165 ms (3,638 half-rate samples; the ring holds 3,654 plus the interpolation
 *    neighbour). Changes glide like DD-3 (~0.2 s).
 *  - Stale words in the tail (another effect's, or the tuner's) are never read: reads beyond the
 *    fill count give zero, so no clearing pass and no dry-only start.
 *  - REPEAT 0..60 % (0 = the classic single slap), TONE 0..100 = two one-poles at 1.5..8 kHz
 *    in the loop (a tape-style darker repeat at 0), LEVEL 0..100 (echo level, dry at unity).
 * Parameters (library human units): TIME ms, LEVEL, REPEAT, TONE.
 * No sine, no divide, no out-of-line call per sample. */
#include "../delay/delay.h"
#include "../../engine/metadata.h"
#define FROST_SLAP_OFF 18432u                                  /* = SHIMMER's SH_WORDS */
#define FROST_SLAP_WORDS (FROST_DELAY_WORDS-FROST_SLAP_OFF)    /* 3,656 */
#define FROST_SLAP_MAX_MS 165.0f
#define FROST_SLAP_MAX_H 3639u                                 /* ceil(165 ms x 22.05) */
typedef char FrostSlapFits[(FROST_SLAP_MAX_H+2u<=FROST_SLAP_WORDS)?1:-1];
typedef struct { FrostDelay *ring; FrostDelayRate rate; float distance,lp[2]; unsigned pos,valid; } FrostSlap;
/* Ring words a delay-class partner uses from the start of the ring (its highest index + 1);
 * FROST_DELAY_WORDS = the whole ring (no SLAP beside it). Values are the partners' own
 * constants (each partner's header asserts it stays inside the ring); tests/test_slap.py
 * checks every listed partner neither reads nor writes the tail. */
unsigned frost_slap_partner_words(unsigned type);
static inline int frost_slap_partner_ok(unsigned type){return frost_slap_partner_words(type)<=FROST_SLAP_OFF;}
void frost_slap_reset(FrostSlap *s);
float frost_slap_sample(FrostSlap *s,float x,const float *p);
void frost_slap_block(void *state,const float *x,float *y,unsigned n,const float *p,const float *p_start);
#endif
