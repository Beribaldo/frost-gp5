/* Host fixture for POINT (the Airwindows port): the kernel on bare FrostPoint
 * state, per sample or in settled blocks. No chain. */
#include "../effects/common/frost_dsp.c"
#include "../effects/point/point.c"
#if defined(_WIN32)
#define API __declspec(dllexport)
#else
#define API __attribute__((visibility("default")))
#endif
static FrostPoint pt_state;
API void pt_reset(void){frost_point_reset(&pt_state);}
API void pt_block(const float *x,float *y,unsigned n,const float *p,unsigned chunk)
{unsigned i;if(!chunk)return;for(i=0;i<n;i+=chunk){unsigned m=n-i<chunk?n-i:chunk;frost_point_block(&pt_state,x+i,y+i,m,p,0);}}
API void pt_sample(const float *x,float *y,unsigned n,const float *p)
{unsigned i;for(i=0;i<n;++i)y[i]=frost_point_sample(&pt_state,x[i],p);}
