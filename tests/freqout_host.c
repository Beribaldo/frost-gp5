/* Host fixture for FREQOUT: the kernel on bare FrostFreqout state, per
 * sample or in settled blocks of any size. No chain. */
#include "../effects/common/frost_dsp.c"
#include "../effects/freqout/freqout.c"
#if defined(_WIN32)
#define API __declspec(dllexport)
#else
#define API __attribute__((visibility("default")))
#endif
static FrostFreqout fo_state;
API void fo_reset(void){frost_freqout_reset(&fo_state);}
API void fo_block(const float *x,float *y,unsigned n,const float *p,unsigned chunk)
{unsigned i;if(!chunk)return;for(i=0;i<n;i+=chunk){unsigned m=n-i<chunk?n-i:chunk;frost_freqout_block(&fo_state,x+i,y+i,m,p,0);}}
API void fo_sample(const float *x,float *y,unsigned n,const float *p)
{unsigned i;for(i=0;i<n;++i)y[i]=frost_freqout_sample(&fo_state,x[i],p);}
API unsigned fo_state_bytes(void){return (unsigned)sizeof(FrostFreqout);}
