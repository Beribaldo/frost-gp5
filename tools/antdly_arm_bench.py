"""ARM emulator cost of ANT DELAY (effects/antdly, prototype) against TAPE and SHIMMER, per 64-sample block.

Compiles tools/antdly_arm_bench.c with the firmware's arm-none-eabi-gcc flags, runs the settled block
entries in the Unicorn Cortex-M4 emulator (as tools/shimmer_arm_bench.py) and prints instructions
per block, the overlay module sizes and sizeof(FrostAntDelay) on the target. EMULATOR INSTRUCTION
COUNTS, not pedal cycles: TAPE's measured pedal cost (engine/load_budget.h, 28,200) scales them.

  <emu python> tools/antdly_arm_bench.py --toolchain <dir with arm-none-eabi-gcc>
"""
import argparse,struct,sys
from pathlib import Path
ROOT=Path(__file__).resolve().parents[1]
sys.path.insert(0,str(ROOT/'tools'))
import pitch_arm_bench as pab
TAPE_PEDAL=28200
SETTINGS=[('TAPE default',0,(350.,40.,30.,35.,40.,30.,0.,0.),None),
          ('SHIMMER default',1,(60.,50.,35.,50.,80.,0.),None),
          ('SHIMMER CLOUD HQ full',1,(100.,100.,100.,100.,100.,0.,1.,1.),None),
          ('ANT DELAY default',2,(),(110.,45.,0.,50.)),
          ('ANT DELAY full',2,(),(165.,100.,100.,100.)),
          ('SHIMMER CLOUD HQ + ANT DELAY',3,(100.,100.,100.,100.,100.,0.,1.,1.),(165.,100.,100.,100.))]
def compile_tree(tc,out):
    out.mkdir(parents=True,exist_ok=True);(out/'bench.ld').write_text(pab.LD)
    bench=pab.wsl_path(ROOT/'tools/antdly_arm_bench.c');inc=pab.wsl_path(ROOT)
    pab.tool(tc,'arm-none-eabi-gcc',pab.FLAGS+['-I'+inc,'-c',bench,'-o',pab.wsl_path(out/'bench.o')])
    pab.tool(tc,'arm-none-eabi-gcc',pab.FLAGS+['-I'+inc,'-T',pab.wsl_path(out/'bench.ld'),bench,'-lgcc','-o',pab.wsl_path(out/'bench.elf')])
    sizes={}
    for line in pab.tool(tc,'arm-none-eabi-objdump',['-h',pab.wsl_path(out/'bench.o')]).splitlines():
        f=line.split()
        if len(f)>3 and f[1].startswith('.ovl.'):
            m=f[1][5:].split('.')[0];sizes[m]=sizes.get(m,0)+int(f[2],16)
    return out/'bench.elf',sizes
def measure(elf,blocks=1400):
    e=pab.Emu(elf);res={}
    for name,k,p,q in SETTINGS:
        e.u.mem_write(e.sym['bench_p'],struct.pack('<8f',*(list(p)+[0.]*8)[:8]))
        if q:e.u.mem_write(e.sym['bench_q'],struct.pack('<4f',*q))
        e.call('bench_reset',k)
        counts=[(e.call('bench_fill',0 if b<20 else 2),e.call('bench_block',k))[1] for b in range(blocks)]
        s=counts[40:];res[name]=dict(mean=round(sum(s)/len(s)),p99=sorted(s)[int(.99*len(s))],max=max(s))
    res['_slap_bytes']=struct.unpack('<I',e.u.mem_read(e.sym['bench_slap_bytes'],4))[0]
    return res
def main():
    a=argparse.ArgumentParser(description=__doc__,formatter_class=argparse.RawDescriptionHelpFormatter)
    a.add_argument('--toolchain',required=True);o=a.parse_args()
    elf,sizes=compile_tree(o.toolchain,ROOT/'build/antdly/arm');r=measure(elf)
    t=r['TAPE default']['max']
    for name,_,_,_ in SETTINGS:
        print('%-26s instructions/block mean %6d  p99 %6d  max %6d  ~%6d cycles (x TAPE %d)'%(name,r[name]['mean'],r[name]['p99'],r[name]['max'],round(r[name]['max']/t*TAPE_PEDAL),TAPE_PEDAL))
    for m in sorted(sizes):print('overlay %-8s %5d bytes'%(m,sizes[m]))
    print('sizeof(FrostAntDelay) on the target: %d bytes (slot state union: 152)'%r['_slap_bytes'])
if __name__=='__main__':main()
