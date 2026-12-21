"""2026-12-20 (ring parts, effects/delay/delay.h FROST_RING_PARTS): on the pedal BBD, TAPE, PING and CLEARCOAT
have a small kernel (the code size of before tail delays) and a ring part with the tail path, loaded only
while a tail delay shares the ring with an owner (firmware/dsp/overlay_plan.h). A block with its own ring must sound the
same with either: this host build runs the small kernels (FROST_RING_PARTS_TEST) and compares them, block by block, with
the usual host kernels, which have the tail path and which tests/test_ring_tail.py checks."""
import ctypes as ct,os,random,sys,unittest
from pathlib import Path
ROOT=Path(__file__).resolve().parents[1]
sys.path[:0]=[str(ROOT/'tools'),str(ROOT/'tests')]
from host import build
BBD,TAPE,PING,VERBITY2,CLEARCOAT,DIGI=18,42,60,73,75,17
SR=44100

class RingPartsTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        ext='.dll' if os.name=='nt' else '.so'
        cls.small=ct.CDLL(str(build(ROOT/('build/ring_parts_small'+ext),ROOT/'tests/chain_host.c',flags=['-DFROST_RING_PARTS_TEST=1'])))
        cls.full=ct.CDLL(str(build(ROOT/('build/ring_parts_full'+ext),ROOT/'tests/chain_host.c')))
        for c in (cls.small,cls.full):
            c.chain_set.argtypes=[ct.c_uint,ct.c_uint,ct.c_float];c.chain_parameter_bound.restype=ct.c_float
    def play(self,c,t,vals,x):
        c.chain_init();a=(ct.c_uint*1)(t);self.assertEqual(c.chain_configure(a,1),1);self.assertEqual(c.chain_enable(0,1),1)
        for p,v in vals.items():
            if c.chain_set(0,p,v)!=1:self.assertEqual(c.chain_set(0,p,float(round(v))),1)
        X=(ct.c_float*64)();Y=(ct.c_float*64)();out=[]
        for b in range(0,len(x),64):
            for i in range(64):X[i]=x[b+i] if b+i<len(x) else 0.0
            self.assertEqual(c.chain_process_block(X,Y,64),1);out+=list(Y)
        return out
    def test_small_kernels_sound_the_same(self):
        rnd=random.Random(5);x=[(rnd.random()-0.5)*0.6*((i//11025)%2==0)+(0.9 if i%9000==0 else 0.0) for i in range(SR*2)]
        for t in (BBD,TAPE,PING,CLEARCOAT,DIGI,VERBITY2):
            n=self.full.chain_parameter_count(t)
            for trial in range(4):
                r=random.Random(100*t+trial)
                vals={p:(self.full.chain_parameter_bound(t,p,2) if not trial else
                         self.full.chain_parameter_bound(t,p,0)+(self.full.chain_parameter_bound(t,p,1)-self.full.chain_parameter_bound(t,p,0))*r.random())
                      for p in range(n)}
                with self.subTest(type=t,trial=trial):
                    self.assertEqual(self.play(self.small,t,vals,x),self.play(self.full,t,vals,x))

if __name__=='__main__':unittest.main()
