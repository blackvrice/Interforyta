import copy
import contextlib
import io
import json
from pathlib import Path
import sys
import tempfile
import unittest
from unittest import mock

ROOT = Path(__file__).resolve().parents[1]; sys.path.insert(0,str(ROOT/'tools'))
import hybrid_input_preflight as study


class HybridInputTests(unittest.TestCase):
    def test_all_sizes_policies_and_probes_have_identical_frames(self):
        self.assertEqual(len(study.process_order()),12)
        for size,policy,probe in study.process_order():
            data = study.expected_record(size,policy,probe)
            self.assertEqual(study.validate_record(data,size,policy,probe)['verified_frames'],7)
            original = study.expected_record(size,'callback-type','control')
            self.assertEqual([row['frame'] for row in data['steps']],[row['frame'] for row in original['steps']])

    def test_only_typed_rejection_counters_change(self):
        for size in study.SIZES:
            before = study.expected_record(size,'callback-type','counts'); after = study.expected_record(size,'preflight-type','counts')
            self.assertEqual([row['counters']['copies'] for row in before['steps']],[0,0,1,1,1,1,0])
            self.assertEqual([row['counters']['copies'] for row in after['steps']],[0,0,0,1,1,1,0])
            before['input_policy'] = 'preflight-type'; before['steps'][2]['counters'] = dict.fromkeys(study.model_copy.COUNTERS,0)
            self.assertEqual(before,after)

    def test_wrong_policy_missing_metadata_and_type_counter_are_rejected(self):
        for field,value in [('input_policy','callback-type'),('registered_typed_inputs',True),('input_protocol_sha256','0'*64)]:
            data = study.expected_record(8,'preflight-type','counts'); data[field] = value
            with self.subTest(field=field), self.assertRaises(ValueError): study.validate_record(data,8,'preflight-type','counts')
        data = study.expected_record(8,'preflight-type','counts'); data['steps'][2]['counters']['copies'] = 1
        with self.assertRaises(ValueError): study.validate_record(data,8,'preflight-type','counts')

    def test_domain_rejection_and_partial_write_still_require_staging(self):
        for phase in (3,4,5):
            data = study.expected_record(128,'preflight-type','counts'); data['steps'][phase]['counters']['copies'] = 0
            with self.subTest(phase=phase), self.assertRaises(ValueError): study.validate_record(data,128,'preflight-type','counts')
        data = study.expected_record(128,'preflight-type','counts'); data['steps'][4]['frame']['nodes'][-2]['value'] += 1
        with self.assertRaises(ValueError): study.validate_record(data,128,'preflight-type','counts')

    def test_control_null_memory_timing_and_execution_are_strict(self):
        for kind in ('counter','memory','time','execution','teardown'):
            data = study.expected_record(8,'preflight-type','control')
            if kind == 'counter': data['steps'][2]['counters'] = dict.fromkeys(study.model_copy.COUNTERS,0)
            elif kind == 'memory': data['allocation_bytes'] = 0
            elif kind == 'time': data['timings'] = {}
            elif kind == 'execution': data['execution']['native_frames'] = 6
            else: data['teardown_rejected'] = False
            with self.subTest(kind=kind), self.assertRaises(ValueError): study.validate_record(data,8,'preflight-type','control')

    def test_protocol_and_size_are_bounded_and_default_is_preserved(self):
        for size in (True,0,129):
            with self.assertRaises(ValueError): study.expected_record(size,'preflight-type','counts')
        with tempfile.TemporaryDirectory() as directory:
            data = study.load_protocol(); data['default_policy'] = 'preflight-type'; path = Path(directory)/'protocol.json'; path.write_text(json.dumps(data),encoding='utf-8')
            with mock.patch.object(study,'PROTOCOL',path), self.assertRaises(ValueError): study.load_protocol()

    def test_missing_required_binary_fails_without_dropping_a_policy(self):
        self.assertEqual(study.process_order()[:4],[(8,p,q) for p in study.POLICIES for q in study.PROBES])
        with tempfile.TemporaryDirectory() as directory:
            output = Path(directory)/'result'; output.mkdir()
            with self.assertRaises(FileNotFoundError): study.collect(Path(directory)/'absent',output)

    def test_cli_forwards_configuration_and_does_not_replace_results(self):
        with tempfile.TemporaryDirectory() as directory, mock.patch.object(study,'collect',return_value={'status':'passed'}) as collect, contextlib.redirect_stdout(io.StringIO()), contextlib.redirect_stderr(io.StringIO()):
            output = Path(directory)/'result'; args = ['--build',directory,'--output',str(output),'--configuration','Debug']
            self.assertEqual(study.main(args),0); self.assertEqual(collect.call_args.args[-1],'Debug')
            original = (output/'summary.json').read_bytes(); self.assertEqual(study.main(args),1); self.assertEqual((output/'summary.json').read_bytes(),original)


if __name__ == '__main__': unittest.main()
