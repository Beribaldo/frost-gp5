/* Host fixture for DEESS (ID 89): the deess kernel on bare FrostDeess
 * state (per-sample and settled block entries, in chunks). No chain,
 * workspace or other production hook. */
#include "../effects/common/frost_dsp.c"
#include "../effects/voice/deess.c"
#if defined(_WIN32)
#define API __declspec(dllexport)
#else
#define API __attribute__((visibility("default")))
#endif
static FrostDeess ds_state;
API void ds_reset(void){frost_deess_reset(&ds_state);}
/* The settled block entry, called in chunks of the given size. */
API void ds_block(const float *x,float *y,unsigned n,const float *p,unsigned chunk)
{
    unsigned i;
    if(!chunk)return;
    for(i=0;i<n;i+=chunk){unsigned m=n-i<chunk?n-i:chunk;frost_deess_block(&ds_state,x+i,y+i,m,p,0);}
}
/* The per-sample entry, one call per sample. */
API void ds_sample(const float *x,float *y,unsigned n,const float *p)
{unsigned i;for(i=0;i<n;++i)y[i]=frost_deess_sample(&ds_state,x[i],p);}
