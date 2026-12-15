/* ========================================
 *  AUTOPAN: adapted from Airwindows AutoPan
 *  Copyright (c) 2016 airwindows, Airwindows uses the MIT license
 *  (Chris Johnson; full license text in THIRD_PARTY_NOTICES.md)
 * ======================================== */
#include "autopan.h"
#include "../common/frost_dsp.h"
#include "../../engine/hot_code.h"
#include "../../engine/stereo.h"
#include "../../engine/overlay_far_on.h"

/* The original draws oldfpd = 0.4294967295 + fpd * 0.0000000000618 (fpd a 32-bit random):
 * 0.4295..0.6949, mean 0.5622. Here the factor is that over its mean: 0.764..1.236. */
#define AP_LO 0.76394f
#define AP_SPAN 0.47213f

static inline __attribute__((always_inline)) uint32_t ap_xs(uint32_t *r){uint32_t x=*r;x^=x<<13;x^=x>>17;x^=x<<5;*r=x;return x;}
/* sin(2 pi phase), phase in [0, 1): the frost_sin01 polynomial, inline (no call per sample). */
static inline __attribute__((always_inline)) float ap_sin01(float phase)
{
    float t=phase<0.25f?4.0f*phase:phase<0.75f?2.0f-4.0f*phase:4.0f*phase-4.0f,t2=t*t;
    return t*(1.57079633f+t2*(-0.64596409f+t2*(0.07969262f+t2*(-0.00468175f+t2*0.00015957f))));
}

void frost_autopan_reset(FrostAutopan *s){s->phase=0xC0000000u;s->speed=1.0f;s->rng=0x2545F491u;}   /* starts at sin = -1 (the original's rate = 3.0 rad is near the bottom too) */

FROST_HOT FROST_NOINLINE FROST_OVL(autopan) void frost_autopan_block(void *state,const float *x,float *y,unsigned n,const float *p,const float *p_start)
{
    FrostAutopan *s=(FrostAutopan *)state;unsigned i;
    const unsigned st=frost_side_on();
    const float base=frost_clampf(p[0],0.05f,10.0f)*(4294967296.0f/FROST_FS),   /* phase steps a sample at the nominal speed */
        depth=frost_clampf(p[1]*0.01f,0.0f,1.0f),half=0.5f*depth,
        drift=frost_clampf(p[3]*0.01f,0.0f,1.0f),
        lo=1.0f-drift*(1.0f-AP_LO),span=drift*AP_SPAN;
    const uint32_t offset=(uint32_t)((0.5f-0.005f*frost_clampf(p[2],0.0f,100.0f))*4294967296.0f);   /* 0.5 cycle at PHASE 0 (opposite) .. 0 at 100 (in phase) */
    uint32_t ph=s->phase,r=s->rng,inc;float speed=s->speed;
    float *sd=frost_side;unsigned sq=frost_side_pos;
    (void)p_start;
    inc=(uint32_t)(base*speed+0.5f);
    for(i=0;i<n;++i){
        float xi=x[i],sl,sr;uint32_t nx=ph+inc;
        if(nx<ph){speed=lo+span*(float)(ap_xs(&r)>>8)*(1.0f/16777216.0f);inc=(uint32_t)(base*speed+0.5f);}   /* a new speed each cycle */
        ph=nx;
        sl=ap_sin01((float)(ph>>8)*(1.0f/16777216.0f));sr=ap_sin01((float)((ph+offset)>>8)*(1.0f/16777216.0f));
        y[i]=xi+xi*half*(sl+sr);
        if(st){sd[sq&(FROST_SIDE_BLOCK-1u)]=xi*half*(sl-sr);++sq;}
    }
    if(st){frost_side_pos=sq;frost_side_used=1;}
    s->phase=ph;s->speed=speed;s->rng=r;
}
FROST_HOT FROST_NOINLINE FROST_OVL(autopan) float frost_autopan_sample(FrostAutopan *s,float x,const float *p)
{float y;frost_autopan_block(s,&x,&y,1u,p,0);return y;}
#include "../../engine/overlay_far_off.h"
