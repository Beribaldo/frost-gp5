/* ========================================
 *  FRACTURE: adapted from Airwindows Fracture2
 *  Copyright (c) airwindows, Airwindows uses the MIT license
 *  (Chris Johnson; full license text in THIRD_PARTY_NOTICES.md)
 * ======================================== */
#include "fracture.h"
#include "../common/frost_dsp.h"
#include "../../engine/hot_code.h"
#include "../../engine/overlay_far_on.h"

#define FR_HALF_PI 1.57079633f
#define FR_TWO_PI 6.28318531f
#define FR_INV_TWO_PI 0.159154943f
#define FR_UMAX 100.530965f          /* 32 pi: the folded argument's limit */
#define FR_MAKEUP 0.28f              /* wet makeup: LEVEL 50 near the dry guitar (tests/test_fracture.py prints it) */

static inline __attribute__((always_inline)) float fr_flush(float v){return (v<1e-20f && v>-1e-20f)?0.0f:v;}
/* sin(r) for r in [-pi, pi]: folded into [-pi/2, pi/2], odd polynomial (|error| < 1e-6). */
static inline __attribute__((always_inline)) float fr_sin_pi(float r)
{
    float t,t2;
    if(r>FR_HALF_PI)r=3.14159265f-r;else if(r< -FR_HALF_PI)r=-3.14159265f-r;
    t=r*(1.0f/FR_HALF_PI);t2=t*t;   /* the frost_sin01 polynomial, t in [-1, 1] */
    return t*(1.57079633f+t2*(-0.64596409f+t2*(0.07969262f+t2*(-0.00468175f+t2*0.00015957f))));
}
/* sin and cos of v, |v| <= FR_UMAX: reduced to [-pi, pi] by the nearest multiple of 2 pi. */
static inline __attribute__((always_inline)) void fr_sincos(float v,float *s,float *c)
{
    float k=v*FR_INV_TWO_PI,r,rc;int ki=(int)(k+(k>=0.0f?0.5f:-0.5f));
    r=v-(float)ki*FR_TWO_PI;
    *s=fr_sin_pi(r);
    rc=r+FR_HALF_PI;if(rc>3.14159265f)rc-=FR_TWO_PI;   /* cos r = sin(r + pi/2) */
    *c=fr_sin_pi(rc);
}
/* The fold itself (the original's transfer), for the ADAA fallback. */
static inline __attribute__((always_inline)) float fr_fold(float v,float thr)
{
    float s,c;fr_sincos(v,&s,&c);
    if(v>FR_HALF_PI)return s*thr+(1.0f-thr);
    if(v< -FR_HALF_PI)return s*thr-(1.0f-thr);
    return s;
}
/* The sine part's antiderivative, -w(v) cos(v): bounded, so no cancellation. */
static inline __attribute__((always_inline)) float fr_h(float v,float thr)
{
    float s,c;fr_sincos(v,&s,&c);
    return (v>FR_HALF_PI || v< -FR_HALF_PI)?-thr*c:-c;
}
static inline __attribute__((always_inline)) float fr_g(float v){float a=v<0.0f?-v:v;return a>FR_HALF_PI?a-FR_HALF_PI:0.0f;}

void frost_fracture_reset(FrostFracture *s){s->u=0.0f;s->tone=0.0f;}

FROST_HOT FROST_NOINLINE FROST_OVL(fracture) void frost_fracture_block(void *state,const float *x,float *y,unsigned n,const float *p,const float *p_start)
{
    FrostFracture *s=(FrostFracture *)state;unsigned i;
    const unsigned stages=p[1]>=3.5f?4u:p[1]>=2.5f?3u:p[1]>=1.5f?2u:p[1]>=0.5f?1u:0u;
    const float drive=frost_exp2(p[0]*0.06f),                 /* 1..64 (0..36 dB) */
        thr=frost_clampf(p[2]*0.01f,0.0f,1.0f),rest=1.0f-thr,
        a_tone=frost_onepole(frost_clampf(1500.0f*frost_exp2(p[3]*0.03f),1500.0f,12000.0f)),
        mix=frost_clampf(p[4]*0.01f,0.0f,1.0f),
        level=frost_level(p[5]),
        gw=mix*FR_MAKEUP*level,gd=(1.0f-mix)*level;
    float u0=s->u,tone=s->tone;unsigned k;
    (void)p_start;
    for(i=0;i<n;++i){
        float xi=x[i],u=xi*drive,d,w;
        for(k=0;k<stages;++k){u*=(u<0.0f?1.0f-u:1.0f+u);u=frost_rail(u,FR_UMAX);}   /* the Fracture stages */
        u=frost_rail(u,FR_UMAX);
        d=u-u0;
        if(d>1e-3f || d< -1e-3f){
            float lin;
            if(u>FR_HALF_PI && u0>FR_HALF_PI)lin=rest;                        /* both past the top: the clip part is constant */
            else if(u< -FR_HALF_PI && u0< -FR_HALF_PI)lin=-rest;
            else lin=rest*(fr_g(u)-fr_g(u0))/d;
            w=(fr_h(u,thr)-fr_h(u0,thr))/d+lin;
        }else w=fr_fold(0.5f*(u+u0),thr);                                    /* close samples: the fold at the midpoint */
        u0=u;
        tone=fr_flush(tone+a_tone*(w-tone));   /* per sample, so the block and sample entries stay identical */
        y[i]=gw*tone+gd*xi;
    }
    s->u=u0;s->tone=tone;
}
FROST_HOT FROST_NOINLINE FROST_OVL(fracture) float frost_fracture_sample(FrostFracture *s,float x,const float *p)
{float y;frost_fracture_block(s,&x,&y,1u,p,0);return y;}
#include "../../engine/overlay_far_off.h"
