import contextlib
import copy
import io
import json
from pathlib import Path
import sys
import tempfile
import unittest
from unittest import mock
ROOT=Path(__file__).resolve().parents[1];sys.path.insert(0,str(ROOT/'tools'))
import model_memory_gate as gate


def profile(mode='observed'):return json.loads((ROOT/f'tests/data/model-memory-{mode}-valid.json').read_text(encoding='utf-8'))


class ModelMemoryGateTests(unittest.TestCase):
    def test_native_observed_and_control_profiles_have_same_data_but_separate_observers(self):
        observed=profile();control=profile('control');case=observed['case']
        stats=gate.validate_profile(observed,case,'observed');self.assertEqual(stats['live_blocks'],0);self.assertEqual(stats['live_requested_bytes'],0)
        self.assertGreater(stats['allocated_bytes'],0);self.assertIsNone(gate.validate_profile(control,case,'control'))
        for left,right in zip(observed['states'],control['states']):
            for field in ('step','owner_destroyed','current','history'):self.assertEqual(left[field],right[field])

    def test_gate_has_72_conditions_and_144_mode_pairs_not_216_pilot_repetitions(self):
        spec=gate.load_protocol();order=gate.process_order();self.assertEqual(len(order),144);self.assertFalse(spec['pilot_executed'])
        self.assertEqual(len({tuple(c.items()) for c,m in order}),72)
        for i in range(0,len(order),2):self.assertEqual(order[i][0],order[i+1][0]);self.assertEqual([order[i][1],order[i+1][1]],gate.MODES)

    def test_long_utf8_oracle_frames_and_fifo_survive_clear_and_owner_release(self):
        case=dict(size=128,scenario='structure',history_limit=4,text_profile='long-utf8',policy='shared-rows')
        states=gate.expected_states(case,'control');self.assertEqual(len(states),8);self.assertEqual(states[4]['current'],[])
        self.assertEqual([h['step'] for h in states[-1]['history']],[2,3,4,5]);self.assertIsNone(states[-1]['current'])
        self.assertEqual(states[0]['current_frame']['nodes'][2]['text'],'가'*64+' 0: 0')
        self.assertEqual(states[-1]['history_frames'][2]['nodes'][0]['id'],'dynamic.root')
        self.assertEqual(len(states[-1]['history_frames'][2]['nodes']),2)

    def test_wrong_case_current_value_retained_version_and_history_order_are_rejected(self):
        for kind in ('case','current','history','step'):
            data=profile();case=copy.deepcopy(data['case'])
            if kind=='case':data['case']['history_limit']=True
            elif kind=='current':data['states'][1]['current'][-1]['value']-=1
            elif kind=='history':data['states'][-1]['history'][0]['cards'][0]['title']='changed'
            else:data['states'][-1]['history'][0]['step']=0
            with self.subTest(kind=kind),self.assertRaises(ValueError):gate.validate_profile(data,case,'observed')

    def test_owner_destruction_reference_execution_and_retained_frame_lifetime_are_required(self):
        for field,value in [('expired_handle_rejected',False),('initial_frame_preserved',False),('native_frames',0),('style_attempts',0)]:
            data=profile('control');data['control'][field]=value
            with self.subTest(field=field),self.assertRaises(ValueError):gate.validate_profile(data,data['case'],'control')
        data=profile();data['states'][-1]['owner_destroyed']=False
        with self.assertRaises(ValueError):gate.validate_profile(data,data['case'],'observed')

    def test_control_current_reference_and_all_historical_frames_are_full_oracle_matches(self):
        for kind in ('current','history','missing','paint'):
            data=profile('control')
            if kind=='current':data['states'][1]['current_frame']['nodes'][2]['text']='wrong'
            elif kind=='history':data['states'][-1]['history_frames'][0]['event']='initial'
            elif kind=='missing':data['states'][0]['history_frames'].clear()
            else:data['states'][0]['current_frame']['paint'].reverse()
            with self.subTest(kind=kind),self.assertRaises(ValueError):gate.validate_profile(data,data['case'],'control')

    def test_memory_host_must_exclude_control_frames_and_control_must_exclude_observer(self):
        data=profile();data['states'][0]['current_frame']=profile('control')['states'][0]['current_frame']
        with self.assertRaises(ValueError):gate.validate_profile(data,data['case'],'observed')
        data=profile('control');data['observer']=profile()['observer']
        with self.assertRaises(ValueError):gate.validate_profile(data,data['case'],'control')
        data=profile();data['observer_linked']=False
        with self.assertRaises(ValueError):gate.validate_profile(data,data['case'],'observed')

    def test_faults_noninteger_counters_and_process_memory_timing_claims_are_rejected(self):
        for field,value in [('fault_mask',1),('dropped_events',1),('failed_attempts',1),('reentrant_calls',1),('thread_violations',1),('out_of_scope_frees',1),('allocated_bytes',True)]:
            data=profile();data['observer'][field]=value
            with self.subTest(field=field),self.assertRaises(ValueError):gate.validate_profile(data,data['case'],'observed')
        for field in ('process_memory_bytes','timing_ms'):
            data=profile();data[field]=0
            with self.subTest(field=field),self.assertRaises(ValueError):gate.validate_profile(data,data['case'],'observed')

    def test_replay_detects_false_peak_leak_operation_order_and_fake_empty_probe(self):
        for kind in ('peak','leak','order','empty','observe'):
            data=profile();native=data['observer'];records=native['records']
            if kind=='peak':native['peak_live_requested_bytes']=0
            elif kind=='leak':records[-1]['events'].pop()
            elif kind=='order':records.reverse()
            elif kind=='empty':
                for record in records:record['events']=[]
                for field in gate.observer.TOTALS:native[field]=0
            else:records[5]['operation']='idle_mutate'
            with self.subTest(kind=kind),self.assertRaises(ValueError):gate.validate_profile(data,data['case'],'observed')

    def test_protocol_and_missing_native_binary_are_not_silently_skipped(self):
        with tempfile.TemporaryDirectory() as directory:
            spec=gate.load_protocol();spec['pilot_executed']=True;path=Path(directory)/'protocol.json';path.write_text(json.dumps(spec),encoding='utf-8')
            with mock.patch.object(gate,'PROTOCOL',path),self.assertRaises(ValueError):gate.load_protocol()
            output=Path(directory)/'result';output.mkdir()
            with self.assertRaises(FileNotFoundError):gate.collect(Path(directory)/'missing',output)

    def test_cli_preserves_existing_evidence_and_configuration(self):
        with tempfile.TemporaryDirectory() as directory,mock.patch.object(gate,'collect',return_value={'status':'passed'}) as collect,contextlib.redirect_stdout(io.StringIO()),contextlib.redirect_stderr(io.StringIO()):
            output=Path(directory)/'result';args=['--build',directory,'--output',str(output),'--configuration','Debug']
            self.assertEqual(gate.main(args),0);self.assertEqual(collect.call_args.args[-1],'Debug');before=(output/'summary.json').read_bytes()
            self.assertEqual(gate.main(args),1);self.assertEqual((output/'summary.json').read_bytes(),before)

    def test_persisted_summary_cannot_hide_missing_conditions_or_promote_pilot(self):
        with tempfile.TemporaryDirectory() as directory:
            output=Path(directory);summary=dict(schema_version=1,artifact_kind='model-memory-connection-gate',status='passed',protocol_sha256=gate.runner.sha256(gate.PROTOCOL),case_count=72,process_count=144,
                observed_processes=72,control_processes=72,current_frames=360,reference_frames=360,history_frames=540,requested_bytes_observed=True,pilot_executed=False,
                planned_pilot_processes=216,process_memory_bytes=None,timing_ms=None,ranking_allowed=False,architecture_selected=False,jobs=[])
            for promoted in (False,True):
                summary['pilot_executed']=promoted;(output/'summary.json').write_text(json.dumps(summary),encoding='utf-8')
                with self.subTest(promoted=promoted),self.assertRaises(ValueError):gate.verify_results(output,output)


if __name__=='__main__':unittest.main()
