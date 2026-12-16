"""Preset CTL assignments through real PARA/foot gestures and simulated flash."""
import ctypes as ct
import os
from pathlib import Path
import sys
import unittest
ROOT=Path(__file__).resolve().parents[1]
sys.path[:0]=[str(ROOT/'tools'),str(ROOT/'tests')]
from host import build
import settings_nav as N

class CtlTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.lib=ct.CDLL(str(build(ROOT/('build/ctl.dll' if os.name=='nt' else 'build/ctl.so'),ROOT/'tests/slot_editor_host.c',includes=[ROOT/'tests/stubs'])))
        N.open_on_first_row(cls.lib)
    def setUp(self):
        self.lib.ge_init();self.settle();self.lib.ge_paint();self.settle()
    def settle(self):
        c=self.lib;stable=0
        for _ in range(400):
            c.ge_pump(1)
            stable=stable+1 if c.ge_ready() else 0
            if stable>=6:return
        self.fail('controller did not settle')
    def select(self,slot):
        c=self.lib
        for _ in range(16):   # up to one turn per block (nine on a nine-slot pedal)
            if c.ge_selected()==slot:return
            c.ge_turn(1)
        self.fail('slot not found')
    def assign(self,slot,on=1):
        c=self.lib;self.select(slot);c.ge_press()
        c.ge_turn(c.ge_row_total()-3);self.assertEqual(c.ge_row_kind(c.ge_parameter()),7)   # CTL, then ON/OFF, BACK
        c.ge_press();c.ge_turn(on-((c.ge_ctl_mask()>>slot)&1));self.assertEqual(c.ge_paint(),0)
        c.ge_press();c.ge_foot();self.settle()
    def mode(self,on=1,tap=False,home=None):
        c=self.lib;c.ge_long_press()
        if tap:N.set_value(c,N.TAP_TEMPO,1)
        N.set_value(c,N.FOOTSWITCH,on-c.ge_ctl_mode())   # before HOME: STOMP hides the row
        if home is not None:N.set_value(c,N.HOME,home)
        N.leave(c);self.settle()
    def states(self):return [self.lib.ge_actual_enabled(i) for i in range(6)]
    def test_default_selected_and_empty_ctl_group(self):
        c=self.lib;self.assertEqual(c.ge_ctl_mask(),0);self.assertEqual(c.ge_ctl_mode(),0)
        before=self.states();c.ge_foot();self.settle();self.assertEqual(self.states(),[v^(i==1) for i,v in enumerate(before)])
        self.mode();before=self.states();c.ge_foot();self.settle();self.assertEqual(self.states(),before)
    def test_mixed_states_toggle_individually_and_unassigned_stay(self):
        c=self.lib;self.assign(0);self.assign(1)
        self.select(1);c.ge_foot();self.settle();before=self.states()
        self.assertEqual(before[:2],[1,0]);self.select(3);self.mode()
        c.ge_foot();self.settle();self.assertEqual(self.states(),[v^(i in (0,1)) for i,v in enumerate(before)])
        c.ge_foot();self.settle();self.assertEqual(self.states(),before)
        self.assertEqual(c.ge_ctl_mask(),3)
    def test_hold_tuner_does_not_toggle_ctl_and_bounce_toggles_once(self):
        c=self.lib;self.assign(0);self.assign(2);self.mode();before=self.states()
        c.ge_foot_hold();self.settle();self.assertEqual(c.ge_view(),14);self.assertEqual(self.states(),before)
        c.ge_foot();self.settle();self.assertEqual(c.ge_view(),0)
        for down,ms in [(1,60),(0,3),(1,3),(0,3),(1,3),(0,80)]:c.ge_foot_edge(down,ms)
        c.ge_tick_draw();self.settle();self.assertEqual(self.states(),[v^(i in (0,2)) for i,v in enumerate(before)])
    def test_assignments_saved_per_patch_and_recalled_after_reboot(self):
        c=self.lib;self.assign(0);self.assign(2);self.mode()
        self.assertEqual(c.ge_flash_save(0),1);self.settle()
        self.assign(0,0);self.assign(1)
        self.assertEqual(c.ge_flash_save(1),1);self.settle();self.assertEqual(c.ge_ctl_mask(),6)
        self.assertEqual(c.ge_flash_load(0),1);self.settle();self.assertEqual(c.ge_ctl_mask(),5)
        self.assertEqual(c.ge_flash_load(1),1);self.settle();self.assertEqual(c.ge_ctl_mask(),6)
        c.ge_reboot();self.settle();c.ge_paint();self.settle()
        self.assertEqual(c.ge_ctl_mode(),1);self.assertEqual(c.ge_ctl_mask(),6)
    def test_large_chain_in_ctl_mode_steps_only_through_the_ctl_group(self):
        """2026-12-05: LARGE chain + CTL mode shows (and PARA visits) only the CTL blocks and the LIST screen."""
        c=self.lib;self.assign(0);self.assign(2);c.ge_long_press();N.set_value(c,N.CHAIN,1);N.leave(c);self.settle();self.mode()
        self.assertEqual(c.ge_chain_size(),2);self.assertEqual(c.ge_view(),0)
        seen=[]
        for _ in range(6):
            c.ge_turn(1);self.assertEqual(c.ge_paint(),0);seen.append(c.ge_selected() if c.ge_view()==0 else 'list')
        self.assertEqual(set(seen),{0,2,'list'})
        self.mode(on=0);seen=set()
        for _ in range(12):c.ge_turn(1);seen.add(c.ge_selected())
        self.assertGreater(len(seen),2)                                 # CTL mode off: every block again
    def test_ab_mode_swaps_the_last_two_presets(self):
        """2026-12-14: FOOTSWITCH = A/B: a tap loads the preset before the current one; the next tap comes back."""
        c=self.lib
        for i in (0,1,2,5):self.assertEqual(c.ge_flash_save(i),1);self.settle()
        for i in (0,5):self.assertEqual(c.ge_flash_load(i),1);self.settle()
        self.mode(on=2);self.assertEqual(c.ge_ctl_mode(),2);before=self.states()
        def tap():c.ge_foot();self.settle();return c.ge_current_preset()
        self.assertEqual([tap() for _ in range(4)],[0,5,0,5]);self.assertEqual(c.ge_view(),0);self.assertEqual(self.states(),before)
        self.assertEqual(c.ge_flash_load(2),1);self.settle()           # another preset: the pair is now 5 and 2
        self.assertEqual([tap() for _ in range(3)],[5,2,5])
        c.ge_foot_hold();self.settle();self.assertEqual(c.ge_view(),14);self.assertEqual(c.ge_current_preset(),5)   # a hold: the tuner
        c.ge_foot();self.settle();self.assertEqual((c.ge_view(),c.ge_current_preset()),(0,5))
        c.ge_pump(150)                                                  # the power-cycle write waits 2 s on the preset
        c.ge_reboot();self.settle();c.ge_paint();self.settle()
        self.assertEqual((c.ge_ctl_mode(),c.ge_current_preset()),(2,5))
        self.assertEqual([tap() for _ in range(3)],[2,5,2])            # 2026-12-16: the pair survives a power cycle
    def test_ab_light_tells_a_from_b(self):
        """2026-12-16: on A/B the light is LED ON on the lower preset of the pair (A) and LED OFF on the other (B)."""
        c=self.lib
        for i in (1,4):self.assertEqual(c.ge_flash_save(i),1);self.settle()
        self.mode(on=2);off=c.ge_led()                                # B of the pair the two saves made (4, then 1)
        self.assertEqual(c.ge_flash_load(4),1);self.settle();self.assertEqual(c.ge_flash_load(1),1);self.settle()
        a=c.ge_led();c.ge_foot();self.settle();self.assertEqual(c.ge_current_preset(),4);b=c.ge_led()
        self.assertNotEqual(a,b);self.assertEqual(b,off)
        c.ge_foot();self.settle();self.assertEqual((c.ge_current_preset(),c.ge_led()),(1,a))
    def test_ab_mode_without_presets_and_quick_taps(self):
        c=self.lib;self.mode(on=2);before=self.states();c.ge_foot();self.settle();self.assertEqual(self.states(),before)
        for i in (0,1):self.assertEqual(c.ge_flash_save(i),1);self.settle()
        for i in (0,1):self.assertEqual(c.ge_flash_load(i),1);self.settle()
        for taps in range(2,7):
            for _ in range(taps):c.ge_foot()
            self.settle();self.assertIn(c.ge_current_preset(),(0,1));self.assertEqual(c.ge_midi_pending(),255)
        now=c.ge_current_preset();c.ge_foot();self.settle();self.assertEqual(c.ge_current_preset(),1-now)
    def test_ab_mode_is_for_the_chain_only(self):
        c=self.lib
        for i in (0,1):self.assertEqual(c.ge_flash_save(i),1);self.settle()
        self.mode(on=2,home=1);self.select(1);before=self.states();preset=c.ge_current_preset();c.ge_foot();self.settle()
        self.assertEqual(self.states(),[v^(i==1) for i,v in enumerate(before)]);self.assertEqual(c.ge_current_preset(),preset)
    def test_stomp_ignores_ctl_mode(self):
        """2026-12-05: CTL mode is for the home chain; in STOMP the footswitch always switches the selected block."""
        c=self.lib;self.assign(0);self.mode(home=1)
        self.assertEqual(c.ge_view(),13);self.select(1);before=self.states();c.ge_foot();self.settle()
        self.assertEqual(self.states(),[v^(i==1) for i,v in enumerate(before)])
    def test_stomp_preset_screen_footswitch_loads_the_next_preset(self):
        """2026-12-05: on STOMP's preset screen (PARA before block 1) the footswitch steps to the next preset."""
        c=self.lib
        self.assertEqual(c.ge_flash_save(0),1);self.settle();self.assertEqual(c.ge_flash_save(1),1);self.settle()
        self.assertEqual(c.ge_flash_load(0),1);self.settle();self.assertEqual(c.ge_current_preset(),0)
        self.mode(on=0,home=1);self.assertEqual(c.ge_view(),13)
        order=[c.ge_order(i) for i in range(9)];c.ge_turn(-(order.index(c.ge_selected())+1))   # the preset screen
        self.assertEqual(c.ge_view(),12);c.ge_foot();self.settle()
        self.assertEqual(c.ge_current_preset(),1);self.assertEqual(c.ge_view(),12)
        c.ge_turn(1);self.assertEqual((c.ge_view(),c.ge_selected()),(13,order[0]))   # back to STOMP, on block 1
        before=self.states();c.ge_foot();self.settle()   # on a block: switches it, as always
        self.assertEqual(self.states(),[v^(i==order[0]) for i,v in enumerate(before)])
    def test_legacy_preset_defaults_to_disabled_and_replacement_clears_ctl(self):
        c=self.lib;self.assertEqual(c.ge_flash_save(0),1);self.settle()
        self.assign(1);self.assertEqual(c.ge_flash_load(0),1);self.settle();self.assertEqual(c.ge_ctl_mask(),0)
        self.assign(1);c.ge_press();c.ge_turn(c.ge_human_count(c.ge_type(1))+1)   # REMOVE
        c.ge_press();c.ge_press();self.settle();self.assertEqual(c.ge_type(1),255);self.assertEqual(c.ge_ctl_mask(),0)
    def test_position_keeps_assignment_and_lost_reply_does_not_double_toggle(self):
        c=self.lib;self.assign(0);c.ge_press();c.ge_turn(c.ge_human_count(c.ge_type(0)))   # POSITION
        c.ge_press();c.ge_turn(2);c.ge_press();self.settle();c.ge_foot()
        self.assertEqual(c.ge_order(2),0);self.assertEqual(c.ge_ctl_mask(),1)
        self.mode();before=self.states();c.ge_drop(1,1);c.ge_foot();self.settle()
        self.assertEqual(self.states(),[v^(i==0) for i,v in enumerate(before)])
    def test_edit_cancel_preserves_assignment_and_menu_foot_is_back(self):
        c=self.lib;self.assign(0);before=self.states();self.select(0);c.ge_press();c.ge_turn(c.ge_row_total()-3)
        c.ge_press();c.ge_turn(1);c.ge_foot();self.assertEqual(c.ge_view(),1)
        self.assertEqual(c.ge_ctl_mask(),1);c.ge_foot();self.settle();self.assertEqual(self.states(),before)

if __name__=='__main__':unittest.main()
