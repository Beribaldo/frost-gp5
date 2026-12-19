#include "slap.h"
#include "../shimmer/shimmer.h"
#include "../freeze/freeze.h"
#include "../reverse/reverse.h"
#include "../lofi/lofi.h"
#include "../duckverb/duckverb.h"
#include "../pitchdly/pitchdly.h"
#include "../common/frost_dsp.h"
#include "../../engine/hot_code.h"
#include "../../engine/overlay_far_on.h"
/* SHIMMER: its two 8,192-word rings, then the 2,048-word diffuser ring (shimmer.c: SH_WORDS). */
#define SLAP_SHIMMER_WORDS (FROST_SHIMMER_WORDS+2048u)
typedef char SlapAfterShimmer[(SLAP_SHIMMER_WORDS==FROST_SLAP_OFF)?1:-1];
FROST_COLD unsigned frost_slap_partner_words(unsigned type)
{
    switch(type){
    case FROST_SHIMMER:return SLAP_SHIMMER_WORDS;
    case FROST_FREEZE:return FROST_FREEZE_WORDS;
    case FROST_REVERSE:return FROST_REVERSE_WORDS;
    case FROST_LOFI:return FROST_LOFI_WORDS;
    case FROST_DUCKVERB:return FROST_DUCKVERB_WORDS;
    case FROST_PITCHDLY:return FROST_PITCHDLY_WORDS;
    default:return FROST_DELAY_WORDS;   /* DELAY, DD-3, TAPE, PING, DM-2, VERBITY2, CLEARCOAT, DUALECHO, TAPESTOP, HAVOC */
    }
}
void frost_slap_reset(FrostSlap *s)
{s->distance=0.0f;s->lp[0]=s->lp[1]=0.0f;s->pos=s->valid=0;frost_dr_reset(&s->rate);}
/* TIME in half-rate samples, clamped to the ring (40..165 ms). */
static inline __attribute__((always_inline)) float slap_desired(const float *p)
{float d=p[0]*22.05f;if(d<882.0f)d=882.0f;if(d>FROST_SLAP_MAX_MS*22.05f)d=FROST_SLAP_MAX_MS*22.05f;return d;}
/* DD-3's glide (~0.2 s, at least 0.25 sample per step); the first call snaps. */
static inline __attribute__((always_inline)) float slap_glide(float distance,float desired)
{
    float d=desired-distance,step=d*(1.0f/512.0f);
    if(distance==0.0f)return desired;
    if(step<0.25f && step>-0.25f)step=d>0.25f?0.25f:d< -0.25f?-0.25f:d;
    return distance+step;
}
/* Ring store: ssat at +/- 4.0, scale 8192, truncated toward zero, so a feedback loop with gain < 1
 * always decays to exact zero (rounding would hold a one-LSB limit cycle at REPEAT > 50 %). */
static inline __attribute__((always_inline)) int16_t slap_pcm16(float v)
{int32_t q=(int32_t)(frost_rail(v,3.9998f)*8192.0f);return (int16_t)q;}
/* One half-rate step: read the echo at distance (linear interpolation), filter, write u + fb*echo. */
static inline __attribute__((always_inline)) float slap_step(FrostSlap *s,int16_t *b,float u,float desired,float fb,float a)
{
    unsigned d,i,j,pos=s->pos;float f,e0,e1,echo;
    s->distance=slap_glide(s->distance,desired);
    d=(unsigned)s->distance;f=s->distance-(float)d;
    /* a word at distance d (>= 882) is valid once d words were written; unwritten ones read 0 */
    if(d>s->valid){echo=0.0f;}
    else{
        i=pos>=d?pos-d:pos+FROST_SLAP_WORDS-d;j=i?i-1u:FROST_SLAP_WORDS-1u;
        e0=frost_unpcm16(b[i]);e1=d<s->valid?frost_unpcm16(b[j]):0.0f;echo=e0+f*(e1-e0);
    }
    echo=frost_lp(&s->lp[1],frost_lp(&s->lp[0],echo,a),a);
    b[pos]=slap_pcm16(u+fb*echo);
    /* silence stays silence: the loop filters flushed to exact zero every 64 steps (keyed on the
     * ring position, so the sample and block entries agree bit for bit) */
    if(!(pos&63u)){if(s->lp[0]<1e-20f && s->lp[0]>-1e-20f)s->lp[0]=0.0f;if(s->lp[1]<1e-20f && s->lp[1]>-1e-20f)s->lp[1]=0.0f;}
    if(++pos==FROST_SLAP_WORDS)pos=0;
    s->pos=pos;if(s->valid<FROST_SLAP_WORDS)++s->valid;
    return echo;
}
/* Knobs once per call (bit-identical between the sample and the block entry). */
typedef struct { float desired,fb,lv,a; } SlapKnobs;
static inline __attribute__((always_inline)) SlapKnobs slap_knobs(const float *p)
{
    SlapKnobs k;float tone=frost_clampf(p[3]*0.01f,0.0f,1.0f);
    k.desired=slap_desired(p);
    k.lv=frost_clampf(p[1]*0.01f,0.0f,1.0f);
    k.fb=0.6f*frost_clampf(p[2]*0.01f,0.0f,1.0f);
    /* 1.5..8 kHz, squared taper (most of the knob in the darker, tape-like range) */
    k.a=FROST_DR_POLE(frost_onepole(1500.0f+6500.0f*tone*tone));
    return k;
}
FROST_HOT FROST_NOINLINE FROST_OVL(slap) void frost_slap_block(void *state,const float *x,float *y,unsigned n,const float *p,const float *p_start)
{
    /* the state in a local copy (registers, not memory, across the loop), written back once */
    FrostSlap *s=(FrostSlap *)state,w=*s;int16_t *b=w.ring->line.pcm+FROST_SLAP_OFF;
    const SlapKnobs k=slap_knobs(p);unsigned i;(void)p_start;
    for(i=0;i<n;++i){
        float u=0.0f,echo=0.0f;unsigned odd=frost_dr_in(&w.rate,x[i],&u);
        if(odd)echo=slap_step(&w,b,u,k.desired,k.fb,k.a);
        y[i]=frost_rail(x[i]+k.lv*frost_dr_out(w.rate.a,echo,odd),8.0f);
    }
    *s=w;
}
FROST_NOINLINE FROST_OVL(slap) float frost_slap_sample(FrostSlap *s,float x,const float *p)
{float y;frost_slap_block(s,&x,&y,1u,p,0);return y;}
#include "../../engine/overlay_far_off.h"
