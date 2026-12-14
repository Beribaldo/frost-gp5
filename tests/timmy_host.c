/* Host fixture for CLEARDRV (TIMMY, ID 88): the timmy kernels on bare
 * FrostDrive state (per-sample and settled block entries, in chunks), plus
 * the BREAK kernel at its defaults for the loudness comparison. No chain,
 * workspace or other production hook. */
#include "../effects/common/frost_dsp.c"
#include "../effects/drives/drives.c"
#include "../effects/timmy/timmy.c"
#if defined(_WIN32)
#define API __declspec(dllexport)
#else
#define API __attribute__((visibility("default")))
#endif
static FrostTimmy tm_state;
static FrostDrive tm_break;
API void tm_reset(void){frost_timmy_reset(&tm_state);frost_drive_reset(&tm_break);}
/* The settled block entry, called in chunks of the given size. */
API void tm_block(const float *x,float *y,unsigned n,const float *p,unsigned chunk)
{
    unsigned i;
    if(!chunk)return;
    for(i=0;i<n;i+=chunk){unsigned m=n-i<chunk?n-i:chunk;frost_timmy_block(&tm_state,x+i,y+i,m,p,0);}
}
/* The per-sample entry, one call per sample. */
API void tm_sample(const float *x,float *y,unsigned n,const float *p)
{unsigned i;for(i=0;i<n;++i)y[i]=frost_timmy_sample(&tm_state,x[i],p);}
/* BREAK (FROST_BLUESBREAKER) per-sample, for the RMS comparison only. */
API void tm_break_sample(const float *x,float *y,unsigned n,const float *p)
{unsigned i;for(i=0;i<n;++i)y[i]=frost_bluesbreaker_sample(&tm_break,x[i],p);}
