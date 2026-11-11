import copy
import json
from pathlib import Path
import sys
import tempfile
import unittest

ROOT=Path(__file__).resolve().parents[1]
sys.path.insert(0,str(ROOT/'tools'))
import runtime_components as r4
import verify_runtime_components as frames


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


if __name__=='__main__':unittest.main()
