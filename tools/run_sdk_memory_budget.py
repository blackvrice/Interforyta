"""Compare unchanged D3D12 renderer output with and without memory budget sampling."""
import argparse
import json
from pathlib import Path
import platform
import subprocess
import sys

from compare_complexity_diagnostics import capture, write
import run_experiment as runner
from verify_sdk_renderer import require, validate


ROOT = Path(__file__).resolve().parents[1]


def collect(directory, executable, mode, observed, expect_builder):
    directory.mkdir()
    image = directory / "layered.rgba"
    command = [executable, mode, "--rgba", image]
    if observed:
        command.append("--memory-budget")
    receipt = capture(directory, "process", command, ROOT, None, timeout=70)
    require(receipt["exit_code"] == 0 and not receipt["stderr"], f"Renderer process failed: {directory.name}")
    record = json.loads(receipt["stdout"])
    validate(record, mode, expect_builder, expect_memory_budget=observed)
    require(("memory_budget" in record) == observed, "Unexpected optional memory budget output")
    require(image.stat().st_size == 131 * 79 * 4, "Layered RGBA capture byte count differs")
    return record, runner.sha256(image)


def run(executable, output, expect_builder):
    identity = runner.sha256(executable)
    output.mkdir(parents=True, exist_ok=False)
    pairs, adapters = [], {}
    observed_queries = unsupported_queries = 0
    for round_index in range(3):
        modes = ("hardware", "warp") if round_index % 2 == 0 else ("warp", "hardware")
        for mode in modes:
            order = ("control", "observed") if (round_index + (mode == "warp")) % 2 == 0 else ("observed", "control")
            tag = f"round-{round_index + 1}-{mode}"
            runs = {name: collect(output / f"{tag}-{name}", executable, mode, name == "observed", expect_builder)
                    for name in order}
            control, control_hash = runs["control"]
            observed, observed_hash = runs["observed"]
            adapter = {key: observed[key] for key in ("adapter", "adapter_id", "sdk_fingerprint", "software")}
            require(all(control[key] == value for key, value in adapter.items()), f"Adapter identity differs in {tag}")
            require(adapter == adapters.setdefault(mode, adapter), f"Adapter identity changed between repetitions in {mode}")
            require(control["frames"] == observed["frames"] and control_hash == observed_hash,
                    f"Budget queries altered SDK renderer output in {tag}")
            samples = observed["memory_budget"]["snapshots"]
            supported = sum(sample[segment]["budget"] is not None for sample in samples for segment in ("local", "non_local"))
            observed_queries += supported
            unsupported_queries += 2 * len(samples) - supported
            pairs.append({"round": round_index + 1, "mode": mode, "execution_order": order, "capture_sha256": observed_hash,
                          "pixel_proofs_matched": len(observed["frames"]), "snapshots": len(samples),
                          "observed_queries": supported, "control_receipt": f"{tag}-control/process.json",
                          "observed_receipt": f"{tag}-observed/process.json"})
    require(runner.sha256(executable) == identity, "Renderer executable changed during the memory budget study")
    paths = sorted(p for p in output.rglob("*") if p.is_file())
    summary = {"case_id": "sdk-renderer-d3d12-memory-budget-v1", "status": "passed", "os": platform.platform(),
               "source_base_commit": runner.git(ROOT, "rev-parse", "HEAD"), "executable_sha256": identity,
               "scope": "d3d12-process-adapter-node0", "adapters": adapters, "independent_processes": 2 * len(pairs),
               "observed_queries": observed_queries, "unsupported_queries": unsupported_queries, "pairs": pairs,
               "driver_transfer_bytes": None, "total_vram_usage_bytes": None, "input_to_display_ms": None,
               "ranking_allowed": False,
               "artifacts_sha256": {path.relative_to(output).as_posix(): runner.sha256(path) for path in paths}}
    write(output / "summary.json", summary)
    print(json.dumps({key: summary[key] for key in ("independent_processes", "observed_queries", "unsupported_queries")}))
    return 0


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--executable", type=Path, required=True)
    parser.add_argument("--output", type=Path, required=True)
    parser.add_argument("--expect-builder", action="store_true")
    args = parser.parse_args(argv)
    try:
        return run(args.executable.resolve(strict=True), args.output.resolve(), args.expect_builder)
    except (OSError, ValueError, KeyError, TypeError, subprocess.TimeoutExpired) as error:
        print(str(error), file=sys.stderr)
        return 1


if __name__ == "__main__":
    raise SystemExit(main())
