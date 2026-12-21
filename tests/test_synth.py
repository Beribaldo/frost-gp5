"""SYNTH (111): the tracking mono synth, through the real registry and its block entry
(tests/new_effects_host.c). Host evidence only; the DSP cost in load_budget.h is an estimate until the
ARM emulator and the pedal measure it."""
import ctypes as ct,math,unittest
from new_effect_probe import FS,Probe,rms,sine,tone
WAVE,OCTAVE,CUTOFF,RESO,ENV,DECAY,GLIDE,MIX,LEVEL=range(9)
SQR,SAW,PULSE,SINE,TRI=0.,1.,2.,3.,4.
def note(f,n,a=.4,decay=2.):
    """A plucked string: fundamental and three harmonics, decaying."""
    return [a*math.exp(-i/FS*decay)*(math.sin(2*math.pi*f*i/FS)+.6*math.sin(4*math.pi*f*i/FS)+.4*math.sin(6*math.pi*f*i/FS)+.3*math.sin(8*math.pi*f*i/FS))/2.3 for i in range(n)]
def pitch(y,lo,hi):
    """The loudest frequency between lo and hi Hz, to 1 Hz (Hann-windowed DFT)."""
    best=max(range(int(lo),int(hi)+1),key=lambda f:tone(y,f));return best
class SynthTests(Probe,unittest.TestCase):
    TYPE=111;NAME='synth'
    OPEN={CUTOFF:100.,RESO:0.,ENV:0.}   # filter wide open, so the voice's own pitch shows
    SETS=[{},{WAVE:SQR,OCTAVE:0.,RESO:100.,GLIDE:50.},{WAVE:PULSE,OCTAVE:3.,DECAY:100.,MIX:50.,LEVEL:80.},{WAVE:SAW,OCTAVE:1.,GLIDE:100.},{WAVE:SINE,OCTAVE:2.,GLIDE:30.},{WAVE:TRI,OCTAVE:3.,RESO:80.}]
    def test_registry(self):
        self.check_registry(b'SYNTH',['WAVE','OCTAVE','CUTOFF','RESO','ENV','DECAY','GLIDE','MIX','LEVEL'],'PITCH',workspace=False)
        self.assertEqual(self.c.lib_parameter_count(self.TYPE),9)
    def test_block_equals_sample(self):
        for params in self.SETS:self.check_parity(params)
    def test_silence_stays_silence(self):
        self.assertEqual(self.render([0.]*FS),[0.]*FS)
    def test_mix_zero_level_50_is_the_input(self):
        x=note(196.,FS//2);self.assertEqual(self.render(x,{MIX:0.}),self.floats(x))
    def test_tracks_the_note(self):
        """SAW at OCTAVE 0 plays the note: low E, A, G, high E and the 17th fret of the high E."""
        for f in (82.41,110.,196.,329.63,880.):
            y=self.render(note(f,FS//2),{WAVE:SAW,**self.OPEN})[FS//8:FS//2]
            self.assertLess(abs(pitch(y,f*.9,f*1.1)-f),max(1.5,f*.005),f)
            self.assertGreater(tone(y,f),3*tone(y,f*1.5),f)   # the note, not a fifth or an octave error
    def test_bright_low_strings_and_quiet_high_notes(self):
        """The two detectors (effects/common/note_track.h): low strings picked near the bridge (2nd and 3rd
        harmonics strong, random phases) play their own note and not an octave and a fifth up, which a 400 Hz
        detector did for most of the note; a quiet note at the 22nd fret is still tracked."""
        import random
        def bright(f,n,a,seed,pos=.12):
            R=random.Random(seed);out=[0.]*n
            for k in range(1,60):
                fk=k*f*math.sqrt(1+1e-4*k*k)
                if fk>8000:break
                g=abs(math.sin(math.pi*k*pos))/k;w=2*math.pi*fk/FS;ph=R.uniform(0,2*math.pi)
                for i in range(n):out[i]+=g*math.exp(-i*k/FS)*math.sin(w*i+ph)
            m=max(abs(v) for v in out);return [a*v/m for v in out]
        for seed in (1,2,3):
            for f,start in ((82.41,FS//5),(110.,FS//40),(146.83,FS//40)):
                y=self.render(bright(f,FS//2,.4,seed),{WAVE:SAW,**self.OPEN})[start:FS//2]
                self.assertGreater(tone(y,f),2*tone(y,3*f),(seed,f))
        f=1174.66;y=self.render(note(f,FS//2,.03),{WAVE:SINE,**self.OPEN,LEVEL:100.})[FS//8:FS//2]
        self.assertLess(abs(pitch(y,f*.95,f*1.05)-f),6.)
    def test_octaves(self):
        f=220.
        for oct,mult in ((0.,.25),(1.,.5),(2.,1.),(3.,2.)):
            for wave in (SQR,SAW):
                y=self.render(note(f,FS//2),{WAVE:wave,OCTAVE:oct,**self.OPEN})[FS//8:FS//2]
                g=f*mult;self.assertLess(abs(pitch(y,g*.9,g*1.1)-g),2.,(oct,wave))
                self.assertGreater(tone(y,g),1.5*tone(y,g*2),(oct,wave))   # a saw's octave is half its fundamental, a square has none
    def test_follows_the_playing(self):
        """The voice takes the guitar's envelope: it fades with the string and is silent after it."""
        x=note(196.,FS)+[0.]*FS
        y=self.render(x,{WAVE:SAW,**self.OPEN})
        early,late,after=rms(y[FS//10:FS//5]),rms(y[4*FS//5:FS]),rms(y[3*FS//2:])
        self.assertGreater(early,2*late);self.assertLess(after,early/100)
    def test_env_opens_the_filter(self):
        """With a low CUTOFF, ENV 100 brings the upper harmonics in on a hard note; ENV 0 keeps them out."""
        x=note(110.,FS//2,.5)
        bright=self.render(x,{WAVE:SAW,CUTOFF:10.,ENV:100.})[FS//20:FS//5]
        dark=self.render(x,{WAVE:SAW,CUTOFF:10.,ENV:0.})[FS//20:FS//5]
        self.assertGreater(tone(bright,880.),4*tone(dark,880.))
    def test_glide_slides(self):
        """GLIDE 100 (300 ms): right after a jump from A2 to A3 the voice is still between the two."""
        x=note(110.,FS//2,decay=.5)+note(220.,FS//2,decay=.5)
        y=self.render(x,{WAVE:SAW,GLIDE:100.,**self.OPEN})
        mid=y[FS//2+FS//40:FS//2+FS//40+FS//20]
        self.assertLess(pitch(mid,100,240),205)
        y=self.render(x,{WAVE:SAW,GLIDE:0.,**self.OPEN})
        self.assertLess(abs(pitch(y[FS//2+FS//10:FS//2+FS//4],100,240)-220),3)
    def test_sine_and_triangle_are_pure(self):
        """SINE has almost nothing above the note; TRI has odd harmonics at about 1/9, 1/25 of it, no even ones."""
        f=220.;x=note(f,FS//2)
        y=self.render(x,{WAVE:SINE,**self.OPEN})[FS//8:FS//2]
        self.assertLess(abs(pitch(y,f*.9,f*1.1)-f),2.)
        for h in (2,3,4,5):self.assertLess(tone(y,f*h),tone(y,f)/50,h)
        y=self.render(x,{WAVE:TRI,**self.OPEN})[FS//8:FS//2]
        self.assertLess(abs(pitch(y,f*.9,f*1.1)-f),2.)
        r3=tone(y,3*f)/tone(y,f);self.assertTrue(1/14<r3<1/6,r3)
        self.assertLess(tone(y,2*f),tone(y,f)/30)
    def test_level_near_unity(self):
        """LEVEL 50, MIX 100, filter open: a medium note comes out within about 6 dB of the guitar."""
        x=note(196.,FS//2)
        for wave in (SQR,SAW,PULSE,SINE,TRI):
            y=self.render(x,{WAVE:wave,**self.OPEN})
            d=20*math.log10(rms(y[FS//10:FS//2])/rms(x[FS//10:FS//2]))
            self.assertLess(abs(d),6.,(wave,d))
if __name__=='__main__':unittest.main()
