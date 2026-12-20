"""PAD (114): FREEZE's pad at half rate with AUTO and SWEEP, through the real registry and its block entry
(tests/new_effects_host.c). Host evidence only; the DSP cost in load_budget.h is an estimate until the pedal
measures it."""
import ctypes as ct,math,unittest
from new_effect_probe import FS,Probe,rms,sine,tone
HOLD,RISE,FALL,TONE,LEVEL,FOOT,STACK,AUTO,SWEEP,SPEED=range(10)
def pluck(f,n,a=.3,decay=3.):
    return [a*math.exp(-i/FS*decay)*math.sin(2*math.pi*f*i/FS) for i in range(n)]
class PadTests(Probe,unittest.TestCase):
    TYPE=114;NAME='pad'
    MANUAL={AUTO:0.,SWEEP:0.}
    SETS=[{},{HOLD:1.,AUTO:0.,SWEEP:0.},{HOLD:1.,AUTO:0.,STACK:1.,SWEEP:100.,SPEED:100.},{AUTO:1.,SWEEP:60.,RISE:0.}]
    def held(self,x,params,hold_from):
        """Render with HOLD off, then switch HOLD on at hold_from without a reset (a press of the footswitch)."""
        self.c.ne_stereo(0,1);self.setup_effect({**params,HOLD:0.})
        out=[]
        for part in (x[:hold_from],x[hold_from:]):
            n=len(part);a=(ct.c_float*n)(*part);l=(ct.c_float*n)();r=(ct.c_float*n)()
            type(self).chunked(a,l,r,n,64);out+=list(l)
            self.assertEqual(self.c.ne_set(HOLD,1.),1)
        return out
    def test_registry(self):
        self.check_registry(b'PAD',['HOLD','RISE','FALL','TONE','LEVEL','FOOT','STACK','AUTO','SWEEP','SPEED'],'REVERB',workspace=True,stereo=True)
        self.assertEqual(self.c.lib_parameter_count(self.TYPE),10)
    def test_block_equals_sample(self):
        for params in self.SETS:self.check_parity(params)
    def test_dry_passes_at_unity_with_hold_and_auto_off(self):
        x=sine(440.,FS//2)
        self.assertEqual(self.render(x,{HOLD:0.,AUTO:0.}),self.floats(x))
    def test_hold_sustains_after_the_input_stops(self):
        """HOLD on (AUTO off): a note held as a pad keeps sounding after the string is silent."""
        x=sine(220.,FS//2,.25)+[0.]*FS
        y=self.held(x,{RISE:0.,**self.MANUAL},FS//4)
        self.assertGreater(rms(y[FS:3*FS//2]),.02)
        self.assertGreater(tone(y[FS:3*FS//2],220.),5*tone(y[FS:3*FS//2],330.))
    def test_auto_follows_the_notes(self):
        """AUTO on: after an A the pad is an A; after a new pick of an E it becomes an E, without any HOLD."""
        x=pluck(220.,FS)+pluck(330.,FS)+[0.]*(FS//2)
        y=self.render(x,{HOLD:0.,AUTO:1.,RISE:0.,SWEEP:0.,LEVEL:100.})
        a=y[FS//2:FS];e=y[FS+FS//2:2*FS]
        self.assertGreater(tone(a,220.),3*tone(a,330.))
        self.assertGreater(tone(e,330.),2*tone(e,220.))
        self.assertGreater(rms(y[2*FS:2*FS+FS//4]),.01)   # the pad stays after the string stops
    def test_hold_with_auto_keeps_the_pad(self):
        """HOLD on while AUTO is on: a new pick does not replace the pad."""
        x=pluck(220.,FS)+pluck(330.,FS)
        y=self.held(x,{AUTO:1.,RISE:0.,SWEEP:0.,LEVEL:100.},FS//4)
        e=y[FS+FS//2:2*FS]
        tail=[e[i]-x[FS+FS//2+i] for i in range(len(e))]   # the pad alone
        self.assertGreater(tone(tail,220.),3*tone(tail,330.))
    def test_sweep_moves_the_tone(self):
        """SWEEP 100 at SPEED 50 (0.5 Hz): the pad's highs come and go; SWEEP 0 leaves them steady."""
        x=[.25*(math.sin(2*math.pi*220*i/FS)+.5*math.sin(2*math.pi*1760*i/FS)) for i in range(FS//2)]+[0.]*(3*FS)
        def highs(sweep):
            y=self.held(x,{AUTO:0.,RISE:0.,SWEEP:sweep,SPEED:50.,TONE:100.,LEVEL:100.},FS//4)
            return [tone(y[k:k+FS//8],1760.) for k in range(FS,3*FS,FS//8)]
        hi=highs(100.);flat=highs(0.)
        print('SWEEP 100 highs max/min %.1f, SWEEP 0 %.1f'%(max(hi)/min(hi),max(flat)/min(flat)))
        self.assertGreater(max(hi)/min(hi),4*max(flat)/min(flat))
    def test_silence_stays_silence(self):
        self.assertEqual(self.render([0.]*FS,{AUTO:1.}),[0.]*FS)
    def test_stays_bounded(self):
        x=[.9*math.sin(2*math.pi*110*i/FS) for i in range(2*FS)]
        y=self.render(x,{HOLD:1.,AUTO:1.,STACK:1.,SWEEP:100.,SPEED:100.,LEVEL:100.})
        self.assertLess(max(abs(v) for v in y),4.)
        self.assertTrue(all(v==v for v in y))
if __name__=='__main__':unittest.main()
