from collections import Counter
from pathlib import Path
import sys
import unittest

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools"))
import runtime_observer as obs


class RuntimeObserverTests(unittest.TestCase):
    def setUp(self):
        self.spec = obs.registration()
        self.base = obs.contract.load_protocol()
        self.pilot = obs.rgb.load_rgb_protocol()

    def trace(self, profile, target="dear-imgui", gpu=True):
        gl = target in obs.GL
        features = obs.FEATURES[profile]
        query = gl and gpu and "gpu" in features
        samples = []
        for cycle in range(11):
            for index, op in enumerate(obs.contract.OPERATIONS):
                observation = obs.contract.expected_observation(100, cycle, op, self.base)
                width = observation["width"]
                row = dict(cycle=cycle, operation=op, warmup=cycle < 3, dispatch_ms=0.2,
                           observed_ms=1.0, render_readback_ms=2.0, request_to_rgb_ms=3.1, observation=observation,
                           rgb_proof=dict(width=width, height=900, bytes=width * 900 * 3, canvas=list(obs.rgb.CANVAS),
                                          first_card=list(obs.rgb.CANVAS if op == "destroy" else obs.rgb.CARD),
                                          first_card_ink=0 if op == "destroy" else 20),
                           observer_calls_ns=dict(resources_before_ns=900 if "resources" in features else None,
                                                  resources_after_ns=1100 if "resources" in features else None,
                                                  gl=dict(begin_query_ns=200 if query else None, end_query_ns=400 if query else None,
                                                          read_gl_rgb_ns=500_000 if gl else None,
                                                          query_result_ns=800 if query else None)))
                if "gpu" in features:
                    status = "measured" if query else "timer-query-unavailable" if gl else "software-renderer"
                    row["gpu_timing"] = dict(status=status, counter_bits=32 if query else 0, gl_vendor="vendor" if gl else "",
                                             gl_renderer="device" if gl else "", gl_version="4.6" if gl else "",
                                             elapsed_ns=1000 if query else None, elapsed_ms=0.001 if query else None)
                if "resources" in features:
                    start = (cycle * 4 + index) * 100
                    row["process_resources"] = dict(before=dict(kernel_100ns=start, user_100ns=0, private_bytes=100, working_set_bytes=80),
                                                    after=dict(kernel_100ns=start + 100, user_100ns=0, private_bytes=110, working_set_bytes=85),
                                                    cpu_ms=0.01)
                if "work" in features:
                    row["renderer_work"] = dict(status="measured" if gl else "software-renderer",
                                                draw_calls=2 if gl else None, submitted_indices=12 if gl else None,
                                                texture_upload_calls=1 if gl else None, texture_upload_bytes=16 if gl else None)
                samples.append(row)
        return dict(case_id=obs.contract.CASE, schema_version=1, framework=target, count=100, pilot=True,
                    complete=True, warmup_cycles=3, sample_cycles=8, virtualized=False,
                    observed_unit_scope=obs.contract.SCOPES[target], layout_cpu_ms=None, gpu_ms=None, input_to_display_ms=None,
                    execution_mode=obs.MODE, observer_protocol_id=self.spec["case_id"], observer_profile=profile,
                    render_backend=obs.rgb.BACKENDS[target], variant=obs.rgb.HOSTS[target][1], window_presented=False,
                    presentation_path=None, samples=samples)

    def validate(self, data):
        return obs.validated(data, dict(framework=data["framework"], count=100, profile=data["observer_profile"]),
                             self.spec, self.base, self.pilot)

    def test_matched_profiles_rotate_order_and_repeat(self):
        plan = list(obs.schedule(self.spec, False))
        self.assertEqual(len(plan), 120)
        self.assertEqual(len(list(obs.schedule(self.spec, True))), 20)
        for index in range(0, len(plan), 5):
            block = plan[index:index + 5]
            self.assertEqual(Counter(row["profile"] for row in block), dict.fromkeys(obs.PROFILES, 1))
            self.assertEqual(len({(r["round"], r["framework"], r["count"]) for r in block}), 1)
            self.assertEqual(block[0]["profile"], obs.PROFILES[(index // 5) % 5])

    def test_none_has_readback_but_no_optional_metrics(self):
        rows, cap = self.validate(self.trace("none"))
        values = obs.metrics(rows[0])
        self.assertEqual(values["read_gl_rgb_ns"], 500_000)
        self.assertIsNone(values["query_result_ns"])
        self.assertIsNone(values["process_cpu_ms"])
        self.assertIsNone(values["draw_calls"])
        self.assertIsNone(cap)

    def test_software_profiles_preserve_unsupported_values(self):
        rows, cap = self.validate(self.trace("all", "slint"))
        self.assertEqual(cap["status"], "software-renderer")
        self.assertTrue(all(value is None for value in rows[0]["observer_calls_ns"]["gl"].values()))
        self.assertIsNone(obs.metrics(rows[0])["texture_upload_bytes"])

    def test_gpu_query_device_and_cpu_time_are_distinct(self):
        rows, cap = self.validate(self.trace("all"))
        values = obs.metrics(rows[0])
        self.assertEqual(cap["status"], "measured")
        self.assertEqual((values["gpu_elapsed_ns"], values["query_result_ns"], values["process_cpu_ms"]), (1000, 800, 0.01))

    def test_unsupported_gpu_query_keeps_rgb_and_null_result(self):
        rows, cap = self.validate(self.trace("gpu", gpu=False))
        self.assertEqual(cap["status"], "timer-query-unavailable")
        values = obs.metrics(rows[0])
        self.assertEqual(values["read_gl_rgb_ns"], 500_000)
        self.assertIsNone(values["gpu_elapsed_ns"])
        self.assertIsNone(values["query_result_ns"])

    def test_disabled_profile_rejects_unexpected_timing_and_counters(self):
        data = self.trace("none")
        data["samples"][0]["observer_calls_ns"]["resources_before_ns"] = 0
        with self.assertRaisesRegex(ValueError, "Resource API timing"):
            self.validate(data)
        data = self.trace("gpu")
        data["samples"][0]["renderer_work"] = self.trace("work")["samples"][0]["renderer_work"]
        with self.assertRaisesRegex(ValueError, "requested profile"):
            self.validate(data)

    def test_api_time_cannot_exceed_enclosing_render(self):
        data = self.trace("all")
        data["samples"][0]["observer_calls_ns"]["gl"]["query_result_ns"] = 3_000_000
        with self.assertRaisesRegex(ValueError, "enclosing render"):
            self.validate(data)

    def test_statistics_ignore_warmup_and_keep_nulls(self):
        rows, _ = self.validate(self.trace("resources"))
        rows[0]["observer_calls_ns"]["resources_before_ns"] = 9_000_000
        result = obs.statistics_for(rows)["create"]
        self.assertEqual(result["resources_before_ns"], dict(n=8, minimum=900, median=900, maximum=900))
        self.assertIsNone(result["gpu_elapsed_ns"])

    def test_pixel_change_or_missing_profile_invalidates_matched_block(self):
        rows, _ = self.validate(self.trace("none"))
        jobs = [dict(round=1, framework="dear-imgui", count=100, profile=p, statistics=obs.statistics_for(rows),
                     images={op: dict(ppm_sha256=op) for op in obs.contract.OPERATIONS}) for p in obs.PROFILES]
        self.assertEqual(len(obs.matched(jobs)), 4)
        with self.assertRaisesRegex(ValueError, "Incomplete"):
            obs.matched(jobs[:-1])
        jobs[-1]["images"]["create"]["ppm_sha256"] = "different"
        with self.assertRaisesRegex(ValueError, "altered the frame pixels"):
            obs.matched(jobs)


if __name__ == "__main__":
    unittest.main()
