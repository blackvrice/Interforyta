import copy
import json
from pathlib import Path
import sys
import tempfile
import unittest
from unittest import mock

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'tools'))
import compare_dsl_scopes as scopes
from test_authoring_scale import profile as scale_profile


def profile(mode='ast-interpreter', size=8, policy='copy-environment', probe='timing', check=False):
    data = scale_profile(mode, size, check=check or probe == 'counts')
    data.update(scope_protocol_sha256=scopes.runner.sha256(scopes.PROTOCOL), scope_policy=policy, scope_probe='counters' if probe == 'counts' else 'timing')
    for row in data['samples']: row['scope_counters'] = scopes.expected_counts(size, policy) if probe == 'counts' else None
    return data


class ScopeTests(unittest.TestCase):
    def test_copy_records_grow_quadratically_and_shared_forks_still_occur(self):
        for size in scopes.scale.SIZES:
            copied = scopes.expected_counts(size, 'copy-environment'); shared = scopes.expected_counts(size, 'shared-environment')
            self.assertEqual(copied['collection_records_copied'], 9 * size * size)
            self.assertEqual(shared['collection_records_copied'], 0)
            self.assertEqual(shared['forks'], copied['forks']); self.assertEqual(shared['lookups'], copied['lookups'])

    def test_both_policies_and_execution_modes_verify_same_witness(self):
        for mode in scopes.MODES:
            for policy in scopes.POLICIES:
                for probe in ('counts', 'timing'):
                    rows = scopes.validate_profile(profile(mode=mode, policy=policy, probe=probe), mode, 8, policy, probe)
                    self.assertEqual(len(rows), 2 if probe == 'counts' else 13)

    def test_instrumented_results_cannot_contaminate_timing(self):
        data = profile(); data['samples'][0]['scope_counters'] = scopes.expected_counts(8, 'copy-environment')
        with self.assertRaises(ValueError): scopes.validate_profile(data, 'ast-interpreter', 8, 'copy-environment', 'timing')
        with self.assertRaises(ValueError): scopes.validate_profile(profile(probe='counts'), 'ast-interpreter', 8, 'copy-environment', 'timing')

    def test_counters_detect_partial_counting_wrong_locals_and_bool_substitution(self):
        for field, value in (('collection_records_copied', 8), ('scalar_bindings_copied', 0), ('missing_lookups', True), ('bindings_written', 0)):
            data = profile(probe='counts'); data['samples'][0]['scope_counters'][field] = value
            with self.subTest(field=field), self.assertRaises(ValueError): scopes.validate_profile(data, 'ast-interpreter', 8, 'copy-environment', 'counts')

    def test_policy_hash_or_output_drift_is_rejected(self):
        for kind in ('hash', 'policy', 'frame'):
            data = profile()
            if kind == 'hash': data['scope_protocol_sha256'] = '0' * 64
            elif kind == 'policy': data['scope_policy'] = 'shared-environment'
            else: data['witness_frames'][1]['nodes'][-2]['value'] -= 1
            with self.subTest(kind=kind), self.assertRaises(ValueError): scopes.validate_profile(data, 'ast-interpreter', 8, 'copy-environment', 'timing')

    def test_check_and_pilot_cannot_be_mixed(self):
        data = profile(check=True)
        scopes.validate_profile(data, 'ast-interpreter', 8, 'copy-environment', 'timing', True)
        with self.assertRaises(ValueError): scopes.validate_profile(data, 'ast-interpreter', 8, 'copy-environment', 'timing')

    def test_aggregation_excludes_counter_timings_and_keeps_process_medians(self):
        jobs = []
        for probe, round_id, size, mode, policy in scopes.process_order():
            value = {1: 1, 2: 10, 3: 100}[round_id]
            jobs.append(dict(probe=probe, round=round_id, size=size, mode=mode, policy=policy, executable_sha256=f'{mode}-{policy}-{probe}',
                             statistics=None if probe == 'counts' else {key: dict(n=10, min=value, median=value, max=value) for key in scopes.scale.TIMINGS + scopes.scale.DERIVED}))
        stats = scopes.aggregate(jobs)
        self.assertEqual(len(stats), 2 * 2 * 3 * 14)
        self.assertTrue(all(row['n'] == 3 and row['process_medians'] == [1, 10, 100] and row['median'] == 10 for row in stats))
        for changed in (jobs[:-1], list(reversed(jobs)), [jobs[0], *jobs[:-1]]):
            with self.assertRaises(ValueError): scopes.aggregate(changed)
        changed = copy.deepcopy(jobs); changed[-1]['executable_sha256'] = 'changed'
        with self.assertRaises(ValueError): scopes.aggregate(changed)

    def test_registered_protocol_has_default_shared_and_no_timing_counters(self):
        spec = scopes.load_protocol(); self.assertFalse(spec['timing_counters_enabled']); self.assertEqual(spec['default_policy'], 'shared-environment')
        with tempfile.TemporaryDirectory() as directory:
            path = Path(directory) / 'spec.json'; spec['timing_counters_enabled'] = 0; path.write_text(json.dumps(spec), encoding='utf-8')
            with mock.patch.object(scopes, 'PROTOCOL', path), self.assertRaises(ValueError): scopes.load_protocol()


if __name__ == '__main__': unittest.main()
