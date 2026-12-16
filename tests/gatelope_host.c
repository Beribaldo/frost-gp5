/* Host fixture for GATELOPE (the Airwindows port): the kernel on bare FrostGatelope
 * state, per sample or in settled blocks. No chain. */
#include "../effects/common/frost_dsp.c"
#include "../effects/gatelope/gatelope.c"
#if defined(_WIN32)
#define API __declspec(dllexport)
#else
#define API __attribute__((visibility("default")))
#endif
static FrostGatelope gl_state;
API void gl_reset(void){frost_gatelope_reset(&gl_state);}
API void gl_block(const float *x,float *y,unsigned n,const float *p,unsigned chunk)
{unsigned i;if(!chunk)return;for(i=0;i<n;i+=chunk){unsigned m=n-i<chunk?n-i:chunk;frost_gatelope_block(&gl_state,x+i,y+i,m,p,0);}}
API void gl_sample(const float *x,float *y,unsigned n,const float *p)
{unsigned i;for(i=0;i<n;++i)y[i]=frost_gatelope_sample(&gl_state,x[i],p);}
