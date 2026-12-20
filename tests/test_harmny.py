"""HARMNY (115): the diatonic harmonizer, through the real registry and its block entry
(tests/new_effects_host.c). Host evidence only; the DSP cost in load_budget.h is an estimate until the
pedal measures it."""
import ctypes as ct,math,unittest
from new_effect_probe import FS,Probe,rms,tone
KEY,SCALE,VOICE,TRACK,MIX,LEVEL=range(6)
MAJ,MIN,DORIAN,MIXO,PENTA=map(float,range(5))
THIRD_UP,FIFTH_UP,SIXTH_UP,OCT_UP,THIRD_DN,OCT_DN=map(float,range(6))
C,D,E,A=0.,2.,4.,9.
def hz(m):return 440*2**((m-69)/12)
def note(f,n,a=.3):
    return [a*math.exp(-1.5*i/FS)*(math.sin(2*math.pi*f*i/FS)+.5*math.sin(4*math.pi*f*i/FS)) for i in range(n)]
def peak(y,lo,hi):return max(range(int(lo),int(hi)+1),key=lambda f:tone(y,f))
class HarmnyTests(Probe,unittest.TestCase):
    TYPE=115;NAME='harmny'
    SETS=[{},{VOICE:OCT_DN,MIX:100.},{VOICE:OCT_UP,TRACK:100.,KEY:A,SCALE:MIN},{VOICE:THIRD_DN,SCALE:PENTA,LEVEL:70.}]
    def harmony(self,m,params):
        """The harmony alone (MIX 100) of MIDI note m, after the tracker and the splicer settle."""
        y=self.render(note(hz(m),FS),{MIX:100.,**params});return y[FS//3:5*FS//6]
    def check(self,m,want,params):
        g=hz(want);y=self.harmony(m,params)
        self.assertLess(abs(peak(y,g*.96,g*1.04)-g),max(2.,g*.008),(m,want,params))
        if (want-m)%12:self.assertGreater(tone(y,g),2*tone(y,hz(m)),(m,want,params))   # an octave voice shares its harmonics with the note
    def test_registry(self):
        self.check_registry(b'HARMNY',['KEY','SCALE','VOICE','TRACK','MIX','LEVEL'],'PITCH',workspace=True)
        self.assertEqual(self.c.lib_parameter_count(self.TYPE),6)
    def test_block_equals_sample(self):
        for params in self.SETS:self.check_parity(params)
    def test_mix_zero_is_the_input(self):
        x=note(196.,FS//2);self.assertEqual(self.render(x,{MIX:0.}),self.floats(x))
    def test_silence_stays_silence(self):
        self.assertEqual(self.render([0.]*FS),[0.]*FS)
    def test_thirds_follow_the_scale(self):
        """C major, 3RD UP: C4 gets E4 (a major third), D4 gets F4 (a minor third), E4 gets G4, B3 gets D4."""
        for m,want in ((60,64),(62,65),(64,67),(59,62)):self.check(m,want,{KEY:C,SCALE:MAJ,VOICE:THIRD_UP})
    def test_other_voices(self):
        self.check(57,64,{KEY:C,SCALE:MAJ,VOICE:FIFTH_UP})     # A3 -> E4
        self.check(57,65,{KEY:C,SCALE:MAJ,VOICE:SIXTH_UP})     # A3 -> F4
        self.check(57,69,{KEY:C,SCALE:MAJ,VOICE:OCT_UP})       # A3 -> A4
        self.check(57,45,{KEY:C,SCALE:MAJ,VOICE:OCT_DN})       # A3 -> A2
        self.check(64,60,{KEY:C,SCALE:MAJ,VOICE:THIRD_DN})     # E4 -> C4
    def test_key_and_other_scales(self):
        self.check(66,69,{KEY:D,SCALE:MAJ,VOICE:THIRD_UP})     # D major: F#4 -> A4
        self.check(57,60,{KEY:A,SCALE:MIN,VOICE:THIRD_UP})     # A minor: A3 -> C4
        self.check(62,65,{KEY:D,SCALE:DORIAN,VOICE:THIRD_UP})  # D dorian: D4 -> F4
        self.check(67,72,{KEY:C,SCALE:PENTA,VOICE:THIRD_UP})   # C pentatonic (C D E G A): G4, two steps up -> C5
    def test_a_note_outside_the_scale_takes_the_interval_below(self):
        self.check(61,65,{KEY:C,SCALE:MAJ,VOICE:THIRD_UP})     # C#4 takes C's major third: F4
    def test_follows_a_melody(self):
        """C4 then E4 then A3, half a second each, 3RD UP in C major: E4, then G4, then C4."""
        x=note(hz(60),FS//2)+note(hz(64),FS//2)+note(hz(57),FS//2)
        y=self.render(x,{MIX:100.,KEY:C,SCALE:MAJ,VOICE:THIRD_UP})
        for k,want in ((0,64),(1,67),(2,60)):
            seg=y[k*FS//2+FS//8:(k+1)*FS//2];g=hz(want)
            self.assertLess(abs(peak(seg,g*.96,g*1.04)-g),max(2.,g*.01),(k,want))
    def test_level_follows_the_guitar(self):
        x=note(196.,FS)
        for v in (THIRD_UP,OCT_DN):
            y=self.render(x,{VOICE:v,MIX:100.})
            d=20*math.log10(rms(y[FS//3:5*FS//6])/rms(x[FS//3:5*FS//6]))
            self.assertLess(abs(d),3.,(v,d))
if __name__=='__main__':unittest.main()
