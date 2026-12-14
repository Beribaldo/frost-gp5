#include "hlpf.h"
#include <string.h>
#include "../common/filters.h"
#include "../../engine/hot_code.h"
#include "../../engine/overlay_far_on.h"

void frost_hlpf_reset(FrostHlpf *s){memset(s,0,sizeof(*s));s->hp.last[0]=s->lp.last[0]=-1.0f;}
/* Same Chamberlin coefficients as effects/highpass + effects/lowpass. */
static inline void hlpf_coeff(float *c,const float *p)
{
    float ph=p[0]/FROST_FS,sn=frost_sin01(ph),co=frost_sin01(ph+0.25f);
    c[0]=sn/(1.0f+co);c[1]=1.0f/p[1];c[2]=1.0f/(1.0f+c[0]*(c[0]+c[1]));
}
FROST_HOT FROST_NOINLINE FROST_OVL(hlpf) void frost_hlpf_block(void *state,const float *x,float *y,unsigned n,const float *p,const float *p_start)
{
    FrostHlpf *s=(FrostHlpf *)state;unsigned i,k;
    const unsigned nhp=p[0]>20.5f?(p[4]>0.5f?2u:1u):0u,   /* HP FREQ at the 20 Hz stop = OFF */
                 nlp=p[2]<17999.0f?(p[5]>0.5f?2u:1u):0u;  /* LP FREQ at the 18 kHz stop = OFF */
    float hz[4]={s->hp.z[0],s->hp.z[1],s->hp.z[2],s->hp.z[3]},lz[4]={s->lp.z[0],s->lp.z[1],s->lp.z[2],s->lp.z[3]};
    float hc0=0.0f,hc1=0.0f,hc2=0.0f,lc0=0.0f,lc2=0.0f;
    (void)p_start;
    if(nhp){hlpf_coeff(s->hp.c,p);hc0=s->hp.c[0];hc1=s->hp.c[1];hc2=s->hp.c[2];}
    if(nlp){hlpf_coeff(s->lp.c,p+2);lc0=s->lp.c[0];lc2=s->lp.c[2];}
    for(i=0;i<n;++i){
        float v=x[i];
        for(k=0;k<nhp;++k){float *z=hz+2*k,g=hc0,v1=(z[0]+g*(v-z[1]))*hc2,v2=z[1]+g*v1;
            z[0]=2.0f*v1-z[0];z[1]=2.0f*v2-z[1];v=v-hc1*v1-v2;}
        for(k=0;k<nlp;++k){float *z=lz+2*k,g=lc0,v1=(z[0]+g*(v-z[1]))*lc2,v2=z[1]+g*v1;
            z[0]=2.0f*v1-z[0];z[1]=2.0f*v2-z[1];v=v2;}
        y[i]=v;
    }
    s->hp.z[0]=hz[0];s->hp.z[1]=hz[1];s->hp.z[2]=hz[2];s->hp.z[3]=hz[3];
    s->lp.z[0]=lz[0];s->lp.z[1]=lz[1];s->lp.z[2]=lz[2];s->lp.z[3]=lz[3];
}
FROST_HOT FROST_NOINLINE FROST_OVL(hlpf) float frost_hlpf_sample(FrostHlpf *s,float x,const float *p)
{float y;frost_hlpf_block(s,&x,&y,1u,p,p);return y;}
#include "../../engine/overlay_far_off.h"
