/* doc_screens.py's build of the pedal's screen code: the test host (tests/slot_editor_host.c) with the DSP usage meter
 * on, as the release firmware is built, plus a few switches the documentation captures need. */
#define FROST_DSP_USAGE 1
#define FROST_TEST_USB_MONITOR 1   /* the release menus: AUDIO -> DIRECT MONITORING, SYSTEM -> BLUETOOTH */
#include "../firmware/controller/dsp_usage.c"
#include "../tests/slot_editor_host.c"
/* A DSP report (wire format of firmware/controller/dsp_usage.c) saying the DSP runs at about `percent` %. */
API void ge_dsp_percent(unsigned percent)
{
    uint8_t p[24]={1,0x40,24,0,'F','R','X','1'};uint32_t cycles=percent*FROST_DSP_USAGE_BUDGET/100u,code=cycles/FROST_DSP_USAGE_UNIT+1u;
    p[16]=0;p[17]=0;p[18]=0;p[19]=(uint8_t)((code>>7)<<6);p[20]=(uint8_t)(code&127u);
    fw_dsp_report(p,24);
}
/* Show a view directly (STOMP: normally set in GLOBAL SETTINGS -> DISPLAY -> HOME SCREEN). */
API void ge_force_view(unsigned v){view=v;++generation;}
/* GLOBAL SETTINGS -> DISPLAY -> SIGNAL CHAIN: 0 SMALL, 1 MEDIUM, 2 LARGE. */
API void ge_chain_size_set(unsigned n){globals.chain_size=n;++generation;}
/* GLOBAL SETTINGS -> FOOTSWITCH -> FOOTSW: 0 SELECTED, 1 CTL. */
API void ge_ctl_mode_set(unsigned n){globals.footswitch_ctl=n;++generation;}
