"""STEPS (110): the tempo-synced step filter, through the real registry and its block entry
(tests/new_effects_host.c). Host evidence only; the DSP cost in load_budget.h is an estimate until the
ARM emulator and the pedal measure it."""
import ctypes as ct,math,unittest
from new_effect_probe import FS,Probe,rms,sine,tone
STEPS,PATTERN,RATE,FREQ,DEPTH,RESO,GLIDE,FTYPE,MIX=range(9)
OCTAVES,PULSE,RANDOM,RND_LOOP=3.,4.,10.,11.
def noise(n,a=.3,seed=1):
    out=[];s=seed
    for _ in range(n):s=(s*1103515245+12345)&0x7fffffff;out.append(a*(s/0x3fffffff-1.))
    return out
class StepsTests(Probe,unittest.TestCase):
    TYPE=110;NAME='steps'
    SETS=[{},{STEPS:0.,PATTERN:OCTAVES,RATE:5.,RESO:100.,GLIDE:0.,FTYPE:1.},
          {STEPS:1.,PATTERN:RANDOM,RATE:.5,FREQ:0.,DEPTH:100.,MIX:50.},{PATTERN:RND_LOOP,GLIDE:100.,FREQ:100.,DEPTH:100.}]
    def sixteenths(self,y,rate=2.):
        """RMS of each sixteenth note (four a beat), the middle half of each."""
        n=int(FS/(4*rate));return [rms(y[k*n+n//4:k*n+3*n//4]) for k in range(len(y)//n)]
    def test_registry(self):
        self.check_registry(b'STEPS',['STEPS','PATTERN','RATE','FREQ','DEPTH','RESO','GLIDE','TYPE','MIX'],'MODULATION',workspace=False)
        self.assertEqual(self.c.lib_parameter_count(self.TYPE),9)
    def test_block_equals_sample(self):
        for params in self.SETS:self.check_parity(params)
    def test_moving_knobs_keep_block_equal_to_sample(self):
        """FREQ, RESO and GLIDE's derived values are kept in the state, keyed by the knob: with knobs changing every
        64 samples, the block entry and the registry's one-sample entry stay identical."""
        x=noise(64*300);n=64
        def render(sample):
            self.setup_effect({PATTERN:RND_LOOP});out=[]
            for k in range(300):
                for i,v in {FREQ:float(k%101),RESO:float((k*13)%101),GLIDE:float((k*7)%101),PATTERN:float((k//50)%12),DEPTH:float((k*3)%101)}.items():
                    self.assertEqual(self.c.ne_set(i,v),1)
                a=(ct.c_float*n)(*x[n*k:n*k+n]);l=(ct.c_float*n)();r=(ct.c_float*n)()
                if sample:self.c.ne_render_stereo(a,l,r,n)
                else:type(self).chunked(a,l,r,n,64)
                out+=list(l)
            return out
        want=render(True)
        self.assertTrue(all(math.isfinite(v) for v in want))
        self.assertEqual(render(False),want)
    def test_mix_zero_is_the_input(self):
        x=noise(FS//2);self.assertEqual(self.render(x,{MIX:0.}),self.floats(x))
    def test_silence_stays_silence(self):
        self.assertEqual(self.render([0.]*FS,{RESO:100.}),[0.]*FS)
    def test_octaves_open_and_close_on_the_sixteenths(self):
        """OCTAVES, a low-pass from 100 Hz to 5 octaves up: on noise every second sixteenth is clearly louder."""
        y=self.render(noise(2*FS),{PATTERN:OCTAVES,FREQ:0.,DEPTH:100.,RESO:0.,GLIDE:0.})
        s=self.sixteenths(y)
        for k in range(0,len(s)-1,2):self.assertGreater(s[k+1],2.*s[k],(k,s[k],s[k+1]))
    def test_rate_follows_the_tempo(self):
        """At RATE 4 (240 BPM) the sixteenths are half as long: the same alternation on the shorter grid."""
        y=self.render(noise(FS),{PATTERN:OCTAVES,RATE:4.,FREQ:0.,DEPTH:100.,RESO:0.,GLIDE:0.})
        s=self.sixteenths(y,4.)
        for k in range(0,len(s)-1,2):self.assertGreater(s[k+1],2.*s[k],(k,s[k],s[k+1]))
    def test_steps_four_repeats_every_beat(self):
        """STEPS 4 plays the first four steps of a rhythm pattern, so PULSE (15 0 0 0) opens once a beat."""
        y=self.render(noise(2*FS),{STEPS:0.,PATTERN:PULSE,FREQ:0.,DEPTH:100.,RESO:0.,GLIDE:0.})
        s=self.sixteenths(y)
        for k in range(0,len(s)-3,4):self.assertGreater(s[k],2.*max(s[k+1:k+4]),(k,s[k:k+4]))
    def test_steps_four_squeezes_a_contour(self):
        """A contour is read at every fourth step: RAMP UP with STEPS 4 climbs 0 4 8 12, once a beat."""
        y=self.render(noise(2*FS),{STEPS:0.,PATTERN:0.,FREQ:0.,DEPTH:100.,RESO:0.,GLIDE:0.})
        s=self.sixteenths(y)
        for k in range(0,len(s)-3,4):self.assertTrue(s[k]<s[k+1]<s[k+2]<s[k+3],(k,s[k:k+4]))
    def test_rnd_loop_repeats_each_bar_and_random_does_not(self):
        bar=2*FS   # 16 sixteenths at 2 beats a second
        x=noise(2*bar)
        loop=self.sixteenths(self.render(x,{PATTERN:RND_LOOP,FREQ:0.,DEPTH:100.,RESO:0.,GLIDE:0.}))
        rand=self.sixteenths(self.render(x,{PATTERN:RANDOM,FREQ:0.,DEPTH:100.,RESO:0.,GLIDE:0.}))
        self.assertGreater(max(loop[:16])/min(loop[:16]),2.)   # it does move
        for a,b in zip(loop[:16],loop[16:]):self.assertLess(abs(math.log(a/b)),.35)
        self.assertGreater(max(abs(math.log(a/b)) for a,b in zip(rand[:16],rand[16:])),.7)
    def test_bandpass_makeup(self):
        """Band-pass at its centre: a tone there comes out about +4 dB (the fixed make-up), whatever RESO."""
        for reso in (0.,50.,100.):
            y=self.render(sine(1000.,FS//2,.1),{PATTERN:0.,FREQ:62.5,DEPTH:0.,RESO:reso,FTYPE:1.})   # 100 Hz x 2^(62.5 x 0.0532) = 1 kHz
            g=tone(y[FS//4:],1000.)/.1
            self.assertLess(abs(20*math.log10(g)-4.1),1.,(reso,g))
    def test_lowpass_resonance_is_tamed(self):
        """Low-pass at full RESO: the peak at the cutoff stays under about +12 dB, and low notes pass."""
        y=self.render(sine(1000.,FS//2,.1),{PATTERN:0.,FREQ:62.5,DEPTH:0.,RESO:100.})
        self.assertLess(tone(y[FS//4:],1000.)/.1,4.)
        y=self.render(sine(100.,FS//2,.1),{PATTERN:0.,FREQ:62.5,DEPTH:0.,RESO:0.})
        self.assertGreater(tone(y[FS//4:],100.)/.1,.9)
if __name__=='__main__':unittest.main()
