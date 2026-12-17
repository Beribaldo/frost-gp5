#include "exciter.h"
#include "../common/frost_dsp.h"
#include "../../engine/hot_code.h"
#include "../../engine/overlay_far_on.h"

/* tiny filter states to exact zero, so silence stays silence (per sample, so the chunk size cannot change a result) */
static inline __attribute__((always_inline)) float ex_flush(float v){return (v<1e-20f && v>-1e-20f)?0.0f:v;}

void frost_exciter_reset(FrostExciter *s){unsigned i;for(i=0;i<8u;++i)s->z[i]=0.0f;}
/* One block: the knob-derived values are computed once. The per-sample entry is a one-sample block, so both paths use the same arithmetic. Hot state lives in locals and is written back at the end; z[6..7] are the clipper's ADAA1 history, z[4] says whether that history already rests at the bias (see below).
 * MIX 0 copies the input bit for bit and freezes the state. AIR biases the clipper by 0.15 (even harmonics) and by less drive than CRISP (symmetric, x1.35 drive). On the first block after a reset (z[4]==0, keyed on the state, never on the call) the ADAA history is rested at the bias, and the subtracted constant is the clipper's rest value there -- the ADAA of the bias with itself, as in bassamp -- so silence in gives exact silence out from the first sample, with no per-sample branch. The 20 Hz DC blocker runs in both modes, so a MODE change adds no DC step of its own. */
FROST_HOT FROST_NOINLINE FROST_OVL(exciter) void frost_exciter_block(void *state,const float *x,float *y,unsigned n,const float *p,const float *p_start)
{
    FrostExciter *s=(FrostExciter *)state;unsigned i;
    const unsigned crisp=p[3]>0.5f?1u:0u;
    const float a_tune=frost_onepole(2500.0f*frost_exp2(p[0]*0.02f)),   /* TUNE: 2.5 .. 10 kHz */
        a_dc=frost_onepole(20.0f),a_ceil=frost_onepole(14000.0f),
        g=(1.0f+0.06f*p[1])*(crisp?1.35f:1.0f),
        wet=0.0065f*p[2],
        bias=crisp?0.0f:0.15f;   /* AIR: asymmetric clip (even harmonics) */
    float zz=bias,lp0,lp1,dc,ceil,aa[2],rest;
    unsigned primed;
    (void)p_start;
    if(wet==0.0f){for(i=0;i<n;++i)y[i]=x[i];return;}   /* MIX 0: the input, bit for bit */
    rest=FROST_FAR(frost_soft_clip_aa_call)(&zz,bias);   /* the clipper's rest output at the bias */
    lp0=s->z[0];lp1=s->z[1];dc=s->z[2];ceil=s->z[3];aa[0]=s->z[6];aa[1]=s->z[7];
    primed=s->z[4]!=0.0f;
    if(!primed && n){aa[0]=bias;aa[1]=bias;primed=1u;}
    for(i=0;i<n;++i){
        float xi=x[i],hi,h;
        lp0+=a_tune*(xi-lp0);hi=xi-lp0;
        lp1+=a_tune*(hi-lp1);hi-=lp1;
        h=FROST_FAR(frost_soft_clip_aa_call)(aa,hi*g+bias)-rest;
        dc+=a_dc*(h-dc);h-=dc;
        ceil+=a_ceil*(h-ceil);h=ceil;
        lp0=ex_flush(lp0);lp1=ex_flush(lp1);dc=ex_flush(dc);ceil=ex_flush(ceil);
        y[i]=xi+wet*h;
    }
    s->z[0]=lp0;s->z[1]=lp1;s->z[2]=dc;s->z[3]=ceil;
    s->z[4]=primed?1.0f:0.0f;s->z[6]=aa[0];s->z[7]=aa[1];
}
FROST_HOT FROST_NOINLINE FROST_OVL(exciter) float frost_exciter_sample(FrostExciter *s,float x,const float *p)
{float y;frost_exciter_block(s,&x,&y,1u,p,0);return y;}
#include "../../engine/overlay_far_off.h"
