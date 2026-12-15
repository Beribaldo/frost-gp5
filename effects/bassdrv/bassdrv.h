#ifndef FROST_BASSDRV_H
#define FROST_BASSDRV_H
/* BASSDRV ("BASS DRIVE"): a port of Airwindows BassDrive (Chris Johnson, MIT license; see
 * THIRD_PARTY_NOTICES.md and the header of bassdrv.c) to the GP-5: a bass overdrive in the
 * spirit of a SansAmp-style bass preamp, four bands each driven on its own and summed into
 * one more soft clip.
 *
 * The original, kept: PRESENCE (the input scaled, through a high band-pass, then a sine soft
 * clip), HIGH, MID and LOW (each the input soft clipped at its own gain, scaled again,
 * through its band filter; HIGH is soft clipped again after its filter, MID and LOW are
 * summed clean), then DRIVE into a last sine soft clip. PRESENCE and HIGH keep the
 * original's fixed band filters exactly (six zeros, four poles each), run as the original's
 * two banks that take turns sample by sample (each bank at half rate). Gains as the
 * original: presence^5 x 8, high^3 x 4, mid^2, low / 4, drive x 2.
 *
 * Changed for the pedal: mono (the original is two identical channels); float instead of
 * double, so every band filter is factored into second-order sections (transposed direct
 * form II): the original's single fourth-order recursion loses the LOW band in float (its
 * poles sit at 0.99). MID and LOW run in one bank at the full rate (the two banks of all four
 * bands would not fit the per-slot state): their poles and zeros are moved from the half-rate
 * banks, keeping the audible image, so each stays within about 0.5 dB of the original
 * where the band is within 20 dB of its peak (MID 53 Hz..2.4 kHz, LOW 20..555 Hz); further
 * out they part (MID by up to 5 dB around 5 kHz, 30 dB under its peak), and the original's
 * mirror of those bands above 11 kHz goes. The sine soft clip is a polynomial; LEVEL (output, 50 = the original's level,
 * 100 = +6 dB) is added.
 * Parameters (library human units): PRESENCE, HIGH, MID, LOW, DRIVE, LEVEL 0..100.
 * No libm, no divide in the sample loop. Cost: the four pole-free sections are plain
 * three-tap FIRs, sections with k = 1 or b1 = 0 drop those products, the soft clip is an
 * odd degree-7 polynomial, and filter states under 1e-15 are zeroed every 64 samples (by
 * the sample count, so silence settles to exact zero and every block size gives the same
 * output) instead of after each section. State: 36 floats and the sample count. */
typedef struct {
    float pres[2][3][2],high[2][3][2];   /* two banks x three sections x two states */
    float mid[3][2],low[3][2];           /* full rate, one bank */
    unsigned count;                      /* samples so far: bit 0 picks the bank of PRESENCE and HIGH; every 64th clears tiny states */
} FrostBassdrv;
void frost_bassdrv_reset(FrostBassdrv *s);
float frost_bassdrv_sample(FrostBassdrv *s,float x,const float *p);
void frost_bassdrv_block(void *state,const float *x,float *y,unsigned n,const float *p,const float *p_start);   /* settled block entry */
#endif
