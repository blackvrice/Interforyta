import copy
import json
from pathlib import Path
import sys
import tempfile
import unittest
from unittest import mock

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'tools'))
import authoring_scale as scale


def profile(mode='cpp-builder', size=8, check=False):
    hashes, lengths = scale.expected_wire(size); count = 2 if check else 13; warmup = 1 if check else 3
    rows = [dict(cycle=index, warmup=index < warmup, timings={key: 1000 if index < warmup else index - warmup + 1 for key in scale.TIMINGS},
                 independent_layout_ms=None, frame_fnv1a64=hashes.copy(), serialized_bytes=lengths.copy(), nodes_per_frame=size * 2 + 2,
                 paint_per_frame=size * 4 + 3, frontend_calls=1 if mode == 'ast-interpreter' else 0,
                 interpreted_frames=3 if mode == 'ast-interpreter' else 0, compiled_frames=3 if mode == 'cpp-aot' else 0,
                 rebuilds=2 if mode == 'cpp-builder' else None, created=size * 2 + 2 if mode == 'cpp-builder' else None,
                 destroyed=size * 2 + 2 if mode == 'cpp-builder' else None, live=0 if mode == 'cpp-builder' else None) for index in range(count)]
    return dict(schema_version=1, case_id='p2-authoring-scale-v1', protocol_sha256=scale.runner.sha256(scale.PROTOCOL),
                mode=mode, size=size, run_kind='check' if check else 'pilot', samples=rows, witness_frames=scale.expected_frames(size))


class ScaleTests(unittest.TestCase):
    def test_oracle_covers_all_rows_outside_viewport_and_single_id_update(self):
        for size in scale.SIZES:
            frames = scale.expected_frames(size)
            self.assertEqual(len(frames[0]['nodes']), size * 2 + 2)
            self.assertEqual(len(frames[0]['paint']), size * 4 + 3)
            self.assertEqual(frames[1]['nodes'][-2]['value'], size)
            self.assertEqual(frames[2]['nodes'], frames[1]['nodes'])
        self.assertGreater(scale.expected_frames(128)[0]['nodes'][-1]['bounds'][1], 900)

    def test_profiles_validate_three_modes_and_warmup_is_excluded(self):
        for mode in scale.MODES:
            rows = scale.validate_profile(profile(mode), mode, 8)
            stats = scale.summarize(rows)
            self.assertEqual(stats['construct_ms'], dict(n=10, min=1, median=5.5, max=10))
            self.assertEqual(stats['updated_prepare_record_ms']['median'], 11)

    def test_check_profiles_are_separate_and_rejected_as_pilot(self):
        data = profile(check=True)
        self.assertEqual(len(scale.validate_profile(data, 'cpp-builder', 8, True)), 2)
        with self.assertRaises(ValueError): scale.validate_profile(data, 'cpp-builder', 8)

    def test_missing_duplicate_reordered_cycles_and_bad_counts_are_rejected(self):
        for kind in ('missing', 'duplicate', 'reorder', 'counter', 'warmup'):
            data = profile()
            if kind == 'missing': data['samples'].pop()
            elif kind == 'duplicate': data['samples'][1] = copy.deepcopy(data['samples'][0])
            elif kind == 'reorder': data['samples'].reverse()
            elif kind == 'counter': data['samples'][0]['rebuilds'] = 3
            else: data['samples'][0]['warmup'] = 1
            with self.subTest(kind=kind), self.assertRaises(ValueError): scale.validate_profile(data, 'cpp-builder', 8)

    def test_bad_timing_layout_zero_and_wrong_execution_mode_are_rejected(self):
        for value in (True, None, float('nan'), float('inf'), -1):
            data = profile(); data['samples'][0]['timings']['dispatch_ms'] = value
            with self.subTest(value=value), self.assertRaises(ValueError): scale.validate_profile(data, 'cpp-builder', 8)
        data = profile(); data['samples'][0]['independent_layout_ms'] = 0
        with self.assertRaises(ValueError): scale.validate_profile(data, 'cpp-builder', 8)
        data = profile('cpp-aot'); data['samples'][0]['frontend_calls'] = 1
        with self.assertRaises(ValueError): scale.validate_profile(data, 'cpp-aot', 8)

    def test_full_witness_hash_bytes_and_missing_metrics_are_validated(self):
        for kind in ('witness', 'hash', 'bytes', 'metric'):
            data = profile()
            if kind == 'witness': data['witness_frames'][1]['nodes'][-2]['value'] -= 1
            elif kind == 'hash': data['samples'][-1]['frame_fnv1a64'][1] = '0' * 16
            elif kind == 'bytes': data['samples'][-1]['serialized_bytes'][0] += 1
            else: del data['samples'][0]['timings']['dispatch_ms']
            with self.subTest(kind=kind), self.assertRaises(ValueError): scale.validate_profile(data, 'cpp-builder', 8)

    def test_process_medians_keep_rounds_independent_and_reject_bad_identity(self):
        jobs = []
        for round_id, size, mode in scale.process_order():
            value = {1: 1, 2: 5, 3: 100}[round_id]
            jobs.append(dict(round=round_id, size=size, mode=mode, executable_sha256=mode,
                             statistics={metric: dict(n=10, min=value, median=value, max=value) for metric in scale.TIMINGS + scale.DERIVED}))
        stats = scale.aggregate(jobs)
        self.assertTrue(all(row['n'] == 3 and row['process_medians'] == [1, 5, 100] and row['median'] == 5 for row in stats))
        for changed in (jobs[:-1], list(reversed(jobs)), [jobs[0], *jobs[:-1]]):
            with self.assertRaises(ValueError): scale.aggregate(changed)
        changed = copy.deepcopy(jobs); changed[-1]['executable_sha256'] = 'changed'
        with self.assertRaises(ValueError): scale.aggregate(changed)

    def test_protocol_is_typed_and_size_is_bounded(self):
        for size in (True, 0, 129):
            with self.assertRaises(ValueError): scale.expected_frames(size)
        with tempfile.TemporaryDirectory() as directory:
            path = Path(directory) / 'protocol.json'; data = scale.load_protocol(); data['process_rounds'] = True
            path.write_text(json.dumps(data), encoding='utf-8')
            with mock.patch.object(scale, 'PROTOCOL', path), self.assertRaises(ValueError): scale.load_protocol()


if __name__ == '__main__': unittest.main()
