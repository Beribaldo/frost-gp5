/* Host fixture for ENSEMBLE (the Airwindows port): the kernel on bare FrostEnsemble state with
 * its own 2,048-word ring (the workspace on the pedal), per sample or in settled
 * blocks. No chain. */
#include "../effects/common/frost_dsp.c"
#include "../effects/ensemble/ensemble.c"
#if defined(_WIN32)
#define API __declspec(dllexport)
#else
#define API __attribute__((visibility("default")))
#endif
static FrostEnsemble en_state;
static int16_t en_ring[2048];
API void en_reset(void){en_state.buf=en_ring;frost_ensemble_reset(&en_state);}
API void en_block(const float *x,float *y,unsigned n,const float *p,unsigned chunk)
{unsigned i;if(!chunk)return;for(i=0;i<n;i+=chunk){unsigned m=n-i<chunk?n-i:chunk;frost_ensemble_block(&en_state,x+i,y+i,m,p,0);}}
API void en_sample(const float *x,float *y,unsigned n,const float *p)
{unsigned i;for(i=0;i<n;++i)y[i]=frost_ensemble_sample(&en_state,x[i],p);}
