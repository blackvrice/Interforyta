from pathlib import Path
import sys
import tempfile
import unittest

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools"))
import runtime_animation as anim


class RuntimeAnimationTests(unittest.TestCase):
    def setUp(self):
        self.spec = anim.registration()
        self.study = self.spec["pilot"]
        self.job = dict(round=1, framework="qt-quick", logical_rows=10000)

    def trace(self):
        rows = []
        for index in range(self.study["warmup"] + self.study["measured"]):
            due = index * self.spec["period_ns"]
            scroll, x, alpha = anim.state_for(self.job["logical_rows"], index, self.spec)
            rows.append(dict(frame=index, due_ns=due, started_ns=due, applied_ns=due + 100_000,
                             rgb_ns=due + 600_000, verified_ns=due + 800_000, first_row=scroll // 40,
                             last_row=(scroll + 399) // 40, marker_x=x, marker_rgb=list(anim.marker_color(alpha))))
        return dict(case_id=self.spec["case_id"], schema_version=1, framework="qt-quick",
                    render_backend=anim.rgb.BACKENDS["qt-quick"], complete=True, pilot=True, logical_rows=10000,
                    bounded_rows=11, period_ns=self.spec["period_ns"], warmup_frames=12, measured_frames=60,
                    window_presented=False, vsync=None, gpu_ms=None, display_ms=None, samples=rows)

    def validate(self, trace):
        return anim.validated(trace, self.job, self.spec, pilot=True)

    def test_schedule_reverses_counts_and_rotates_targets(self):
        formal = list(anim.schedule(self.spec["formal"]))
        self.assertEqual(len(formal), 24)
        self.assertEqual(formal[8], dict(round=2, framework="slint", logical_rows=100000))
        self.assertEqual(len({tuple(row.values()) for row in formal}), 24)
        self.assertEqual(len(list(anim.schedule(self.study))), 4)

    def test_motion_is_continuous_through_reversal_and_new_cycle(self):
        states = [anim.state_for(100000, i, self.spec) for i in range(121)]
        self.assertEqual(states[0], states[-1])
        self.assertEqual(states[60], (2_000_240, 144, 184))
        for before, after in zip(states, states[1:]):
            self.assertEqual(tuple(abs(a - b) for a, b in zip(before, after)), (4, 2, 2))

    def test_wrong_row_or_marker_is_rejected(self):
        for key, value in (("first_row", 0), ("last_row", 9999), ("marker_x", 20), ("marker_rgb", [0, 0, 0])):
            data = self.trace()
            data["samples"][24][key] = value
            with self.subTest(key=key), self.assertRaisesRegex(ValueError, "native scroll"):
                self.validate(data)

    def test_rejects_skipped_frames_and_rebased_deadlines(self):
        data = self.trace()
        data["samples"][19]["frame"] = 20
        with self.assertRaisesRegex(ValueError, "frame order"):
            self.validate(data)
        data = self.trace()
        data["samples"][19]["due_ns"] -= 1
        with self.assertRaisesRegex(ValueError, "pacing"):
            self.validate(data)

    def test_rejects_overlap_and_early_wake(self):
        data = self.trace()
        data["samples"][1]["started_ns"] -= 1
        with self.assertRaisesRegex(ValueError, "pacing"):
            self.validate(data)
        data = self.trace()
        data["samples"][0]["verified_ns"] = data["samples"][1]["started_ns"] + 1
        with self.assertRaisesRegex(ValueError, "pacing"):
            self.validate(data)

    def test_deadline_miss_retained_and_warmup_excluded(self):
        data = self.trace()
        # One slow measured frame, followed by a frame that starts one full period late.
        last = data["samples"][-1]
        for key in ("started_ns", "applied_ns", "rgb_ns", "verified_ns"):
            last[key] += self.spec["period_ns"]
        rows = self.validate(data)
        outcome = anim.describe(rows, self.study, self.spec)
        self.assertEqual(outcome["start_after_next_due"], 1)
        self.assertEqual(outcome["rgb_after_next_due"], 1)
        self.assertEqual(outcome["statistics"]["wake_late_ms"]["n"], 60)
        self.assertEqual(outcome["statistics"]["wake_late_ms"]["p50_ms"], 0)
        self.assertEqual(outcome["statistics"]["rgb_interval_ms"]["n"], 59)

    def test_wrong_mode_and_claims_of_visible_output_are_rejected(self):
        for key, value in (("pilot", False), ("window_presented", True), ("vsync", False), ("gpu_ms", 0)):
            data = self.trace()
            data[key] = value
            with self.subTest(key=key), self.assertRaisesRegex(ValueError, "identity"):
                self.validate(data)

    def test_snapshot_classifier_checks_alignment_and_opacity(self):
        index = 12
        scroll, x, alpha = anim.state_for(10000, index, self.spec)
        width, height = 480, 900
        image = bytearray(bytes(anim.BACKGROUND) * (width * height))
        for y in range(400):
            offset = ((16 + y) * width + 18) * 3
            image[offset:offset + 3] = bytes(anim.row_color((scroll + y) // 40))
        for px in (x, x + 12, x + 23):
            offset = (462 * width + px) * 3
            image[offset:offset + 3] = bytes(anim.marker_color(alpha))
        with tempfile.TemporaryDirectory() as directory:
            frame = Path(directory) / "frame.ppm"
            header = b"P6\n480 900\n255\n"
            frame.write_bytes(header + image)
            self.assertEqual(anim.check_capture(frame, self.job, index, self.spec)[:2], (width, height))
            image[(462 * width + x) * 3] += 3
            frame.write_bytes(header + image)
            with self.assertRaisesRegex(ValueError, "opacity"):
                anim.check_capture(frame, self.job, index, self.spec)


if __name__ == "__main__":
    unittest.main()
