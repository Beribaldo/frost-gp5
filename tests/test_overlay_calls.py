"""Optional linked-firmware regression: overlay modules must run from their pool copy; set FROST_OVERLAY_ELF.

A module is linked in flash and runs from a copy in the effect pool, so a PC-relative call to code outside the module
lands at the wrong address there (VERBITY2 as soon as it was chosen, DUALECHO and TAPE on a QUALITY change, 2026-12-18).
The scan needs only the ELF; the run needs Unicorn. No device access, no physical timing.
    FROST_OVERLAY_ELF=<stage>/build/audit/dsp.elf python -m unittest tests.test_overlay_calls
"""
import os
from pathlib import Path
import struct
import sys
import unittest

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools"))
from audit_gp5_layout import Elf   # noqa: E402

ELF = os.environ.get("FROST_OVERLAY_ELF")
SCRATCH = 0x60000000


def wide_branches(code, base):
    """(address, target) of every halfword pair that reads as a Thumb-2 BL or B.W (encodings T1 and T4)."""
    for at in range(0, len(code) - 3, 2):
        h1, h2 = struct.unpack_from("<HH", code, at)
        if h1 & 0xF800 != 0xF000 or h2 & 0x9000 != 0x9000:
            continue
        s, j1, j2 = h1 >> 10 & 1, h2 >> 13 & 1, h2 >> 11 & 1
        offset = (h1 & 0x3FF) << 12 | (h2 & 0x7FF) << 1 | (1 ^ j1 ^ s) << 23 | (1 ^ j2 ^ s) << 22
        yield base + at, base + at + 4 + offset - (s << 24)


class WideBranchTest(unittest.TestCase):
    def test_decoder(self):   # from a linked image: VERBITY2's memset call, and a jump forward and back
        self.assertEqual(list(wide_branches(bytes.fromhex("d6f7e8fd"), 0x2E858)), [(0x2E858, 0x542C)])
        self.assertEqual(list(wide_branches(bytes.fromhex("00f000b8"), 0x1000)), [(0x1000, 0x1004)])
        self.assertEqual(list(wide_branches(bytes.fromhex("fff7feff"), 0x1000)), [(0x1000, 0x1000)])
        self.assertEqual(list(wide_branches(bytes.fromhex("dff8041000bf"), 0x1000)), [])


@unittest.skipUnless(ELF, "set FROST_OVERLAY_ELF")
class OverlayCallsTest(unittest.TestCase):
    def test_modules_make_no_relative_call_outside_themselves(self):
        elf = Elf(ELF)
        table = next(s for s in elf.symbols if s["name"] == "frost_ovl_modules")
        rows = list(struct.iter_unpack("<IIII", elf.memory(table["address"], table["size"])))
        self.assertGreater(len(rows), 50)
        # a literal could read as a branch: count only those that hit a symbol exactly
        names = {s["address"] & ~1: s["name"] for s in elf.symbols if s["name"] and not s["name"].startswith("$")}
        found = [(kind, hex(at), names[to]) for kind, start, end, _entry in rows
                 for at, to in wide_branches(elf.memory(start, end - start), start)
                 if not start <= to < end and to in names]
        self.assertEqual(found, [], "(type, flash address, callee): call these through FROST_FAR or a frost_far_ pointer")

    def test_every_effect_runs_from_the_pool(self):
        try:
            from emulate_gp5_startup import Target
            import unicorn   # noqa: F401
        except ImportError:
            self.skipTest("needs Unicorn")

        def start():
            t = Target(ELF)
            t.uc.mem_map(SCRATCH, 0x4000)
            self.assertTrue(t.boot()["reached_audio_poll"])
            return t

        def call(t, name, *args):
            result = t.call(name, *args)
            if not result["returned"]:
                raise RuntimeError("%s stopped at pc %s: %s" % (name, result["pc"], result["error"]))
            return result["r0"]

        def play(t, blocks):
            for _ in range(blocks):
                call(t, "fw_process", SCRATCH + 0x1000, SCRATCH + 0x2000, SCRATCH + 0x3000)

        t, failed = start(), []
        chain = t.symbols["frost_chain"]["address"]
        wave = [(i * 7919 % 2001 - 1000) << 18 for i in range(64)]
        for kind in range(t.symbols["frost_load_cost"]["size"] // 4):
            step = "choosing it"
            try:
                t.uc.mem_write(SCRATCH, struct.pack("<18I", kind, *[255] * 8, *range(9)))
                t.uc.mem_write(SCRATCH + 0x1000, struct.pack("<64i", *wave))
                self.assertTrue(call(t, "frost_chain_request_route", chain, SCRATCH, SCRATCH + 36, 9), kind)
                for _ in range(64):
                    play(t, 1)
                    if not call(t, "frost_chain_transition", chain):
                        break
                else:
                    self.fail("route change to type %d never ended" % kind)
                self.assertEqual(struct.unpack("<I", t.uc.mem_read(chain, 4))[0], kind)
                call(t, "frost_chain_enable", chain, 0, 1)
                play(t, 24)
                for parameter in range(10):   # switches (QUALITY, MODE...) take both values; knobs just move
                    for value in (1.0, 0.0):
                        step = "parameter %d = %g" % (parameter, value)
                        t.uc.reg_write(t.arm.UC_ARM_REG_S0, struct.unpack("<I", struct.pack("<f", value))[0])
                        if call(t, "frost_chain_set", chain, 0, parameter):
                            play(t, 12)
            except RuntimeError as error:
                failed.append((kind, step, str(error)))
                t = start()   # the modeled processor is lost after a bad jump
        # 2026-12-20: tail delays beside owners run their ring parts (firmware.h FROST_OVL_RING_MODULES); both orders
        DD3, DM2, TAPE, PING, SHIMMER, LOFI, VERBITY2, DUCKVERB, CLEARCOAT = 17, 18, 42, 60, 68, 72, 73, 74, 75
        DELAY, FREEZE = 5, 70
        # and (option 2) a DUCKVERB on the reverb memory beside other delay-memory blocks
        for pair in ((CLEARCOAT, TAPE), (CLEARCOAT, DM2), (PING, CLEARCOAT), (DD3, CLEARCOAT), (SHIMMER, TAPE),
                     (LOFI, PING), (VERBITY2, DM2), (DUCKVERB, DD3), (DUCKVERB, FREEZE), (DELAY, DUCKVERB),
                     (DUCKVERB, CLEARCOAT, TAPE), (DUCKVERB, DUCKVERB)):
            step = "choosing it"
            try:
                t.uc.mem_write(SCRATCH, struct.pack("<18I", *pair, *[255] * (9 - len(pair)), *range(9)))
                t.uc.mem_write(SCRATCH + 0x1000, struct.pack("<64i", *wave))
                self.assertTrue(call(t, "frost_chain_request_route", chain, SCRATCH, SCRATCH + 36, 9), pair)
                for _ in range(64):
                    play(t, 1)
                    if not call(t, "frost_chain_transition", chain):
                        break
                else:
                    self.fail("route change to %s never ended" % (pair,))
                for slot in range(len(pair)):
                    call(t, "frost_chain_enable", chain, slot, 1)
                play(t, 48)
                for slot in range(len(pair)):
                    for parameter in range(10):
                        for value in (1.0, 0.0):
                            step = "slot %d parameter %d = %g" % (slot, parameter, value)
                            t.uc.reg_write(t.arm.UC_ARM_REG_S0, struct.unpack("<I", struct.pack("<f", value))[0])
                            if call(t, "frost_chain_set", chain, slot, parameter):
                                play(t, 6)
            except RuntimeError as error:
                failed.append((pair, step, str(error)))
                t = start()
        self.assertEqual(failed, [])


if __name__ == "__main__":
    unittest.main()
