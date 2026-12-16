/* Host fixture for NASTY (the Airwindows port): the kernel on bare FrostNasty state with
 * its own 2,048-word ring (the workspace on the pedal), per sample or in settled
 * blocks. No chain. */
#include "../effects/common/frost_dsp.c"
#include "../effects/nasty/nasty.c"
#if defined(_WIN32)
#define API __declspec(dllexport)
#else
#define API __attribute__((visibility("default")))
#endif
static FrostNasty na_state;
static int16_t na_ring[2048];
API void na_reset(void){na_state.buf=na_ring;frost_nasty_reset(&na_state);}
API void na_block(const float *x,float *y,unsigned n,const float *p,unsigned chunk)
{unsigned i;if(!chunk)return;for(i=0;i<n;i+=chunk){unsigned m=n-i<chunk?n-i:chunk;frost_nasty_block(&na_state,x+i,y+i,m,p,0);}}
API void na_sample(const float *x,float *y,unsigned n,const float *p)
{unsigned i;for(i=0;i<n;++i)y[i]=frost_nasty_sample(&na_state,x[i],p);}
