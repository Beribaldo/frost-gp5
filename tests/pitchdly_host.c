/* Host fixture for PITCHDLY (the Airwindows PitchDelay port): the kernel on bare
 * FrostPitchdly state with its own delay workspace, per sample or in settled blocks. No chain. */
#include "../effects/common/frost_dsp.c"
#include "../effects/pitchdly/pitchdly.c"
#if defined(_WIN32)
#define API __declspec(dllexport)
#else
#define API __attribute__((visibility("default")))
#endif
static FrostDelay pd_ring;
static FrostPitchdly pd_state;
/* garbage: fill the ring with another effect's words first (the reset clear must remove them) */
API void pd_reset(unsigned garbage)
{unsigned i;for(i=0;i<FROST_DELAY_WORDS;++i)pd_ring.line.pcm[i]=garbage?(int16_t)(i*7919u):0;pd_state.ring=&pd_ring;frost_pitchdly_reset(&pd_state);}
API void pd_null_ring(void){pd_state.ring=0;frost_pitchdly_reset(&pd_state);}
API void pd_block(const float *x,float *y,unsigned n,const float *p,unsigned chunk)
{unsigned i;if(!chunk)return;for(i=0;i<n;i+=chunk){unsigned m=n-i<chunk?n-i:chunk;frost_pitchdly_block(&pd_state,x+i,y+i,m,p,0);}}
API void pd_sample(const float *x,float *y,unsigned n,const float *p)
{unsigned i;for(i=0;i<n;++i)y[i]=frost_pitchdly_sample(&pd_state,x[i],p);}
