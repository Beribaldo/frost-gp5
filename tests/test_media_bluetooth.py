"""Bounded BLE stop/resume, queue reset and interrupt-state preservation."""
import ctypes as ct
import os
from pathlib import Path
import sys
import unittest
ROOT=Path(__file__).resolve().parents[1]
sys.path.insert(0,str(ROOT/'tools'))
from host import build
class BluetoothDriverTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.lib=ct.CDLL(str(build(ROOT/('build/media_bluetooth.dll' if os.name=='nt' else 'build/media_bluetooth.so'),ROOT/'tests/media_bluetooth_host.c')))
    def values(self):return [self.lib.get(i) for i in range(14)]
    def test_disable_connected_clears_queues_and_events(self):
        c=self.lib;c.init(1,2,1);c.enable(0);v=self.values()
        self.assertEqual(v,[0,1,0x16,1,0,0,0,1,0,0,0,0,0,0])
        c.enable(0);self.assertEqual(self.values(),v)
    def test_resume_advertising_and_preserve_masked_interrupts(self):
        c=self.lib;c.init(1,1,0);c.enable(0);c.enable(1)
        self.assertEqual(self.values(),[1,0,0,0,1,1,1,2,0,1,0,256,0x33A,0])
        before=self.values();c.enable(1);self.assertEqual(self.values(),before)
    def test_uninitialized_or_failed_radio_does_not_touch_registers(self):
        c=self.lib;c.init(0,0,1);before=self.values();c.enable(1);c.enable(0)
        self.assertEqual(self.values(),before)
class ConnectionIntervalTests(unittest.TestCase):
    """frost_ble_ask_interval: one Connection Parameter Update Request per connection, 1.5 s after it starts."""
    @classmethod
    def setUpClass(cls):
        cls.lib=BluetoothDriverTests.lib if hasattr(BluetoothDriverTests,'lib') else ct.CDLL(str(build(ROOT/('build/media_bluetooth.dll' if os.name=='nt' else 'build/media_bluetooth.so'),ROOT/'tests/media_bluetooth_host.c')))
    def setUp(self):
        c=self.lib;c.conn(0,0,0);c.ask(0);c.l2cap_reset()   # OFF: forget the last connection
    def sent(self):return self.lib.l2cap(0)
    def test_asks_once_after_the_wait_on_a_slow_connection(self):
        c=self.lib;c.conn(2,1,72)                     # connected, 45 ms = 72 slots of 625 us (Android's own pick)
        c.ask(1000);c.ask(2499);self.assertEqual(self.sent(),0)   # the 1.5 s wait runs from the first call
        c.ask(2500);self.assertEqual(self.sent(),1)
        self.assertEqual((c.l2cap(1),c.l2cap(2)),(5,12))           # LE signaling channel, 12 bytes
        self.assertEqual([c.l2cap(3+i) for i in range(12)],[0x12,0x01,8,0,6,0,12,0,0,0,0xF4,0x01])
        c.ask(9000);self.assertEqual(self.sent(),1)                # once per connection
    def test_a_new_connection_asks_again(self):
        c=self.lib;c.conn(2,1,72);c.ask(0);c.ask(1500);self.assertEqual(self.sent(),1)
        c.conn(2,2,72);c.ask(2000);self.assertEqual(self.sent(),1);c.ask(3500);self.assertEqual(self.sent(),2)
    def test_a_fast_connection_is_left_alone(self):
        c=self.lib;c.conn(2,1,24);c.ask(0);c.ask(5000)             # 24 slots = 15 ms: already fast enough
        self.assertEqual(self.sent(),0)
    def test_a_rejection_asks_once_more_for_15_ms(self):
        c=self.lib;c.conn(2,1,48);c.ask(0);c.ask(1500);self.assertEqual(self.sent(),1)   # an iPhone: 30 ms
        c.ask(1600);self.assertEqual(self.sent(),1)                # no answer yet: wait
        c.answer(0x81);c.ask(1700);self.assertEqual(self.sent(),2) # rejected: 15..15 ms, Apple's minimum
        self.assertEqual([c.l2cap(3+i) for i in range(12)],[0x12,0x02,8,0,12,0,12,0,0,0,0xF4,0x01])
        self.assertEqual(c.retried(),1)
        c.answer(0x81);c.ask(1800);self.assertEqual(self.sent(),2) # rejected again: give up on this connection
    def test_an_accepted_request_is_not_repeated(self):
        c=self.lib;c.conn(2,1,72);c.ask(0);c.ask(1500);c.answer(0x80);c.ask(1600)
        self.assertEqual(self.sent(),1);self.assertEqual(c.retried(),0)
    def test_a_new_connection_clears_the_retry(self):
        c=self.lib;c.conn(2,1,48);c.ask(0);c.ask(1500);c.answer(0x81);c.ask(1600);self.assertEqual(self.sent(),2)
        c.conn(2,2,48);c.ask(2000);self.assertEqual(c.retried(),0)
        c.ask(3500);self.assertEqual(self.sent(),3)
        self.assertEqual(c.l2cap(4),0x01)                          # the first request again, 7.5..15 ms
    def test_not_connected_sends_nothing(self):
        c=self.lib;c.conn(1,1,72);c.ask(0);c.ask(5000);self.assertEqual(self.sent(),0)
class NewConnectionTests(unittest.TestCase):
    """frost_ble_conn_fresh: what the last connection left half done is not carried into the next one."""
    @classmethod
    def setUpClass(cls):
        cls.lib=BluetoothDriverTests.lib if hasattr(BluetoothDriverTests,'lib') else ct.CDLL(str(build(ROOT/('build/media_bluetooth.dll' if os.name=='nt' else 'build/media_bluetooth.so'),ROOT/'tests/media_bluetooth_host.c')))   # one copy: Windows cannot rebuild a loaded DLL
    def test_half_built_reply_and_messages_are_dropped(self):
        c=self.lib;c.stale();c.fresh()
        self.assertEqual([c.parser(i) for i in range(5)],[0,0,0,0,0])
    def test_queued_events_and_notifications_are_kept(self):
        c=self.lib;c.stale();c.fresh()
        self.assertEqual([c.parser(i) for i in range(5,8)],[3,1,1])
if __name__=='__main__':unittest.main()
