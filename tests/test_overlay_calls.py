"""tools/check_overlay_calls.py: no PC-relative branch may leave an overlay module (it runs from a copy)."""
import os
import shutil
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

ROOT=Path(__file__).resolve().parents[1]
sys.path.insert(0,str(ROOT/'tools'))
import check_overlay_calls as checker  # noqa: E402

def tool(*names):
    for name in names:
        found=shutil.which(name)
        if found:return found
    return None

CLANG=os.environ.get('CC') if os.environ.get('CC','').endswith('clang') else tool('clang')
LLD=tool('ld.lld')
ARM=['--target=thumbv7em-none-eabihf','-mcpu=cortex-m4','-mfloat-abi=hard','-mfpu=fpv4-sp-d16','-O2']   # not -ffreestanding: clang then keeps the loop; GCC makes memset either way

def can_build_arm():
    if not CLANG or not LLD:return False
    with tempfile.TemporaryDirectory() as d:
        src=Path(d)/'t.c';src.write_text('int f(int x){return x+1;}\n')
        return subprocess.run([CLANG,*ARM,'-c',str(src),'-o',str(Path(d)/'t.o')],capture_output=True).returncode==0

class Decoder(unittest.TestCase):
    def test_bl_targets(self):
        # BL +0 (F000 F800) and BL -4 (F7FF FFFE).
        self.assertEqual(list(checker.branches(bytes.fromhex('00f000f8'),0x100)),[(0x100,0x104,'bl')])
        self.assertEqual(list(checker.branches(bytes.fromhex('fff7feff'),0x100)),[(0x100,0x100,'bl')])
    def test_16_bit_branches_and_other_instructions(self):
        # B.N +0 (E000), BEQ +2 (D001), CBZ r0,+4 (B110), then a 32-bit LDR (F8D0 1004) that is no branch.
        found=list(checker.branches(bytes.fromhex('00e001d010b1d0f80410'),0x200))
        self.assertEqual(found,[(0x200,0x204,'b'),(0x202,0x208,'bcc'),(0x204,0x20c,'cbz')])

@unittest.skipUnless(can_build_arm(),'needs clang with the ARM target and ld.lld')
class LinkedImage(unittest.TestCase):
    """A small image laid out like the GP-5 one: resident code in FLASH, modules in XFLASH."""
    SOURCE=r'''
#define OVL(id) __attribute__((section(".ovl." #id),noinline))
void *memset(void *d,int c,unsigned n){unsigned char *p=d;while(n--)*p++=(unsigned char)c;return d;}
void __aeabi_memclr4(void *d,unsigned n){memset(d,0,n);}
void __aeabi_memclr(void *d,unsigned n){memset(d,0,n);}
float (*volatile far_helper)(float);
float helper(float x){return x*0.5f;}
OVL(bad) void bad_clear(unsigned *w,unsigned from,unsigned to){unsigned i;for(i=from;i<to;++i)w[i]=0u;}
OVL(good) float good_block(float *y,unsigned n){unsigned i;float s=0.0f;for(i=0;i<n;++i)s+=y[i];return far_helper(s);}
OVL(good) float good_sample(float x){float y=x;return good_block(&y,1u);}
int main(void){return 0;}
'''
    def build(self,d,extra=''):
        src=d/'m.c';src.write_text(self.SOURCE+extra);obj=d/'m.o';elf=d/'m.elf'
        subprocess.run([CLANG,*ARM,'-c',str(src),'-o',str(obj)],check=True)
        sections=''.join('  .ovl_%s : ALIGN(8) { __ovl_%s_start = .; KEEP(*(.ovl.%s)) . = ALIGN(4); __ovl_%s_end = .; } > XFLASH\n'%(i,i,i,i)
                         for i in ('bad','good'))
        (d/'m.ld').write_text('MEMORY {\n  FLASH (rx) : ORIGIN = 0x4400, LENGTH = 0xC000\n  XFLASH (rx) : ORIGIN = 0x14000, LENGTH = 0x55028\n'
                              '  RAM (rw) : ORIGIN = 0x20000000, LENGTH = 0x8000\n}\nSECTIONS {\n  .text : { *(.text*) *(.rodata*) } > FLASH\n'
                              +sections+'  .data : { *(.data*) *(.bss*) *(COMMON) } > RAM\n  /DISCARD/ : { *(.ARM.exidx*) }\n}\n')
        subprocess.run([LLD,'-T',str(d/'m.ld'),'-e','main','-o',str(elf),str(obj)],check=True)
        return elf
    def test_a_compiler_memset_in_a_module_is_found_and_a_pointer_call_is_not(self):
        with tempfile.TemporaryDirectory() as d:
            elf=self.build(Path(d))
            table,problems=checker.check(elf)
            self.assertEqual(sorted(table),['bad','good'])
            self.assertTrue(problems,'the zeroing loop became a memset call (clang -O2)')
            self.assertTrue(all(p.startswith('overlay bad:') for p in problems),problems)
            self.assertTrue(any('memclr' in p or 'memset' in p for p in problems),problems)
            self.assertEqual(checker.main([str(elf)]),1)
    def test_a_volatile_clear_stays_inside_its_module(self):
        fixed=self.SOURCE.replace('for(i=from;i<to;++i)w[i]=0u;','for(i=from;i<to;++i)((volatile unsigned *)w)[i]=0u;')
        with tempfile.TemporaryDirectory() as d:
            src=Path(d)
            saved=self.SOURCE
            try:
                self.SOURCE=fixed;elf=self.build(src)
            finally:
                self.SOURCE=saved
            self.assertEqual(checker.check(elf)[1],[])
            self.assertEqual(checker.main([str(elf)]),0)

class BuildHook(unittest.TestCase):
    def test_overlay_builds_run_the_check(self):
        text=(ROOT/'tools/prepare_gp5.py').read_text(encoding='utf-8')
        self.assertIn('check_overlay_calls.py',text)
        self.assertIn("for name in ('check_overlay_calls.py','audit_gp5_layout.py')",text)

if __name__=='__main__':
    unittest.main()
