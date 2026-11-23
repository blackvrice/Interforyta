import copy
from pathlib import Path
import sys
import unittest

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools"))

import diagnose_component_labels as planner
import run_repeated_change as trial


class RepeatedChangeTests(unittest.TestCase):
    def setUp(self):
        self.request = dict(actual="Selected: Item 0", expected="Metric: Item 0", model="Item 0",
                            order="ascending",
                            files={"card.qml": '// 한글\ntext: "Selected: " + label',
                                   "other.cpp": 'write("Selected: unrelated");'})

    def test_candidate_order_and_unicode_offsets(self):
        ascending = planner.candidates(self.request)
        self.assertEqual([row["file"] for row in ascending], ["card.qml", "other.cpp"])
        for row in ascending:
            content = self.request["files"][row["file"]]
            start = row["offset"]
            self.assertEqual(content[start:start + len(row["before"])], "Selected: ")
            self.assertEqual(row["after"], "Metric: ")
        self.request["order"] = "descending"
        self.assertEqual(planner.candidates(self.request), ascending[::-1])

    def test_only_literal_prefixes_are_candidates(self):
        self.request["files"]["extra.cpp"] = 'write("a \\"quoted\\" Selected: word");'
        self.assertEqual(len(planner.candidates(self.request)), 2)

    def test_private_injection_location_is_outside_request(self):
        with self.assertRaisesRegex(ValueError, "Unexpected diagnostic inputs"):
            planner.candidates(dict(self.request, mutation_file="card.qml"))

    def test_diagnostic_cannot_read_external_paths(self):
        for name in ("../private.cpp", "foo\\private.cpp", "D:private.cpp", "private.txt"):
            with self.subTest(name=name), self.assertRaisesRegex(ValueError, "source name"):
                planner.candidates(dict(self.request, files={name: '"Selected: "'}))

    def test_incorrect_model_suffix_and_no_matches_are_rejected(self):
        with self.assertRaisesRegex(ValueError, "decoration mismatches"):
            planner.candidates(dict(self.request, model="Item 1"))
        with self.assertRaisesRegex(ValueError, "bounded candidate set"):
            planner.candidates(dict(self.request, files={"card.qml": '"Different: "'}))

    def test_runtime_mismatch_requires_failed_process_and_single_observation(self):
        symptom = 'M2_label actual "Selected: Item 0" expected "Metric: Item 0" model "Item 0"'
        self.assertEqual(trial.observed_mismatch(dict(exit_code=1, stderr=symptom)),
                         {key: self.request[key] for key in ("actual", "expected", "model")})
        for exit_code, stderr in ((0, symptom), (1, "unknown"), (1, symptom + "\n" + symptom)):
            with self.subTest(exit_code=exit_code, stderr=stderr), self.assertRaises(ValueError):
                trial.observed_mismatch(dict(exit_code=exit_code, stderr=stderr))

    def test_counterbalanced_schedule_rejects_changed_order(self):
        registration = trial.read(trial.FIXTURE)
        trial.validate_schedule(registration)
        broken = copy.deepcopy(registration)
        broken["rounds"][1]["order"] = registration["rounds"][0]["order"]
        with self.assertRaisesRegex(ValueError, "unbalanced"):
            trial.validate_schedule(broken)

    def test_registered_replacements_match_once(self):
        for baseline in ("missing", "duplicate duplicate"):
            with self.subTest(baseline=baseline), self.assertRaisesRegex(ValueError, "exactly once"):
                trial.replace_once(baseline, "duplicate", "fixed")
        self.assertEqual(trial.replace_once("one duplicate", "duplicate", "fixed"), "one fixed")

    def test_longer_labels_allow_only_first_card_text_pixels(self):
        grid = trial.contract.load_protocol()["grid"]
        width = grid["narrow_width"]
        before = trial.rgb.CARD * (width * trial.rgb.FRAME_HEIGHT)
        after = bytearray(before)
        start = (46 * width + 92) * 3
        after[start:start + 60] = b"\xff" * 60
        with self.assertRaisesRegex(ValueError, "outside"):
            trial.rgb.state_pixel_change(before, after, width, grid)
        self.assertEqual(trial.rgb.state_pixel_change(before, after, width, grid, text_half_width=120), 20)
        after[(46 * width + 421) * 3] = 255
        with self.assertRaisesRegex(ValueError, "outside"):
            trial.rgb.state_pixel_change(before, after, width, grid, text_half_width=120)


if __name__ == "__main__":
    unittest.main()
