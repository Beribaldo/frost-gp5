/* Host fixture for the RAT-style dist (MOUSE) CLIP switch: the per-sample and
 * settled block entries on bare FrostDrive state, the STD kernel copied
 * verbatim from git show HEAD:effects/drives/drives.c (before CLIP existed) as
 * the bit-exact reference, and no chain, workspace or other production hook. */
#include "../effects/common/frost_dsp.c"
#include "../effects/drives/drives.c"
#if defined(_WIN32)
#define API __declspec(dllexport)
#else
#define API __attribute__((visibility("default")))
#endif
static FrostDrive rc_new,rc_ref;
API void rc_reset(void){frost_drive_reset(&rc_new);frost_drive_reset(&rc_ref);}
/* The settled block entry, called in chunks of the given size. */
API void rc_block(const float *x,float *y,unsigned n,const float *p,unsigned chunk)
{
    unsigned i;
    if(!chunk)return;
    for(i=0;i<n;i+=chunk){unsigned m=n-i<chunk?n-i:chunk;frost_rat_block(&rc_new,x+i,y+i,m,p,0);}
}
/* The per-sample entry, one call per sample. */
API void rc_sample(const float *x,float *y,unsigned n,const float *p)
{unsigned i;for(i=0;i<n;++i)y[i]=frost_rat_sample(&rc_new,x[i],p);}
/* STD as it was: the 0.55f hard clip and the 1.2f output, same rat_knobs and state. */
static inline __attribute__((always_inline)) float rat_step_std_reference(FrostDrive *s,float x,const float *c)
{
    float v;

    v=x+c[0]*frost_hp(&s->z[0],x,frost_onepole(60.0f))+c[1]*frost_hp(&s->z[1],x,frost_onepole(1540.0f));
    v=frost_lp(&s->z[2],v,c[2]);
    v=4.0f*frost_soft_clip_aa(&s->z[6],v*0.25f);          /* 32d: ADAA1 */
    v=0.55f*frost_hard_clip_aa(&s->z[8],v*(1.0f/0.55f));
    v=frost_lp(&s->z[3],v,c[3]);
    v=frost_hp(&s->z[4],v,frost_onepole(20.0f));
    return drive_out(1.2f*v*c[4]);
}
API void rc_reference(const float *x,float *y,unsigned n,const float *p)
{
    float c[5];unsigned i;
    rat_knobs(&rc_ref,p);c[0]=rc_ref.c[0];c[1]=rc_ref.c[1];c[2]=rc_ref.c[2];c[3]=rc_ref.c[3];c[4]=rc_ref.c[4];
    for(i=0;i<n;++i)y[i]=rat_step_std_reference(&rc_ref,x[i],c);
}
