import copy
import json
from pathlib import Path
import sys
import unittest

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools"))
from run_product_baseline import distribution, gate, summarize, validate, FRAME_COUNT, FRAME_TIMES


def receipt(app="settings", supported=True):
    header = dict(product_baseline="header", app=app, cpu_scope="wm_paint" if app == "settings" else "sdk_profiled_present",
                  gpu_scope="ui_composition_pass", adapter="Microsoft Basic Render Driver", adapter_id=1, sdk_fingerprint="sdk",
                  validation=False, gpu_supported=supported, width=640, height=480, dpi=96, warmup=8, cycles=1,
                  reference_hashes=["0123456789abcdef", "0123456789abcdee"] if app == "settings" else ["0123456789abcdef"])
    before = dict(product_baseline="checkpoint", cycle=0, frames=0, compared_pixels=0, cycle_wall_ms=0,
                  private_bytes=100, working_set_bytes=110, process_cpu_ticks=100, native_resources=3,
                  native_resource_bytes=400, generation=1, native_pending=0, logical_pending=0)
    labels = ("steady", "popup_open", "popup_close") if app == "settings" else ("editor_cycle",) * FRAME_COUNT[app]
    frames = []
    for index, label in enumerate(labels, 1):
        frame = dict(product_baseline="frame", index=index, cycle=1, workload=label,
                     **{key: 1.0 for key in FRAME_TIMES}, draw_calls=1, scissor_calls=1, geometry_upload_bytes=64,
                     texture_upload_bytes=0, submissions=1)
        frame["update_ms"] = frame["display_list_ms"] = 1.0 if app == "settings" else None
        frame["layout_ms"] = 1.0 if app == "settings" and label != "steady" else None
        frame["gpu_pass_ms"] = 1.0 if supported else None
        frames.append(frame)
    after = dict(before, cycle=1, frames=len(frames), compared_pixels=1000, cycle_wall_ms=10, process_cpu_ticks=200)
    end = dict(product_baseline="complete", frames=len(frames), compared_pixels=1000, correctness=True, close=True)
    return [header, before, *frames, after, end]


def raw(records):
    return "\n".join(json.dumps(row) for row in records)


class ProductBaselineTests(unittest.TestCase):
    def test_distributions_keep_missing(self):
        self.assertIsNone(distribution([None])["p95"])
        self.assertEqual(distribution([1, 2, 3, 4])["p50"], 2)
        self.assertEqual(distribution([1, 2, 3, 4])["p99"], 4)
        self.assertEqual(distribution([1, 2, 3, 4])["variance"], 1.25)

    def test_all_app_scopes(self):
        for app in FRAME_COUNT:
            _, frames, checkpoints = validate(raw(receipt(app)), app, "warp", 1)
            self.assertEqual(summarize(frames, checkpoints)["frame_count"], FRAME_COUNT[app])
        _, frames, checkpoints = validate(raw(receipt("media", False)), "media", "warp", 1)
        self.assertIsNone(summarize(frames, checkpoints)["workloads_ms"]["editor_cycle"]["gpu_pass_ms"]["p99"])

    def test_composition_candidate_counters(self):
        rows = receipt()
        rows[0]["composition_reuse"] = True
        for frame in rows[2:5]:
            frame["composition_targets_created"] = 0
            frame["composition_targets_reused"] = 3
        _, frames, checkpoints = validate(raw(rows), "settings", "warp", 1, True)
        self.assertEqual(summarize(frames, checkpoints)["composition_targets"]["composition_targets_reused"], 9)
        with self.assertRaises(ValueError): validate(raw(rows), "settings", "warp", 1)
        rows[2]["composition_targets_reused"] = 0
        with self.assertRaises(ValueError): validate(raw(rows), "settings", "warp", 1, True)

    def test_upload_counters_and_bounds(self):
        rows = receipt()
        rows[0]["upload_reuse"] = True
        for frame in rows[2:5]:
            frame.update(upload_buffers_created=0, upload_buffers_reused=2)
        rows[1].update(retained_upload_buffers=2, retained_upload_bytes=256, total_upload_created=2, total_upload_reused=6)
        rows[-2].update(retained_upload_buffers=2, retained_upload_bytes=256, total_upload_created=2, total_upload_reused=18)
        _, frames, checkpoints = validate(raw(rows), "settings", "warp", 1, reuse_upload=True)
        report = summarize(frames, checkpoints)
        self.assertEqual(report["upload_frame_buffers"]["upload_buffers_reused"], 6)
        self.assertEqual(report["upload_workload_buffers"]["total_upload_reused"], 12)
        for key, value in (("retained_upload_buffers",17),("retained_upload_bytes",16*1024*1024+1),("total_upload_reused",7)):
            changed = copy.deepcopy(rows); changed[-2][key] = value
            with self.assertRaises(ValueError): validate(raw(changed), "settings", "warp", 1, reuse_upload=True)
        with self.assertRaises(ValueError): validate(raw(rows), "settings", "warp", 1)

    def test_reject_invalid_records(self):
        for index, key, value in ((0,"validation",True),(0,"cpu_scope","cycle"),(2,"index",9),(2,"gpu_pass_ms",None),
                                  (2,"layout_ms",1),(2,"record_ms",float("nan")),(2,"submissions",0),(-2,"native_pending",1),
                                  (-2,"compared_pixels",0),(-1,"close",False)):
            with self.subTest(key=key):
                records = copy.deepcopy(receipt()); records[index][key] = value
                with self.assertRaises(ValueError): validate(raw(records), "settings", "warp", 1)
        records = receipt("game"); records[-2]["native_resources"] += 1
        with self.assertRaises(ValueError): validate(raw(records), "game", "warp", 1)
        records = receipt(); del records[3]
        with self.assertRaises(ValueError): validate(raw(records), "settings", "warp", 1)

    def test_editor_gui_handles_strict_receipt(self):
        rows = receipt("media")
        rows[0]["gui_handles_sampled"] = True
        for row in (rows[1], rows[-2]):
            row.update(gdi_handles=6, user_handles=11)
        _, frames, checkpoints = validate(raw(rows), "media", "warp", 1)
        self.assertEqual(summarize(frames, checkpoints)["gui_handles"]["user_handles"], {"initial": 11, "peak": 11, "final": 11})
        for key, value in (("gdi_handles", 7), ("user_handles", 10), ("gdi_handles", 0), ("user_handles", True)):
            changed = copy.deepcopy(rows)
            changed[-2][key] = value
            with self.assertRaises(ValueError): validate(raw(changed), "media", "warp", 1)
        del rows[-2]["gdi_handles"]
        with self.assertRaises(ValueError): validate(raw(rows), "media", "warp", 1)

    def test_command_list_counters(self):
        rows = receipt()
        rows[0]["command_reuse"] = True
        for frame in rows[2:5]:
            frame.update(command_lists_created=0, command_lists_reused=1)
        rows[1].update(retained_command_lists=1, total_command_created=1, total_command_reused=6)
        rows[-2].update(retained_command_lists=1, total_command_created=1, total_command_reused=9)
        _, frames, checkpoints = validate(raw(rows), "settings", "warp", 1, reuse_commands=True)
        report = summarize(frames, checkpoints)
        self.assertEqual(report["command_workload_lists"], {"total_command_created": 0, "total_command_reused": 3})
        self.assertEqual(report["command_frame_lists"], {"command_lists_created": 0, "command_lists_reused": 3})
        for key, value in (("retained_command_lists",2),("total_command_reused",7),("total_command_created",0)):
            changed = copy.deepcopy(rows); changed[-2][key] = value
            with self.assertRaises(ValueError): validate(raw(changed), "settings", "warp", 1, reuse_commands=True)
        with self.assertRaises(ValueError): validate(raw(rows), "settings", "warp", 1)
        rows[2]["command_lists_created"] = 1
        with self.assertRaises(ValueError): validate(raw(rows), "settings", "warp", 1, reuse_commands=True)

    def test_preparation_receipt_bounds(self):
        rows = receipt()
        rows[0].update(batch_glyphs=False, geometry_reuse=True, layout_reuse=True)
        for frame in rows[2:5]:
            frame.update(clipped_glyph_quads=0, prepared_geometry_reused=True, layout_cache_hit=frame["layout_ms"] is not None)
        for row in (rows[1], rows[-2]):row.update(retained_geometry_entries=2, retained_geometry_bytes=1024, retained_layout_entries=2)
        _, frames, checkpoints = validate(raw(rows), "settings", "warp", 1, reuse_geometry=True, reuse_layout=True)
        self.assertEqual(summarize(frames, checkpoints)["preparation"]["layout_cache_hit"], 2)
        for index,key,value in ((-2,"retained_geometry_entries",3),(-2,"retained_geometry_bytes",4*1024*1024+1),(2,"layout_cache_hit",True),(2,"clipped_glyph_quads",1)):
            invalid=copy.deepcopy(rows); invalid[index][key]=value
            with self.assertRaises(ValueError):validate(raw(invalid), "settings", "warp", 1, reuse_geometry=True, reuse_layout=True)

    def test_correctness_gate_requires_validation(self):
        proof = dict(settings_frame_profiler="passed", adapter="Microsoft Basic Render Driver", validation_errors=0)
        self.assertEqual(gate(raw([proof]), "settings", "warp"), proof)
        proof["validation_errors"] = None
        with self.assertRaises(ValueError): gate(raw([proof]), "settings", "warp")
        graph = dict(game_graph_win32="passed", selection=True, zoom_anchor=True, pan=True, capture_cancel=True, scene_isolated=True)
        game = dict(game_3d="passed", adapter="Microsoft Basic Render Driver", validation=True)
        self.assertEqual(gate(raw([graph, game]), "game", "warp"), game)
        graph["selection"] = False
        with self.assertRaises(ValueError): gate(raw([graph, game]), "game", "warp")


if __name__ == "__main__":
    unittest.main()
