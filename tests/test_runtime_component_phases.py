import unittest

from test_runtime_components import trace
import runtime_component_phases as phases


def timing_trace(framework="qt-quick"):
    data = trace(framework)
    data.update(execution_mode=phases.MODE, phase_protocol_id="r4-offscreen-phases-v1",
                variant=phases.rgb.HOSTS[framework][1], render_backend=phases.rgb.BACKENDS[framework],
                window_presented=False, presentation_path=None,
                startup_phase_ns=dict(adapter_begin=100, adapter_ready=1000, first_request=10_000_000,
                                      first_rgb=15_000_000, first_rgb_verified=16_000_000))
    for index, row in enumerate(data["samples"]):
        base = (index + 1) * 10_000_000
        width = row["observation"]["width"]
        destroy = row["operation"] == "destroy"
        marks = dict(request=base, dispatch=base + 1_000_000,
                     layout_hook=None if framework in ("slint", "dear-imgui") else base + 1_500_000,
                     query=base + 2_000_000, observe=base + 2_500_000, render_start=base + 3_000_000,
                     render_prepared=base + 3_500_000, draw_returned=base + 4_500_000,
                     rgb_returned=base + 5_000_000, rgb_verified=base + 6_000_000)
        row.update(dispatch_ms=1.0, observed_ms=2.5, render_readback_ms=2.0, request_to_rgb_ms=5.0, phase_ns=marks,
                   rgb_proof=dict(width=width, height=900, bytes=width * 900 * 3,
                                  canvas=list(phases.rgb.CANVAS), first_card=list(phases.rgb.CANVAS if destroy else phases.rgb.CARD),
                                  first_card_ink=0 if destroy else 20))
    return data


class RuntimeComponentPhaseTests(unittest.TestCase):
    def setUp(self):
        self.spec = phases.registration()
        self.protocol = phases.contract.load_protocol()
        self.rgb_pilot = phases.rgb.load_rgb_protocol()

    def validate(self, data):
        return phases.validated(data, data["framework"], 100, self.spec, self.protocol, self.rgb_pilot)

    def test_support_matrix_preserves_unseparated_native_hooks(self):
        for framework in phases.contract.FRAMEWORKS:
            data = timing_trace(framework)
            _, rows = self.validate(data)
            metrics = phases.intervals(rows[0]["phase_ns"], phases.REQUEST_INTERVALS)
            standalone = framework in ("qt-quick", "rmlui")
            self.assertEqual(metrics["layout_hook_ms"], 0.5 if standalone else None)
            self.assertEqual(metrics["adapter_query_ms"], 0.5 if standalone else 1.0)

    def test_startup_must_match_first_create(self):
        data = timing_trace()
        data["startup_phase_ns"]["first_rgb_verified"] += 1
        with self.assertRaisesRegex(ValueError, "first verified create"):
            self.validate(data)

    def test_rejects_out_of_order_and_unsupported_hooks(self):
        data = timing_trace()
        data["samples"][0]["phase_ns"]["draw_returned"] = 0
        with self.assertRaisesRegex(ValueError, "draw_returned"):
            self.validate(data)
        data = timing_trace("slint")
        data["samples"][0]["phase_ns"]["layout_hook"] = 0
        with self.assertRaisesRegex(ValueError, "Unsupported"):
            self.validate(data)
        data = timing_trace("rmlui")
        data["samples"][0]["phase_ns"]["layout_hook"] = None
        with self.assertRaisesRegex(ValueError, "Invalid.*layout_hook"):
            self.validate(data)

    def test_rejects_mismatched_legacy_elapsed_fields(self):
        data = timing_trace()
        data["samples"][0]["dispatch_ms"] = 0.9
        with self.assertRaisesRegex(ValueError, "dispatch_ms"):
            self.validate(data)

    def test_requests_cannot_overlap_previous_frame_verification(self):
        data = timing_trace()
        data["samples"][0]["phase_ns"]["rgb_verified"] = data["samples"][1]["phase_ns"]["request"] + 1
        data["startup_phase_ns"]["first_rgb_verified"] = data["samples"][0]["phase_ns"]["rgb_verified"]
        with self.assertRaisesRegex(ValueError, "overlap"):
            self.validate(data)

    def test_legacy_gpu_resources_are_excluded(self):
        data = timing_trace()
        data["samples"][0]["gpu_timing"] = None
        with self.assertRaisesRegex(ValueError, "instrumentation"):
            self.validate(data)

    def test_r4_native_state_and_pixel_witness_still_required(self):
        data = timing_trace()
        data["samples"][2]["observation"]["probes"][0]["label"] = "Item 0"
        with self.assertRaisesRegex(ValueError, "stale observed label"):
            self.validate(data)
        data = timing_trace()
        data["samples"][0]["rgb_proof"]["first_card_ink"] = 0
        with self.assertRaisesRegex(ValueError, "rendered text"):
            self.validate(data)

    def test_process_medians_exclude_first_cycle_and_preserve_null(self):
        data = timing_trace("slint")
        start, samples = self.validate(data)
        samples[0]["phase_ns"]["render_prepared"] += 600_000
        sample_sets = [({"framework": "slint", "count": 100}, start, samples)] * 3
        results = phases.statistics_for(sample_sets, self.spec, self.protocol)
        metrics = {item["metric"]: item for item in results if item["operation"] == "create"}
        self.assertEqual(metrics["render_prepare_ms"]["process_values_ms"], [0.5, 0.5, 0.5])
        self.assertEqual(metrics["layout_hook_ms"]["process_values_ms"], [None, None, None])
        self.assertIsNone(metrics["layout_hook_ms"]["distribution_ms"])
        self.assertEqual(metrics["draw_call_ms"]["distribution_ms"]["n"], 3)

    def test_registers_separate_pilot_and_repeated_schedule(self):
        pilot = list(phases.schedule(self.spec, self.protocol, True))
        full = list(phases.schedule(self.spec, self.protocol, False))
        self.assertEqual(len(pilot), 4)
        self.assertEqual(len(full), 36)
        self.assertEqual((full[12]["framework"], full[12]["count"]), ("slint", 10000))
        self.assertEqual(len({tuple(job.values()) for job in full}), 36)


if __name__ == "__main__":
    unittest.main()
