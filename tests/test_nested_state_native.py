import contextlib
import copy
import io
from pathlib import Path
import sys
import tempfile
import unittest
ROOT=Path(__file__).resolve().parents[1];sys.path.insert(0,str(ROOT/'tools'))
import authoring_nested_state as protocol
import verify_nested_state as native


class NativeNestedValidationTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):cls.trace=protocol.reference_trace()

    def record(self,mode='ast-copy'):
        compiled=mode.startswith('aot');shared=mode.endswith('shared')
        return dict(schema_version=1,case_id='p2-nested-state-lifecycle-v1',origin='native-candidate',mode=mode,
                    protocol_sha256=native.runner.sha256(protocol.PROTOCOL),tokens_sha256=native.runner.sha256(ROOT/'fixtures/tokens.json'),
                    dsl_source_sha256=native.runner.sha256(ROOT/'prototypes/declarative-dsl/nested_state.gui'),steps=copy.deepcopy(self.trace),
                    execution=dict(prepare_calls=98,checkpoint_frames=76,binding_sends=22,action_callbacks=21,successful_callbacks=20,frontend_calls=0 if compiled else 3,
                                   interpreted_evaluations=0 if compiled else 98,compiled_evaluations=98 if compiled else 0,shared_scopes=shared,scope_forks=100,
                                   deep_environment_copies=0 if shared else 100,collection_records_copied=0 if shared else 500,expired_owner_witnesses=3,retained_frame_unchanged=True))

    def rejects(self,change,mode='ast-copy'):
        data=self.record(mode);change(data)
        with self.assertRaises((ValueError,KeyError,TypeError)):native.validate_record(data,mode)

    def test_four_synthetic_validator_fixtures_require_no_process_claim(self):
        for mode in native.DSL_MODES:
            v=native.validate_record(self.record(mode),mode)
            self.assertEqual((v['verified_frames'],v['logical_created'],v['logical_released'],v['final_live']),(76,47,47,0))
            self.assertNotIn('native_processes',v)

    def test_reference_wrong_mode_and_extra_native_claim_rejected(self):
        for key,value in [('origin','reference-oracle'),('mode','aot-copy'),('native_verified',True),('schema_version',True)]:
            with self.subTest(key=key):self.rejects(lambda d:d.update({key:value}))

    def test_compiled_domain_tokens_and_dsl_source_hashes_checked(self):
        for key in ('protocol_sha256','tokens_sha256','dsl_source_sha256'):self.rejects(lambda d:d.update({key:'0'*64}))

    def test_typed_cells_hidden_generation_lifetime_and_journal_checked(self):
        changes=[lambda d:d['steps'][8]['owners'][0]['cells'][0].update(visible=False),
                 lambda d:d['steps'][12]['owners'][0]['cells'][0].update(generation=1),
                 lambda d:d['steps'][18]['results'][0]['journal'].reverse(),
                 lambda d:d['steps'][36]['results'][0].update(status='rejected-type'),
                 lambda d:d['steps'][39]['owners'][0].update(alive=True)]
        for change in changes:self.rejects(change)

    def test_full_paint_and_node_types_checked(self):
        self.rejects(lambda d:d['steps'][0]['frames'][0]['frame']['paint'][0].update(color='#000000'))
        self.rejects(lambda d:d['steps'][0]['frames'][0]['frame']['nodes'][0].update(enabled=1))

    def test_ast_and_aot_actual_evaluations_must_match_separate_prepares(self):
        for mode in native.DSL_MODES:
            key='compiled_evaluations' if mode.startswith('aot') else 'interpreted_evaluations'
            self.rejects(lambda d:d['execution'].update({key:76}),mode)
            self.rejects(lambda d:d['execution'].update(frontend_calls=1),mode)

    def test_bound_button_and_action_callbacks_are_distinct(self):
        for key,value in [('binding_sends',20),('action_callbacks',22),('successful_callbacks',21),('prepare_calls',76)]:
            self.rejects(lambda d:d['execution'].update({key:value}))

    def test_copy_shared_scope_paths_cannot_be_relabeled(self):
        self.rejects(lambda d:d['execution'].update(deep_environment_copies=0))
        self.rejects(lambda d:d['execution'].update(collection_records_copied=1),'ast-shared')
        self.rejects(lambda d:d['execution'].update(shared_scopes=False),'aot-shared')

    def test_weak_owner_immutable_frame_and_counter_types_checked(self):
        for key,value in [('expired_owner_witnesses',0),('retained_frame_unchanged',False),('scope_forks',False)]:
            self.rejects(lambda d:d['execution'].update({key:value}))

    def test_existing_output_never_overwritten(self):
        with tempfile.TemporaryDirectory() as folder:
            output=Path(folder);marker=output/'keep';marker.write_bytes(b'untouched')
            with contextlib.redirect_stderr(io.StringIO()):
                self.assertEqual(native.main(['--executable','missing.exe','--mode','ast-copy','--output',str(output)]),1)
            self.assertEqual(marker.read_bytes(),b'untouched');self.assertFalse((output/'summary.json').exists())

    def hybrid(self):
        return dict(schema_version=1,case_id='p2-nested-state-lifecycle-v1',origin='native-candidate',mode='hybrid',protocol_sha256=native.runner.sha256(protocol.PROTOCOL),
                    tokens_sha256=native.runner.sha256(ROOT/'fixtures/tokens.json'),style_sha256=native.runner.sha256(ROOT/'prototypes/hybrid-cpp-style/nested_state.gstyle'),steps=copy.deepcopy(self.trace),
                    execution=dict(prepare_calls=98,checkpoint_frames=76,callback_calls=22,successful_callbacks=20,native_evaluations=98,
                                   style_load_attempts=3,style_load_successes=3,style_revisions=3,expired_owner_witnesses=3,expired_style_witnesses=3,retained_frame_unchanged=True))

    def test_hybrid_validator_fixture_has_separate_style_and_snapshot_counts(self):
        self.assertEqual(native.validate_record(self.hybrid(),'hybrid')['verified_frames'],76)
        self.assertEqual(native.MODES,protocol.MODES)

    def test_hybrid_requires_current_style_hash_and_three_real_owner_style_lifetimes(self):
        for key,value in [('style_load_attempts',1),('expired_style_witnesses',0),('native_evaluations',76),('callback_calls',21),('style_revisions',True)]:
            data=self.hybrid();data['execution'][key]=value
            with self.assertRaises(ValueError):native.validate_record(data,'hybrid')
        data=self.hybrid();data['style_sha256']='0'*64
        with self.assertRaises(ValueError):native.validate_record(data,'hybrid')

    def test_hybrid_has_no_dsl_execution_or_extra_claims(self):
        for key,value in [('dsl_source_sha256','0'*64),('native_verified',True),('origin','reference-oracle')]:
            data=self.hybrid();data[key]=value
            with self.assertRaises(ValueError):native.validate_record(data,'hybrid')

    def test_hybrid_reparent_and_owner_recreation_still_require_full_state(self):
        data=self.hybrid();data['steps'][18]['owners'][0]['cells'][0]['count']+=1
        with self.assertRaises(ValueError):native.validate_record(data,'hybrid')
        data=self.hybrid();data['steps'][37]['owners'][2]['token']=1
        with self.assertRaises(ValueError):native.validate_record(data,'hybrid')


if __name__=='__main__':unittest.main()
