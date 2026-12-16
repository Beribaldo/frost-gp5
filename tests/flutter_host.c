/* Host fixture for FLUTTER (the Airwindows port): the kernel on bare FrostFlutter state with
 * its own 2,048-word ring (the workspace on the pedal), per sample or in settled
 * blocks. No chain. */
#include "../effects/common/frost_dsp.c"
#include "../effects/flutter/flutter.c"
#if defined(_WIN32)
#define API __declspec(dllexport)
#else
#define API __attribute__((visibility("default")))
#endif
static FrostFlutter fl_state;
static int16_t fl_ring[2048];
API void fl_reset(void){fl_state.buf=fl_ring;frost_flutter_reset(&fl_state);}
API void fl_block(const float *x,float *y,unsigned n,const float *p,unsigned chunk)
{unsigned i;if(!chunk)return;for(i=0;i<n;i+=chunk){unsigned m=n-i<chunk?n-i:chunk;frost_flutter_block(&fl_state,x+i,y+i,m,p,0);}}
API void fl_sample(const float *x,float *y,unsigned n,const float *p)
{unsigned i;for(i=0;i<n;++i)y[i]=frost_flutter_sample(&fl_state,x[i],p);}
