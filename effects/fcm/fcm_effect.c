#include "fcm_effect.h"
#include "../eq/tone.h"
#include "../../firmware/protocol/fcm_wire.h"
#include "../common/frost_dsp.h"
#include "../../engine/hot_code.h"
#include "../../engine/overlay_far_on.h"
/* Everything the kernels call lives in the same overlay module (.ovl.fcm):
 * overlay code may not call code outside itself (except the far helpers). */
#if defined(__GNUC__) && !defined(__clang__)
#define FROST_FCM_OPT __attribute__((optimize("no-tree-loop-distribute-patterns","fp-contract=off")))
#else
#define FROST_FCM_OPT
#endif
#define FCMI_FN FROST_HOT FROST_OVL(fcm) FROST_FCM_OPT
/* Model loading and history initialization run from dsp-data flash.
 * The overlay reaches the load entry through an absolute far call. */
#define FCMI_COLD_FN FROST_XCODE_TAIL_APPEND FROST_NOINLINE FROST_FCM_OPT
#include "fcm_iir.c"
#include "fcm_default_model.h"   /* frost_fcm_default_model (public, MIT-derived) */
#if defined(__arm__) && defined(GP5_FIRMWARE)
FROST_LARGE_WORKSPACE   /* zeroed at start-up = EMPTY */
#endif
FrostFcmRx frost_fcm_rx;
#ifdef FROST_OVERLAYS
FrostFcmBlockFn frost_fcm_block_kernel=0;  /* set by frost_ovl_load to the loaded copy */
#else
FrostFcmBlockFn frost_fcm_block_kernel=frost_fcm_block;
#endif
/* from_rx: the workspace model is the received record (index loaded-1). */
typedef struct { uint32_t loaded,epoch,from_rx; FcmiModel model; FcmiState st; float tone[2]; } FrostFcmWorkspace;
typedef char frost_fcm_ws_fits[sizeof(FrostFcmWorkspace)<=sizeof(((FrostModulation *)0)->line)?1:-1];
/* Cold: marks the workspace for (re)setup on the next audio call. */
void frost_fcm_reset(FrostFcm *s){if(s->ring)s->ring->valid=0;}
/* The received record, if it is HELD for this MODEL. COMMIT holds a record only
 * after its CRC and frost_fcm_model_valid (section counts <= FCMI_MAX_SOS, finite,
 * stable), so no check repeats here (2026-12-08: room for the STANDARD shelf). */
FROST_TONE_INLINE const FcmiModel *held_model(unsigned index)
{
    const FrostFcmRx *r=&frost_fcm_rx;
    if(r->state!=FROST_FCM_RX_HELD || r->index!=index)return 0;
    return &r->rec.model;
}
/* FROST_FAR names this local function in assembly. Keep its named entry. */
FCMI_COLD_FN __attribute__((used)) static void fcm_reload_model(FrostFcmWorkspace *w,const FcmiModel *src,unsigned idx,unsigned lite)
{
    const uint32_t *a;uint32_t *d;unsigned k;
    if(!src)src=held_model(idx);
    w->from_rx=src!=0;if(!src)src=&frost_fcm_default_model;
    a=(const uint32_t *)(const void *)src;d=(uint32_t *)(void *)&w->model;
    for(k=0;k<sizeof(FcmiModel)/4u;++k)d[k]=a[k];
    /* STANDARD treble shelf (2026-12-08): STANDARD's 1x stages lose top octave against
     * ENHANCED by the same amount on every model tried (built-in and six converted
     * captures; any drive or level): -0.7 dB at 4-6 kHz, -2.4 at 8-10, -4 at 10-12,
     * -5.5 to -6 at 12-17 kHz, 0 at 20-22 kHz (ENHANCED's anti-alias filter). The
     * biquad kept in the built-in model's spare post[3] (unity at DC, poles at radius
     * 0.60) restores it to within 0.3 dB per band up to 16 kHz
     * (local-build/fcm-spectra-20261208); STANDARD plays it as one more post section.
     * A QUALITY change reloads the model, so the shelf starts from rest. */
    if(lite && w->model.n_post<FCMI_MAX_SOS)w->model.post[w->model.n_post++]=frost_fcm_default_model.post[FCMI_MAX_SOS-1u];
    fcmi_reset(&w->st,&w->model);
    /* Reset has already cleared both qualities' histories. */
    w->st.lite=lite;
    w->tone[0]=w->tone[1]=0.0f;
}
FCMI_FN static FrostFcmWorkspace *setup(FrostFcm *s,const float *p)
{
    FrostFcmWorkspace *w=(FrostFcmWorkspace *)(void *)&s->ring->line;unsigned idx=(unsigned)(p[0]+0.5f);
    const unsigned lite=p[6]>=0.5f,key=idx+1u+(lite<<8);   /* QUALITY is part of the loaded model (shelf) */
    const FcmiModel *held=0;int reload=!s->ring->valid || w->loaded!=key;
    /* A new epoch matters only if it changes what this MODEL plays. */
    if(!reload && w->epoch!=frost_fcm_rx.epoch){held=held_model(idx);reload=w->from_rx || held;if(!reload)w->epoch=frost_fcm_rx.epoch;}
    if(reload){
        FROST_FAR(fcm_reload_model)(w,held,idx,lite);
        w->loaded=key;w->epoch=frost_fcm_rx.epoch;s->ring->valid=1u;
    }
    return w;
}
/* The unsigned interval covers one ULP above 8 through infinity.
 * NaNs remain available to the chain's fault check. */
FROST_TONE_INLINE float fcm_output_limit(float x)
{
    union {float f;uint32_t u;} value;value.f=x;
    const uint32_t magnitude=value.u&0x7fffffffu;
    if(magnitude-0x41000001u<=0x7f800000u-0x41000001u)
        value.u=(value.u&0x80000000u)|0x41000000u;
    return value.f;
}
FCMI_FN void frost_fcm_block(void *state,const float *x,float *y,unsigned n,const float *p,const float *p_start)
{
    FrostFcm *s=(FrostFcm *)state;FrostFcmWorkspace *w=setup(s,p);const float g=frost_db_to_gain(p[1]),lv=frost_level(p[2]);unsigned f,j;float tone[3],tone0[3],dt[3];
    unsigned neutral=p[3]==0.0f && p[4]==0.0f && p[5]==0.0f;
    for(j=0;j<3;++j)tone[j]=neutral?1.0f:frost_db_to_gain(p[3+j]);
    if(p_start){
        /* Ramp from the block-start values (one block of <= FCMI_BLOCK samples). */
        const float g0=frost_db_to_gain(p_start[1]),l0=frost_level(p_start[2]);
        const float dg=(g-g0)/(float)n,dl=(lv-l0)/(float)n;float t[FCMI_BLOCK];
        neutral=neutral && p_start[3]==0.0f && p_start[4]==0.0f && p_start[5]==0.0f;
        for(j=0;j<3;++j){tone0[j]=neutral?1.0f:frost_db_to_gain(p_start[3+j]);dt[j]=(tone[j]-tone0[j])/(float)n;}
        if(n>FCMI_BLOCK)n=FCMI_BLOCK;
        if(neutral)w->tone[0]=w->tone[1]=0.0f;
        for(f=0;f<n;++f)t[f]=x[f]*(g0+dg*(float)(f+1u));
        fcmi_process(&w->st,t,t,n);
        if(neutral){
            for(f=0;f<n;++f)y[f]=fcm_output_limit(t[f]*(l0+dl*(float)(f+1u)));
        }else{
            for(f=0;f<n;++f){float tg[3];
                for(j=0;j<3;++j)tg[j]=tone0[j]+dt[j]*(float)(f+1u);
                float v=frost_tone_sample(t[f],tg,w->tone);
                y[f]=fcm_output_limit(v*(l0+dl*(float)(f+1u)));
            }
        }
        return;
    }
    if(neutral)w->tone[0]=w->tone[1]=0.0f;
    while(n){
        unsigned m=n<FCMI_BLOCK?n:FCMI_BLOCK;float t[FCMI_BLOCK];
        for(f=0;f<m;++f)t[f]=x[f]*g;
        fcmi_process(&w->st,t,t,m);
        if(neutral)for(f=0;f<m;++f)y[f]=fcm_output_limit(t[f]*lv);
        else for(f=0;f<m;++f)y[f]=fcm_output_limit(frost_tone_sample(t[f],tone,w->tone)*lv);
        x+=m;y+=m;n-=m;
    }
}
FROST_HOT FROST_NOINLINE FROST_OVL(fcm) FROST_FCM_OPT
float frost_fcm_sample(FrostFcm *s,float x,const float *p)
{float y;frost_fcm_block(s,&x,&y,1u,p,0);return y;}
#if defined(FROST_OVERLAYS) && defined(__arm__) && defined(GP5_FIRMWARE)
/* Layout gap (2026-12-07): STANDARD's ADAA code and the fused cascades made this
 * module larger; the gap after its end (.ovl_gap.fcm: not part of the module, not
 * copied into the pool) makes the shift of every later dsp-data module a multiple
 * of 512 bytes, so their alignment is the same as before: module +416, gap 96 (build).
 * The STANDARD shelf and the FCM reload and processing changes shrink the module.
 * The larger gap keeps later overlay start addresses fixed. */
__attribute__((section(".ovl_gap.fcm"),used,noinline,naked)) void frost_fcm_layout_gap(void){ __asm__ volatile(".space 204"); }   /* never called */
#endif
#include "../../engine/overlay_far_off.h"
