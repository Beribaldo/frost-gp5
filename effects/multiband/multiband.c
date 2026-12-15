#include "multiband.h"
#include <string.h>
#include "../common/filters.h"
#include "../../engine/hot_code.h"
#include "../../engine/overlay_far_on.h"

void frost_multiband_reset(FrostMultiband *s){unsigned i;memset(s,0,sizeof(*s));for(i=0;i<3;++i)s->gain[i]=s->target[i]=1.0f;}
/* One call a block (2026-12-15): the state in locals, MIX and LEVEL once, the 16-sample control rate
 * on the counter kept in the state. The per-sample entry is a one-sample block (bit-identical). */
FROST_NOINLINE FROST_OVL(multiband) void frost_multiband_block(void *state,const float *x,float *out,unsigned n,const float *p,const float *p_start)
{
    FrostMultiband *s=(FrostMultiband *)state;unsigned m,i,k=s->n;
    const float mix=p[6],level=frost_level(p[7]);
    float split[2],env[3],gain[3],target[3],attack=s->attack,release=s->release;
    (void)p_start;
    split[0]=s->split[0];split[1]=s->split[1];
    for(i=0;i<3;++i){env[i]=s->env[i];gain[i]=s->gain[i];target[i]=s->target[i];}
    for(m=0;m<n;++m){
        const float xm=x[m];float b[3],y=0.0f;const unsigned update=!(k++&15u);
        if(update){attack=frost_time_ms(p[4]);release=frost_time_ms(p[5]);}
        frost_split3(split,xm,b);
        for(i=0;i<3;++i){float a=frost_absf(b[i]);env[i]+=(a-env[i])*(a>env[i]?attack:release);
            if(update){float over=frost_gain_to_db(env[i])-p[i],db=over>0.0f?over*(1.0f/p[3]-1.0f):0.0f;target[i]=frost_db_to_gain(db);}
            gain[i]+=(target[i]-gain[i])*0.01f;y+=b[i]*gain[i];
        }
        out[m]=(xm+(y-xm)*mix*0.01f)*level;
    }
    s->split[0]=split[0];s->split[1]=split[1];
    for(i=0;i<3;++i){s->env[i]=env[i];s->gain[i]=gain[i];s->target[i]=target[i];}
    s->attack=attack;s->release=release;s->n=k;
}
FROST_NOINLINE FROST_OVL(multiband) float frost_multiband_sample(FrostMultiband *s,float x,const float *p)
{float y;frost_multiband_block(s,&x,&y,1u,p,0);return y;}

#include "../../engine/overlay_far_off.h"
