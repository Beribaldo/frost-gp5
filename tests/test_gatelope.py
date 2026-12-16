"""effects/gatelope (GATELOPE): the Airwindows Gatelope port, through the bare kernel host
(tests/gatelope_host.c). Block entry equals the per-sample entry bit for bit in every
chunk size; the float kernel follows a double model of the original (corners that open
above THRESH and drift together below it, two filter banks taking turns, THRESH cubed);
a note above THRESH passes; once the playing drops below THRESH the sound darkens and
thins and then stops dead; MIX 0 is the dry signal; silence stays silence. Host
evidence only."""
import math,unittest
from aw_kernel import Kernel,sine,bits,rms,FS,f32
THRESH,TREBLE,BASS,ATTACK,MIX=range(5)
def params(thresh=15,treble=60,bass=50,attack=0,mix=100):return [float(v) for v in (thresh,treble,bass,attack,mix)]
def reference(x,p):
    A,B,C,D,E=(max(0,min(1,v/100)) for v in p)
    thr=A**3;tdec=1+(1-B)**2/4196;bdec=1+(1-C)**2/8192;slow=D**3*3+.003
    lp=[0.0,0.0];hp=[0.0,0.0];t=1.0;b=0.0;out=[]
    for i,v in enumerate(x):
        k=i&1;a=abs(v)
        if a>thr:
            att=max(0.0,slow-a*slow*.5);t=min(2.0,t+att);b=max(0.0,b-2*att)
            lp=[v,v];hp=[0.0,0.0]
        else:
            t=(t-b)/tdec+b;b=(b-t)/bdec+t
        lp[k]=v if t>=1 else lp[k]*(1-t)+v*t
        b=min(b,1.0)
        hp[k]=hp[k]*(1-b)+v*b if b>0 else 0.0
        w=lp[k]-hp[k] if t>b+1e-4 else 0.0
        out.append((1-E)*v+E*w)
    return out
def note_then_quiet(n=FS//2,quiet=FS,a=.4,q=.002,f=196):
    return [a*math.sin(2*math.pi*f*i/FS) for i in range(n)]+[q*math.sin(2*math.pi*f*(i+n)/FS) for i in range(quiet)]
class GatelopeTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):cls.k=Kernel('gatelope','gl',5)
    def test_block_matches_sample(self):
        x=note_then_quiet()
        for p in (params(),params(30,0,100,60,70),params(5,100,0)):
            ref=bits(self.k.run(x,p))
            for ch in (1,7,32,64):self.assertEqual(bits(self.k.run(x,p,ch)),ref,(p,ch))
    def test_matches_double_model(self):
        x=note_then_quiet()
        for p in (params(),params(25,20,80,50,80),params(10,100,0,0,100)):
            y=self.k.run(x,p);r=reference(x,p)
            err=max(abs(a-b) for a,b in zip(y,r))
            self.assertLess(err,1e-3,(p,err))
    def test_note_above_threshold_passes(self):
        x=sine(FS//2,196,.4);y=self.k.run(x,params())
        self.assertLess(max(abs(a-b) for a,b in zip(x[2000:],y[2000:])),1e-6)
    def test_closes_by_filtering_then_stops(self):
        x=note_then_quiet();y=self.k.run(x,params())
        n=FS//2;early=rms(y[n+200:n+2400])/rms(x[n+200:n+2400])
        later=rms(y[n+FS//2:n+FS//2+2200])/rms(x[n+FS//2:n+FS//2+2200])
        self.assertGreater(early,.3);self.assertLess(later,early*.2)
        y=self.k.run(note_then_quiet(quiet=7*FS),params())   # the corners meet: exact silence from then on
        self.assertTrue(all(v==0.0 for v in y[-FS//2:]),'the gate ends shut')
    def test_mix_zero_is_dry(self):
        x=note_then_quiet();y=self.k.run(x,params(mix=0))
        self.assertEqual(bits(y),bits(x))
    def test_silence_stays_silence(self):
        y=self.k.run(sine(4000,196,.4)+[0.0]*FS,params())
        self.assertTrue(all(v==0.0 for v in y[-FS//2:]))
if __name__=='__main__':unittest.main()
