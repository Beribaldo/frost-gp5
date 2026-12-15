/* Host fixture for the momentary effects, STUTTER (91), TAPESTOP (92) and GLITCH (93): the bare kernels with their
 * own rings (per-sample and settled block entries, in chunks). No chain or other production hook. */
#include <string.h>
#include "../effects/common/frost_dsp.c"
#include "../effects/stutter/stutter.c"
#include "../effects/tapestop/tapestop.c"
#include "../effects/glitch/glitch.c"
#if defined(_WIN32)
#define API __declspec(dllexport)
#else
#define API __attribute__((visibility("default")))
#endif
static FrostStutter st;static FrostTapeStop ts;static FrostGlitch gl;
static FrostDelay delay_ring;static FrostModulation mod_ring;
/* 0 STUTTER, 1 TAPESTOP, 2 GLITCH; the rings start full of rubbish, as a workspace another effect left. */
API void mo_reset(unsigned kind)
{
    memset(&delay_ring,0x5a,sizeof delay_ring);memset(&mod_ring,0x5a,sizeof mod_ring);
    ts.ring=&delay_ring;gl.ring=&mod_ring;
    if(kind==0)frost_stutter_reset(&st);else if(kind==1)frost_tapestop_reset(&ts);else frost_glitch_reset(&gl);
}
/* chunk 0: the per-sample entry; else the settled block entry in chunks. */
API void mo_render(unsigned kind,const float *x,float *y,unsigned n,const float *p,unsigned chunk)
{
    unsigned i;
    if(!chunk){
        for(i=0;i<n;++i)y[i]=kind==0?frost_stutter_sample(&st,x[i],p):kind==1?frost_tapestop_sample(&ts,x[i],p):frost_glitch_sample(&gl,x[i],p);
        return;
    }
    for(i=0;i<n;i+=chunk){
        unsigned m=n-i<chunk?n-i:chunk;
        if(kind==0)frost_stutter_block(&st,x+i,y+i,m,p,0);else if(kind==1)frost_tapestop_block(&ts,x+i,y+i,m,p,0);else frost_glitch_block(&gl,x+i,y+i,m,p,0);
    }
}
