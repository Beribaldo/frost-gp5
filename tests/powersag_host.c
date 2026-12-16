/* Host fixture for POWERSAG (the Airwindows port): the kernel on bare FrostPowersag
 * state, per sample or in settled blocks. No chain. */
#include "../effects/common/frost_dsp.c"
#include "../effects/powersag/powersag.c"
#if defined(_WIN32)
#define API __declspec(dllexport)
#else
#define API __attribute__((visibility("default")))
#endif
static FrostPowersag ps_state;
API void ps_reset(void){frost_powersag_reset(&ps_state);}
API void ps_block(const float *x,float *y,unsigned n,const float *p,unsigned chunk)
{unsigned i;if(!chunk)return;for(i=0;i<n;i+=chunk){unsigned m=n-i<chunk?n-i:chunk;frost_powersag_block(&ps_state,x+i,y+i,m,p,0);}}
API void ps_sample(const float *x,float *y,unsigned n,const float *p)
{unsigned i;for(i=0;i<n;++i)y[i]=frost_powersag_sample(&ps_state,x[i],p);}
