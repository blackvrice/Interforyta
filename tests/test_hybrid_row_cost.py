import contextlib
import copy
import io
import json
from pathlib import Path
import sys
import tempfile
import unittest
from unittest import mock
ROOT=Path(__file__).resolve().parents[1]; sys.path.insert(0,str(ROOT/'tools'))
import hybrid_row_cost as cost


def profile(size=8,scenario='value',policy='whole-model',check=False):
    hashes,bytes_,counts=cost.expected_wire(size,scenario); warmup=1 if check else 3; count=2 if check else 13
    rows=[dict(cycle=i,warmup=i<warmup,timings={k:1000 if i<warmup else i-warmup+1 for k in cost.metrics(scenario)},
               frame_fnv1a64=hashes.copy(),serialized_bytes=bytes_.copy(),row_counts=counts.copy(),native_frames=len(cost.SCENARIOS[scenario]),
               final_rows=counts[-1],style_revision=1,style_load_attempts=1,style_load_successes=1,teardown_rejected=True) for i in range(count)]
    return dict(schema_version=1,case_id='p2-hybrid-row-cost-v1',protocol_sha256=cost.runner.sha256(cost.PROTOCOL),policy=policy,size=size,scenario=scenario,
                run_kind='check' if check else 'pilot',counter_mode='disabled',external_history_roots=0,input_policy='preflight-type',independent_layout_ms=None,
                allocation_bytes=None,retained_root_cost_ms=None,samples=rows,witness_frames=cost.expected_frames(size,scenario))


class RowCostTests(unittest.TestCase):
    def test_both_scenarios_policies_and_sizes_have_fixed_witness_and_end_sizes(self):
        for size in cost.SIZES:
            for scenario in cost.SCENARIOS:
                for policy in cost.POLICIES:
                    data=profile(size,scenario,policy); self.assertEqual(len(cost.validate_profile(data,size,scenario,policy)),13)
                    self.assertEqual(data['samples'][0]['final_rows'],size if scenario=='value' else 1)
        frames=cost.expected_frames(128,'structure'); self.assertEqual([len(f['nodes']) for f in frames],[258,260,260,258,2,4,4])
        self.assertEqual(frames[5]['nodes'][2]['text'],'Item new: 2')

    def test_warmup_is_excluded_and_construct_is_sample_sum(self):
        rows=cost.validate_profile(profile(),8,'value','whole-model'); stats=cost.summarize(rows,'value')
        self.assertEqual(stats['model_ms'],dict(n=10,min=1,median=5.5,max=10)); self.assertEqual(stats['construct_ms']['median'],11)
        self.assertEqual(stats['recorded_work_ms']['median'],5.5*len(cost.metrics('value')))

    def test_prepare_record_is_summed_before_median(self):
        data=profile(); rows=data['samples'][3:]
        for index,row in enumerate(rows):
            row['timings']['updated_prepare_ms']=1 if index<6 else 100
            row['timings']['updated_record_ms']=100 if index<4 else 1
        stats=cost.summarize(data['samples'],'value')
        self.assertEqual(stats['updated_prepare_record_ms']['median'],101)
        self.assertEqual(stats['updated_prepare_ms']['median']+stats['updated_record_ms']['median'],2)

    def test_invalid_timing_types_and_missing_release_interval_are_rejected(self):
        for value in (True,None,float('nan'),float('inf'),-1):
            data=profile(); data['samples'][0]['timings']['teardown_ms']=value
            with self.subTest(value=value),self.assertRaises(ValueError): cost.validate_profile(data,8,'value','whole-model')
        for field in ('model_ms','style_ms','handle_release_ms','updated_release_ms'):
            data=profile(); del data['samples'][0]['timings'][field]
            with self.subTest(field=field),self.assertRaises(ValueError): cost.validate_profile(data,8,'value','whole-model')

    def test_counter_history_pure_layout_and_memory_claims_are_rejected(self):
        for field,value in [('counter_mode','counts'),('external_history_roots',1),('independent_layout_ms',0),('allocation_bytes',0),('retained_root_cost_ms',0)]:
            data=profile(); data[field]=value
            with self.subTest(field=field),self.assertRaises(ValueError): cost.validate_profile(data,8,'value','whole-model')
        data=profile(); data['samples'][0]['timings']['initial_mutate_ms']=0
        with self.assertRaises(ValueError): cost.validate_profile(data,8,'value','whole-model')

    def test_check_cycles_and_pilot_cannot_be_mixed_or_reordered(self):
        data=profile(check=True); self.assertEqual(len(cost.validate_profile(data,8,'value','whole-model',True)),2)
        with self.assertRaises(ValueError): cost.validate_profile(data,8,'value','whole-model')
        for kind in ('missing','duplicate','reversed','warmup'):
            changed=profile()
            if kind=='missing': changed['samples'].pop()
            elif kind=='duplicate': changed['samples'][1]=copy.deepcopy(changed['samples'][0])
            elif kind=='reversed': changed['samples'].reverse()
            else: changed['samples'][0]['warmup']=1
            with self.subTest(kind=kind),self.assertRaises(ValueError): cost.validate_profile(changed,8,'value','whole-model')

    def test_witness_fingerprint_bytes_rows_and_actual_execution_are_checked(self):
        for kind in ('witness','hash','bytes','rows','native','style','lifetime'):
            data=profile(32,'structure','shared-rows')
            if kind=='witness': data['witness_frames'][2]['nodes'].reverse()
            elif kind=='hash': data['samples'][1]['frame_fnv1a64'][1]='0'*16
            elif kind=='bytes': data['samples'][1]['serialized_bytes'][1]+=1
            elif kind=='rows': data['samples'][1]['row_counts'][1]=32
            elif kind=='native': data['samples'][1]['native_frames']=6
            elif kind=='style': data['samples'][1]['style_load_attempts']=0
            else: data['samples'][1]['teardown_rejected']=False
            with self.subTest(kind=kind),self.assertRaises(ValueError): cost.validate_profile(data,32,'structure','shared-rows')

    def test_process_order_keeps_rounds_independent_and_binary_fixed(self):
        order=cost.process_order(); self.assertEqual(len(order),36); self.assertEqual(len(cost.process_order(True)),12)
        self.assertEqual([x[1:] for x in order[12:24]],[x[1:] for x in reversed(order[:12])])
        jobs=[]
        for round_,size,scenario,policy in order:
            value={1:1,2:5,3:100}[round_]
            jobs.append(dict(round=round_,size=size,scenario=scenario,policy=policy,executable_sha256=policy,
                             statistics={k:dict(n=10,min=value,median=value,max=value) for k in cost.metrics(scenario)+cost.derived_metrics(scenario)}))
        stats=cost.aggregate(jobs); self.assertTrue(all(s['n']==3 and s['median']==5 and s['process_medians']==[1,5,100] for s in stats))
        for changed in (jobs[:-1],list(reversed(jobs)),[jobs[0],*jobs[:-1]]):
            with self.assertRaises(ValueError): cost.aggregate(changed)
        changed=copy.deepcopy(jobs); changed[-1]['executable_sha256']='different'
        with self.assertRaises(ValueError): cost.aggregate(changed)
        changed=copy.deepcopy(jobs); changed[0]['round']=True
        with self.assertRaises(ValueError): cost.aggregate(changed)

    def test_protocol_and_size_and_missing_binary_are_strict(self):
        for size in (True,0,129):
            with self.assertRaises(ValueError): cost.expected_frames(size,'value')
        with tempfile.TemporaryDirectory() as directory:
            data=cost.load_protocol(); data['counter_mode']='counts'; path=Path(directory)/'protocol.json'; path.write_text(json.dumps(data),encoding='utf-8')
            with mock.patch.object(cost,'PROTOCOL',path),self.assertRaises(ValueError): cost.load_protocol()
            output=Path(directory)/'result'; output.mkdir()
            with self.assertRaises(FileNotFoundError): cost.collect(Path(directory)/'missing',output)

    def test_cli_preserves_existing_results_and_forwards_check(self):
        with tempfile.TemporaryDirectory() as directory,mock.patch.object(cost,'collect',return_value={'status':'passed'}) as collect,contextlib.redirect_stdout(io.StringIO()),contextlib.redirect_stderr(io.StringIO()):
            output=Path(directory)/'result'; args=['--build',directory,'--output',str(output),'--check','--configuration','Debug']
            self.assertEqual(cost.main(args),0); self.assertEqual(collect.call_args.args[-2:],('Debug',True))
            before=(output/'summary.json').read_bytes(); self.assertEqual(cost.main(args),1); self.assertEqual((output/'summary.json').read_bytes(),before)


if __name__=='__main__': unittest.main()
