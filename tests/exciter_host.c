/* Host fixture for EXCITER: the exciter kernel on bare FrostExciter state
 * (per-sample and settled block entries, in chunks). No chain, workspace
 * or other production hook. */
#include "../effects/common/frost_dsp.c"
#include "../effects/voice/exciter.c"
#if defined(_WIN32)
#define API __declspec(dllexport)
#else
#define API __attribute__((visibility("default")))
#endif
static FrostExciter ex_state;
API void ex_reset(void){frost_exciter_reset(&ex_state);}
/* The settled block entry, called in chunks of the given size. */
API void ex_block(const float *x,float *y,unsigned n,const float *p,unsigned chunk)
{
    unsigned i;
    if(!chunk)return;
    for(i=0;i<n;i+=chunk){unsigned m=n-i<chunk?n-i:chunk;frost_exciter_block(&ex_state,x+i,y+i,m,p,0);}
}
/* The per-sample entry, one call per sample. */
API void ex_sample(const float *x,float *y,unsigned n,const float *p)
{unsigned i;for(i=0;i<n;++i)y[i]=frost_exciter_sample(&ex_state,x[i],p);}
