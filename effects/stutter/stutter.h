#ifndef FROST_STUTTER_H
#define FROST_STUTTER_H
/* STUTTER ("KILL STUTTER"): a momentary killswitch / rhythmic chopper. While HOLD is on the signal is gated at
 * RATE (2..32 Hz, exponential) with DUTY of each cycle open (0 = closed all the time, a killswitch; 100 = open).
 * SLEW 0..100 sets the edges (0.5..15 ms). MODE STEADY, or the rate times a factor that moves over 1.2 s from
 * each press: RAMP UP 0.5 to 2.5, RAMP DN 2.0 to 0.35. Engaging and releasing crossfade over 3 ms; with HOLD
 * off the output is the input, bit for bit. No buffer, no workspace.
 * Parameters: HOLD OFF/ON, RATE, DUTY, SLEW 0..100, MODE, FOOT (used by the controller only).
 * As FREEZE, a preset loaded with HOLD already ON does nothing until HOLD goes OFF and ON again. */
typedef struct {
    float phase,ramp;      /* position in the gate cycle, and in the 1.2 s rate ramp */
    float env,g;           /* the gate (1 open) and the effect's crossfade */
    unsigned armed;        /* HOLD has been seen off since the reset */
} FrostStutter;
void frost_stutter_reset(FrostStutter *s);
float frost_stutter_sample(FrostStutter *s,float x,const float *p);
void frost_stutter_block(void *state,const float *x,float *y,unsigned n,const float *p,const float *p_start);   /* settled block entry */
#endif
