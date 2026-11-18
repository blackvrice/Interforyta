import contextlib
import copy
import io
import json
import math
from pathlib import Path
import sys
import tempfile
import unittest
ROOT=Path(__file__).resolve().parents[1];sys.path.insert(0,str(ROOT/'tools'))
import controlled_change as task
import run_controlled_change as native


def stderr(mode):
    if mode=='builder':return ''
    if mode=='hybrid':return json.dumps(dict(hybrid_execution=dict(mode='hybrid-cpp-style',frames=18,style_revision=1,style_load_attempts=1,style_load_successes=1)))
    return json.dumps(dict(dsl_execution=dict(mode='cpp-aot' if mode=='aot' else 'ast-interpreter',frontend_calls=0 if mode=='aot' else 2,interpreted_frames=0 if mode=='aot' else 18,compiled_frames=18 if mode=='aot' else 0)))


class ControlledChangeTests(unittest.TestCase):
    def original(self,mode):return {name:(ROOT/name).read_bytes() for name in task.PATHS[mode]}

    def test_protocol_registers_twelve_cases_and_null_productivity_milestones(self):
        p=task.load_protocol();self.assertEqual((p['expected_builds'],p['successful_recordings'],p['successful_frames']),(60,48,864))
        self.assertTrue(all(p[k] is None for k in ('ttfa_ms','ttfi_ms','tfc_ms','ttm_ms','blind_ttd_ms')))

    def test_real_source_patch_anchors_and_exact_restore_for_all_paths(self):
        for mode in task.MODES:
            original=self.original(mode);variants=task.patches(mode,original)
            self.assertEqual(variants['baseline'],original);self.assertEqual(variants['restore'],original);self.assertEqual(variants['change'],variants['recovery'])
            self.assertNotEqual(variants['known-fault'],variants['change']);self.assertTrue(all(b'missing_metric' not in v for v in variants['change'].values()))
            self.assertIn(b'missing_metric',variants['known-fault'][task.PATHS[mode][0]])

    def test_ast_aot_share_one_authoring_patch_and_independent_execution_paths(self):
        a=task.patches('ast',self.original('ast'));b=task.patches('aot',self.original('aot'));self.assertEqual(a,b)
        self.assertNotEqual(task.TARGETS['ast'],task.TARGETS['aot'])

    def test_patch_fails_if_actual_authoring_anchor_drifted(self):
        for mode in task.MODES:
            files=self.original(mode);files[task.PATHS[mode][0]]=b'changed source'
            with self.assertRaises(ValueError):task.patches(mode,files)

    def test_source_diff_separates_hand_authored_files_from_generated_outputs(self):
        for mode in task.MODES:
            old=self.original(mode);new=task.patches(mode,old)['change'];patch,m=task.source_diff(old,new)
            self.assertEqual(m['file_count'],2 if mode=='hybrid' else 1);self.assertEqual(m['added_lines'],dict(builder=3,ast=2,aot=2,hybrid=4)[mode])
            self.assertEqual(m['removed_lines'],m['added_lines']);self.assertIn(b'Apply change',patch);self.assertNotIn('generated_renderers.hpp',m['changed_files'])

    def test_reference_changes_dashboard_only_and_preserves_actual_callback_values(self):
        before=task.reference('builder',False);after=task.reference('builder',True);self.assertEqual(before['frames'][:9],after['frames'][:9])
        values=[]
        for frame in after['frames'][9:]:
            for node in frame['nodes']:
                if node['role']=='metric':self.assertTrue(node['text'].startswith('Metric • '))
                if node['id']=='dashboard.card.latency':values.append(node['value'])
                if node['id']=='dashboard.update-latency':self.assertEqual((node['text'],node['bounds'][2:]),('Apply change',[192,36]))
        self.assertEqual(values[0],24);self.assertEqual(values[-1],42)

    def test_validator_synthetic_records_do_not_claim_native_processes(self):
        for mode in task.MODES:
            for changed in (False,True):
                v=task.validate_recording(task.reference(mode,changed),stderr(mode),mode,changed);self.assertEqual(v['verified_frames'],18);self.assertNotIn('native_processes',v)

    def test_wrong_paint_bounds_label_types_and_execution_rejected(self):
        a=task.reference('builder',True);a['frames'][10]['nodes'][0]['enabled']=1
        with self.assertRaises(ValueError):task.validate_recording(a,'','builder',True)
        a=task.reference('builder',True);a['frames'][10]['paint'][-1]['text']='stale'
        with self.assertRaises(ValueError):task.validate_recording(a,'','builder',True)
        with self.assertRaises(ValueError):task.validate_recording(task.reference('aot',True),stderr('ast'),'aot',True)

    def test_native_compiler_and_dsl_checker_diagnostics_are_distinct_stages(self):
        for mode in task.MODES:
            cpp=mode in ('builder','hybrid');message='app.hpp(90,31): error C2039: missing_metric is not a member' if cpp else "dashboard_change.gui:13:64: E_NAME: unknown binding 'card.missing_metric'"
            build=dict(status='passed' if mode=='ast' else 'failed',exit_code=0 if mode=='ast' else 1,stdout=message if mode!='ast' else '',stderr='')
            run=dict(status='failed',exit_code=1,stdout='',stderr=message) if mode=='ast' else None
            d=task.diagnostic(mode,build,run);self.assertEqual(d['stage'],task.load_protocol()['expected_rejection'][mode]);self.assertIsNone(d['blind_ttd_ms'])

    def test_missing_expected_diagnostic_or_stale_binary_run_rejected(self):
        build=dict(status='failed',exit_code=1,stdout='different compiler error',stderr='')
        with self.assertRaises(ValueError):task.diagnostic('builder',build)
        build['stdout']='app.hpp(90,31): error C2039: missing_metric is not a member'
        with self.assertRaises(ValueError):task.diagnostic('builder',build,dict(status='passed',exit_code=0))

    def test_statistics_require_three_snapshots_and_no_nan_or_boolean_durations(self):
        jobs=[dict(mode=m,stages=[dict(stage=s,build_wall_ms=r,apply_build_validate_ms=r+1,patch_apply_ms=0.1,native_wall_ms=None if s=='known-fault' and m!='ast' else 0.2) for s in task.STAGES]) for r in (1,2,3) for m in task.MODES]
        g=native.aggregate(jobs);self.assertEqual(len(g),20);self.assertEqual(g[0]['metrics']['build_wall_ms']['median'],2)
        for bad in (math.nan,math.inf,True):
            broken=copy.deepcopy(jobs);broken[0]['stages'][0]['build_wall_ms']=bad
            with self.assertRaises(ValueError):native.aggregate(broken)
        with self.assertRaises(ValueError):native.aggregate(jobs[:-1])

    def test_existing_output_and_outside_workspace_protected(self):
        with tempfile.TemporaryDirectory() as folder:
            output=Path(folder);marker=output/'keep';marker.write_bytes(b'untouched')
            with contextlib.redirect_stderr(io.StringIO()):self.assertEqual(native.main(['--output',str(output),'--workspace',str(output/'work')]),1)
            self.assertEqual(marker.read_bytes(),b'untouched');self.assertFalse((output/'summary.json').exists())
            with self.assertRaises(ValueError):native.collect(output,output/'outside-workspace')


if __name__=='__main__':unittest.main()
