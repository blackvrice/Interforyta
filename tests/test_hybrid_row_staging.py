import contextlib
import io
import json
from pathlib import Path
import sys
import tempfile
import unittest
from unittest import mock
ROOT=Path(__file__).resolve().parents[1]; sys.path.insert(0,str(ROOT/'tools'))
import hybrid_row_staging as study


class RowStagingTests(unittest.TestCase):
    def test_all_policies_and_controls_preserve_all_eight_frames(self):
        self.assertEqual(len(study.process_order()),12)
        for size,policy,probe in study.process_order():
            data=study.expected_record(size,policy,probe); self.assertEqual(study.validate_record(data,size,policy,probe)['verified_frames'],8)
            original=study.expected_record(size,'whole-model','control')
            self.assertEqual([row['frame'] for row in data['steps']],[row['frame'] for row in original['steps']])
            self.assertEqual(data['steps'][6]['frame']['nodes'][2]['value'],1)
            self.assertEqual(data['steps'][6]['frame']['nodes'][-2]['value'],size)

    def test_normal_update_reduces_rows_but_pointer_table_is_accounted(self):
        for size in study.SIZES:
            before=study.expected_counts(size,'whole-model',5); after=study.expected_counts(size,'shared-rows',5)
            self.assertEqual((before['model_copies'],before['row_copies']),(1,size))
            self.assertEqual(after,dict(model_copies=1,root_refs_copied=1,table_copies=1,pointer_slots_copied=size,row_copies=1,row_fields_copied=3))
            self.assertEqual(study.expected_counts(size,'shared-rows',3),dict(model_copies=1,root_refs_copied=1,table_copies=0,pointer_slots_copied=0,row_copies=0,row_fields_copied=0))

    def test_zero_or_missing_pointer_table_and_bool_counters_are_rejected(self):
        for field,value in [('model_copies',0),('root_refs_copied',0),('table_copies',0),('pointer_slots_copied',0),('row_copies',True),('row_fields_copied',0)]:
            data=study.expected_record(128,'shared-rows','counts'); data['steps'][5]['counters'][field]=value
            with self.subTest(field=field),self.assertRaises(ValueError): study.validate_record(data,128,'shared-rows','counts')
        data=study.expected_record(128,'shared-rows','counts'); del data['steps'][5]['counters']['table_copies']
        with self.assertRaises(ValueError): study.validate_record(data,128,'shared-rows','counts')

    def test_partial_write_failure_is_counted_and_model_is_rolled_back(self):
        data=study.expected_record(8,'shared-rows','counts')
        self.assertEqual(data['steps'][4]['counters']['row_copies'],1)
        self.assertEqual(data['steps'][4]['frame']['nodes'][-2]['value'],7)
        data['steps'][4]['frame']['nodes'][-2]['value']=8
        with self.assertRaises(ValueError): study.validate_record(data,8,'shared-rows','counts')

    def test_controls_timing_memory_and_lifetime_metadata_are_strict(self):
        for kind in ('counts','time','bytes','execution','teardown','sequence'):
            data=study.expected_record(32,'shared-rows','control')
            if kind=='counts': data['steps'][0]['counters']=dict.fromkeys(study.COUNTERS,0)
            elif kind=='time': data['timings']={}
            elif kind=='bytes': data['allocation_bytes']=0
            elif kind=='execution': data['execution']['native_frames']=7
            elif kind=='teardown': data['teardown_rejected']=False
            else: data['steps'].reverse()
            with self.subTest(kind=kind),self.assertRaises(ValueError): study.validate_record(data,32,'shared-rows','control')

    def test_protocol_scope_and_size_are_fixed(self):
        for size in (True,0,129):
            with self.assertRaises(ValueError): study.expected_record(size,'whole-model','counts')
        with tempfile.TemporaryDirectory() as directory:
            data=study.load_protocol(); data['scope']='general-mutation'; path=Path(directory)/'protocol.json'; path.write_text(json.dumps(data),encoding='utf-8')
            with mock.patch.object(study,'PROTOCOL',path),self.assertRaises(ValueError): study.load_protocol()

    def test_missing_binary_is_not_silently_excluded(self):
        self.assertEqual(study.process_order()[:4],[(8,p,q) for p in study.POLICIES for q in study.PROBES])
        with tempfile.TemporaryDirectory() as directory:
            output=Path(directory)/'result'; output.mkdir()
            with self.assertRaises(FileNotFoundError): study.collect(Path(directory)/'missing',output)

    def test_cli_keeps_existing_results_and_forwards_configuration(self):
        with tempfile.TemporaryDirectory() as directory,mock.patch.object(study,'collect',return_value={'status':'passed'}) as collect,contextlib.redirect_stdout(io.StringIO()),contextlib.redirect_stderr(io.StringIO()):
            output=Path(directory)/'result'; args=['--build',directory,'--output',str(output),'--configuration','Debug']
            self.assertEqual(study.main(args),0); self.assertEqual(collect.call_args.args[-1],'Debug')
            previous=(output/'summary.json').read_bytes(); self.assertEqual(study.main(args),1); self.assertEqual((output/'summary.json').read_bytes(),previous)


if __name__=='__main__': unittest.main()
