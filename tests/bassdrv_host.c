/* Host fixture for BASSDRV (the Airwindows BassDrive port): the kernel on bare FrostBassdrv
 * state, per sample or in settled blocks. No chain. */
#include "../effects/common/frost_dsp.c"
#include "../effects/bassdrv/bassdrv.c"
#if defined(_WIN32)
#define API __declspec(dllexport)
#else
#define API __attribute__((visibility("default")))
#endif
static FrostBassdrv bd_state;
API void bd_reset(void){frost_bassdrv_reset(&bd_state);}
API void bd_block(const float *x,float *y,unsigned n,const float *p,unsigned chunk)
{unsigned i;if(!chunk)return;for(i=0;i<n;i+=chunk){unsigned m=n-i<chunk?n-i:chunk;frost_bassdrv_block(&bd_state,x+i,y+i,m,p,0);}}
API void bd_sample(const float *x,float *y,unsigned n,const float *p)
{unsigned i;for(i=0;i<n;++i)y[i]=frost_bassdrv_sample(&bd_state,x[i],p);}
