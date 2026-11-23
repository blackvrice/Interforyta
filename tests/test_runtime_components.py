import copy
import contextlib
import io
import json
from pathlib import Path
import shutil
import sys
import tempfile
import unittest

ROOT=Path(__file__).resolve().parents[1]
sys.path.insert(0,str(ROOT/'tools'))
import runtime_components as r4
import verify_runtime_components as frames
import compare_runtime_components as archives
import runtime_preview_isolated as isolated_preview


def trace(framework='qt-quick',count=100):
    p=r4.load_protocol();task=p['pilot'];samples=[]
    for cycle in range(task['warmup_cycles']+task['sample_cycles']):
        for operation in r4.OPERATIONS:
            samples.append(dict(cycle=cycle,operation=operation,warmup=cycle<task['warmup_cycles'],dispatch_ms=10 if cycle==0 else 0.1,
                observed_ms=99 if cycle==0 else 0.4,observation=r4.expected_observation(count,cycle,operation,p)))
    return dict(schema_version=1,case_id=r4.CASE,framework=framework,count=count,pilot=True,complete=True,
        warmup_cycles=1,sample_cycles=2,virtualized=False,observed_unit_scope=r4.SCOPES[framework],samples=samples,
        layout_cpu_ms=None,gpu_ms=None,input_to_display_ms=None)


def replicate_jobs():
    protocol, spec = r4.load_protocol(), frames.load_replicate_protocol()
    jobs = []
    for planned in frames.replicate_plan(protocol, spec):
        framework = planned["framework"]
        value = {1: 2, 2: 10, 3: 100}[planned["round"]]
        def stats(fields):
            return {operation: {field: dict(n=2, median=value) for field in fields} for operation in r4.OPERATIONS}
        software = framework in ("qt-quick", "slint")
        jobs.append(dict(framework=framework, count=planned["count"], round=planned["round"], status="passed",
                         variant=frames.HOSTS[framework][1], render_backend=frames.BACKENDS[framework],
                         executable_sha256=framework, gpu_capability=dict(status="software-renderer" if software else "measured"),
                         renderer_work_status="software-renderer" if software else "measured",
                         statistics=stats(frames.TIMING_FIELDS), resource_statistics=stats(frames.RESOURCE_FIELDS),
                         gpu_statistics=None if software else stats(("gpu_render_ms",)),
                         renderer_work_statistics=None if software else stats(frames.WORK_FIELDS)))
    return jobs


class ComponentRuntimeTests(unittest.TestCase):
    def test_plan_rotates_unique_jobs_without_measurements(self):
        p=r4.plan(r4.load_protocol());self.assertEqual(p['status'],'not_run')
        self.assertEqual(len(p['jobs']),36);self.assertEqual(p['planned_measured_requests'],14400)
        self.assertEqual(p['planned_warmup_requests'],2880);self.assertFalse(p['native_execution_verified'])
        self.assertEqual(len({(x['round'],x['framework'],x['count']) for x in p['jobs']}),36)
        self.assertEqual(p['jobs'][12]['framework'],'slint');self.assertEqual(p['jobs'][12]['count'],10000)
        pilot=r4.plan(r4.load_protocol(),True);self.assertEqual(len(pilot['jobs']),12)
        self.assertEqual(pilot['planned_measured_requests'],96)

    def test_registered_protocol_rejects_changed_or_wrong_nested_types(self):
        for key,value in [('padding',True),('gap',20.0),('cell_height',0)]:
            p=r4.load_protocol();p['grid'][key]=value
            with tempfile.TemporaryDirectory() as directory:
                path=Path(directory)/'p.json';path.write_text(json.dumps(p),encoding='utf-8')
                with self.assertRaises(ValueError):r4.load_protocol(path)

    def test_known_large_grid_geometry_and_height(self):
        p=r4.load_protocol();bounds,columns,height=r4.geometry(10000,1440,9999,p)
        self.assertEqual(bounds,dict(x=1085,y=209936,width=335,height=64));self.assertEqual(columns,4);self.assertEqual(height,210020)
        bounds,columns,height=r4.geometry(10000,800,9999,p)
        self.assertEqual(bounds,dict(x=410,y=419936,width=370,height=64));self.assertEqual(columns,2);self.assertEqual(height,420020)
        for args in [(0,800,0),(100,40,0),(100,800,100),(True,800,0)]:
            with self.assertRaises(ValueError):r4.geometry(*args,p)

    def test_contract_accepts_registered_framework_count_pairs(self):
        for framework in r4.FRAMEWORKS:
            for count in (100,1000,10000):self.assertEqual(len(r4.validate_trace(trace(framework,count),framework,count,True)),12)

    def test_stale_text_or_reused_version_is_rejected(self):
        for change in [dict(label='Item 0'),dict(version=0),dict(id=1)]:
            data=trace();data['samples'][2]['observation']['probes'][0].update(change)
            with self.assertRaises(ValueError):r4.validate_trace(data,'qt-quick',100,True)

    def test_layout_and_realized_count_must_change(self):
        for change in [dict(observed_unit_count=12),dict(observed_unit_count=None),dict(columns=4),dict(content_height=2120)]:
            data=trace();data['samples'][1]['observation'].update(change)
            with self.assertRaises(ValueError):r4.validate_trace(data,'qt-quick',100,True)
        data=trace();data['samples'][1]['observation']['probes'][0]['width']=335
        with self.assertRaises(ValueError):r4.validate_trace(data,'qt-quick',100,True)

    def test_geometry_tolerance_rejects_nan_and_outside_bounds(self):
        for value in [float('nan'),float('inf'),20.501,True]:
            data=trace();data['samples'][0]['observation']['probes'][0]['x']=value
            with self.assertRaises(ValueError):r4.validate_trace(data,'qt-quick',100,True)
        data=trace();data['samples'][0]['observation']['probes'][0]['x']=20.5
        r4.validate_trace(data,'qt-quick',100,True)

    def test_missing_duplicate_probes_and_destroy_residue_are_rejected(self):
        for action in ('missing','duplicate','residue'):
            data=trace()
            if action=='missing':data['samples'][2]['observation']['probes'].pop()
            elif action=='duplicate':data['samples'][0]['observation']['probes'][1]=copy.deepcopy(data['samples'][0]['observation']['probes'][0])
            else:data['samples'][3]['observation']['observed_unit_count']=1
            with self.assertRaises(ValueError):r4.validate_trace(data,'qt-quick',100,True)

    def test_operation_order_warmup_and_sample_completeness(self):
        for change in [dict(cycle=1),dict(operation='destroy'),dict(warmup=0),dict(warmup=False)]:
            data=trace();data['samples'][0].update(change)
            with self.assertRaises(ValueError):r4.validate_trace(data,'qt-quick',100,True)
        data=trace();data['samples'].pop()
        with self.assertRaises(ValueError):r4.validate_trace(data,'qt-quick',100,True)

    def test_finite_ordered_intervals_and_timeout(self):
        for change in [dict(dispatch_ms=-1),dict(observed_ms=float('nan')),dict(dispatch_ms=100),dict(observed_ms=5001),dict(observed_ms=0),dict(dispatch_ms=True)]:
            data=trace();data['samples'][0].update(change)
            with self.assertRaises(ValueError):r4.validate_trace(data,'qt-quick',100,True)

    def test_scope_unsupported_metrics_and_boolean_identity(self):
        for change in [dict(complete=False),dict(count=True),dict(virtualized=True),dict(gpu_ms=0),dict(layout_cpu_ms=0),dict(observed_unit_scope='model-only')]:
            with self.assertRaises(ValueError):r4.validate_trace({**trace(),**change},'qt-quick',100,True)

    def test_warmup_is_preserved_but_excluded_from_statistics(self):
        samples=r4.validate_trace(trace(),'qt-quick',100,True);stats=r4.statistics_for(samples)
        self.assertEqual(len(samples),12)
        for op in r4.OPERATIONS:
            self.assertEqual(stats[op]['observed_ms']['n'],2);self.assertEqual(stats[op]['observed_ms']['max'],0.4)

    def test_cli_plans_are_immutable_and_never_native_results(self):
        with tempfile.TemporaryDirectory() as directory:
            output=Path(directory)/'plan.json'
            self.assertEqual(r4.main(['--plan','--output',str(output)]),0)
            self.assertEqual(json.loads(output.read_text())['artifact_kind'],'execution-plan')
            with self.assertRaises(FileExistsError):r4.main(['--plan','--output',str(output)])

    def test_generated_build_header_is_idempotent(self):
        with tempfile.TemporaryDirectory() as directory:
            output=Path(directory)/'r4.hpp'
            for _ in range(2):r4.main(['--emit-header','--output',str(output)])
            self.assertIn('ComponentGridSpec grid{1000,4,2,20,20,64,10000}',output.read_text())

    def test_cli_trace_validation_does_not_certify_native_execution(self):
        with tempfile.TemporaryDirectory() as directory:
            source=Path(directory)/'synthetic-unit-test.json';source.write_text(json.dumps(trace()),encoding='utf-8')
            output=Path(directory)/'check.json'
            r4.main(['--validate',str(source),'--framework','qt-quick','--count','100','--pilot','--output',str(output)])
            result=json.loads(output.read_text());self.assertEqual(result['status'],'contract_passed')
            self.assertFalse(result['native_execution_verified']);self.assertFalse(result['ranking_allowed'])


    def test_blank_render_fails_even_with_expected_dimensions(self):
        spec = r4.load_protocol()["grid"]
        width = spec["narrow_width"]
        pixels = frames.CANVAS * (width * frames.FRAME_HEIGHT)
        with self.assertRaisesRegex(ValueError, "rendered grid"):
            frames.inspect_frame(pixels, width, spec, spec["narrow_columns"])

    def test_state_pixels_must_change_in_the_first_card_text_region(self):
        spec = r4.load_protocol()["grid"]
        width = spec["narrow_width"]
        before = frames.CANVAS * (width * frames.FRAME_HEIGHT)
        with self.assertRaisesRegex(ValueError, "no rendered text change"):
            frames.state_pixel_change(before, before, width, spec)
        after = bytearray(before)
        offset = (48 * width + 180) * 3
        after[offset:offset + 60] = b"\xff" * 60
        self.assertEqual(frames.state_pixel_change(before, after, width, spec), 20)
        after[0] = 0
        with self.assertRaisesRegex(ValueError, "outside the card 0 text region"):
            frames.state_pixel_change(before, after, width, spec)


    def test_rgb_pilot_rejects_missing_proof_and_inconsistent_intervals(self):
        protocol = r4.load_protocol()
        pilot = frames.load_rgb_protocol()
        sample = dict(operation="destroy", observed_ms=2, observation={"width": 800},
                      render_readback_ms=3, request_to_rgb_ms=5,
                      rgb_proof=dict(width=800, height=900, bytes=2160000, canvas=[17, 24, 39],
                                     first_card=[17, 24, 39], first_card_ink=0))
        frames.validate_rgb_sample(sample, protocol, pilot)
        with self.assertRaisesRegex(ValueError, "invalid RGB timing"):
            frames.validate_rgb_sample({**sample, "request_to_rgb_ms": 4}, protocol, pilot)
        with self.assertRaisesRegex(ValueError, "missing RGB proof"):
            frames.validate_rgb_sample({**sample, "rgb_proof": None}, protocol, pilot)
        stale = {**sample["rgb_proof"], "first_card": [32, 39, 55]}
        with self.assertRaisesRegex(ValueError, "invalid RGB proof"):
            frames.validate_rgb_sample({**sample, "rgb_proof": stale}, protocol, pilot)

    def test_rgb_pilot_statistics_exclude_warmup(self):
        samples = [
            dict(operation=operation, warmup=warmup, **dict.fromkeys(frames.TIMING_FIELDS, value))
            for operation in r4.OPERATIONS
            for warmup, value in ((True, 100), (False, 2), (False, 4))
        ]
        stats = frames.pilot_statistics(samples)
        for operation in r4.OPERATIONS:
            self.assertEqual(stats[operation]["request_to_rgb_ms"], dict(n=2, min=2, median=3, max=4))

    def test_window_preview_requires_ordered_paint_and_input_evidence(self):
        protocol = r4.load_protocol()
        data = trace()
        data.update(pilot=False, warmup_cycles=0, sample_cycles=1, execution_mode="window-preview",
                    window_presented=True, variant=frames.HOSTS["qt-quick"][1],
                    render_backend=frames.BACKENDS["qt-quick"], presentation_path="win32-stretch-dibits",
                    preview_input_source="win32-window-message-queue")
        data["samples"] = [{**row, "warmup": False} for row in data["samples"][:4]]
        stages = [dict(operation=operation, gdi_paint_completed=True, action=action)
                  for operation, action in zip(r4.OPERATIONS, ("space", "enter", "right", "escape"))]
        data["preview_stages"] = stages
        frames.validate_window_preview(data, "qt-quick", 100, protocol)
        for invalid in (stages[:3], stages[::-1], [{**stages[0], "action": "close"}, *stages[1:]],
                        [{**stages[0], "gdi_paint_completed": False}, *stages[1:]]):
            with self.assertRaisesRegex(ValueError, "visible preview"):
                frames.validate_window_preview({**data, "preview_stages": invalid}, "qt-quick", 100, protocol)
        with self.assertRaisesRegex(ValueError, "GDI timing identity"):
            frames.validate_window_preview(data, "qt-quick", 100, protocol, require_timing=True)
        timed = [dict(stage, source_rgb_verified=True,
                      phase_ns=dict(request=i * 10 + 1, rgb_ready=i * 10 + 2, gdi_complete=i * 10 + 3))
                 for i, stage in enumerate(stages)]
        record = {**data, "preview_timing_protocol_id": "r4-win32-preview-gdi-v1",
                  "display_scanout_ms": None, "preview_stages": timed}
        frames.validate_window_preview(record, "qt-quick", 100, protocol, require_timing=True)
        for marks in (dict(request=1, rgb_ready=3, gdi_complete=2), dict(request=True, rgb_ready=2, gdi_complete=3),
                      dict(request=0, rgb_ready=1, gdi_complete=2), dict(request=1, rgb_ready=2)):
            invalid = [timed[0], {**timed[1], "phase_ns": marks}, *timed[2:]]
            with self.assertRaisesRegex(ValueError, "GDI timing differs"):
                frames.validate_window_preview({**record, "preview_stages": invalid}, "qt-quick", 100, protocol)
        with self.assertRaisesRegex(ValueError, "GDI timing identity"):
            frames.validate_window_preview({**record, "display_scanout_ms": 0}, "qt-quick", 100, protocol)
        with self.assertRaisesRegex(ValueError, "input timing is required"):
            frames.validate_window_preview(record, "qt-quick", 100, protocol, require_input_timing=True)

        input_stages = [dict(stage, phase_ns=dict(stage["phase_ns"], advance_accepted=i * 10 + 4 if i < 3 else None))
                        for i, stage in enumerate(timed)]
        input_record = {**record, "preview_timing_protocol_id": frames.PREVIEW_GDI_PROTOCOLS[1],
                        "preview_stages": input_stages}
        frames.validate_window_preview(input_record, "qt-quick", 100, protocol, require_input_timing=True)
        self.assertEqual(isolated_preview.input_intervals(input_stages), [
            dict(from_operation=before, to_operation=after, action=action, input_to_request_ns=7, input_to_gdi_ns=9)
            for before, after, action in zip(r4.OPERATIONS, r4.OPERATIONS[1:], ("space", "enter", "right"))
        ])
        for index, accepted in ((0, None), (0, True), (0, 2), (0, 12), (3, 35)):
            with self.subTest(stage=index, accepted=accepted):
                invalid = copy.deepcopy(input_stages)
                invalid[index]["phase_ns"]["advance_accepted"] = accepted
                with self.assertRaisesRegex(ValueError, "GDI timing|input timing|close recorded an advance"):
                    frames.validate_window_preview({**input_record, "preview_stages": invalid}, "qt-quick", 100, protocol)
        with self.assertRaisesRegex(ValueError, "different key sequence"):
            isolated_preview.input_intervals([{**input_stages[0], "action": "enter"}, *input_stages[1:]])

    def test_process_resources_validate_raw_counters_and_allow_zero_or_parallel_cpu(self):
        before = dict(kernel_100ns=100, user_100ns=200, private_bytes=8192, working_set_bytes=4096)
        after = dict(kernel_100ns=100100, user_100ns=200200, private_bytes=4096, working_set_bytes=8192)
        sample = dict(request_to_rgb_ms=1, process_resources=dict(before=before, after=after, cpu_ms=30))
        frames.validate_process_resources([sample])
        zero = dict(process_resources=dict(before=after, after=after, cpu_ms=0))
        frames.validate_process_resources([sample, zero])
        for data in (None, {**sample["process_resources"], "cpu_ms": 1},
                     dict(before=after, after=before, cpu_ms=0),
                     dict(before={**before, "private_bytes": -1}, after=after, cpu_ms=30),
                     dict(before={**before, "user_100ns": True}, after=after, cpu_ms=30)):
            with self.assertRaises(ValueError):
                frames.validate_process_resources([{**sample, "process_resources": data}])
        with self.assertRaisesRegex(ValueError, "decreased"):
            frames.validate_process_resources([sample, sample])

    def test_resource_statistics_use_measured_requests(self):
        samples = []
        for operation in r4.OPERATIONS:
            for warmup, cpu in ((True, 100), (False, 0), (False, 20)):
                resource = dict(kernel_100ns=0, user_100ns=0, private_bytes=8192, working_set_bytes=4096)
                row = dict(operation=operation, warmup=warmup,
                           process_resources=dict(cpu_ms=cpu, before=resource, after=resource))
                samples.append({**row, **frames.resource_values(row)})
        stats = frames.pilot_statistics(samples, frames.RESOURCE_FIELDS)
        for operation in r4.OPERATIONS:
            self.assertEqual(stats[operation]["process_cpu_ms"], dict(n=2, min=0, median=10, max=20))
            self.assertEqual(stats[operation]["private_after_bytes"]["median"], 8192)

    def test_gpu_queries_preserve_raw_nanoseconds_and_unsupported_nulls(self):
        measured = dict(status="measured", counter_bits=64, elapsed_ns=250000, elapsed_ms=0.25,
                        gl_vendor="test-vendor", gl_renderer="test-renderer", gl_version="3.3")
        frames.validate_gpu_samples([dict(gpu_timing=measured)], "dear-imgui")
        software = dict(status="software-renderer", counter_bits=0, elapsed_ns=None, elapsed_ms=None,
                        gl_vendor="", gl_renderer="", gl_version="")
        frames.validate_gpu_samples([dict(gpu_timing=software)], "slint")
        unavailable = {**measured, "status": "timer-query-unavailable", "counter_bits": 0,
                       "elapsed_ns": None, "elapsed_ms": None}
        frames.validate_gpu_samples([dict(gpu_timing=unavailable)], "rmlui")
        for data in (None, {**measured, "elapsed_ms": 0.2}, {**measured, "elapsed_ns": True},
                     {**measured, "counter_bits": 1}, {**measured, "gl_renderer": ""},
                     {**unavailable, "elapsed_ms": 0}):
            with self.assertRaises(ValueError):
                frames.validate_gpu_samples([dict(gpu_timing=data)], "dear-imgui")
        with self.assertRaisesRegex(ValueError, "capability changed"):
            frames.validate_gpu_samples([dict(gpu_timing=measured), dict(gpu_timing=unavailable)], "rmlui")

    def test_renderer_work_preserves_zero_uploads_and_unsupported_nulls(self):
        data = dict(status="measured", draw_calls=1, submitted_indices=6, texture_upload_calls=0, texture_upload_bytes=0)
        frames.validate_renderer_work([dict(operation="create", renderer_work=data)], "dear-imgui")
        software = dict(status="software-renderer", **dict.fromkeys(frames.WORK_FIELDS))
        frames.validate_renderer_work([dict(operation="create", renderer_work=software)], "qt-quick")
        for invalid in (None, {**data, "draw_calls": 0}, {**data, "submitted_indices": True},
                        {**data, "texture_upload_bytes": 4}, {**data, "texture_upload_calls": 1, "texture_upload_bytes": 3}):
            with self.assertRaises(ValueError):
                frames.validate_renderer_work([dict(operation="create", renderer_work=invalid)], "rmlui")
        with self.assertRaisesRegex(ValueError, "null"):
            frames.validate_renderer_work([dict(operation="create", renderer_work={**software, "draw_calls": 0})], "slint")

    def test_replicates_rotate_order_and_aggregate_process_medians(self):
        protocol, spec = r4.load_protocol(), frames.load_replicate_protocol()
        plan = frames.replicate_plan(protocol, spec)
        self.assertEqual(len(plan), 36)
        self.assertEqual((plan[12]["framework"], plan[12]["count"], plan[12]["round"]), ("slint", 10000, 2))
        self.assertEqual((plan[24]["framework"], plan[24]["count"], plan[24]["round"]), ("dear-imgui", 100, 3))
        stats = frames.replicate_statistics(replicate_jobs(), protocol, spec)
        self.assertEqual(len(stats), 552)
        for row in stats:
            self.assertEqual((row["n"], row["process_medians"], row["min"], row["median"], row["max"]),
                             (3, [2, 10, 100], 2, 10, 100))
        self.assertFalse(any(row["framework"] == "slint" and row["metric"] == "gpu_render_ms" for row in stats))

    def test_replicates_reject_missing_failed_or_changed_processes(self):
        protocol, spec = r4.load_protocol(), frames.load_replicate_protocol()
        jobs = replicate_jobs()
        invalid = [jobs[:-1], [jobs[0], *jobs[:-1]]]
        for key, value in (("status", "failed"), ("round", True), ("variant", "changed"),
                           ("gpu_capability", {"status": "changed"}), ("gpu_statistics", {})):
            changed = copy.deepcopy(jobs)
            changed[0][key] = value
            invalid.append(changed)
        for changed in invalid:
            with self.assertRaises(ValueError):
                frames.replicate_statistics(changed, protocol, spec)


class ArchiveComparisonTests(unittest.TestCase):
    BASE = ROOT / 'benchmarks/results/runtime-components/2026-11-11'

    @classmethod
    def setUpClass(cls):
        cls.before = archives.load_archive(cls.BASE / 'offscreen-replicates-01')
        cls.after = archives.load_archive(cls.BASE / 'offscreen-rml-viewport-01')

    def damaged_archive(self, mutate, message):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory) / 'archive'
            shutil.copytree(self.BASE / 'offscreen-rml-viewport-01', root)
            summary = archives.read_json(root / 'summary.json')
            mutate(root, summary)
            (root / 'summary.json').write_text(json.dumps(summary), encoding='utf-8')
            with self.assertRaisesRegex(ValueError, message):
                archives.load_archive(root)

    @staticmethod
    def rewrite_evidence(root, summary):
        job = summary['jobs'][0]
        (root / job['receipt']).with_name('evidence.json').write_text(json.dumps(job), encoding='utf-8')

    def test_published_archives_recompute_statistics_and_preserve_old_variant(self):
        result = archives.compare(self.before, self.after)
        self.assertEqual((result['processes_per_archive'], result['matched_native_observations'],
                          result['matched_png_files'], result['metric_count']), (36, 432, 144, 552))
        self.assertFalse(result['native_execution_repeated'])
        self.assertFalse(result['ranking_allowed'])
        job = next(job for job in self.before['summary']['jobs'] if job['framework'] == 'rmlui')
        self.assertEqual(job['variant'], 'rcss-flex-wrap-layout-only')
        software = self.after['summary']['jobs'][0]
        self.assertIsNone(software['gpu_statistics'])
        self.assertIsNone(software['renderer_work_statistics'])
        draw = next(row for row in result['metrics'] if all(row['before'][k] == v for k, v in
                    dict(framework='rmlui', count=10000, operation='create', metric='draw_calls').items()))
        self.assertEqual((draw['before']['median'], draw['after']['median']), (10044.0, 88.0))

    def test_receipt_bytes_must_match_recorded_hash(self):
        def corrupt(root, summary):
            path = root / summary['jobs'][0]['receipt']
            path.write_bytes(path.read_bytes() + b'\n')
        self.damaged_archive(corrupt, 'SHA-256 mismatch')

    def test_missing_duplicate_and_reordered_processes_fail(self):
        for mutate in (lambda jobs: jobs.pop(), lambda jobs: jobs.__setitem__(1, copy.deepcopy(jobs[0])),
                       lambda jobs: jobs.reverse()):
            with self.subTest(mutate=mutate):
                self.damaged_archive(lambda root, summary: mutate(summary['jobs']), 'registered process order')

    def test_job_statistics_are_recomputed_from_raw_requests(self):
        def corrupt(root, summary):
            summary['jobs'][0]['statistics']['create']['dispatch_ms']['median'] += 1
            self.rewrite_evidence(root, summary)
        self.damaged_archive(corrupt, 'job statistics')

    def test_aggregate_statistics_and_totals_are_recomputed(self):
        for key in ('replicate_statistics', 'verified_frames'):
            def corrupt(root, summary):
                if key == 'replicate_statistics':
                    summary[key][0]['median'] += 1
                else:
                    summary[key] += 1
            with self.subTest(key=key):
                self.damaged_archive(corrupt, 'process-median statistics|verified_frames')

    def test_csv_content_is_checked_even_when_its_hash_is_updated(self):
        def corrupt(root, summary):
            path = root / 'requests.csv'
            path.write_text(path.read_text(encoding='utf-8').replace('True', 'False', 1), encoding='utf-8')
            summary['requests_sha256'] = archives.runner.sha256(path)
        self.damaged_archive(corrupt, 'CSV row 1')

    def test_capture_bytes_must_match_recorded_hash(self):
        def corrupt(root, summary):
            job = summary['jobs'][0]
            path = (root / job['receipt']).parent / job['images']['create']['path']
            path.write_bytes(path.read_bytes() + b'changed')
        self.damaged_archive(corrupt, 'SHA-256 mismatch')

    def test_software_metrics_cannot_be_filled_with_zero(self):
        def corrupt(root, summary):
            summary['jobs'][0]['gpu_statistics'] = 0
            self.rewrite_evidence(root, summary)
        self.damaged_archive(corrupt, 'job gpu_statistics')

    def test_receipt_source_and_executable_identity_are_checked(self):
        for key in ('source_commit', 'executable'):
            def corrupt(root, summary):
                job = summary['jobs'][0]
                path = root / job['receipt']
                record = archives.read_json(path)
                if key == 'source_commit':
                    record[key] = '0' * 40
                else:
                    record[key]['sha256'] = '0' * 64
                path.write_text(json.dumps(record), encoding='utf-8')
                job['receipt_sha256'] = archives.runner.sha256(path)
                self.rewrite_evidence(root, summary)
            with self.subTest(key=key):
                self.damaged_archive(corrupt, 'uniform source_commit|recorded executable hash')

    def test_paths_cannot_escape_archive_or_use_recorded_absolute_paths(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory) / 'archive'
            root.mkdir()
            outside = root.parent / 'outside.json'
            outside.write_text('{}', encoding='utf-8')
            for relative in ('../outside.json', str(outside), 'D:/old-build/host.exe', r'\outside.json', ''):
                with self.subTest(relative=relative), self.assertRaises(ValueError):
                    archives.artifact_file(root, relative)

    def test_comparison_rejects_context_observation_and_capture_mismatch(self):
        for kind in ('context', 'observation', 'capture', 'gpu'):
            changed = copy.deepcopy(self.after)
            if kind == 'context':
                changed['identities'][0]['os'] = 'other'
            elif kind == 'observation':
                changed['samples'][0][0]['observation'] = {}
            elif kind == 'capture':
                changed['summary']['jobs'][0]['images']['create']['sha256'] = '0' * 64
            else:
                changed['summary']['jobs'][0]['gpu_capability'] = {}
            with self.subTest(kind=kind), self.assertRaises(ValueError):
                archives.compare(self.before, changed)

    def test_zero_baseline_has_null_ratio_and_missing_metrics_fail(self):
        zero = dict(framework='rmlui', count=100, operation='destroy', metric='draw_calls', median=0)
        result = archives.metric_changes([zero], [{**zero, 'median': 2}])[0]
        self.assertEqual(result['median_delta'], 2)
        self.assertIsNone(result['median_ratio'])
        for before, after in (([zero], []), ([zero, zero], [zero]), ([zero], [{**zero, 'median': None}])):
            with self.subTest(before=before, after=after), self.assertRaises(ValueError):
                archives.metric_changes(before, after)

    def test_cli_failure_creates_no_result_and_success_cannot_overwrite(self):
        with tempfile.TemporaryDirectory() as directory, contextlib.redirect_stderr(io.StringIO()):
            output = Path(directory) / 'result.json'
            args = ['--before', str(Path(directory) / 'missing'), '--after', str(self.BASE / 'offscreen-rml-viewport-01'),
                    '--output', str(output)]
            self.assertEqual(archives.main(args), 1)
            self.assertFalse(output.exists())
            output.write_text('keep', encoding='utf-8')
            args[1] = str(self.BASE / 'offscreen-replicates-01')
            self.assertEqual(archives.main(args), 1)
            self.assertEqual(output.read_text(encoding='utf-8'), 'keep')


if __name__=='__main__':unittest.main()
