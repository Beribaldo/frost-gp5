/* Host fixture for ANT DELAY (effects/antdly, type 109): a partner effect and ANT DELAY share one
 * FrostDelay, as they would in a chain (partner, then ANT DELAY); the chain itself through library_host.c. */
#include "library_host.c"
#ifdef SH_WORDS
typedef char AdOffIsShimmerWords[(SH_WORDS==FROST_ANTDLY_OFF)?1:-1];
#endif
static FrostDelay sl_ring;
static FrostInstance sl_partner;
static FrostAntDelay sl_slap;
API unsigned sl_antdly(void){return FROST_ANTDLY;}
static float sl_p[4]={110.0f,45.0f,0.0f,50.0f};
API unsigned sl_words(void){return FROST_ANTDLY_WORDS;}
API unsigned sl_off(void){return FROST_ANTDLY_OFF;}
API unsigned sl_state_bytes(void){return (unsigned)sizeof(FrostAntDelay);}
API unsigned sl_union_bytes(void){return (unsigned)sizeof(FrostEffectState);}
API int sl_partner_ok(unsigned type){return frost_antdly_partner_ok(type);}
/* Fill the whole ring (both parts) with a pattern: v != 0 marks it as stale. */
API void sl_fill(int16_t v,unsigned from,unsigned to){unsigned i;for(i=from;i<to && i<FROST_DELAY_WORDS;++i)sl_ring.line.pcm[i]=v;}
API int sl_count(int16_t v,unsigned from,unsigned to){unsigned i;int n=0;for(i=from;i<to && i<FROST_DELAY_WORDS;++i)n+=sl_ring.line.pcm[i]==v;return n;}
API void sl_scramble_tail(unsigned seed)
{unsigned i;for(i=FROST_ANTDLY_OFF;i<FROST_DELAY_WORDS;++i){seed=seed*1664525u+1013904223u;sl_ring.line.pcm[i]=(int16_t)(seed>>16);}}
/* type FROST_EMPTY: no partner (ANT DELAY alone on the ring). */
API int sl_reset(unsigned type)
{
    if(type!=FROST_EMPTY){frost_instance_init_workspace(&sl_partner,type,&sl_ring);if(sl_partner.type!=type)return 0;}
    else sl_partner.type=FROST_EMPTY;
    sl_slap.ring=&sl_ring;frost_antdly_reset(&sl_slap);return 1;
}
API int sl_partner_set(unsigned p,float v){if(sl_partner.type==FROST_EMPTY || p>=FROST_PARAMETERS)return 0;sl_partner.current[p]=v;return 1;}
API void sl_set(unsigned p,float v){if(p<4u)sl_p[p]=v;}
/* mode bit 0: run the partner; bit 1: run ANT DELAY after it; bit 2: ANT DELAY through its per-sample entry. */
API void sl_render(const float *x,float *y,unsigned n,unsigned mode)
{
    const FrostEffect *d=frost_effect_find(sl_partner.type);unsigned i,k;float t[64];
    for(i=0;i<n;i+=64u){
        unsigned m=n-i<64u?n-i:64u;
        frost_side_begin();
        for(k=0;k<m;++k)t[k]=(mode&1u) && d?d->sample(&sl_partner.state,x[i+k],sl_partner.current):x[i+k];
        if(mode&2u){
            if(mode&4u)for(k=0;k<m;++k)y[i+k]=frost_antdly_sample(&sl_slap,t[k],sl_p);
            else frost_antdly_block(&sl_slap,t,y+i,m,sl_p,0);
        }else for(k=0;k<m;++k)y[i+k]=t[k];
    }
}
/* Effect IDs by index: the partners first, then delay-class types that fill the ring. */
static const unsigned sl_types[]={FROST_SHIMMER,FROST_FREEZE,FROST_REVERSE,FROST_LOFI,FROST_DUCKVERB,FROST_PITCHDLY,
    FROST_DELAY,FROST_DD3,FROST_DM2,FROST_TAPE,FROST_PINGPONG,FROST_VERBITY2,FROST_CLEARCOAT,FROST_DUALECHO,FROST_TAPESTOP,FROST_HAVOC};
API unsigned sl_type(unsigned k){return k<sizeof sl_types/sizeof *sl_types?sl_types[k]:FROST_EMPTY;}
API unsigned sl_empty(void){return FROST_EMPTY;}
