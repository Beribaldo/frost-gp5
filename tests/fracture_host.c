/* Host fixture for FRACTURE (the Airwindows Fracture2 wavefolder): the kernel
 * on bare FrostFracture state (per-sample and settled block entries, in
 * chunks). No chain, workspace or other production hook. */
#include "../effects/common/frost_dsp.c"
#include "../effects/fracture/fracture.c"
#if defined(_WIN32)
#define API __declspec(dllexport)
#else
#define API __attribute__((visibility("default")))
#endif
static FrostFracture fr_state;
API void fr_reset(void){frost_fracture_reset(&fr_state);}
/* The settled block entry, called in chunks of the given size. */
API void fr_block(const float *x,float *y,unsigned n,const float *p,unsigned chunk)
{
    unsigned i;
    if(!chunk)return;
    for(i=0;i<n;i+=chunk){unsigned m=n-i<chunk?n-i:chunk;frost_fracture_block(&fr_state,x+i,y+i,m,p,0);}
}
/* The per-sample entry, one call per sample. */
API void fr_sample(const float *x,float *y,unsigned n,const float *p)
{unsigned i;for(i=0;i<n;++i)y[i]=frost_fracture_sample(&fr_state,x[i],p);}
/* The bare fold (no ADAA), for the transfer-curve check. */
API float fr_curve(float v,float thr){return fr_fold(v,thr);}
