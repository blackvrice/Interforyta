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
import hybrid_row_history as history


def profile(size=8,scenario='structure',policy='shared-rows',limit=4,check=False):
    hashes,bytes_,counts=history.base.expected_wire(size,scenario);steps=history.retained_steps(scenario,limit)
    warmup=1 if check else 3;count=2 if check else 13;replays=[*steps,steps[-1]]
    rows=[dict(cycle=i,warmup=i<warmup,timings={k:1000 if i<warmup else i-warmup+1 for k in history.metrics(scenario,limit)},
               frame_fnv1a64=hashes.copy(),serialized_bytes=bytes_.copy(),row_counts=counts.copy(),native_frames=len(history.SCENARIOS[scenario]),final_rows=counts[-1],
               style_revision=1,style_load_attempts=1,style_load_successes=1,teardown_rejected=True,history_counts=[len(x) for x in steps],history_step_ids=copy.deepcopy(steps),
               history_replay_hashes=[[hashes[s] for s in group] for group in replays] if check else [],history_released=True) for i in range(count)]
    expected=history.base.expected_frames(size,scenario)
    return dict(schema_version=1,case_id='p2-hybrid-row-history-v1',protocol_sha256=history.runner.sha256(history.PROTOCOL),policy=policy,size=size,scenario=scenario,history_limit=limit,
                run_kind='check' if check else 'pilot',counter_mode='disabled',input_policy='preflight-type',independent_layout_ms=None,allocation_bytes=None,samples=rows,
                witness_frames=expected,history_witness_frames=[[expected[s] for s in group] for group in replays] if check else [])


class RowHistoryTests(unittest.TestCase):
    def test_all_policy_size_history_scenario_and_check_identities(self):
        for size in history.SIZES:
            for scenario in history.SCENARIOS:
                for policy in history.POLICIES:
                    for limit in history.LIMITS:
                        for check in (False,True):
                            data=profile(size,scenario,policy,limit,check)
                            self.assertEqual(len(history.validate_profile(data,size,scenario,policy,limit,check)),2 if check else 13)

    def test_fifo_includes_clear_and_does_not_capture_idle_or_fake_eviction(self):
        self.assertEqual(history.retained_steps('structure',4),[[0],[0,1],[0,1,2],[0,1,2,3],[1,2,3,4],[2,3,4,5],[2,3,4,5]])
        self.assertEqual(history.retained_steps('value',4),[[0],[0,1],[0,1]])
        self.assertEqual(history.retained_steps('value',0),[[],[],[]])
        self.assertNotIn('initial_capture_ms',history.metrics('value',0));self.assertNotIn('updated_evict_ms',history.metrics('value',4))
        self.assertIn('updated_evict_ms',history.metrics('value',1));self.assertIn('cleared_evict_ms',history.metrics('structure',4))

    def test_retained_witness_and_replay_after_owner_death_must_match_old_version(self):
        for kind in ('witness','after-owner','phase-hash','version-id','count','release','owner'):
            data=profile(check=True)
            if kind=='witness':data['history_witness_frames'][-1][0]['nodes'][2]['text']='changed'
            elif kind=='after-owner':data['samples'][1]['history_replay_hashes'][-1][0]='0'*16
            elif kind=='phase-hash':data['samples'][0]['history_replay_hashes'][1].reverse()
            elif kind=='version-id':data['samples'][1]['history_step_ids'][-1]=[0,1,2,3]
            elif kind=='count':data['samples'][1]['history_counts'][-1]=5
            elif kind=='release':data['samples'][1]['history_released']=False
            else:data['samples'][1]['teardown_rejected']=False
            with self.subTest(kind=kind),self.assertRaises(ValueError):history.validate_profile(data,8,'structure','shared-rows',4,True)

    def test_pilot_excludes_history_render_observers_and_check_is_separate(self):
        data=profile();data['history_witness_frames']=[[]]
        with self.assertRaises(ValueError):history.validate_profile(data,8,'structure','shared-rows',4)
        data=profile();data['samples'][0]['history_replay_hashes']=[[]]
        with self.assertRaises(ValueError):history.validate_profile(data,8,'structure','shared-rows',4)
        with self.assertRaises(ValueError):history.validate_profile(profile(check=True),8,'structure','shared-rows',4)

    def test_warmup_exclusion_and_history_sum_before_median(self):
        data=profile(scenario='value',limit=1);stats=history.summarize(data['samples'],'value',1)
        self.assertEqual(stats['initial_capture_ms'],dict(n=10,min=1,median=5.5,max=10))
        rows=data['samples'][3:]
        for i,row in enumerate(rows):
            for key in row['timings']:row['timings'][key]=0
            row['timings']['initial_capture_ms']=1 if i<6 else 100
            row['timings']['updated_capture_ms']=100 if i<4 else 1
        stats=history.summarize(data['samples'],'value',1)
        self.assertEqual(stats['history_work_ms']['median'],101)
        self.assertEqual(stats['initial_capture_ms']['median']+stats['updated_capture_ms']['median'],2)
        self.assertEqual(stats['recorded_work_ms']['median'],101)

    def test_strict_timing_identity_fields_and_unmeasured_claims(self):
        for field,value in [('history_limit',True),('history_limit',3),('allocation_bytes',0),('independent_layout_ms',0),('counter_mode','counts')]:
            data=profile();data[field]=value
            with self.subTest(field=field,value=value),self.assertRaises(ValueError):history.validate_profile(data,8,'structure','shared-rows',4)
        for value in (True,None,-1,float('nan'),float('inf')):
            data=profile();data['samples'][1]['timings']['history_release_ms']=value
            with self.subTest(value=value),self.assertRaises(ValueError):history.validate_profile(data,8,'structure','shared-rows',4)
        for kind in ('missing','extra','cycle','warmup'):
            data=profile()
            if kind=='missing':del data['samples'][0]['timings']['cleared_evict_ms']
            elif kind=='extra':data['samples'][0]['timings']['idle_capture_ms']=0
            elif kind=='cycle':data['samples'].reverse()
            else:data['samples'][0]['warmup']=1
            with self.subTest(kind=kind),self.assertRaises(ValueError):history.validate_profile(data,8,'structure','shared-rows',4)

    def test_current_frame_bytes_hashes_rows_style_and_native_execution(self):
        for kind in ('hash','bytes','rows','style','native'):
            data=profile()
            if kind=='hash':data['samples'][0]['frame_fnv1a64'][0]='0'*16
            elif kind=='bytes':data['samples'][0]['serialized_bytes'][0]+=1
            elif kind=='rows':data['samples'][0]['row_counts'][0]+=1
            elif kind=='style':data['samples'][0]['style_load_successes']=0
            else:data['samples'][0]['native_frames']=0
            with self.subTest(kind=kind),self.assertRaises(ValueError):history.validate_profile(data,8,'structure','shared-rows',4)

    def test_independent_process_medians_order_and_binary_provenance(self):
        order=history.process_order();self.assertEqual(len(order),108);self.assertEqual(len(history.process_order(True)),36)
        self.assertEqual([p[1:] for p in order[36:72]],[p[1:] for p in reversed(order[:36])])
        jobs=[]
        for round_,size,scenario,limit,policy in order:
            value={1:1,2:5,3:100}[round_]
            jobs.append(dict(round=round_,size=size,scenario=scenario,history_limit=limit,policy=policy,executable_sha256=policy,
                             statistics={k:dict(n=10,min=value,median=value,max=value) for k in history.metrics(scenario,limit)+history.derived_metrics(scenario)}))
        self.assertTrue(all(x['n']==3 and x['median']==5 and x['process_medians']==[1,5,100] for x in history.aggregate(jobs)))
        for kind in ('missing','reversed','binary','bool-limit','nan'):
            data=copy.deepcopy(jobs)
            if kind=='missing':data.pop()
            elif kind=='reversed':data.reverse()
            elif kind=='binary':data[-1]['executable_sha256']='other'
            elif kind=='bool-limit':data[0]['history_limit']=False
            else:data[-1]['statistics']['history_work_ms']['median']=float('nan')
            with self.subTest(kind=kind),self.assertRaises(ValueError):history.aggregate(data)

    def test_protocol_and_missing_native_are_not_silently_skipped(self):
        with tempfile.TemporaryDirectory() as directory:
            path=Path(directory)/'protocol.json';data=history.load_protocol();data['history_limits']=[0,1,8];path.write_text(json.dumps(data),encoding='utf-8')
            with mock.patch.object(history,'PROTOCOL',path),self.assertRaises(ValueError):history.load_protocol()
            output=Path(directory)/'result';output.mkdir()
            with self.assertRaises(FileNotFoundError):history.collect(Path(directory)/'missing',output)

    def test_cli_preserves_existing_results_and_forwards_check(self):
        with tempfile.TemporaryDirectory() as directory,mock.patch.object(history,'collect',return_value={'status':'passed'}) as collect,contextlib.redirect_stdout(io.StringIO()),contextlib.redirect_stderr(io.StringIO()):
            output=Path(directory)/'result';args=['--build',directory,'--output',str(output),'--check','--configuration','Debug']
            self.assertEqual(history.main(args),0);self.assertEqual(collect.call_args.args[-2:],('Debug',True))
            before=(output/'summary.json').read_bytes();self.assertEqual(history.main(args),1);self.assertEqual((output/'summary.json').read_bytes(),before)


if __name__=='__main__':unittest.main()
