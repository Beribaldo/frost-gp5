/* STEPS: a tempo-synced step filter for the Frost GP-5, written for this firmware (see steps.h). */
#include "steps.h"
#include "../common/frost_dsp.h"
#include "../../engine/hot_code.h"
#include "../../engine/overlay_far_on.h"

#define ST_PATTERNS 12u
#define ST_RANDOM 10u
#define ST_RND_LOOP 11u
#define ST_TOP 8000.0f        /* no cutoff above this */
#define ST_BP_MAKEUP 1.6f     /* band-pass make-up, about +4 dB */
#define ST_OCTAVES 5.0f       /* DEPTH 100 */
/* Contours (RAMP UP, RAMP DN, TRIANGLE, STAIRS): a shorter cycle reads every second or fourth step, so the whole
 * shape fits; the rhythm patterns play their first 4 or 8 steps. */
#define ST_CONTOURS ((1u<<0)|(1u<<1)|(1u<<2)|(1u<<6))

/* Sixteen 4-bit levels, the first step in the low nibble. */
static const uint64_t st_patterns[ST_RND_LOOP-1u] FROST_XRODATA={   /* read once a block */
    0xFEDCBA9876543210ull,   /* RAMP UP   0 1 2 .. 15 */
    0x0123456789ABCDEFull,   /* RAMP DN   15 14 .. 0 */
    0x13579BDFFDB97531ull,   /* TRIANGLE  1 3 5 .. 15 15 .. 1 */
    0xF0F0F0F0F0F0F0F0ull,   /* OCTAVES   0 15 0 15 .. */
    0x000F000F000F000Full,   /* PULSE     15 0 0 0 .. */
    0xFA50FA50FA50FA50ull,   /* ARP       0 5 10 15 .. */
    0x4488CCFFFFCC8844ull,   /* STAIRS    4 4 8 8 12 12 15 15 15 15 12 12 8 8 4 4 */
    0x353A363C383F383Full,   /* TECHNO    15 3 8 3 15 3 8 3 12 3 6 3 10 3 5 3 */
    0xD692F40CD692F40Cull,   /* FUNK      12 0 4 15 2 9 6 13 .. */
    0x0F0C080F040C000Full    /* GALLOP    15 0 0 0 12 0 4 0 15 0 8 0 12 0 15 0 */
};

/* 2^x for x in [-20, 20], inline: a cubic on the fraction (relative error about 1e-4). */
static inline __attribute__((always_inline)) float st_exp2(float x)
{
    union {float f;uint32_t u;} v;
    int i;float fr;
    if(x<-20.0f)x=-20.0f;else if(x>20.0f)x=20.0f;
    i=(int)(x+32.0f)-32;fr=x-(float)i;
    v.u=(uint32_t)(i+127)<<23;
    return v.f*(1.0f+fr*(0.6960656f+fr*(0.2244002f+fr*0.0794938f)));
}
static inline __attribute__((always_inline)) float st_flush(float v){return (v<1e-20f && v>-1e-20f)?0.0f:v;}
static inline __attribute__((always_inline)) uint32_t st_next(uint32_t r){return r*1664525u+1013904223u;}

void frost_steps_reset(FrostSteps *s)
{
    s->loop[0]=s->loop[1]=0;s->phase=0;s->rng=0x9E3779B9u;s->last=16u;s->held=0;s->pattern=ST_PATTERNS;s->tick=0;
    s->low=s->band=0.0f;s->lev=0.0f;s->f=0.0f;
    s->k_freq=s->k_reso=s->k_glide=0.0f;s->k_base=s->k_q=s->k_a=0.0f;s->k_valid=0;
}

/* One block. Knob-derived values once a call (cached while the knobs stay); the clock, the glide and
 * the filter per sample; the coefficient every 8 samples by the state's count. The per-sample entry is
 * a one-sample block, so block == sample. */
FROST_HOT FROST_NOINLINE FROST_OVL(steps) void frost_steps_block(void *state,const float *x,float *y,unsigned n,const float *p,const float *p_start)
{
    FrostSteps *s=(FrostSteps *)state;unsigned i;
    const unsigned len=p[0]<0.5f?4u:p[0]<1.5f?8u:16u,
        pat=p[1]>=(float)(ST_PATTERNS-1u)?ST_PATTERNS-1u:p[1]<=0.0f?0u:(unsigned)(p[1]+0.5f),
        bp=p[7]>0.5f,
        stride=(ST_CONTOURS>>pat)&1u?16u/len:1u;
    const uint32_t inc=(uint32_t)(frost_clampf(p[2],0.25f,10.0f)*(0.25f*4294967296.0f/FROST_FS));   /* a bar is four beats */
    if(!s->k_valid || p[3]!=s->k_freq || p[5]!=s->k_reso || p[6]!=s->k_glide){
        s->k_freq=p[3];s->k_reso=p[5];s->k_glide=p[6];s->k_valid=1u;
        s->k_base=100.0f*st_exp2(frost_clampf(p[3],0.0f,100.0f)*0.0532193f);               /* 100 Hz .. 4 kHz */
        s->k_q=1.4142136f*st_exp2(frost_clampf(p[5],0.0f,100.0f)*-0.045f);                 /* damping 1.41 .. 0.062 */
        s->k_a=1.0f/(1.0f+0.001f*st_exp2(frost_clampf(p[6],0.0f,100.0f)*0.0764386f)*FROST_FS);   /* 1 .. 200 ms */
    }
    const float base=s->k_base,q=s->k_q,a=s->k_a,
        depth=frost_clampf(p[4],0.0f,100.0f)*(ST_OCTAVES/(100.0f*15.0f)),   /* octaves per level */
        top=ST_TOP/base,
        gain=bp?ST_BP_MAKEUP*q:(q>=0.7071068f?1.0f:q*1.4142136f),   /* band-pass: peak gain 1.6; low-pass: tamed resonance */
        mix=frost_clampf(p[8],0.0f,100.0f)*0.01f;
    float low=s->low,band=s->band,lev=s->lev,f=s->f;
    uint32_t phase=s->phase,rng=s->rng;unsigned last=s->last,held=s->held,tick=s->tick;
    uint64_t levels;
    (void)p_start;
    if(pat==ST_RND_LOOP && s->pattern!=ST_RND_LOOP){   /* draw the loop once */
        unsigned k;uint64_t l=0;
        for(k=0;k<16u;++k){rng=st_next(rng);l|=(uint64_t)(rng>>28)<<(4u*k);}
        s->loop[0]=(uint32_t)l;s->loop[1]=(uint32_t)(l>>32);
    }
    s->pattern=pat;
    levels=pat==ST_RND_LOOP?((uint64_t)s->loop[1]<<32|s->loop[0]):pat==ST_RANDOM?0:st_patterns[pat];
    for(i=0;i<n;++i){
        const unsigned six=phase>>28,step=(six&(len-1u))*stride;
        unsigned v;float h;
        if(six!=last && pat==ST_RANDOM){rng=st_next(rng);held=rng>>28;}
        last=six;
        v=pat==ST_RANDOM?held:(unsigned)(levels>>(4u*step))&15u;
        lev+=a*((float)v*depth-lev);
        if(!(tick&7u)){   /* refresh the coefficient: where the glide is now */
            float r=st_exp2(lev);if(r>top)r=top;
            f=2.0f*frost_sin01_inl(base*r*(0.5f/(2.0f*FROST_FS)));
        }
        {const float xi=x[i];float wet;
         low+=f*band;h=xi-low-q*band;band+=f*h;
         low+=f*band;h=xi-low-q*band;band+=f*h;
         wet=gain*(bp?band:low);
         y[i]=xi+mix*(wet-xi);}
        if(!(++tick&63u)){low=st_flush(low);band=st_flush(band);}
        phase+=inc;
    }
    s->low=low;s->band=band;s->lev=lev;s->f=f;
    s->phase=phase;s->rng=rng;s->last=last;s->held=held;s->tick=tick;
}
FROST_HOT FROST_NOINLINE FROST_OVL(steps) float frost_steps_sample(FrostSteps *s,float x,const float *p)
{float y;frost_steps_block(s,&x,&y,1u,p,0);return y;}
#include "../../engine/overlay_far_off.h"
