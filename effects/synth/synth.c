/* SYNTH: a tracking mono synth for the Frost GP-5, written for this firmware (see synth.h). */
#include "synth.h"
#include "../common/frost_dsp.h"
#include "../../engine/hot_code.h"
#include "../../engine/overlay_far_on.h"

#define SY_TOP 8000.0f        /* no cutoff above this */
#define SY_OCTAVES 5.0f       /* ENV 100 */
#define SY_HYST 0.15f         /* comparator hysteresis, of the detector level */
#define SY_FLOOR 1e-4f        /* hysteresis on a silent detector */
#define SY_MINPER 24u         /* 1.8 kHz: a shorter period is a stray crossing */
#define SY_MAXPER 1100u       /* 40 Hz: a longer one is a pause, not a note */
#define SY_ENVGAIN 0.8f       /* voice level against the guitar envelope (host-calibrated, tests/test_synth.py) */
/* Each wave scaled to the RMS of the saw, so WAVE does not change the level: SQR 1, PULSE (25 %, centred) 0.866,
 * SINE 0.7071, TRI the saw's. */
#define SY_SQR 0.57735f
#define SY_PULSE 0.66667f
#define SY_SINE 0.81650f      /* sine: RMS 0.7071 -> the saw's 0.5774 (TRI's RMS is the saw's already) */
#define SY_TOUCH 4.0f         /* an envelope of 0.25 opens the filter all the way (ENV) */

static inline __attribute__((always_inline)) float sy_exp2(float x)   /* 2^x, x in [-20, 20], inline (as STEPS) */
{
    union {float f;uint32_t u;} v;int i;float fr;
    if(x<-20.0f)x=-20.0f;else if(x>20.0f)x=20.0f;
    i=(int)(x+32.0f)-32;fr=x-(float)i;v.u=(uint32_t)(i+127)<<23;
    return v.f*(1.0f+fr*(0.6960656f+fr*(0.2244002f+fr*0.0794938f)));
}
static inline __attribute__((always_inline)) float sy_flush(float v){return (v<1e-20f && v>-1e-20f)?0.0f:v;}
/* 400 Hz 4-pole Butterworth, two RBJ biquads (Q 0.5412, 1.3066), transposed direct form II, b1 = 2 b0, b2 = b0. */
static inline __attribute__((always_inline)) float sy_lp(float *z,float x,float b0,float a1,float a2)
{float y=b0*x+z[0];z[0]=2.0f*b0*x-a1*y+z[1];z[1]=b0*x-a2*y;return y;}
/* PolyBLEP correction for a step of +1 .. -1 at phase 0; t in [0,1), r = 1 / step. */
static inline __attribute__((always_inline)) float sy_blep(float t,float dt,float r)
{
    if(t<dt){t*=r;return t+t-t*t-1.0f;}
    if(t>1.0f-dt){t=(t-1.0f)*r;return t*t+t+t+1.0f;}
    return 0.0f;
}
static inline __attribute__((always_inline)) float sy_median(float a,float b,float c)
{return a>b?(b>c?b:(a>c?c:a)):(a>c?a:(b>c?c:b));}

void frost_synth_reset(FrostSynth *s)
{
    unsigned k;
    s->hp=s->fe=0.0f;for(k=0;k<4u;++k)s->z[k]=0.0f;
    s->sq=s->ff1=s->ff2=-1.0f;s->dl=0.0f;s->count=0;s->frac=0.0f;s->per[0]=s->per[1]=s->per[2]=400.0f;
    s->target=s->inc=1.0f/400.0f;s->inv=400.0f;s->phase=0.0f;s->env=0.0f;
    s->low=s->band=s->f=0.0f;s->tick=0;
}

/* One block. Knob-derived values once a call (inline arithmetic, cheap enough to redo on every sample
 * entry call); tracking, oscillator, envelope and filter per sample; the coefficient every 8 samples by
 * the state's count. The per-sample entry is a one-sample block, so block == sample. */
FROST_HOT FROST_NOINLINE FROST_OVL(synth) void frost_synth_block(void *state,const float *x,float *y,unsigned n,const float *p,const float *p_start)
{
    FrostSynth *s=(FrostSynth *)state;unsigned i;
    const unsigned wave=p[0]<0.5f?0u:p[0]<1.5f?1u:p[0]<2.5f?2u:p[0]<3.5f?3u:4u,   /* SQR SAW PULSE SINE TRI */
        oct=p[1]<0.5f?0u:p[1]<1.5f?1u:p[1]<2.5f?2u:3u;          /* -2 -1 0 +1 */
    const float mult=oct==0u?0.25f:oct==1u?0.5f:oct==2u?1.0f:2.0f,
        base=100.0f*sy_exp2(frost_clampf(p[2],0.0f,100.0f)*0.0643856f),          /* 100 Hz .. 8 kHz */
        q=1.4142136f*sy_exp2(frost_clampf(p[3],0.0f,100.0f)*-0.045f),            /* damping 1.41 .. 0.062 */
        envoct=frost_clampf(p[4],0.0f,100.0f)*(SY_OCTAVES/100.0f),
        a_att=1.0f/(0.002f*FROST_FS),
        a_rel=1.0f/(0.02f*sy_exp2(frost_clampf(p[5],0.0f,100.0f)*0.0664386f)*FROST_FS),   /* 20 .. 2000 ms */
        gl=frost_clampf(p[6],0.0f,100.0f),
        a_gl=gl<=0.0f?1.0f:1.0f/(0.003f*gl*FROST_FS),                         /* 0 .. 300 ms */
        gain=q>=0.7071068f?1.0f:q*1.4142136f,                                   /* tamed resonance, as STEPS */
        mix=frost_clampf(p[7],0.0f,100.0f)*0.01f,
        level=frost_clampf(p[8],0.0f,100.0f)*0.02f,
        a_hp=0.003549f,                                                         /* frost_onepole(25 Hz) */
        a_fe=1.0f/(0.01f*FROST_FS);
    float hp=s->hp,z0=s->z[0],z1=s->z[1],z2=s->z[2],z3=s->z[3],fe=s->fe,sq=s->sq,ff1=s->ff1,ff2=s->ff2,
        target=s->target,inc=s->inc,inv=s->inv,phase=s->phase,env=s->env,low=s->low,band=s->band,f=s->f,
        dl=s->dl,frac=s->frac,p0=s->per[0],p1=s->per[1],p2=s->per[2];
    uint32_t count=s->count;unsigned tick=s->tick;
    (void)p_start;
    for(i=0;i<n;++i){
        const float xi=x[i],ax=xi<0.0f?-xi:xi;
        float d,h,v,dt,t,wet;
        /* tracking */
        hp+=a_hp*(xi-hp);d=xi-hp;
        {float zz[2]={z0,z1};d=sy_lp(zz,d,0.000771173062f,-1.8969295f,0.900014195f);z0=zz[0];z1=zz[1];}
        {float zz[2]={z2,z3};d=sy_lp(zz,d,0.000794438319f,-1.95415732f,0.957335075f);z2=zz[0];z3=zz[1];}
        {const float ad=d<0.0f?-d:d;fe+=a_fe*(ad-fe);}
        ++count;
        {const float hy=SY_HYST*fe+SY_FLOOR;
         if(sq<0.0f){
             if(d>hy){
                 sq=1.0f;ff1=-ff1;if(ff1>0.0f)ff2=-ff2;
                 if(count>=SY_MINPER){
                     const float fr=(d-hy)/(d-dl);   /* once a period: the part of this sample past the crossing */
                     if(count<=SY_MAXPER){float m;p0=p1;p1=p2;p2=(float)count-fr+frac;m=sy_median(p0,p1,p2);target=1.0f/m;inv=m;}
                     count=0;frac=fr;
                 }
             }
         }else if(d< -hy)sq=-1.0f;}
        dl=d;
        if(count>4u*SY_MAXPER)count=4u*SY_MAXPER;
        /* oscillator */
        inc+=a_gl*(target-inc);
        dt=inc*mult;if(dt>0.45f)dt=0.45f;
        phase+=dt;if(phase>=1.0f)phase-=1.0f;
        {const float r=inv/mult;   /* 1 / dt, from the target (exact once the glide settles) */
         if(wave==0u && oct!=3u)v=SY_SQR*(oct==2u?sq:oct==1u?ff1:ff2);
         else if(wave==1u){v=2.0f*phase-1.0f;v-=sy_blep(phase,dt,r);}
         else if(wave==0u){v=phase<0.5f?1.0f:-1.0f;v+=sy_blep(phase,dt,r);t=phase+0.5f;if(t>=1.0f)t-=1.0f;v-=sy_blep(t,dt,r);v*=SY_SQR;}
         else if(wave==2u){v=phase<0.25f?1.0f:-1.0f;v+=sy_blep(phase,dt,r);t=phase+0.75f;if(t>=1.0f)t-=1.0f;v-=sy_blep(t,dt,r);v=SY_PULSE*(v+0.5f);}
         else if(wave==3u){   /* sine: a parabola per half cycle, then one correction step (about 0.1 %), no libm */
             t=1.0f-2.0f*phase;v=4.0f*t*(1.0f-__builtin_fabsf(t));v=SY_SINE*(v+0.225f*(v*__builtin_fabsf(v)-v));}
         else v=1.0f-4.0f*__builtin_fabsf(phase-0.5f);}   /* triangle: no step, so no PolyBLEP */
        /* envelope, filter */
        env+=(ax>env?a_att:a_rel)*(ax-env);
        if(!(tick&7u)){
            float o=env*SY_TOUCH;if(o>1.0f)o=1.0f;
            {float fc=base*sy_exp2(envoct*o);if(fc>SY_TOP)fc=SY_TOP;f=2.0f*frost_sin01_inl(fc*(0.5f/(2.0f*FROST_FS)));}
        }
        v*=env*SY_ENVGAIN;
        low+=f*band;h=v-low-q*band;band+=f*h;
        low+=f*band;h=v-low-q*band;band+=f*h;
        wet=gain*low;
        y[i]=level*(xi+mix*(wet-xi));
        if(!(++tick&63u)){hp=sy_flush(hp);z0=sy_flush(z0);z1=sy_flush(z1);z2=sy_flush(z2);z3=sy_flush(z3);dl=sy_flush(dl);fe=sy_flush(fe);env=sy_flush(env);low=sy_flush(low);band=sy_flush(band);}
    }
    s->hp=hp;s->z[0]=z0;s->z[1]=z1;s->z[2]=z2;s->z[3]=z3;s->fe=fe;s->sq=sq;s->ff1=ff1;s->ff2=ff2;
    s->dl=dl;s->frac=frac;s->count=count;s->per[0]=p0;s->per[1]=p1;s->per[2]=p2;s->target=target;s->inc=inc;s->inv=inv;s->phase=phase;
    s->env=env;s->low=low;s->band=band;s->f=f;s->tick=tick;
}
FROST_HOT FROST_NOINLINE FROST_OVL(synth) float frost_synth_sample(FrostSynth *s,float x,const float *p)
{float y;frost_synth_block(s,&x,&y,1u,p,0);return y;}
#include "../../engine/overlay_far_off.h"
