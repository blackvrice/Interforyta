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
import allocation_observer as observer


def profile():return json.loads((ROOT/'tests/data/allocation-observer-valid.json').read_text(encoding='utf-8'))
def canary(data,name):return next(row for row in data['canaries'] if row['name']==name)


class AllocationObserverTests(unittest.TestCase):
    def test_native_canaries_are_separate_from_model_memory_and_expected_failures(self):
        rows=observer.validate_profile(profile());self.assertEqual(len(rows),22)
        self.assertEqual(sum(row['valid_measurement'] for row in rows),9)
        self.assertEqual(sum(row['expected_fault_mask']!=0 for row in rows),13)
        self.assertEqual(canary(profile(),'transient')['observer']['peak_live_requested_bytes'],96)

    def test_header_does_not_accept_synthetic_or_model_process_or_timing_claims(self):
        for key,value in [('origin','synthetic-contract'),('protocol_sha256','0'*64),('model_memory_observed',True),('process_memory_bytes',0),('timing_ms',0)]:
            data=profile();data[key]=value
            with self.subTest(key=key),self.assertRaises(ValueError):observer.validate_profile(data)

    def test_missing_duplicate_reordered_canaries_and_operations_are_invalid(self):
        for kind in ('missing','duplicate','reversed','operation'):
            data=profile()
            if kind=='missing':data['canaries'].pop()
            elif kind=='duplicate':data['canaries'][1]=copy.deepcopy(data['canaries'][0])
            elif kind=='reversed':data['canaries'].reverse()
            else:canary(data,'transient')['observer']['records'].reverse()
            with self.subTest(kind=kind),self.assertRaises(ValueError):observer.validate_profile(data)

    def test_faults_cannot_be_hidden_or_reclassified_as_valid(self):
        for kind in ('hidden','extra','bool','injection'):
            data=profile();row=canary(data,'failure')
            if kind=='hidden':row['observer']['fault_mask']=0
            elif kind=='extra':row['observer']['fault_mask']|=4
            elif kind=='bool':row['expected_fault_mask']=True
            else:row['injection']=False
            with self.subTest(kind=kind),self.assertRaises(ValueError):observer.validate_profile(data)

    def test_alignment_family_sized_and_constructor_cleanup_coverage_is_required(self):
        for kind in ('alignment','family','sized','constructor'):
            data=profile();row=canary(data,'families')['observer']['records'][0]['events']
            if kind=='alignment':row[16]['alignment']=3
            elif kind=='family':row[0]['kind']='array'
            elif kind=='sized':row[3]['supplied_size']=None
            else:canary(data,'constructor-cleanup')['observer']['records'][0]['events'].pop()
            with self.subTest(kind=kind),self.assertRaises(ValueError):observer.validate_profile(data)

    def test_claimed_byte_totals_peak_boolean_and_capacity_cannot_replace_event_replay(self):
        for key,value in [('allocated_bytes',0),('peak_live_requested_bytes',64),('live_blocks',False),('observer_static_bytes',0),('ledger_capacity',1)]:
            data=profile();canary(data,'transient')['observer'][key]=value
            with self.subTest(key=key),self.assertRaises(ValueError):observer.validate_profile(data)
        data=profile();canary(data,'zero-null')['observer']['observer_static_bytes']+=1
        with self.assertRaises(ValueError):observer.validate_profile(data)

    def test_invalid_streams_keep_drops_out_of_scope_and_leaks_explicit(self):
        for name,field,value in [('event-capacity','dropped_events',0),('out-of-scope','out_of_scope_events',[]),('unbalanced','live_requested_bytes',0),('failure','failed_attempts',0),('reentry','reentrant_calls',0),('thread','thread_violations',0)]:
            data=profile();canary(data,name)['observer'][field]=value
            with self.subTest(name=name),self.assertRaises(ValueError):observer.validate_profile(data)

    def test_zero_live_blocks_and_reused_pointer_ids_are_not_only_byte_counts(self):
        data=profile();canary(data,'zero-null')['observer']['max_live_blocks']=0
        with self.assertRaises(ValueError):observer.validate_profile(data)
        data=profile();events=canary(data,'pointer-reuse')['observer']['records'][0]['events'];events[2]['id']=1;events[3]['id']=1
        with self.assertRaises(ValueError):observer.validate_profile(data)

    def test_stl_reachability_and_delayed_control_block_release_are_checked(self):
        data=profile();canary(data,'exclusion')['observer']['allocated_bytes']=40
        with self.assertRaises(ValueError):observer.validate_profile(data)
        data=profile();canary(data,'stl-buffers')['observer']['records'][1]['events'].clear()
        with self.assertRaises(ValueError):observer.validate_profile(data)
        data=profile();rows=canary(data,'shared-control-block')['observer']['records'];rows[1]['events']=rows[2]['events'];rows[2]['events']=[]
        with self.assertRaises(ValueError):observer.validate_profile(data)

    def test_protocol_and_missing_binary_are_not_silently_skipped(self):
        with tempfile.TemporaryDirectory() as directory:
            spec=observer.load_protocol();spec['model_memory_observed']=True;path=Path(directory)/'protocol.json';path.write_text(json.dumps(spec),encoding='utf-8')
            with mock.patch.object(observer,'PROTOCOL',path),self.assertRaises(ValueError):observer.load_protocol()
            output=Path(directory)/'result';output.mkdir()
            with self.assertRaises(FileNotFoundError):observer.collect(Path(directory)/'missing',output)

    def test_cli_preserves_existing_evidence_and_configuration(self):
        with tempfile.TemporaryDirectory() as directory,mock.patch.object(observer,'collect',return_value={'status':'passed'}) as collect,contextlib.redirect_stdout(io.StringIO()),contextlib.redirect_stderr(io.StringIO()):
            output=Path(directory)/'result';args=['--build',directory,'--output',str(output),'--configuration','Debug']
            self.assertEqual(observer.main(args),0);self.assertEqual(collect.call_args.args[-1],'Debug');before=(output/'summary.json').read_bytes()
            self.assertEqual(observer.main(args),1);self.assertEqual((output/'summary.json').read_bytes(),before)

    def test_persisted_receipts_profiles_rounds_and_binary_are_revalidated(self):
        with tempfile.TemporaryDirectory() as directory:
            root=Path(directory);build=root/'build';(build/'Release').mkdir(parents=True);exe=build/'Release/gui_allocation_observer.exe';exe.write_bytes(b'unit-fixture-only')
            output=root/'result';output.mkdir();source=observer.runner.source_manifest(ROOT);data=profile()
            def record(args):
                path=Path(args[args.index('--output')+1]);receipt=dict(schema_version=2,status='passed',exit_code=0,failure=None,source_changed_during_run=False,
                    executable_changed_during_run=False,source_sha256=source,fixture_sha256={k:v for k,v in source.items() if k.startswith('fixtures/')},
                    command=[str(exe.resolve())],executable=dict(path=str(exe.resolve()),sha256=observer.runner.sha256(exe)),source_commit='unit-fixture',stdout=json.dumps(data))
                path.write_text(json.dumps(receipt),encoding='utf-8');return 0
            with mock.patch.object(observer.runner,'main',side_effect=record),mock.patch.object(observer.runner,'git',return_value='unit-fixture'):
                summary=observer.collect(build,output)
            path=output/'summary.json';path.write_text(json.dumps(summary),encoding='utf-8');observer.verify_results(output,build)
            changed=copy.deepcopy(summary);changed['jobs'].reverse();path.write_text(json.dumps(changed),encoding='utf-8')
            with self.assertRaises(ValueError):observer.verify_results(output,build)
            path.write_text(json.dumps(summary),encoding='utf-8');profile_path=output/'round-1/profile.json';profile_path.write_text('{}',encoding='utf-8')
            with self.assertRaises(ValueError):observer.verify_results(output,build)


if __name__=='__main__':unittest.main()
