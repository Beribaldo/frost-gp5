#ifndef FROST_CONTROLLER_DELAY_LINK_H
#define FROST_CONTROLLER_DELAY_LINK_H
#include "engine/effect.h"
#include "effects/tuner/tuner.h"

/* One ring owner at a time. The DSP mutes the route while the tuner owns
 * this memory, and a mode, generation or tag change resets the new owner. */
static union {
    FrostDelay delay;
    float tuner[FROST_TUNER_BYTES/sizeof(float)];
} irl_delay_memory;
static FrostEffectState irl_delay_state;
static FrostTuner irl_tuner;
static uint32_t irl_delay_tag,irl_delay_generation=UINT32_MAX,irl_tuner_serial;
static unsigned irl_delay_type;
static float irl_delay_params[FROST_PARAMETERS],irl_delay_wet,irl_delay_side[FROST_IRL_BLOCK];
static unsigned irl_delay_quiet,irl_delay_rest;
#ifndef FROST_IRL_HOST
/* Controller owns exactly one delay ring. Never select the DSP-only shared-ring
 * paths added after the original controller-delay experiment. Host fixtures
 * already get these symbols from engine/effect.c. */
const unsigned *frost_ring_owner=0;
int16_t *frost_duckverb_rev=0;
/* These globals are consumed by the existing stereo kernels. */
float *frost_side=irl_delay_side;
unsigned frost_side_pos,frost_side_used,frost_stereo_output,frost_side_route_ok=1u;
#endif

#define FROST_LINK_DELAY_MODELS(M) \
    M(DD3,dd3,ring) M(DM2,dm2,ring) M(TAPE,tape,ring) M(PINGPONG,pingpong,ring) \
    M(SHIMMER,shimmer,ring) M(FREEZE,freeze,ring) M(REVERSE,reverse,ring) M(LOFI,lofi,ring) \
    M(VERBITY2,verbity2,ring) M(DUCKVERB,duckverb,ring) M(CLEARCOAT,clearcoat,ring) \
    M(DUALECHO,dualecho,ring) M(TAPESTOP,tapestop,ring) M(PITCHDLY,pitchdly,ring) M(HAVOC,havoc,buf) \
    M(GRAIN,grain,ring) M(PAD,pad,ring)

static void irl_delay_reset_model(unsigned type)
{
    switch(type){
    case FROST_DELAY:frost_delay_reset(&irl_delay_memory.delay);break;
/* The PCM data used by HAVOC starts at the address of the delay object. */
#define BIND_ring (&irl_delay_memory.delay)
#define BIND_buf (irl_delay_memory.delay.line.pcm)
#define RESET(model,kernel,storage) case FROST_##model: \
    irl_delay_state.kernel.storage=BIND_##storage;frost_##kernel##_reset(&irl_delay_state.kernel);break;
    FROST_LINK_DELAY_MODELS(RESET)
#undef RESET
#undef BIND_buf
#undef BIND_ring
    }
}
static void frost_pingpong_block(void *state,const float *x,float *y,unsigned n,const float *p,const float *start)
{
    unsigned i;(void)start;
    for(i=0;i<n;++i)y[i]=frost_pingpong_sample(state,x[i],p);
}
static void irl_delay_render(unsigned type,const float *x,float *y,const float *p)
{
    switch(type){
#define PROCESS(model,kernel,storage) case FROST_##model: \
    frost_##kernel##_block(&irl_delay_state.kernel,x,y,FROST_IRL_BLOCK,p,0);break;
    FROST_LINK_DELAY_MODELS(PROCESS)
#undef PROCESS
    }
}
typedef struct { float min,max,initial;unsigned flags; } IrlDelayParam;
#define PARAM(label,unit,lo,hi,step,initial,scale,flags,labels) \
    {(float)(lo)/(float)(scale),(float)(hi)/(float)(scale),(float)(initial)/(float)(scale),flags}
#define PARAMS(model,kernel,storage) static const IrlDelayParam irl_params_##model[]={FROST_LIB_##model(PARAM)};
FROST_LINK_DELAY_MODELS(PARAMS)
#undef PARAMS
#undef PARAM
static const IrlDelayParam *irl_delay_controls(unsigned type,unsigned *count)
{
    switch(type){
#define ENTRY(model,kernel,storage) case FROST_##model: \
    *count=sizeof irl_params_##model/sizeof *irl_params_##model;return irl_params_##model;
    FROST_LINK_DELAY_MODELS(ENTRY)
#undef ENTRY
    default:*count=0;return 0;
    }
}
#undef FROST_LINK_DELAY_MODELS
/* Tail-on uses the same input gate as the DSP chain. For ordinary bypass,
 * crossfade the time-aligned input and processed output, then release the
 * link path at rest so a bypassed delay doesn't add steady latency. */
static unsigned irl_delay_effect(unsigned type,unsigned flags,const float *x,float *y)
{
    float gated[FROST_IRL_BLOCK],level[FROST_IRL_BLOCK],peak=0.0f;
    float wet=irl_delay_wet,target=(flags&FROST_IRL_DELAY_ENABLED)?1.0f:0.0f;
    const unsigned tail=(flags&FROST_IRL_DELAY_TAIL)!=0;
    const unsigned cut=(flags&FROST_IRL_DELAY_CUT)!=0;
    const unsigned additive=type==FROST_DD3 || type==FROST_DM2 || type==FROST_PINGPONG ||
        type==FROST_FREEZE || type==FROST_HAVOC;
    const unsigned delta=additive || (tail && wet==0.0f && target==0.0f);
    unsigned n,result=0;
    if(!target && (irl_delay_rest || (!tail && wet<=0.0001f))){
        if(!irl_delay_rest)irl_delay_reset_model(type);
        irl_delay_rest=1u;irl_delay_wet=0.0f;return 0;
    }
    irl_delay_rest=0;
    for(n=0;n<FROST_IRL_BLOCK;++n){
        if(tail || cut){
            const float step=tail?1.0f/1024.0f:1.0f/128.0f;
            if(wet<target){wet+=step;if(wet>target)wet=target;}
            else if(wet>target){wet-=step;if(wet<target)wet=target;}
        }else wet+=0.004525f*(target-wet);
        level[n]=wet;
        gated[n]=tail?x[n]*wet:x[n];
    }
    irl_delay_wet=wet;
    irl_delay_render(type,gated,y,irl_delay_params);
    for(n=0;n<FROST_IRL_BLOCK;++n){
        if(tail){
            y[n]-=gated[n];
            float mag=y[n]<0.0f?-y[n]:y[n];
            if(mag>peak)peak=mag;
            if(!delta)y[n]+=x[n];
        }else{
            y[n]=level[n]*(y[n]-x[n]);
            if(!delta)y[n]+=x[n];
            irl_delay_side[n]*=level[n];
        }
    }
    if(tail){
        if(wet==0.0f && target==0.0f && peak<3.0e-5f){
            if(++irl_delay_quiet>=345u){irl_delay_reset_model(type);irl_delay_rest=1u;}
        }else irl_delay_quiet=0;
    }
    if(delta)result|=FROST_IRL_DELAY_ADD;
    return result|1u;
}

static unsigned irl_delay_block(const int32_t *in,int32_t *out,unsigned stream,uint32_t generation)
{
    const unsigned at=FROST_IRL_W_AUDIO+stream*FROST_IRL_BLOCK;
    const uint32_t tag=(uint32_t)in[FROST_IRL_W_TAG];
    const unsigned flags=(uint32_t)in[FROST_IRL_W_FLAGS];
    const unsigned type=((uint32_t)in[FROST_IRL_W_VERSIONS]>>16)&255u;
    const unsigned fresh=type!=irl_delay_type || generation!=irl_delay_generation || tag!=irl_delay_tag+1u;
    const unsigned reply=(((1u<<stream)<<8)|generation)<<FROST_IRL_DELAY_N_SHIFT;
    float x[FROST_IRL_BLOCK],y[FROST_IRL_BLOCK];
    unsigned n,result=1u;
    union {float f;uint32_t u;} v;

    if(type!=FROST_IRL_TUNER_TYPE && !frost_type_is_delay(type))return 0;
    irl_delay_type=type;irl_delay_generation=generation;irl_delay_tag=tag;
    for(n=0;n<FROST_IRL_BLOCK;++n){
        v.u=(uint32_t)in[at+n];x[n]=(v.f>=-16.0f && v.f<=16.0f)?v.f:0.0f;
    }
    if(type==FROST_IRL_TUNER_TYPE){
        if(fresh){frost_tuner_start(&irl_tuner,irl_delay_memory.tuner,sizeof irl_delay_memory.tuner);++irl_tuner_serial;}
        uint32_t prev=irl_tuner.seq;
        frost_tuner_block(&irl_tuner,x,FROST_IRL_BLOCK);
        if(prev!=irl_tuner.seq)++irl_tuner_serial;
        out[FROST_IRL_W_TAPS]=(int32_t)irl_tuner_serial;
        v.f=irl_tuner.freq;out[FROST_IRL_W_TAPS+1]=(int32_t)v.u;
        v.f=irl_tuner.clarity;out[FROST_IRL_W_TAPS+2]=(int32_t)v.u;
        return reply;
    }
    if(fresh){irl_delay_reset_model(type);irl_delay_wet=0.0f;irl_delay_quiet=irl_delay_rest=0u;}
    if(type==FROST_DELAY){
        float p[3];
        p[0]=(float)in[FROST_IRL_W_PARAMS]*(1.0f/32.0f);
        p[1]=(float)in[FROST_IRL_W_PARAMS+1]*(1.0f/65536.0f);p[2]=1.0f;
        if(!(p[0]>=1.0f && p[0]<=500.0f))p[0]=1.0f;
        if(!(p[1]>=0.0f && p[1]<=0.95f))p[1]=0.95f;
        for(n=0;n<FROST_IRL_BLOCK;++n)y[n]=frost_delay_sample(&irl_delay_memory.delay,x[n],p);
    }else{
        unsigned count;
        const IrlDelayParam *controls=irl_delay_controls(type,&count);
        if(!controls)return 0;
#ifdef FROST_IRL_HOST
        float *saved_side=frost_side;
        unsigned saved_pos=frost_side_pos,saved_used=frost_side_used;
        unsigned saved_stereo=frost_stereo_output,saved_ok=frost_side_route_ok;
        frost_side=irl_delay_side;frost_side_route_ok=1;
#endif
        frost_side_begin();frost_stereo_output=(flags&FROST_IRL_DELAY_STEREO)!=0;
        for(n=0;n<FROST_IRL_BLOCK;++n)irl_delay_side[n]=0.0f;
        for(n=0;n<count;++n){
            v.u=(uint32_t)in[FROST_IRL_W_PARAMS+n];
            if(!(v.f>=controls[n].min && v.f<=controls[n].max))v.f=controls[n].initial;
            /* 64 steps of the engine's 0.004525 per-sample glide. */
            if(fresh || (controls[n].flags&FROST_PARAM_STEPPED))irl_delay_params[n]=v.f;
            else irl_delay_params[n]+=0.2519288635417879f*(v.f-irl_delay_params[n]);
        }
        result=irl_delay_effect(type,flags,x,y);
        if(result && frost_side_used){
            result|=FROST_IRL_DELAY_SIDE;
            for(n=0;n<FROST_IRL_BLOCK;n+=2u){
                float a=irl_delay_side[n],b=irl_delay_side[n+1u];
                uint32_t lo=(a>=-16.0f && a<=16.0f)?frost_half_store_inl(a):0;
                uint32_t hi=(b>=-16.0f && b<=16.0f)?frost_half_store_inl(b):0;
                out[FROST_IRL_W_TAPS+n/2u]=(int32_t)(lo|(hi<<16));
            }
        }
#ifdef FROST_IRL_HOST
        frost_side=saved_side;frost_side_pos=saved_pos;frost_side_used=saved_used;
        frost_stereo_output=saved_stereo;frost_side_route_ok=saved_ok;
#endif
    }
    if(!result)return 0;
    for(n=0;n<FROST_IRL_BLOCK;++n){v.f=y[n];out[at+n]=(int32_t)v.u;}
    return reply|(result&~1u);
}
#endif
