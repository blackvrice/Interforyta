"""Check the selected Editor paths against the retained lifecycle contract."""
import argparse
import json
from pathlib import Path
import sys
import tempfile

from compare_complexity_diagnostics import capture, require, write
from controlled_change import equal
from phase3_markup import lower
from run_experiment import git, sha256, source_manifest
from run_phase3_markup import ROOT, SOURCES
from verify_dsl_incremental import manifest_digest

SOURCE = SOURCES / "editor_docked.xml"


def verify(record):
    equal(record["schema_version"], 1, "Unexpected integrated lifecycle schema")
    rows = record["checkpoints"]
    frames = [row["frame"] for row in rows]
    equal([frame["event"] for frame in frames],
          ["initial", "select_camera", "worker_resize", "detach", "deferred_dock", "reattach"],
          "Lifecycle sequence differs")
    equal([frame["sequence"] for frame in frames], list(range(6)), "Rollback advanced the frame sequence")
    equal([row["revision"] for row in rows], list(range(1, 7)), "Rollback advanced the lifecycle revision")
    equal([row["subscriptions"] for row in rows], [9, 9, 9, 8, 8, 9],
          "Subscriptions did not track the published Editor tree")
    equal([len(frame["nodes"]) for frame in frames], [9, 9, 9, 8, 8, 9], "Unexpected mounted nodes")
    for frame in frames:
        equal((frame["workload"], frame["viewport"]), ("editor", [960, 540]), "Unexpected Editor surface")
    node_maps = [{node["id"]: node for node in frame["nodes"]} for frame in frames]
    expected_viewport = [[216, 144, 480, 296], [216, 144, 480, 296], [216, 144, 512, 296],
                         None, None, [240, 144, 512, 296]]
    equal([nodes.get("editor.viewport", {}).get("bounds") for nodes in node_maps], expected_viewport,
          "Worker, removal, or deferred command produced the wrong Viewport")
    for inspector in ("editor.scene.selection", "editor.preview.selection"):
        equal([nodes[inspector]["value"] for nodes in node_maps], ["Scene"] + ["Camera"] * 5,
              "Editor selection did not survive a lifecycle transition")
        equal([nodes[inspector]["bounds"][0] for nodes in node_maps], [736, 736, 736, 736, 16, 16],
              "The deferred dock command ran before removal callbacks returned")
    equal(record["worker_outcomes"], ["applied", "stale", "stale"], "Wrong worker FIFO outcomes")
    equal((record["rejected_document"], record["staging_rollbacks"]), ("E_LAYOUT", 2),
          "Expected the invalid document and both injected rollback cases")
    equal((record["dropped_on_close"], record["subscriptions_after_close"]), (1, 0),
          "Shutdown left pending work or subscriptions")
    require(0 < record["old_generation"] < record["restored_generation"], "Viewport generation was not replaced")


def run(executable, output):
    output.mkdir(parents=True, exist_ok=False)
    before = source_manifest(ROOT)
    xml = SOURCE.read_text(encoding="utf-8")
    lowered, _ = lower(SOURCE.name, xml)
    document = output / "editor.gui"
    document.write_text(lowered, encoding="utf-8", newline="\n")

    def execute(name, arguments):
        receipt = capture(output, name, [executable, *arguments], ROOT, None, timeout=20)
        require(receipt["exit_code"] == 0 and not receipt["stderr"],
                f"{name} failed ({receipt['exit_code']}): {receipt['stderr']}")
        record = json.loads(receipt["stdout"])
        verify(record)
        return record

    builder = execute("builder", [])
    xml_record = execute("xml", [document])
    equal(builder, xml_record, "Selected C++ and XML lifecycle observations differ")
    require(source_manifest(ROOT) == before, "Verification changed the working sources")
    write(output / "summary.json", dict(
        schema_version=1, task_id="P3-09", status="passed", parent_source_commit=git(ROOT, "rev-parse", "HEAD"),
        source_manifest_sha256=manifest_digest(before), executable_sha256=sha256(executable),
        authoring_paths=["builder", "xml"], verified_frames=2 * len(builder["checkpoints"]),
        staging_rollbacks=2 * builder["staging_rollbacks"], rejected_documents=2,
        stale_worker_completions=2 * builder["worker_outcomes"].count("stale"), subscriptions_after_close=0,
        files_sha256={path.name: sha256(path) for path in sorted(output.iterdir())},
    ))
    print("P3-09: two authoring paths, 12 frame checkpoints, 4 staging rollbacks, 4 stale worker completions")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--executable", required=True, type=Path)
    mode = parser.add_mutually_exclusive_group(required=True)
    mode.add_argument("--check", action="store_true")
    mode.add_argument("--output", type=Path)
    args = parser.parse_args()

    try:
        executable = args.executable.resolve(strict=True)
        if args.check:
            with tempfile.TemporaryDirectory() as scratch:
                run(executable, Path(scratch) / "run")
        else:
            run(executable, args.output.resolve())
    except (OSError, ValueError, KeyError, TypeError) as error:
        print(error, file=sys.stderr)
        raise SystemExit(1)


if __name__ == "__main__":
    main()
