import contextlib
import copy
import io
import json
from pathlib import Path
import sys
import tempfile
import unittest
ROOT=Path(__file__).resolve().parents[1]; sys.path.insert(0, str(ROOT/'tools'))
import authoring_nested_state as protocol
import verify_nested_state_builder as native


class NestedBuilderValidatorTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        # Synthetic validator input only, never recorded or claimed as native evidence.
        trace=protocol.reference_trace()
        sent=sum(r['status']=='sent' for s in trace for r in s['results'])
        callbacks=sum(r['status'] in ('sent','rejected-type','rejected-overflow') and r['op'] in ('send','send_saved') for s in trace for r in s['results'])
        cls.record=dict(schema_version=1, case_id='p2-nested-state-lifecycle-v1', mode='builder', origin='native-candidate',
                        protocol_sha256=native.runner.sha256(protocol.PROTOCOL), tokens_sha256=native.runner.sha256(ROOT/'fixtures/tokens.json'), steps=trace,
                        execution=dict(prepare_calls=76+callbacks, checkpoint_frames=76, callback_calls=callbacks, successful_callbacks=sent,
                                       native_created=100, native_destroyed=100, native_live=0, native_rebuilds=40, expired_owner_witnesses=3, retained_frame_unchanged=True))

    def rejects(self, change):
        data=copy.deepcopy(self.record); change(data)
        with self.assertRaises((ValueError,KeyError,TypeError)): native.validate_record(data)

    def test_accepts_validator_fixture_without_native_process_claim(self):
        v=native.validate_record(self.record)
        self.assertEqual((v['verified_checkpoints'],v['verified_frames'],v['logical_created'],v['logical_released']),(40,76,47,47))
        self.assertNotIn('native_processes',v)

    def test_reference_or_other_mode_or_extra_claim_rejected(self):
        for name,value in [('origin','reference-oracle'),('mode','ast-copy'),('native_verified',True),('schema_version',True)]:
            with self.subTest(name=name): self.rejects(lambda d: d.update({name:value}))

    def test_compiled_protocol_and_tokens_must_match(self):
        for name in ('protocol_sha256','tokens_sha256'):
            self.rejects(lambda d: d.update({name:'0'*64}))

    def test_whole_state_journal_owner_and_frame_are_checked(self):
        mutations=[lambda d:d['steps'][12]['owners'][0]['cells'][0].update(generation=999),
                   lambda d:d['steps'][18]['results'][0]['journal'].reverse(),
                   lambda d:d['steps'][35]['owners'][0].update(alive=True),
                   lambda d:d['steps'][33]['slots'][0].update(status='active'),
                   lambda d:d['steps'][0]['frames'][0]['frame']['paint'][0].update(color='#000000'),
                   lambda d:d['steps'][0]['frames'][0]['frame']['nodes'][0].update(enabled=1)]
        for change in mutations: self.rejects(change)

    def test_execution_requires_actual_callback_prepares_separate_from_frames(self):
        for key,value in [('prepare_calls',76),('callback_calls',0),('successful_callbacks',0),('checkpoint_frames',456),('expired_owner_witnesses',0)]:
            with self.subTest(key=key): self.rejects(lambda d:d['execution'].update({key:value}))

    def test_native_teardown_and_immutable_frame_required(self):
        for key,value in [('native_live',1),('native_destroyed',99),('native_created',0),('retained_frame_unchanged',False),('native_rebuilds',0),('native_rebuilds',999)]:
            with self.subTest(key=key): self.rejects(lambda d:d['execution'].update({key:value}))

    def test_counter_bool_or_missing_counter_rejected(self):
        self.rejects(lambda d:d['execution'].update(native_created=True))
        self.rejects(lambda d:d['execution'].pop('callback_calls'))

    def test_existing_output_is_never_overwritten(self):
        with tempfile.TemporaryDirectory() as folder:
            output=Path(folder); marker=output/'marker'; marker.write_bytes(b'keep')
            with contextlib.redirect_stderr(io.StringIO()):
                self.assertEqual(native.main(['--executable','missing.exe','--output',str(output)]),1)
            self.assertEqual(marker.read_bytes(),b'keep'); self.assertFalse((output/'summary.json').exists())


if __name__=='__main__': unittest.main()
