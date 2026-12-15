/* Host fixture for AUTOPAN (the Airwindows AutoPan port): the kernel on bare
 * FrostAutopan state, mono or with the side signal (engine/stereo.h), per
 * sample or in settled blocks of up to FROST_SIDE_BLOCK samples. Left and
 * right are mid +/- side, as the output stage makes them. No chain. */
#include "../effects/common/frost_dsp.c"
#include "../effects/autopan/autopan.c"
#if defined(_WIN32)
#define API __declspec(dllexport)
#else
#define API __attribute__((visibility("default")))
#endif
static float ap_side_buf[FROST_SIDE_BLOCK];
float *frost_side=ap_side_buf;
unsigned frost_side_pos,frost_side_used,frost_stereo_output,frost_side_route_ok=1u;
static FrostAutopan ap_state;
API void ap_reset(void){frost_autopan_reset(&ap_state);}
API void ap_stereo(unsigned output,unsigned route_ok){frost_stereo_output=output;frost_side_route_ok=route_ok;}
/* The settled block entry in chunks (chunk <= FROST_SIDE_BLOCK); l = mid + side, r = mid - side. */
API void ap_block(const float *x,float *l,float *r,unsigned n,const float *p,unsigned chunk)
{
    unsigned i,k;
    if(!chunk || chunk>FROST_SIDE_BLOCK)return;
    for(i=0;i<n;i+=chunk){unsigned m=n-i<chunk?n-i:chunk;frost_side_begin();frost_autopan_block(&ap_state,x+i,l+i,m,p,0);
        for(k=0;k<m;++k){float v=frost_side_used?frost_side[k]:0.0f;r[i+k]=l[i+k]-v;l[i+k]+=v;}}
}
/* The per-sample entry, one call per sample (one-sample blocks). */
API void ap_sample(const float *x,float *l,float *r,unsigned n,const float *p)
{
    unsigned i;
    for(i=0;i<n;++i){float v;frost_side_begin();l[i]=frost_autopan_sample(&ap_state,x[i],p);v=frost_side_used?frost_side[0]:0.0f;r[i]=l[i]-v;l[i]+=v;}
}
