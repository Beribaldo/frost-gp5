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
/* 2026-12-17: fcmi_reset (a model load, not every block) runs from dsp-data flash, after every established
 * cold function, so it is not copied into the overlay pool with the module (-176 bytes); the module reaches it
 * through an absolute far call. fcmi_set_lite stays: setup() calls it every block. */
#define FCMI_COLD_FN FROST_XCODE_TAIL_APPEND FROST_NOINLINE FROST_FCM_OPT
#include "fcm_iir.c"
#include "fcm_default_model.h"   /* frost_fcm_default_model (public, MIT-derived) */
#if defined(__arm__) && defined(GP5_FIRMWARE)
__attribute__((section(".large")))   /* zeroed at start-up = EMPTY */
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
FCMI_FN static const FcmiModel *held_model(unsigned index)
{
    const FrostFcmRx *r=&frost_fcm_rx;
    if(r->state!=FROST_FCM_RX_HELD || r->index!=index)return 0;
    return &r->rec.model;
}
FCMI_FN static FrostFcmWorkspace *setup(FrostFcm *s,const float *p)
{
    FrostFcmWorkspace *w=(FrostFcmWorkspace *)(void *)&s->ring->line;unsigned idx=(unsigned)(p[0]+0.5f);
    const unsigned lite=p[6]>=0.5f,key=idx+1u+(lite<<8);   /* QUALITY is part of the loaded model (shelf) */
    const FcmiModel *held=0;int reload=!s->ring->valid || w->loaded!=key;
    /* A new epoch matters only if it changes what this MODEL plays. */
    if(!reload && w->epoch!=frost_fcm_rx.epoch){held=held_model(idx);reload=w->from_rx || held;if(!reload)w->epoch=frost_fcm_rx.epoch;}
    if(reload){
        const FcmiModel *src=held?held:held_model(idx);const uint32_t *a;uint32_t *d;unsigned k;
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
        if((key>>8) && w->model.n_post<FCMI_MAX_SOS)w->model.post[w->model.n_post++]=frost_fcm_default_model.post[FCMI_MAX_SOS-1u];
        FROST_FAR(fcmi_reset)(&w->st,&w->model);w->tone[0]=w->tone[1]=0.0f;w->loaded=key;w->epoch=frost_fcm_rx.epoch;s->ring->valid=1u;
    }
    fcmi_set_lite(&w->st,lite);
    return w;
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
        for(f=0;f<n;++f){float v=t[f],tg[3];
            if(!neutral){for(j=0;j<3;++j)tg[j]=tone0[j]+dt[j]*(float)(f+1u);v=frost_tone_sample(v,tg,w->tone);}
            y[f]=frost_rail(v*(l0+dl*(float)(f+1u)),8.0f);}
        return;
    }
    if(neutral)w->tone[0]=w->tone[1]=0.0f;
    while(n){
        unsigned m=n<FCMI_BLOCK?n:FCMI_BLOCK;float t[FCMI_BLOCK];
        for(f=0;f<m;++f)t[f]=x[f]*g;
        fcmi_process(&w->st,t,t,m);
        for(f=0;f<m;++f){float v=neutral?t[f]:frost_tone_sample(t[f],tone,w->tone);y[f]=frost_rail(v*lv,8.0f);}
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
 * 2026-12-08: STANDARD shelf, module -40 net, gap 136 (later modules keep their addresses). */
__attribute__((section(".ovl_gap.fcm"),used,noinline,naked)) void frost_fcm_layout_gap(void){ __asm__ volatile(".space 136"); }   /* never called */
#endif
#include "../../engine/overlay_far_off.h"
