"""Offline check of a linked GP-5 DSP ELF: overlay modules make no PC-relative branch out of themselves.

An overlay module (FROST_OVL, section .ovl_<id>) is linked in dsp-data flash and runs from a copy in the LARGE
pool, at another address. A PC-relative branch (BL, B, B<cond>, CBZ) whose target lies outside the module lands
at a wrong address once the module runs from the pool: the DSP jumps into nothing and hangs (VERBITY2 calling
memset, 2026-12-19). Calls out of a module must go through a pointer (engine/overlay_far_on.h). The usual source
is a call the compiler adds itself: a zeroing or copying loop or a struct initializer turned into memset/memcpy,
a static helper it did not inline, or a libgcc helper (64-bit division, double maths).

    python tools/check_overlay_calls.py build/audit/dsp.elf

Exit status 1 and one line per branch when any is found. Never accesses hardware.
"""
import argparse
import re
import struct
import sys
from pathlib import Path

sys.path.insert(0,str(Path(__file__).resolve().parent))
from audit_gp5_layout import Elf  # noqa: E402

def _sign(value,bits):
    return value-(1<<bits) if value&(1<<(bits-1)) else value

def branches(code,base):
    """(address, target, kind) for each PC-relative branch in Thumb code `code` linked at `base`."""
    i=0
    while i+2<=len(code):
        a=base+i;h1=struct.unpack_from('<H',code,i)[0]
        if (h1&0xF800) in (0xE800,0xF000,0xF800):
            if i+4>len(code):break
            h2=struct.unpack_from('<H',code,i+2)[0]
            if (h1&0xF800)==0xF000 and h2&0x8000:
                s=(h1>>10)&1;j1=(h2>>13)&1;j2=(h2>>11)&1;op=h2&0xD000
                if op in (0xD000,0x9000,0xC000):
                    i1=1-(j1^s);i2=1-(j2^s)
                    imm=_sign((s<<24)|(i1<<23)|(i2<<22)|((h1&0x3FF)<<12)|((h2&0x7FF)<<1),25)
                    if op==0xC000:yield a,((a+4)&~3)+imm,'blx'
                    else:yield a,a+4+imm,'bl' if op==0xD000 else 'b.w'
                elif op==0x8000 and ((h1>>6)&0xF)<0xE:
                    imm=_sign((s<<20)|(j2<<19)|(j1<<18)|((h1&0x3F)<<12)|((h2&0x7FF)<<1),21)
                    yield a,a+4+imm,'bcc.w'
            i+=4;continue
        if (h1&0xF000)==0xD000 and ((h1>>8)&0xF)<0xE:yield a,a+4+_sign((h1&0xFF)<<1,9),'bcc'
        elif (h1&0xF800)==0xE000:yield a,a+4+_sign((h1&0x7FF)<<1,12),'b'
        elif (h1&0xF500)==0xB100:yield a,a+4+((((h1>>9)&1)<<6)|(((h1>>3)&0x1F)<<1)),'cbz'
        i+=2

def modules(elf):
    """{module id: (start, end)} from the linker's __ovl_<id>_start / __ovl_<id>_end symbols."""
    found={}
    for s in elf.symbols:
        m=re.fullmatch(r'__ovl_(\w+)_(start|end)',s['name'])
        if m:found.setdefault(m.group(1),{})[m.group(2)]=s['address']
    return {k:(v['start'],v['end']) for k,v in found.items() if 'start' in v and 'end' in v and v['end']>v['start']}

def thumb_ranges(elf,start,end):
    """Code ranges of [start, end) by the ARM mapping symbols ($t code, $d literal pool)."""
    marks=sorted({(s['address'],s['name'].split('.')[0]) for s in elf.mappings if start<=s['address']<end})
    if not marks or marks[0][0]>start:marks.insert(0,(start,'$t'))
    for (a,kind),nxt in zip(marks,marks[1:]+[(end,None)]):
        if kind=='$t' and nxt[0]>a:yield a,nxt[0]

def name_at(elf,address):
    best=None
    for f in elf.functions:
        if f['address']<=address<f['address']+f['size']:return f['name']
        if f['address']<=address and (best is None or f['address']>best['address']):best=f
    return (best['name']+'+'+hex(address-best['address'])) if best else hex(address)

def check(path):
    elf=Elf(path);problems=[];table=modules(elf)
    for module,(start,end) in sorted(table.items()):
        for a,b in thumb_ranges(elf,start,end):
            for at,target,kind in branches(elf.memory(a,b-a),a):
                if not start<=target<end:
                    problems.append(f'overlay {module}: {kind} at {at:#x} in {name_at(elf,at)} -> {target:#x} ({name_at(elf,target)}), outside the module')
    return table,problems

def main(argv=None):
    ap=argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument('elf',type=Path)
    a=ap.parse_args(argv)
    table,problems=check(a.elf)
    if not table:
        print('No overlay modules (__ovl_<id>_start/_end) in '+str(a.elf),file=sys.stderr);return 2
    for p in problems:print(p)
    print(f'{len(table)} overlay modules, {len(problems)} branches out of a module',file=sys.stderr)
    return 1 if problems else 0

if __name__=='__main__':
    sys.exit(main())
