#include "exciter.h"
#include "../common/frost_dsp.h"
#include "../../engine/hot_code.h"
#include "../../engine/overlay_far_on.h"
/* Interface only: the DSP comes in its own change. */
void frost_exciter_reset(FrostExciter *s){unsigned i;for(i=0;i<8u;++i)s->z[i]=0.0f;}
FROST_HOT FROST_NOINLINE FROST_OVL(voice) void frost_exciter_block(void *state,const float *x,float *y,unsigned n,const float *p,const float *p_start)
{unsigned i;(void)state;(void)p;(void)p_start;for(i=0;i<n;++i)y[i]=x[i];}
FROST_HOT FROST_NOINLINE FROST_OVL(voice) float frost_exciter_sample(FrostExciter *s,float x,const float *p)
{float y;frost_exciter_block(s,&x,&y,1u,p,0);return y;}
#include "../../engine/overlay_far_off.h"
