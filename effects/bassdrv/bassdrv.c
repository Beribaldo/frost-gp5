/* ========================================
 *  BASSDRV: adapted from Airwindows BassDrive
 *  Copyright (c) 2016 airwindows, Airwindows uses the MIT license
 *  (Chris Johnson; full license text in THIRD_PARTY_NOTICES.md)
 * ======================================== */
#include "bassdrv.h"
#include <string.h>
#include "../common/frost_dsp.h"
#include "../../engine/hot_code.h"
#include "../../engine/overlay_far_on.h"

void frost_bassdrv_reset(FrostBassdrv *s){memset(s,0,sizeof(*s));}

/* sin(x) with x clamped to +/- pi/2: the original's "bridge rectifier" soft clip. The
 * polynomial is held to +/-1 so the last clip bounds the output by LEVEL. */
static inline __attribute__((always_inline)) float bd_clip(float x)
{float t,t2,r;if(x>1.57079633f)return 1.0f;if(x< -1.57079633f)return -1.0f;t=x*0.63661977f;t2=t*t;
 r=t*(1.57079633f+t2*(-0.64596409f+t2*(0.07969262f+t2*(-0.00468175f+t2*0.00015689f))));
 return r>1.0f?1.0f:(r< -1.0f?-1.0f:r);}
static inline __attribute__((always_inline)) float bd_flush(float v){return (v<1e-15f && v>-1e-15f)?0.0f:v;}
/* One second-order section, transposed direct form II (two states):
 * y = k (x + x2) + b1 x1 + a1 y1 + a2 y2. Every numerator here is symmetric (k, b1, k). */
static inline __attribute__((always_inline)) float bd_t2(float *z,float x,float k,float b1,float a1,float a2)
{float y=k*x+z[0];z[0]=bd_flush(b1*x+a1*y+z[1]);z[1]=bd_flush(k*x+a2*y);return y;}
/* PRESENCE and HIGH: the original's band filters exactly, (i0 + i6) + a (i1 + i5) - (i2 + i4)
 * - 2 a i3 over 1 - c5 z^-1 - c4 z^-2 - c3 z^-3 - c2 z^-4, factored (in double) into three
 * sections, in the original's two banks that take turns sample by sample. */
static inline __attribute__((always_inline)) float bd_presence(float (*z)[2],float x)
{x=bd_t2(z[0],x,1.0f,-2.0f,0.0f,0.0f);x=bd_t2(z[1],x,1.0f,1.9152966321f,-0.2545365210f,-0.5080409663f);
 return bd_t2(z[2],x,1.0f,2.0f,0.7932529599f,-0.5566902676f);}
static inline __attribute__((always_inline)) float bd_high(float (*z)[2],float x)
{x=bd_t2(z[0],x,1.0f,-0.5141967433f,0.5609055167f,-0.4113659610f);x=bd_t2(z[1],x,1.0f,-2.0f,1.5411107584f,-0.6875178996f);
 return bd_t2(z[2],x,1.0f,2.0f,0.0f,0.0f);}
/* MID and LOW at the full rate, one bank: the same poles and zeros moved from the half-rate
 * banks (square roots, keeping the audible image), gain matched at the band's peak; within
 * about 0.5 dB of the original where the band is within 20 dB of its peak (host test). */
static inline __attribute__((always_inline)) float bd_mid(float (*z)[2],float x)
{x=bd_t2(z[0],x,2.1259148681f,0.0f,1.7898435517f,-0.8160258751f);x=bd_t2(z[1],x,1.0f,-2.0f,0.0f,0.0f);
 return bd_t2(z[2],x,1.0f,-1.7829822711f,1.9715182843f,-0.9720604772f);}
static inline __attribute__((always_inline)) float bd_low(float (*z)[2],float x)
{x=bd_t2(z[0],x,2.0320757081f,-4.0641514162f,0.0f,0.0f);x=bd_t2(z[1],x,1.0f,0.0f,1.9926536750f,-0.9926986724f);
 return bd_t2(z[2],x,1.0f,-1.9797349456f,1.9650197782f,-0.9660090633f);}

FROST_HOT FROST_NOINLINE FROST_OVL(bassdrv) void frost_bassdrv_block(void *state,const float *x,float *y,unsigned n,const float *p,const float *p_start)
{
    FrostBassdrv *s=(FrostBassdrv *)state;unsigned i,fl=s->flip;
    const float A=frost_clampf(p[0]*0.01f,0.0f,1.0f),B=frost_clampf(p[1]*0.01f,0.0f,1.0f),C=frost_clampf(p[2]*0.01f,0.0f,1.0f),
        D=frost_clampf(p[3]*0.01f,0.0f,1.0f),E=frost_clampf(p[4]*0.01f,0.0f,1.0f);
    const float presence=A*A*A*A*A*8.0f,high=B*B*B*4.0f,mid=C*C,low=D*0.25f,drive=E*2.0f,level=frost_clampf(p[5]*0.02f,0.0f,2.0f);
    (void)p_start;
    for(i=0;i<n;++i){
        float xi=x[i],sum;
        sum=bd_clip(bd_presence(s->pres[fl],xi*presence));
        sum+=bd_clip(bd_high(s->high[fl],bd_clip(xi*high)*high));
        sum+=bd_mid(s->mid,bd_clip(xi*mid)*mid);
        sum+=bd_low(s->low,bd_clip(xi*low)*low);
        y[i]=level*bd_clip(sum*drive);
        fl^=1u;
    }
    s->flip=fl;
}
FROST_NOINLINE FROST_OVL(bassdrv) float frost_bassdrv_sample(FrostBassdrv *s,float x,const float *p)
{float y;frost_bassdrv_block(s,&x,&y,1u,p,0);return y;}

#include "../../engine/overlay_far_off.h"
