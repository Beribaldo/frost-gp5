"""Host simulation of the controller delay using the shared SPI audio link."""
import ctypes as ct
import math
import os
from pathlib import Path
import sys
import unittest

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT/'tools'))
from host import build

BLOCK = ct.c_float * 64
ROUTE = ct.c_uint * 6
DELAY, IR, DD3, PING, SHIMMER, DUCKVERB, DUALECHO, ANTDLY, EMPTY = 5, 3, 17, 60, 68, 74, 80, 109, 255


class ControllerDelayTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        suffix = '.dll' if os.name == 'nt' else '.so'
        cls.c = ct.CDLL(str(build(ROOT/'build'/('controller_delay'+suffix),
            ROOT/'tests/ir_link_host.c', includes=[ROOT/'tests/stubs'],
            flags=['-DFROST_CONTROLLER_DELAY=1', '-DFROST_USB_AUDIO=1', '-Wno-misleading-indentation'])))
        cls.c.ln_parameter.argtypes = [ct.c_uint, ct.c_uint, ct.c_float]
        cls.c.ln_block.argtypes = [ct.POINTER(ct.c_float), ct.POINTER(ct.c_float)]
        cls.c.ln_route.argtypes = [ct.POINTER(ct.c_uint)]
        cls.c.ln_pitch.restype = ct.c_float
        cls.c.ln_clarity.restype = ct.c_float
        cls.c.ln_side.restype = ct.c_float

    def blocks(self, count, impulse=0.0):
        out = []
        for i in range(count):
            x = BLOCK(impulse if i == 0 else 0.0)
            y = BLOCK()
            self.assertEqual(self.c.ln_block(x, y), 1)
            out.extend(y)
        return out

    def setup_delay(self, with_ir=False):
        self.c.ln_init(3 if with_ir else 2)
        slot = int(with_ir)
        self.assertEqual(self.c.ln_type(slot), DELAY)
        for parameter, value in enumerate((10., 0.5, 0.5)):
            self.assertEqual(self.c.ln_parameter(slot, parameter, value), 1)
        self.blocks(400)

    def test_dry_is_immediate_and_feedback_stays_on_controller(self):
        self.setup_delay()
        y = self.blocks(21, 0.5)
        self.assertAlmostEqual(y[0], 0.25, places=4)
        # 10 ms is 441 samples. Transport adds 128 samples once, so the
        # echoes remain 441 samples apart even though each arrives later.
        self.assertAlmostEqual(y[441+128], 0.25, places=4)
        self.assertAlmostEqual(y[882+128], 0.125, places=4)
        self.assertLess(max(abs(v) for v in y[1:441+128]), 0.0001)

    def test_one_ir_and_usb_can_share_delay_frames(self):
        self.setup_delay(with_ir=True)
        self.c.ln_media_play(0x00020001)
        y = self.blocks(20, 0.5)
        self.assertEqual(self.c.ln_remote(), 1)
        self.assertAlmostEqual(y[0], 0.0, places=5)
        self.assertGreater(abs(y[128]), 0.1)
        self.assertGreater(abs(y[441+256]), 0.1)
        self.assertEqual(self.c.ln_media_received(0), 0x00020001)

    def test_shared_workspace_and_link_limits(self):
        self.setup_delay(with_ir=True)
        self.assertEqual(self.c.ln_route(ROUTE(IR, DELAY, IR, EMPTY, EMPTY, EMPTY)), 0)
        self.assertEqual(self.c.ln_route(ROUTE(DD3, DELAY, EMPTY, EMPTY, EMPTY, EMPTY)), 0)
        self.assertEqual(self.c.ln_type(1), DELAY)

    def test_controller_profile_rejects_unsupported_shared_ring_routes(self):
        self.setup_delay()
        for a,b in ((SHIMMER, DD3), (DUCKVERB, DUALECHO), (SHIMMER, ANTDLY), (ANTDLY, EMPTY)):
            with self.subTest(a=a,b=b):
                self.assertEqual(self.c.ln_route(ROUTE(a, b, EMPTY, EMPTY, EMPTY, EMPTY)), 0)
        self.assertEqual(self.c.ln_type(0), DELAY)

    def test_all_delay_workspace_effects_render_on_the_controller(self):
        types = [effect for effect in range(127) if self.c.ln_delay_type(effect)]
        self.assertGreaterEqual(len(types), 16)
        self.c.ln_init(2)
        self.blocks(400)
        for effect in types:
            with self.subTest(effect=effect):
                self.assertEqual(self.c.ln_route(ROUTE(effect, EMPTY, EMPTY, EMPTY, EMPTY, EMPTY)), 1)
                self.blocks(16)
                self.assertEqual(self.c.ln_enable(0, 1), 1)
                self.blocks(60, 0.25)
                self.assertEqual(self.c.ln_delay_peer_type(), effect)

    def test_ping_pong_preserves_dry_and_returns_stereo_echo(self):
        self.c.ln_init(2)
        self.blocks(400)
        self.assertEqual(self.c.ln_route(ROUTE(PING, EMPTY, EMPTY, EMPTY, EMPTY, EMPTY)), 1)
        self.blocks(16)
        self.c.ln_stereo()
        self.assertEqual(self.c.ln_enable(0, 1), 1)
        for index, value in enumerate((20., 30., 60., 100., 0.)):
            self.assertEqual(self.c.ln_parameter(0, index, value), 1)
        self.blocks(120)
        peak = 0.0
        for block in range(40):
            y = BLOCK()
            self.assertEqual(self.c.ln_block(BLOCK(0.5 if not block else 0.0), y), 1)
            if not block:
                self.assertAlmostEqual(y[0], 0.5, places=5)
            peak = max(peak, *(abs(self.c.ln_side(i)) for i in range(64)))
        self.assertGreater(peak, 0.01)

    def test_tuner_mutes_and_releases_the_same_workspace(self):
        self.setup_delay()
        self.blocks(1, 0.5)
        self.c.ln_tune(1)
        pitch = 0.0
        for block in range(160):
            x = BLOCK(*(0.2*math.sin(2*math.pi*110*(block*64+i)/44100) for i in range(64)))
            y = BLOCK()
            self.assertEqual(self.c.ln_block(x, y), 1)
            self.assertFalse(any(y))
            pitch = self.c.ln_pitch()
        self.assertAlmostEqual(pitch, 110.0, delta=0.2)
        self.assertGreater(self.c.ln_clarity(), 0.95)
        self.c.ln_tune(0)
        self.assertLess(max(abs(y) for y in self.blocks(100)), 0.0001)
        self.assertAlmostEqual(self.blocks(14, 0.5)[441+128], 0.25, places=4)

    def test_delay_uses_stream_zero_when_an_ir_stays_on_stream_one(self):
        self.c.ln_init(1)
        self.blocks(400)
        self.assertEqual(self.c.ln_route(ROUTE(DELAY, IR, EMPTY, EMPTY, EMPTY, EMPTY)), 1)
        self.blocks(20)
        self.assertEqual(self.c.ln_type(0), DELAY)
        self.assertEqual(self.c.ln_type(1), IR)
        self.assertEqual(self.c.ln_enable(0, 1), 1)
        for parameter, value in enumerate((10., 0.5, 0.5)):
            self.assertEqual(self.c.ln_parameter(0, parameter, value), 1)
        self.blocks(800)
        y = self.blocks(20, 0.5)
        self.assertGreater(abs(y[128]), 0.1)
        self.assertGreater(abs(y[441+256]), 0.1)

    def test_link_loss_returns_dry_and_discards_the_old_echo(self):
        self.setup_delay()
        self.blocks(1, 0.5)
        self.c.ln_set(0, 0, 0)
        self.blocks(85)
        y = self.blocks(1, 0.3)
        self.assertAlmostEqual(y[0], 0.3, places=5)
        self.c.ln_set(0, 1, 0)
        self.assertLess(max(abs(v) for v in self.blocks(130)), 0.0001)

    def test_cut_bypass_discards_the_echo_before_the_next_block(self):
        self.setup_delay()
        self.assertEqual(self.c.ln_policy(0, 1), 1)
        self.blocks(20)
        self.blocks(1, 0.5)
        self.assertEqual(self.c.ln_enable(0, 0), 1)
        self.blocks(2)
        self.assertEqual(self.c.ln_enable(0, 1), 1)
        self.assertLess(max(abs(v) for v in self.blocks(20)), 0.0001)
