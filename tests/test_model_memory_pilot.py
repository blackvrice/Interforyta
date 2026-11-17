import contextlib
import copy
import csv
import io
import json
from pathlib import Path
import sys
import tempfile
import unittest
from unittest import mock
ROOT=Path(__file__).resolve().parents[1];sys.path.insert(0,str(ROOT/'tools'))
import model_memory_pilot as pilot


def synthetic_stats(case,value):
    # Aggregation-only fixture: one synthetic block spans all operations.
    plan=pilot.gate.memory.operation_plan(case);points=[]
    for i,operation in enumerate(plan):
        first=i==0;last=i==len(plan)-1
        points.append(dict(operation=operation,entry_live_requested_bytes=0 if first else value,allocated_bytes=value if first else 0,
                           freed_bytes=value if last else 0,allocations=int(first),frees=int(last),live_blocks=0 if last else 1,
                           live_requested_bytes=0 if last else value,peak_live_requested_bytes=value))
    return dict(allocated_bytes=value,freed_bytes=value,live_requested_bytes=0,peak_live_requested_bytes=value,total_allocations=1,total_frees=1,
                live_blocks=0,max_live_blocks=1,operations=points)


def jobs(values=None):
    values=values or {1:1,2:5,3:100};result=[]
    for registered in pilot.process_order():
        case={k:registered[k] for k in pilot.AXES};round_=registered['round']
        result.append(dict(round=round_,case=case,statistics=synthetic_stats(case,values[round_]),
                           executable_sha256=('a' if case['policy']=='whole-model' else 'b')*64,event_sha256='c'*64,profile_sha256='d'*64))
    return result


class ModelMemoryPilotTests(unittest.TestCase):
    def test_protocol_binds_existing_native_schema_without_process_memory_or_timing_claims(self):
        spec=pilot.load_protocol();self.assertEqual(spec['native_profile_case_id'],'p2-model-memory-gate-v1');self.assertTrue(spec['gate_required'])
        self.assertTrue(spec['preserve_differences']);self.assertIsNone(spec['timing_ms']);self.assertIsNone(spec['process_memory_bytes']);self.assertFalse(spec['ranking_allowed'])

    def test_216_fresh_process_order_preserves_rounds_and_reverses_second_round(self):
        order=pilot.process_order();self.assertEqual(len(order),216);self.assertEqual([r['round'] for r in order],[1]*72+[2]*72+[3]*72)
        strip=lambda rows:[{k:v for k,v in r.items() if k!='round'} for r in rows]
        self.assertEqual(strip(order[72:144]),list(reversed(strip(order[:72]))));self.assertEqual(strip(order[144:]),strip(order[:72]))

    def test_three_process_values_use_integer_median_and_keep_all_round_values(self):
        samples,stats,repro=pilot.aggregate(jobs());self.assertEqual(len(repro),72)
        self.assertTrue(all(r['n']==3 and r['min']<=r['median']<=r['max'] for r in stats))
        row=next(r for r in stats if r['operation']=='session' and r['metric']=='allocated_bytes')
        self.assertEqual([row[k] for k in ('min','median','max','range','round_values')],[1,5,100,99,[1,5,100]])
        self.assertIs(type(row['median']),int);self.assertEqual(sum(r['operation']=='session' and r['metric']=='allocated_bytes' for r in samples),216)

    def test_valid_round_variation_is_preserved_without_failing_or_averaging_it_away(self):
        data=jobs({1:10,2:10,3:10});case=data[0]['case'];changed=next(j for j in data if j['round']==2 and j['case']==case)
        changed['statistics']=synthetic_stats(case,20);changed['event_sha256']='e'*64;changed['profile_sha256']='f'*64
        samples,stats,repro=pilot.aggregate(data);row=next(r for r in stats if all(r[k]==case[k] for k in pilot.AXES) and r['operation']=='session' and r['metric']=='allocated_bytes')
        self.assertEqual(row['round_values'],[10,20,10]);self.assertEqual(row['median'],10);self.assertEqual(row['range'],10);self.assertFalse(row['identical'])
        self.assertEqual(sum(r['statistics_identical'] for r in repro),71);self.assertEqual(sum(r['event_stream_identical'] for r in repro),71)

    def test_numeric_event_and_profile_reproducibility_are_separate(self):
        data=jobs({1:10,2:10,3:10});data[-1]['event_sha256']='e'*64;data[-1]['profile_sha256']='f'*64
        _,_,repro=pilot.aggregate(data);self.assertTrue(all(r['statistics_identical'] for r in repro))
        self.assertEqual(sum(r['event_stream_identical'] for r in repro),71);self.assertEqual(sum(r['profile_bytes_identical'] for r in repro),71)

    def test_missing_duplicate_reordered_bool_round_and_changed_binary_are_rejected(self):
        original=jobs()
        for kind in ('missing','duplicate','reversed','bool','binary'):
            data=copy.deepcopy(original)
            if kind=='missing':data.pop()
            elif kind=='duplicate':data[1]=copy.deepcopy(data[0])
            elif kind=='reversed':data.reverse()
            elif kind=='bool':data[0]['round']=True
            else:data[-1]['executable_sha256']='e'*64
            with self.subTest(kind=kind),self.assertRaises(ValueError):pilot.aggregate(data)

    def test_noninteger_negative_unbalanced_and_overflow_statistics_are_rejected(self):
        case=jobs()[0]['case']
        for field,value in [('allocated_bytes',True),('peak_live_requested_bytes',-1),('freed_bytes',0),('total_frees',0),('live_blocks',1),('allocated_bytes',2**64)]:
            stats=synthetic_stats(case,10);stats[field]=value
            with self.subTest(field=field,value=value),self.assertRaises(ValueError):pilot.metrics(stats,case)

    def test_operation_order_baseline_sum_and_peak_must_match_session_statistics(self):
        case=jobs()[0]['case']
        for kind in ('order','missing','baseline','sum','peak'):
            stats=synthetic_stats(case,10)
            if kind=='order':stats['operations'].reverse()
            elif kind=='missing':stats['operations'].pop()
            elif kind=='baseline':stats['operations'][1]['entry_live_requested_bytes']=9
            elif kind=='sum':stats['operations'][1]['allocations']=1
            else:stats['peak_live_requested_bytes']=9
            with self.subTest(kind=kind),self.assertRaises(ValueError):pilot.metrics(stats,case)

    def test_existing_native_profile_replays_and_canonical_event_digest_ignores_object_key_order(self):
        data=json.loads((ROOT/'tests/data/model-memory-observed-valid.json').read_text(encoding='utf-8'))
        stats=pilot.gate.validate_profile(data,data['case'],'observed');self.assertTrue(pilot.metrics(stats,data['case']))
        reordered=copy.deepcopy(data)
        for record in reordered['observer']['records']:record['events']=[dict(reversed(list(e.items()))) for e in record['events']]
        self.assertEqual(pilot.event_digest(data),pilot.event_digest(reordered))
        reordered['observer']['records'][0]['events'][0]['bytes']+=1;self.assertNotEqual(pilot.event_digest(data),pilot.event_digest(reordered))

    def test_protocol_and_prerequisite_gate_are_enforced_before_native_execution(self):
        with tempfile.TemporaryDirectory() as directory:
            root=Path(directory);spec=pilot.load_protocol();spec['preserve_differences']=False;path=root/'protocol.json';path.write_text(json.dumps(spec),encoding='utf-8')
            with mock.patch.object(pilot,'PROTOCOL',path),self.assertRaises(ValueError):pilot.load_protocol()
            output=root/'result';output.mkdir()
            with self.assertRaises(ValueError):pilot.collect(root/'missing',output)
            with self.assertRaises(FileNotFoundError):pilot.collect(root/'missing',output,gate_output=root/'missing-gate')

    def test_cli_preserves_existing_results_and_forwards_configuration_and_required_gate(self):
        with tempfile.TemporaryDirectory() as directory,mock.patch.object(pilot,'collect',return_value={'status':'passed'}) as collect,contextlib.redirect_stdout(io.StringIO()),contextlib.redirect_stderr(io.StringIO()):
            output=Path(directory)/'result';args=['--build',directory,'--output',str(output),'--gate',directory,'--configuration','Debug']
            self.assertEqual(pilot.main(args),0);self.assertEqual(collect.call_args.args[2:],('Debug',Path(directory).resolve()))
            before=(output/'summary.json').read_bytes();self.assertEqual(pilot.main(args),1);self.assertEqual((output/'summary.json').read_bytes(),before)

    def test_csv_keeps_integer_round_values_range_and_boolean_flags_and_is_immutable(self):
        _,stats,_=pilot.aggregate(jobs())
        with tempfile.TemporaryDirectory() as directory:
            path=Path(directory)/'statistics.csv';pilot.write_csv(path,stats)
            with path.open(encoding='utf-8',newline='') as stream:rows=list(csv.DictReader(stream))
            row=next(r for r in rows if r['operation']=='session' and r['metric']=='allocated_bytes')
            self.assertEqual((row['round_values'],row['median'],row['range'],row['identical']),('[1, 5, 100]','5','99','False'))
            with self.assertRaises(FileExistsError):pilot.write_csv(path,stats)


if __name__=='__main__':unittest.main()
