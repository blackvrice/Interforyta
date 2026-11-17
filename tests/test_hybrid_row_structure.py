import contextlib
import io
import json
from pathlib import Path
import sys
import tempfile
import unittest
from unittest import mock
ROOT=Path(__file__).resolve().parents[1]; sys.path.insert(0,str(ROOT/'tools'))
import hybrid_row_structure as study


class RowStructureTests(unittest.TestCase):
    def test_all_policies_controls_have_same_cards_and_full_frames(self):
        self.assertEqual(len(study.process_order()),12)
        for size,policy,probe in study.process_order():
            data=study.expected_record(size,policy,probe); self.assertEqual(study.validate_record(data,size,policy,probe)['verified_frames'],21)
            before=study.expected_record(size,'whole-model','control')
            self.assertEqual([(s['cards'],s['frame']) for s in data['steps']],[(s['cards'],s['frame']) for s in before['steps']])

    def test_created_rows_and_retained_references_are_separate_from_copies(self):
        data=study.expected_record(8,'shared-rows','counts')
        self.assertEqual(data['steps'][0]['counters']['row_creations'],8)
        for index,retained in ((1,8),(2,9),(4,8),(6,8),(11,9),(13,0),(15,0),(18,1),(19,0)):
            counters=data['steps'][index]['counters']; self.assertEqual(counters['structural_table_builds'],1); self.assertEqual(counters['retained_pointer_copies'],retained)
            self.assertEqual(counters['row_copies'],0)
        self.assertEqual(data['steps'][3]['counters']['table_copies'],1)
        self.assertEqual(data['steps'][3]['counters']['pointer_slots_copied'],9)

    def test_remount_clear_and_partial_insert_do_not_revive_old_values(self):
        data=study.expected_record(32,'shared-rows','counts'); steps=data['steps']
        self.assertEqual(steps[6]['cards'][0],dict(id='added',title='Added restored',value=7))
        self.assertEqual(steps[11]['cards'],steps[10]['cards']); self.assertEqual(steps[11]['counters']['row_creations'],1)
        self.assertEqual(steps[13]['cards'],[]); self.assertEqual(steps[15]['cards'],[dict(id='item-0',title='Item new',value=2)])
        self.assertEqual(steps[17]['cards'][0]['value'],3); self.assertEqual(steps[-1]['cards'],[])

    def test_missing_identity_evidence_stale_counts_and_histories_are_rejected(self):
        for field,value in [('shared_identity_verified',None),('history_roots_verified',20),('stale_rejections',3),('rollback_checks',3),('teardown_probe_frames',0)]:
            data=study.expected_record(8,'shared-rows','counts'); data[field]=value
            with self.subTest(field=field),self.assertRaises(ValueError): study.validate_record(data,8,'shared-rows','counts')

    def test_boolean_zero_omitted_creation_and_reference_counts_are_rejected(self):
        for field,value in [('row_creations',0),('structural_table_builds',0),('retained_pointer_copies',0),('model_copies',True)]:
            data=study.expected_record(128,'shared-rows','counts'); data['steps'][1]['counters'][field]=value
            with self.subTest(field=field),self.assertRaises(ValueError): study.validate_record(data,128,'shared-rows','counts')
        data=study.expected_record(8,'shared-rows','counts'); del data['steps'][1]['counters']['row_creations']
        with self.assertRaises(ValueError): study.validate_record(data,8,'shared-rows','counts')

    def test_control_null_timing_and_memory_stay_unmeasured(self):
        for kind in ('counter','time','bytes','frame','cards'):
            data=study.expected_record(8,'whole-model','control')
            if kind=='counter': data['steps'][0]['counters']=dict.fromkeys(study.COUNTERS,0)
            elif kind=='time': data['timings']={}
            elif kind=='bytes': data['allocation_bytes']=0
            elif kind=='frame': data['steps'][2]['frame']['paint'].pop()
            else: data['steps'][2]['cards'].reverse()
            with self.subTest(kind=kind),self.assertRaises(ValueError): study.validate_record(data,8,'whole-model','control')

    def test_protocol_size_order_and_missing_binary_are_strict(self):
        for size in (True,0,129):
            with self.assertRaises(ValueError): study.expected_record(size,'shared-rows','counts')
        with tempfile.TemporaryDirectory() as directory:
            data=study.load_protocol(); data['phases'].reverse(); path=Path(directory)/'protocol.json'; path.write_text(json.dumps(data),encoding='utf-8')
            with mock.patch.object(study,'PROTOCOL',path),self.assertRaises(ValueError): study.load_protocol()
            output=Path(directory)/'result'; output.mkdir()
            with self.assertRaises(FileNotFoundError): study.collect(Path(directory)/'missing',output)

    def test_cli_forwards_configuration_and_never_replaces_results(self):
        with tempfile.TemporaryDirectory() as directory,mock.patch.object(study,'collect',return_value={'status':'passed'}) as collect,contextlib.redirect_stdout(io.StringIO()),contextlib.redirect_stderr(io.StringIO()):
            output=Path(directory)/'result'; args=['--build',directory,'--output',str(output),'--configuration','Debug']
            self.assertEqual(study.main(args),0); self.assertEqual(collect.call_args.args[-1],'Debug')
            previous=(output/'summary.json').read_bytes(); self.assertEqual(study.main(args),1); self.assertEqual((output/'summary.json').read_bytes(),previous)


if __name__=='__main__': unittest.main()
