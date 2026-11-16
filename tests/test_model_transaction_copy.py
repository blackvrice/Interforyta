import copy
import json
from pathlib import Path
import sys
import tempfile
import unittest
from unittest import mock

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0,str(ROOT/'tools'))
import model_transaction_copy as study


class TransactionCopyTests(unittest.TestCase):
    def test_all_registered_profiles_match_and_control_has_no_counts(self):
        for size,mode,probe in study.process_order():
            data = study.expected_record(mode,size,probe)
            self.assertEqual(study.validate_record(data,mode,size,probe)['verified_frames'],7)
            if probe == 'control': self.assertTrue(all(row['counters'] is None for row in data['steps']))
            reference = study.expected_record('cpp-builder',size,'control')
            self.assertEqual([row['frame'] for row in data['steps']],[row['frame'] for row in reference['steps']])

    def test_rejected_typed_input_exposes_different_copy_boundary(self):
        for mode in study.MODES:
            data = study.expected_record(mode,128,'counts'); counts = [row['counters']['copies'] for row in data['steps']]
            self.assertEqual(counts,[0,0,int(mode=='hybrid-cpp-style'),1,1,1,0])
            self.assertEqual(data['steps'][4]['frame']['nodes'][-2]['value'],127)
            self.assertEqual(data['steps'][5]['frame']['nodes'][-2]['value'],128)

    def test_copy_counters_are_strictly_typed_and_complete(self):
        for field,value in [('copies',True),('attempts',0),('records',7),('fields',23),('scalars',1),('unclassified',1)]:
            data = study.expected_record('cpp-builder',8,'counts'); data['steps'][3]['counters'][field] = value
            with self.subTest(field=field), self.assertRaises(ValueError): study.validate_record(data,'cpp-builder',8,'counts')
        data = study.expected_record('cpp-builder',8,'counts'); del data['steps'][3]['counters']['copies']
        with self.assertRaises(ValueError): study.validate_record(data,'cpp-builder',8,'counts')

    def test_dsl_payload_scalars_fields_and_execution_are_not_conflated_with_scope(self):
        data = study.expected_record('ast-interpreter',32,'counts'); row = data['steps'][3]['counters']
        self.assertEqual((row['records'],row['fields'],row['scalars']),(32,96,22))
        for kind in ('scalar','policy','execution'):
            changed = copy.deepcopy(data)
            if kind == 'scalar': changed['steps'][3]['counters']['scalars'] = 0
            elif kind == 'policy': changed['execution_policy'] = 'copy-environment'
            else: changed['execution']['compiled_frames'] = 7
            with self.subTest(kind=kind), self.assertRaises(ValueError): study.validate_record(changed,'ast-interpreter',32,'counts')

    def test_timing_memory_and_control_zeros_are_not_accepted(self):
        for field,value in [('timings',{}),('allocation_bytes',0),('teardown_counters',dict.fromkeys(study.COUNTERS,0))]:
            data = study.expected_record('hybrid-cpp-style',8,'control'); data[field] = value
            with self.subTest(field=field), self.assertRaises(ValueError): study.validate_record(data,'hybrid-cpp-style',8,'control')

    def test_rollback_witness_and_phase_sequence_are_checked(self):
        for kind in ('rollback','paint','missing','reorder'):
            data = study.expected_record('cpp-aot',128,'counts')
            if kind == 'rollback': data['steps'][4]['frame']['nodes'][-2]['value'] += 1
            elif kind == 'paint': data['steps'][4]['frame']['paint'].pop()
            elif kind == 'missing': data['steps'].pop()
            else: data['steps'].reverse()
            with self.subTest(kind=kind), self.assertRaises(ValueError): study.validate_record(data,'cpp-aot',128,'counts')

    def test_owner_lifetime_and_hybrid_execution_evidence_are_required(self):
        for field,value in [('teardown_rejected',False),('retained_frame_preserved',False),('rollback_checks',2)]:
            data = study.expected_record('hybrid-cpp-style',8,'counts'); data[field] = value
            with self.subTest(field=field), self.assertRaises(ValueError): study.validate_record(data,'hybrid-cpp-style',8,'counts')
        data = study.expected_record('hybrid-cpp-style',8,'counts'); data['execution']['style_load_attempts'] = 0
        with self.assertRaises(ValueError): study.validate_record(data,'hybrid-cpp-style',8,'counts')

    def test_protocol_and_identity_are_typed_and_bounded(self):
        for size in (True,0,129):
            with self.assertRaises(ValueError): study.expected_record('cpp-builder',size,'counts')
        with self.assertRaises(ValueError): study.expected_record('unknown',8,'counts')
        with tempfile.TemporaryDirectory() as directory:
            data = study.load_protocol(); data['timings'] = 0; path = Path(directory)/'protocol.json'; path.write_text(json.dumps(data),encoding='utf-8')
            with mock.patch.object(study,'PROTOCOL',path), self.assertRaises(ValueError): study.load_protocol()

    def test_process_order_requires_both_probes_and_missing_binary_fails(self):
        order = study.process_order(); self.assertEqual(len(order),24)
        self.assertEqual(order[:2],[(8,'cpp-builder','counts'),(8,'cpp-builder','control')])
        with tempfile.TemporaryDirectory() as directory:
            output = Path(directory)/'result'; output.mkdir()
            with self.assertRaises(FileNotFoundError): study.collect(Path(directory)/'absent',output)

    def test_cli_forwards_configuration_and_preserves_existing_output(self):
        with tempfile.TemporaryDirectory() as directory, mock.patch.object(study,'collect',return_value={'status':'passed'}) as collect:
            output = Path(directory)/'result'; args = ['--build',directory,'--output',str(output),'--configuration','Debug']
            self.assertEqual(study.main(args),0); self.assertEqual(collect.call_args.args[-1],'Debug')
            previous = (output/'summary.json').read_bytes()
            self.assertEqual(study.main(args),1); self.assertEqual((output/'summary.json').read_bytes(),previous)


if __name__ == '__main__': unittest.main()
