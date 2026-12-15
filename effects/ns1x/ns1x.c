#include "ns1x.h"
#include <string.h>
#include "../common/filters.h"
#include "../../engine/hot_code.h"
#include "../../engine/overlay_far_on.h"

void frost_ns1x_reset(FrostNS1X *s){unsigned i;memset(s,0,sizeof(*s));for(i=0;i<3;++i)s->gain[i]=1.0f;}
/* One call a block (2026-12-15): the state in locals, the 16-sample control rate on the counter kept in
 * the state. The per-sample entry is a one-sample block (bit-identical). */
FROST_NOINLINE FROST_OVL(ns1x) void frost_ns1x_block(void *state,const float *x,float *out,unsigned n,const float *p,const float *p_start)
{
    FrostNS1X *s=(FrostNS1X *)state;unsigned m,i,k=s->n;const unsigned gate=p[3]>0.5f;
    float split[2],env[3],gain[3],thr=s->thr,floor=s->floor,release=s->release;
    (void)p_start;
    if(p[3]>1.5f){for(m=0;m<n;++m)out[m]=0.0f;return;}
    split[0]=s->split[0];split[1]=s->split[1];
    for(i=0;i<3;++i){env[i]=s->env[i];gain[i]=s->gain[i];}
    for(m=0;m<n;++m){
        float b[3],y=0.0f;
        if(!(k++&15u)){thr=frost_db_to_gain(-90.0f+0.7f*p[0]);floor=frost_db_to_gain(-0.8f*p[2]);release=frost_time_ms(5.0f+14.95f*p[1]);}
        frost_split3(split,x[m],b);
        for(i=0;i<3;++i){float a=frost_absf(b[i]),v,target;
            env[i]+=(a-env[i])*(a>env[i]?frost_time_ms(0.15f):frost_time_ms(12.0f));
            v=env[i]/thr;target=gate?(v>1.0f?1.0f:0.0f):frost_clampf(v*v,0.0f,1.0f);
            target=floor+(1.0f-floor)*target;
            gain[i]+=(target-gain[i])*(target>gain[i]?frost_time_ms(0.2f):release);
            y+=b[i]*gain[i];
        }
        out[m]=y;
    }
    s->split[0]=split[0];s->split[1]=split[1];
    for(i=0;i<3;++i){s->env[i]=env[i];s->gain[i]=gain[i];}
    s->thr=thr;s->floor=floor;s->release=release;s->n=k;
}
FROST_NOINLINE FROST_OVL(ns1x) float frost_ns1x_sample(FrostNS1X *s,float x,const float *p)
{float y;frost_ns1x_block(s,&x,&y,1u,p,0);return y;}

#include "../../engine/overlay_far_off.h"
