#include "fcm_iir.h"
#if defined(__GNUC__) && !defined(__clang__)
#define FCMI_UNROLL _Pragma("GCC unroll 10")
#else
#define FCMI_UNROLL
#endif
#ifndef FCMI_FN
#define FCMI_FN
#endif
/* fcmi_reset runs only when a model (re)loads: an overlay build may keep it out of its module (FCMI_COLD_FN). */
#ifndef FCMI_COLD_FN
#define FCMI_COLD_FN FCMI_FN
#endif
#ifndef FCMI_EXP_EXACT
#define FCMI_EXP_EXACT 0
#endif
#if FCMI_EXP_EXACT
#include <math.h>
static inline float fcmi_expm1(float z){return expm1f(z);}
#else
/* Preserve the existing binomial curve (1+z/1024)^1024-1. Near zero,
 * adding z/1024 to 1 and subtracting 1 after squaring erased weak signals.
 * Five binomial terms avoid both cancellations; no new model format or
 * transcendental. Larger signals retain the original ten-squaring curve. */
static inline float fcmi_expm1(float z)
{
    float t;
    if(z>=-0.125f)return z*(1.0f+z*(0.49951171875f+z*(0.16617870330810547f+z*(0.041422962909564376f+z*0.008252230892139778f))));
    if(z<-1023.0f)return -1.0f;
    t=1.0f+z*(1.0f/1024.0f);t*=t;t*=t;t*=t;t*=t;t*=t;t*=t;t*=t;t*=t;t*=t;t*=t;return t-1.0f;
}
#endif
/* In-place biquad cascade over n samples; per section the coefficients and
 * the two states stay in registers for the whole block. Sections run in pairs
 * (one load and store per sample for two sections) and the last pass applies
 * `gain` on the way out; each section's arithmetic is unchanged, so the result is
 * bit-identical to one pass per section followed by a separate gain loop. */
FCMI_FN static void fcmi_cascade(const FcmiBiquad *q,float (*z)[2],unsigned sections,float *x,unsigned n,float gain)
{
    unsigned k=0,f;
    if(!sections){for(f=0;f<n;++f)x[f]*=gain;return;}
    for(;k+1u<sections;k+=2u){
        const float b0=q[k].b0,b1=q[k].b1,b2=q[k].b2,a1=q[k].a1,a2=q[k].a2;float z1=z[k][0],z2=z[k][1];
        const float c0=q[k+1u].b0,c1=q[k+1u].b1,c2=q[k+1u].b2,d1=q[k+1u].a1,d2=q[k+1u].a2;float w1=z[k+1u][0],w2=z[k+1u][1];
        const float g=k+2u==sections?gain:1.0f;   /* x 1 is exact */
        for(f=0;f<n;++f){
            const float v=x[f],y=b0*v+z1,u=c0*y+w1;z1=b1*v-a1*y+z2;z2=b2*v-a2*y;w1=c1*y-d1*u+w2;w2=c2*y-d2*u;x[f]=u*g;}
        z[k][0]=z1;z[k][1]=z2;z[k+1u][0]=w1;z[k+1u][1]=w2;
    }
    if(k<sections){
        const float b0=q[k].b0,b1=q[k].b1,b2=q[k].b2,a1=q[k].a1,a2=q[k].a2;float z1=z[k][0],z2=z[k][1];
        for(f=0;f<n;++f){const float v=x[f],y=b0*v+z1;z1=b1*v-a1*y+z2;z2=b2*v-a2*y;x[f]=y*gain;}
        z[k][0]=z1;z[k][1]=z2;
    }
}
FCMI_COLD_FN static void fcmi_clear_os(FcmiState *s)
{
    unsigned i,j;
    for(i=0;i<FCMI_STAGES;++i){
        for(j=0;j<FCMI_AA/2u-1u+FCMI_BLOCK;++j)s->uh[i][j]=0.0f;
        for(j=0;j<FCMI_AA-1u+2u*FCMI_BLOCK;++j)s->vh[i][j]=0.0f;
    }
}
FCMI_COLD_FN void fcmi_reset(FcmiState *s,const FcmiModel *m)
{
    unsigned i;s->m=m;s->env=0.0f;s->lite=0u;
    for(i=0;i<FCMI_STAGES;++i)s->adaa_x[i]=s->adaa_F[i]=s->adaa_v[i]=0.0f;
    for(i=0;i<FCMI_MAX_SOS;++i){s->zpre[i][0]=s->zpre[i][1]=s->zmid[i][0]=s->zmid[i][1]=s->zpost[i][0]=s->zpost[i][1]=0.0f;}
    fcmi_clear_os(s);
}
FCMI_COLD_FN void fcmi_set_lite(FcmiState *s,unsigned lite)
{
    unsigned i;lite=lite!=0u;if(lite==s->lite)return;
    if(!lite)fcmi_clear_os(s);
    else for(i=0;i<FCMI_STAGES;++i)s->adaa_x[i]=s->adaa_F[i]=s->adaa_v[i]=0.0f;   /* no stale LITE history either */
    s->lite=lite;
}
/* 2x oversampled asymmetric exponential saturation, polyphase 20-tap
 * anti-alias filter (phase p uses taps p, p+2, ...), symmetric decimator.
 * 2026-12-01: the converter's anti-alias filter is symmetric (firwin(20, 0.45)), so the odd
 * phase is the even one reversed (o_k = e_{9-k}): the upsampler computes the sum and the
 * difference of the two phases with 5 multiplies each, a0 = S + D, a1 = S - D, and the
 * 2x zero-stuffing gain cancels the 1/2 of that split. Same filter, same result up to
 * float rounding; a received model with a non-symmetric filter keeps the direct form.
 * s->lite (NAM QUALITY LITE): the saturation at 1x with first-order antiderivative
 * anti-aliasing (ADAA, 2026-12-07): each sample is the curve's mean between the
 * previous and the current input, (F(a1)-F(a0))/(a1-a0), with F the exact
 * antiderivative of the curve and F(0)=0:
 *   a>0: F = Ap/Kp g(-Kp a)   a<=0: F = An/Kn g(Kn a)   g(z) = expm1(z)-z, z <= 0.
 * Steps smaller than FCMI_ADAA_STEP use the mean of the curve at both ends
 * (trapezoid; differs from the exact mean by under f''*step^2/12). LITE evaluates
 * the exponential accurately (fcmi_exp_neg): the 1024-power form above has
 * rounding noise of ~1e-5 that the division by the step would amplify. The two
 * forms differ by at most ~2e-4 at the output of a stage. Offline, default
 * model (local-build/fcm-lite-adaa-20261207): non-harmonic residual 15-25 dB below
 * the old 1x LITE and 7-19 dB below 2X at 1-8 kHz; about -0.5 dB at 4 kHz and -2 dB
 * at 8 kHz on the fundamental, about one sample of delay.
 * Cost: one exponential or series per sample gives the
 * antiderivative and the curve value together; the side (sign) is a table
 * row picked from the sign bit, so a sample takes one data-dependent branch plus
 * the step test. */
#define FCMI_SAT(a,Ap,An,Kp,Kn) ((a)>0.0f?-(Ap)*fcmi_expm1(-(Kp)*(a)):(An)*fcmi_expm1((Kn)*(a)))
#define FCMI_ADAA_STEP 1e-3f
/* e^z for z <= 0 to about 1 ulp: z = k ln2 + r, |r| <= ln2/2, degree-6 polynomial,
 * 2^k from the exponent bits. No library call. */
static inline __attribute__((always_inline)) float fcmi_exp_neg(float z)
{
    union { float f; uint32_t u; } b;float r;int k;
    if(z<-87.0f)return 0.0f;
    k=(int)(z*1.44269504f-0.5f);r=(z-(float)k*0.693145752f)-(float)k*1.42860677e-6f;
    b.u=(uint32_t)(k+127)<<23;
    return b.f*(1.0f+r*(1.0f+r*(0.5f+r*(0.16666667f+r*(0.041666668f+r*(0.008333334f+r*0.0013888889f))))));
}
/* One copy for both stages (noinline keeps the overlay module small). env: the
 * envelope (NULL when off); each input is u - k env, as the separate pass did. */
FCMI_FN __attribute__((noinline)) static void fcmi_lite_stage(FcmiState *s,unsigned i,float *u,unsigned n,const float *env,float k)
{
    const FcmiModel *m=s->m;const float Ap=m->Ap[i],An=m->An[i],Kp=m->Kp[i],Kn=m->Kn[i];
    const float cp=Kp!=0.0f?Ap/Kp:0.0f,cn=Kn!=0.0f?An/Kn:0.0f;   /* K = 0: flat curve, F = 0 */
    /* per side {K', c, A'}: z = K' a <= 0, F = c g(z), curve = A' expm1(z); [1] for a > 0 */
    const float side[2][3]={{Kn,cn,An},{-Kp,cp,-Ap}};
    float a0=s->adaa_x[i],F0=s->adaa_F[i],v0=s->adaa_v[i];unsigned f;
    for(f=0;f<n;++f){
        union { float f; int32_t i; } b;const float *q;
        const float a1=env?u[f]-k*env[f]:u[f],d=a1-a0;float z,g,e,F1,v1;
        b.f=a1;q=side[b.i>0];                 /* a1 > 0 (bits; no float compare) */
        z=q[0]*a1;
        if(z>=-0.125f){g=z*z*(0.5f+z*(0.16666667f+z*(0.041666668f+z*(0.008333334f+z*0.0013888889f))));e=g+z;}
        else{e=fcmi_exp_neg(z)-1.0f;g=e-z;}
        F1=q[1]*g;v1=q[2]*e;
        u[f]=__builtin_fabsf(d)>FCMI_ADAA_STEP?(F1-F0)/d:0.5f*(v0+v1);
        a0=a1;F0=F1;v0=v1;
    }
    s->adaa_x[i]=a0;s->adaa_F[i]=F0;s->adaa_v[i]=v0;
}
FCMI_FN static void fcmi_stage(FcmiState *s,unsigned i,float *u,unsigned n,const float *env,float k)
{
    const FcmiModel *m=s->m;const float Ap=m->Ap[i],An=m->An[i],Kp=m->Kp[i],Kn=m->Kn[i],*h=m->aa;
    unsigned f,j;
    float *uh=s->uh[i],*uc=uh+9,*vh=s->vh[i],*vc=vh+19;
    /* 9-slot work: the taps live in locals for the whole block (the loops
     * reloaded them every sample). */
    const float e0=h[0],e1=h[2],e2=h[4],e3=h[6],e4=h[8],e5=h[10],e6=h[12],e7=h[14],e8=h[16],e9=h[18];
    const float o0=h[1],o1=h[3],o2=h[5],o3=h[7],o4=h[9],o5=h[11],o6=h[13],o7=h[15],o8=h[17],o9=h[19];
    const unsigned symmetric=o0==e9 && o1==e8 && o2==e7 && o3==e6 && o4==e5 && o5==e4 && o6==e3 && o7==e2 && o8==e1 && o9==e0;
    if(symmetric){
        const float c0=e0+e9,c1=e1+e8,c2=e2+e7,c3=e3+e6,c4=e4+e5,d0=e0-e9,d1=e1-e8,d2=e2-e7,d3=e3-e6,d4=e4-e5;
        if(env)for(f=0;f<n;++f)uc[f]=u[f]-k*env[f];
        else for(f=0;f<n;++f)uc[f]=u[f];
        for(f=0;f<n;++f){
            const float *q=uc+f;float S,D,a0,a1;
            S=c0*(q[0]+q[-9])+c1*(q[-1]+q[-8])+c2*(q[-2]+q[-7])+c3*(q[-3]+q[-6])+c4*(q[-4]+q[-5]);
            D=d0*(q[0]-q[-9])+d1*(q[-1]-q[-8])+d2*(q[-2]-q[-7])+d3*(q[-3]-q[-6])+d4*(q[-4]-q[-5]);
            a0=S+D;a1=S-D;
            vc[2u*f]=FCMI_SAT(a0,Ap,An,Kp,Kn);vc[2u*f+1u]=FCMI_SAT(a1,Ap,An,Kp,Kn);
        }
    }else{
        if(env)for(f=0;f<n;++f)uc[f]=2.0f*(u[f]-k*env[f]);
        else for(f=0;f<n;++f)uc[f]=2.0f*u[f];
        /* No converted model takes this path (the converter's filter is symmetric):
         * a rolled loop with the same accumulation order keeps the module small. */
        for(f=0;f<n;++f){
            const float *q=uc+f;float a0=0.0f,a1=0.0f,v;
            for(j=0;j<FCMI_AA/2u;++j){v=q[-(int)j];a0+=h[2u*j]*v;a1+=h[2u*j+1u]*v;}
            vc[2u*f]=FCMI_SAT(a0,Ap,An,Kp,Kn);vc[2u*f+1u]=FCMI_SAT(a1,Ap,An,Kp,Kn);
        }
    }
    if(symmetric)for(f=0;f<n;++f){const float *q=vc+2u*f;float a=0.0f;
        a+=e0*(q[0]+q[-19]);a+=o0*(q[-1]+q[-18]);a+=e1*(q[-2]+q[-17]);a+=o1*(q[-3]+q[-16]);a+=e2*(q[-4]+q[-15]);
        a+=o2*(q[-5]+q[-14]);a+=e3*(q[-6]+q[-13]);a+=o3*(q[-7]+q[-12]);a+=e4*(q[-8]+q[-11]);a+=o4*(q[-9]+q[-10]);u[f]=a;}
    else for(f=0;f<n;++f){const float *q=vc+2u*f;float a=0.0f;for(j=0;j<FCMI_AA;++j)a+=h[j]*q[-(int)j];u[f]=a;}
    for(j=0;j<9u;++j)uh[j]=uh[n+j];
    for(j=0;j<19u;++j)vh[j]=vh[2u*n+j];
}
FCMI_FN void fcmi_process(FcmiState *s,const float *x,float *y,unsigned n)
{
    const FcmiModel *m=s->m;float e[FCMI_BLOCK];unsigned i,f;
    if(x!=y)for(f=0;f<n;++f)y[f]=x[f];                    /* the effect calls it in place */
    fcmi_cascade(m->pre,s->zpre,m->n_pre,y,n,m->gain);
    if(m->env_a!=0.0f){float v=s->env;for(f=0;f<n;++f){v+=m->env_a*((y[f]<0.0f?-y[f]:y[f])-v);e[f]=v;}s->env=v;}
    for(i=0;i<FCMI_STAGES;++i){
        if(s->lite){fcmi_lite_stage(s,i,y,n,m->env_a!=0.0f?e:0,m->env_k[i]);}
        else fcmi_stage(s,i,y,n,m->env_a!=0.0f?e:0,m->env_k[i]);
        if(i==0)fcmi_cascade(m->mid,s->zmid,m->n_mid,y,n,1.0f);
    }
    fcmi_cascade(m->post,s->zpost,m->n_post,y,n,1.0f);
}
