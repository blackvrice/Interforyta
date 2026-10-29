import copy
from pathlib import Path
import struct
import sys
import unittest
from unittest.mock import patch

ROOT=Path(__file__).resolve().parents[1]
sys.path.insert(0,str(ROOT/"tools"))
import runtime_idle as idle


def snapshot():
    return dict(perf_ns=1_000_000_000,kernel_100ns=1_000_000,user_100ns=2_000_000,
        working_set_bytes=100,lifetime_peak_working_set_bytes=200,
        counter=dict(pid=1,gui_thread=2,awake_supported=0,render_supported=1,ready=1,
            render_hooks=10,qt_gui_awake=0,message_dequeues=20))


class IdleTests(unittest.TestCase):
    def test_early_exit_preserves_partial_observation_and_never_passes(self):
        raw=struct.pack("<11Q",0x47554949444C4531,1,12,1,0,1,0,1,3,42,1)
        for unreadable_end in (False,True):
            clock=[0.0]
            class Process:
                pid=12
                def poll(self):return 0 if clock[0]>=0.2 else None
            class Win:
                def transition(self,*args):return []
                def pump(self):pass
                def state(self,*args):return dict(owned=True,visible=True,minimized=False,foreground="target",thread=42)
                def resources(self,*args):
                    if unreadable_end and clock[0]>=0.2:raise OSError("Exited process memory unavailable")
                    value=snapshot();return {k:v for k,v in value.items() if k not in ('perf_ns','counter')}
            with patch("runtime_idle.time.perf_counter",side_effect=lambda:clock[0]),patch("runtime_idle.time.perf_counter_ns",side_effect=lambda:int(clock[0]*1e9)),patch("runtime_idle.time.sleep",side_effect=lambda seconds:clock.__setitem__(0,clock[0]+seconds)):
                window=idle.observe(Win(),Process(),None,raw,1,2,'foreground',2,0,8)
            self.assertEqual(window['status'],'failed')
            self.assertFalse(window['observation_complete'])
            self.assertEqual(window['process_exit_code_at_end'],0)
            self.assertIn('start',window)
            self.assertEqual(len(window['state_polls']),2)
            if unreadable_end:self.assertIn('end_snapshot_error',window)
            else:self.assertEqual(window['metrics']['elapsed_s'],0.2)

    def test_transition_waits_for_stability_and_bounds_setup_requests(self):
        from runtime_idle_win32 import Win32
        class Fake:
            attempts=0
            polls=0
            def require_owned(self,*args):pass
            def pump(self):pass
            def show(self,*args):pass
            def allow(self,*args):pass
            def activate(self,*args):self.attempts+=1
            def state(self,*args):
                self.polls+=1
                return dict(owned=True,thread=2,visible=True,minimized=False,
                    foreground="anchor" if self.polls in (1,7) or self.always_wrong else "target")
        for always_wrong in (False,True):
            value=Fake();value.always_wrong=always_wrong;clock=[0.0]
            with patch("runtime_idle_win32.time.perf_counter",side_effect=lambda:clock[0]),patch("runtime_idle_win32.time.sleep",side_effect=lambda seconds:clock.__setitem__(0,clock[0]+seconds)):
                history=Win32.transition(value,10,1,20,"foreground",idle.matches)
            self.assertLessEqual(value.attempts,3)
            self.assertGreaterEqual(history[-1]["elapsed_s"],1)
            if always_wrong:
                self.assertFalse(idle.matches("foreground",history[-1]))
                self.assertEqual(value.attempts,3)
            else:
                last_bad=max(x["elapsed_s"] for x in history if not idle.matches("foreground",x))
                self.assertGreater(history[-1]["elapsed_s"]-last_bad,1)
                self.assertEqual(value.attempts,2)

    def test_anchor_mouse_up_uses_native_msg_field_and_own_window(self):
        from runtime_idle_win32 import Win32
        class Fake:
            anchor_handle=123
            anchor_clicked=False
            events=[(456,0x0202),(123,0x0202)]
            def peek(self,pointer,*args):
                if not self.events:return False
                hwnd,message=self.events.pop(0);pointer._obj.hWnd=hwnd;pointer._obj.message=message;return True
            def translate(self,*args):pass
            def dispatch(self,*args):pass
        value=Fake();Win32.pump(value);self.assertTrue(value.anchor_clicked)

    def test_shared_counter_schema_pid_and_readiness(self):
        raw=struct.pack("<11Q",0x47554949444C4531,1,12,1,0,1,0,1,3,42,1)
        self.assertEqual(idle.decode_counter(raw,12)["message_dequeues"],3)
        for change in [(0,0),(1,2),(2,13),(5,0),(7,2),(9,0)]:
            vals=list(struct.unpack("<11Q",raw));vals[change[0]]=change[1]
            with self.assertRaises(ValueError):idle.decode_counter(struct.pack("<11Q",*vals),12)

    def test_cpu_normalization_and_exact_boundary_deltas(self):
        start=snapshot();end=copy.deepcopy(start)
        end.update(perf_ns=3_000_000_000,kernel_100ns=6_000_000,user_100ns=7_000_000)
        end["counter"].update(render_hooks=14,message_dequeues=26)
        delta=idle.resource_delta(start,end,8)
        self.assertEqual(delta["cpu_ms"],1000)
        self.assertEqual(delta["cpu_one_core_percent"],50)
        self.assertEqual(delta["cpu_system_capacity_percent"],6.25)
        self.assertEqual(delta["message_dequeues_hz"],3)
        self.assertIsNone(delta["qt_gui_awake"])

    def test_zero_cpu_is_valid_but_not_a_wakeup_counter(self):
        a=snapshot();b=copy.deepcopy(a);b["perf_ns"]+=30_000_000_000
        result=idle.resource_delta(a,b,16)
        self.assertEqual(result["cpu_one_core_percent"],0)
        self.assertIsNone(result["os_thread_wakeups"])
        self.assertEqual(idle.describe([0,0,1])["median"],0)

    def test_regressing_cpu_or_gui_counter_rejected(self):
        for field in ["kernel_100ns","user_100ns","render_hooks","message_dequeues"]:
            a=snapshot();b=copy.deepcopy(a);b["perf_ns"]+=1_000_000_000
            if field in b:b[field]-=1
            else:b["counter"][field]-=1
            with self.assertRaises(ValueError):idle.resource_delta(a,b,8)

    def test_changed_identity_or_capability_rejected(self):
        for key in ["pid","gui_thread","awake_supported","render_supported","ready"]:
            a=snapshot();b=copy.deepcopy(a);b["perf_ns"]+=1_000_000_000;b["counter"][key]+=1
            with self.assertRaises(ValueError):idle.resource_delta(a,b,8)

    def test_current_memory_is_not_process_lifetime_peak(self):
        a=snapshot();b=copy.deepcopy(a);b["perf_ns"]+=1_000_000_000;b["working_set_bytes"]=50
        value=idle.resource_delta(a,b,8)
        self.assertEqual(value["working_set_end_bytes"],50)
        self.assertEqual(value["process_lifetime_peak_working_set_end_bytes"],200)
        b["working_set_bytes"]=300
        with self.assertRaises(ValueError):idle.resource_delta(a,b,8)

    def test_foreground_background_minimized_are_distinct(self):
        state=dict(owned=True,visible=True,minimized=False,foreground="target",thread=2)
        self.assertTrue(idle.matches("foreground",state))
        self.assertFalse(idle.matches("background",state))
        self.assertFalse(idle.matches("minimized",state))
        state.update(foreground="anchor")
        self.assertTrue(idle.matches("background",state))
        state["minimized"]=True
        self.assertTrue(idle.matches("minimized",state))
        self.assertFalse(idle.matches("background",state))
        state["owned"]=False
        self.assertFalse(idle.matches("minimized",state))

    def test_incomplete_duration_or_state_drift_rejected(self):
        polls=[dict(owned=True,visible=True,minimized=False,foreground="target",thread=2,perf_ns=i*100_000_000) for i in range(21)]
        good=dict(state="foreground",metrics=dict(elapsed_s=2),state_polls=polls)
        idle.validate_window(good,2,2)
        for delta in [dict(metrics=dict(elapsed_s=1)),dict(state="background"),dict(state_polls=polls[:1])]:
            with self.assertRaises(ValueError):idle.validate_window({**good,**delta},2,2)

    def test_state_poll_gap_rejected(self):
        polls=[dict(owned=True,visible=True,minimized=True,foreground="anchor",thread=2,perf_ns=i*100_000_000) for i in range(21)]
        polls[-1]["perf_ns"]+=2_000_000_000
        with self.assertRaises(ValueError):idle.validate_window(dict(state="minimized",metrics=dict(elapsed_s=2),state_polls=polls),2,2)

    def test_unsupported_render_observer_is_null(self):
        a=snapshot();a["counter"]["render_supported"]=0;b=copy.deepcopy(a);b["perf_ns"]+=1_000_000_000
        result=idle.resource_delta(a,b,8)
        self.assertIsNone(result["render_hooks"])
        self.assertIsNone(result["render_hooks_hz"])

    def test_missing_or_duplicate_run_cannot_complete_matrix(self):
        records=[dict(framework="qt-quick",round=1,status="passed",integrity_passed=True,windows=[]) for _ in range(3)]
        self.assertEqual(idle.summarize(records,3)["status"],"failed")

    def test_bad_descriptive_samples_rejected(self):
        for values in [[],[-1],[float("inf")],[float("nan")],[True]]:
            with self.assertRaises(ValueError):idle.describe(values)
        self.assertEqual(idle.describe([1,2,3])["median"],2)


if __name__=="__main__":unittest.main()
