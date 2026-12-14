/* Host fixture for the Bluesbreaker-style drive (BREAK) MODE switch: the
 * per-sample and settled block entries on bare FrostDrive state, the OD kernel
 * copied verbatim from git show HEAD:effects/drives/drives.c (before MODE
 * existed) as the bit-exact reference, and no chain, workspace or other
 * production hook. */
#include "../effects/common/frost_dsp.c"
#include "../effects/drives/drives.c"
#if defined(_WIN32)
#define API __declspec(dllexport)
#else
#define API __attribute__((visibility("default")))
#endif
static FrostDrive bm_new,bm_ref;
API void bm_reset(void){frost_drive_reset(&bm_new);frost_drive_reset(&bm_ref);}
/* The settled block entry, called in chunks of the given size. */
API void bm_block(const float *x,float *y,unsigned n,const float *p,unsigned chunk)
{
    unsigned i;
    if(!chunk)return;
    for(i=0;i<n;i+=chunk){unsigned m=n-i<chunk?n-i:chunk;frost_bluesbreaker_block(&bm_new,x+i,y+i,m,p,0);}
}
/* The per-sample entry, one call per sample. */
API void bm_sample(const float *x,float *y,unsigned n,const float *p)
{unsigned i;for(i=0;i<n;++i)y[i]=frost_bluesbreaker_sample(&bm_new,x[i],p);}
/* OD as it was: the 0.9f soft clip and the 0.6f output, same coefficients. */
static inline __attribute__((always_inline)) float bb_step_od_reference(FrostDrive *s,float x,const FrostBbCoef *c)
{
    float hp,v,y,lp;
    hp=frost_hp(&s->z[0],x,frost_onepole(50.0f));
    v=frost_lp(&s->z[1],hp*c->drive,frost_onepole(8000.0f));
    y=hp+0.9f*frost_soft_clip_aa(&s->z[6],v*(1.0f/0.9f));
    lp=frost_lp(&s->z[2],y,frost_onepole(1000.0f));y=lp+c->tone*(y-lp);
    y=frost_lp(&s->z[3],y,frost_onepole(7000.0f));y=frost_hp(&s->z[4],y,frost_onepole(20.0f));
    return drive_out(0.6f*y*c->level);
}
API void bm_reference(const float *x,float *y,unsigned n,const float *p)
{
    FrostBbCoef c;float t=p[0]*0.01f,tone=p[1]*0.01f;unsigned i;
    c.drive=2.0f+60.0f*t*t;c.tone=0.25f+1.5f*tone;c.level=frost_level(p[2]);
    for(i=0;i<n;++i)y[i]=bb_step_od_reference(&bm_ref,x[i],&c);
}
