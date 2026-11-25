"""Verify or measure the four Core AOT deployment candidates with identical Settings input."""

from argparse import ArgumentParser
from hashlib import sha256
import json
import math
from pathlib import Path
import platform
import shutil
from statistics import median
from struct import unpack_from
import subprocess
import sys
import tempfile
from time import perf_counter_ns

ROOT = Path(__file__).resolve().parents[1]
DESIGN = ROOT / "prototypes/gxml"
INPUT_NAMES = ("core-settings.gxml", "core-settings.gcss", "registered.model.json")
MODES = ("cpp", "binary", "bytecode", "hybrid")
FRAMES = ("initial", "focused", "cleared", "edited", "pressed", "saved", "narrow")
METRICS = ("materialize_ns", "mount_ns", "first_frame_ns", "input_render_ns")


def run(arguments, *, succeeds=True, timeout=300):
    args = [str(argument) for argument in arguments]
    start = perf_counter_ns()
    result = subprocess.run(args, capture_output=True, timeout=timeout)
    elapsed = perf_counter_ns() - start
    if (result.returncode == 0) != succeeds:
        output = (result.stdout + result.stderr).decode("utf-8", "replace")
        raise RuntimeError(f"Unexpected exit status {result.returncode} for {args!r}\n{output}")
    return result.stdout, result.stderr, elapsed


def digest(data):
    return sha256(data).hexdigest()


def write_json(path, data):
    path.write_text(json.dumps(data, ensure_ascii=False, indent=2) + "\n", encoding="utf-8", newline="\n")


def manifest(path):
    candidates = {}
    for mode, executable, archive in (line.split("\t") for line in path.read_text(encoding="utf-8").splitlines()):
        candidates[mode] = (Path(executable), archive if archive == "-" else Path(archive))
    if tuple(candidates) != MODES:
        raise RuntimeError(f"Unexpected manifest modes {list(candidates)}")
    return candidates


def candidate(paths, action, *args, succeeds=True):
    executable, archive = paths
    return run((executable, action, archive, *args), succeeds=succeeds)


def trace(paths, expected_nodes=None):
    raw = candidate(paths, "--trace")[0]
    lines = raw.decode("utf-8").splitlines()
    headers = [line.split() for line in lines if line.startswith("frame ")]
    if tuple(header[1] for header in headers) != FRAMES or "saves 2" != lines[-1] or "한글🙂".encode() not in raw:
        raise RuntimeError("Settings trace lost a frame, UTF-8 input, or the Save command")
    if expected_nodes is not None and any(header[3] != f"boxes={expected_nodes}" for header in headers):
        raise RuntimeError(f"Settings trace did not arrange {expected_nodes} nodes in each frame")
    return raw


def style_edit(raw):
    if raw.count(b"#284567") != 1:
        raise RuntimeError("The fixture must have exactly one pressed style edit site")
    return raw.replace(b"#284567", b"#284568")


def compile_file(mode, output, inputs, *, style=None, markup=None, cache=None, succeeds=True):
    arguments = [sys.executable, ROOT / "tools/gxmlc.py", mode, "--output", output,
                 "--markup", markup or inputs / INPUT_NAMES[0], "--style", style or inputs / INPUT_NAMES[1],
                 "--model", inputs / INPUT_NAMES[2]]
    if cache is not None:
        arguments.extend(("--cache-dir", cache))
    return run(arguments, succeeds=succeeds)[0]


def check(candidates, source):
    traces = {mode: trace(paths) for mode, paths in candidates.items()}
    if any(raw != traces["cpp"] for raw in traces.values()):
        raise RuntimeError("AOT candidates produced different Settings traces")

    def require(condition, message):
        if not condition:
            raise RuntimeError(message)

    with tempfile.TemporaryDirectory() as directory:
        work = Path(directory)
        archive = candidates["bytecode"][1].read_bytes()
        payload = bytearray(archive[48:])
        cursor = 2
        for _ in range(unpack_from("<H", payload)[0]):
            cursor += 4 + unpack_from("<I", payload, cursor)[0]
        first_opcode = cursor + 2
        require(payload[first_opcode] == 1 and payload[-1] == 0, "Unexpected bytecode opcodes")
        for field, substitution in ((first_opcode, b"\xff"), (first_opcode + 2, b"\xff\xff"), (len(payload) - 1, b"\x01")):
            changed = payload.copy()
            changed[field:field + len(substitution)] = substitution
            bad_program = work / "bad.guib"
            bad_program.write_bytes(archive[:16] + sha256(changed).digest() + changed)
            candidate((candidates["bytecode"][0], bad_program), "--load", succeeds=False)
        candidate((candidates["binary"][0], candidates["bytecode"][1]), "--load", succeeds=False)
        candidate((candidates["bytecode"][0], candidates["binary"][1]), "--load", succeeds=False)

        markup = work / INPUT_NAMES[0]
        markup.write_bytes((source / INPUT_NAMES[0]).read_bytes().replace(b'orientation="horizontal"', b'orientation="vertical"'))
        new_shape = work / "new-shape.guih"
        compile_file("--compile-hybrid-data", new_shape, source, markup=markup)
        candidate((candidates["hybrid"][0], new_shape), "--load", succeeds=False)
        style = work / INPUT_NAMES[1]
        style.write_bytes(style_edit((source / INPUT_NAMES[1]).read_bytes()))
        new_style = work / "new-style.guih"
        compile_file("--compile-hybrid-data", new_style, source, style=style)
        updated_trace = trace((candidates["hybrid"][0], new_style))
        require(updated_trace != traces["hybrid"] and b"40,69,104,255" in updated_trace, "Hybrid style-only update was lost")
        topology = work / "topology.hpp"
        compile_file("--compile-hybrid-header", topology, source)
        shape, mtime = topology.read_bytes(), topology.stat().st_mtime_ns
        compile_file("--compile-hybrid-header", topology, source, style=style)
        require((topology.read_bytes(), topology.stat().st_mtime_ns) == (shape, mtime), "Style edit rewrote native topology")

        cache = work / "cache"
        output = work / "document.guib"
        args = ("--compile-bytecode", output, source)
        require(b"Core cache miss" in compile_file(*args, cache=cache), "Expected initial cache miss")
        original, mtime = output.read_bytes(), output.stat().st_mtime_ns
        require(original == archive, "Bytecode differs from the CMake-built artifact")
        require(b"Core cache hit" in compile_file(*args, cache=cache), "Expected repeat cache hit")
        require(output.stat().st_mtime_ns == mtime, "A cache hit rewrote equal output")
        restored = work / "restored.guib"
        require(b"Core cache hit" in compile_file(args[0], restored, source, cache=cache), "A removed output did not restore from cache")
        require(restored.read_bytes() == original, "Cache restored different bytecode")
        next(cache.iterdir()).write_bytes(b"corrupted")
        require(b"Core cache miss" in compile_file(*args, cache=cache), "A corrupt cache entry was used")
        require((output.read_bytes(), output.stat().st_mtime_ns) == (original, mtime), "Cache recovery changed the output")
        require(b"Core cache miss" in compile_file(*args, style=style, cache=cache), "A changed source used an old cache entry")
        valid, modified = output.read_bytes(), output.stat().st_mtime_ns
        require(valid != original, "Valid style edit produced identical bytecode")
        style.write_text("Button { color: unknown; }", encoding="utf-8")
        compile_file(*args, style=style, cache=cache, succeeds=False)
        require((output.read_bytes(), output.stat().st_mtime_ns) == (valid, modified), "An invalid edit replaced prior bytecode")
    return {"aot_contracts": "passed", "candidates": list(MODES), "matched_frames": len(FRAMES),
            "trace_sha256": digest(traces["cpp"]), "bytecode_checks": 5, "hybrid_checks": 3, "cache_checks": "passed"}


def prepare_inputs(folder, node_count):
    folder.mkdir(parents=True)
    for name in INPUT_NAMES:
        shutil.copyfile(DESIGN / name, folder / name)
    if node_count == 500:
        markup = folder / INPUT_NAMES[0]
        text = markup.read_text(encoding="utf-8")
        insertion = []
        for group, count in enumerate((61, 61, 61, 60)):
            insertion.append(f'    <StackPanel id="load-{group}">\n')
            insertion.extend(f'      <Use id="entry-{group}-{index}" component="card"/>\n' for index in range(count))
            insertion.append("    </StackPanel>\n")
        if text.count("  </Panel>") != 1:
            raise RuntimeError("Settings scale insert point changed")
        markup.write_text(text.replace("  </Panel>", "".join(insertion) + "  </Panel>"), encoding="utf-8", newline="\n")


def measure_build(args, root, workload, mode, node_count):
    case = root / workload / mode
    inputs, work = case / "inputs", case / "build"
    prepare_inputs(inputs, node_count)
    configure = [args.cmake, "-S", DESIGN / "aot", "-B", work, "-G", args.generator,
                 "-DCMAKE_BUILD_TYPE=Release", "-DCMAKE_TRY_COMPILE_CONFIGURATION=Release", "-DBUILD_TESTING=OFF",
                 f"-DPython3_EXECUTABLE={sys.executable}", f"-DCMAKE_PREFIX_PATH={args.prefix}",
                 f"-DGUI_GXML_AOT_INPUT_DIR={inputs}"]
    if args.ninja:
        configure.append(f"-DCMAKE_MAKE_PROGRAM={args.ninja}")
    stdout, stderr, configure_ns = run(configure)
    (case / "configure.log").write_bytes(stdout + stderr)
    paths = manifest(work / "aot-Release.txt")[mode]
    executable, archive = paths
    header = work / "generated" / ("topology.hpp" if mode == "hybrid" else "native.hpp")
    build = [args.cmake, "--build", work, "--config", "Release", "--target", "gui_gxml_aot_" + mode, "--parallel", "1"]

    def run_build(phase):
        stdout, stderr, wall_ns = run(build)
        (case / (phase + ".log")).write_bytes(stdout + stderr)
        return {"wall_ns": wall_ns, "cache_hits": stdout.count(b"Core cache hit"),
                "cache_misses": stdout.count(b"Core cache miss"), "exe_mtime_ns": executable.stat().st_mtime_ns,
                "exe_sha256": digest(executable.read_bytes()), "exe_bytes": executable.stat().st_size,
                "archive_bytes": 0 if archive == "-" else archive.stat().st_size,
                "archive_sha256": None if archive == "-" else digest(archive.read_bytes()),
                "header_mtime_ns": header.stat().st_mtime_ns if header.is_file() else None}

    clean = run_build("clean")
    baseline = trace(paths, node_count)
    noop = run_build("noop")
    if noop["exe_mtime_ns"] != clean["exe_mtime_ns"] or noop["cache_hits"] or noop["cache_misses"]:
        raise RuntimeError(f"Unexpected no-op rebuild in {workload}/{mode}")
    style = inputs / INPUT_NAMES[1]
    original = style.read_bytes()
    style.write_bytes(style_edit(original))
    incremental = run_build("style_edit")
    modified = trace(paths, node_count)
    changed_exe = incremental["exe_mtime_ns"] != clean["exe_mtime_ns"]
    if changed_exe != (mode == "cpp") or modified == baseline or b"40,69,104,255" not in modified:
        raise RuntimeError(f"Unexpected native recompilation or style result in {workload}/{mode}")
    if mode == "hybrid" and clean["header_mtime_ns"] != incremental["header_mtime_ns"]:
        raise RuntimeError("The Hybrid topology header changed on a style-only edit")
    style.write_bytes(original)
    restored = run_build("restore")
    if not restored["cache_hits"] or trace(paths, node_count) != baseline:
        raise RuntimeError(f"Cache restore did not reproduce {workload}/{mode}")
    (case / "trace.txt").write_bytes(baseline)
    return {
        "configure_ns": configure_ns, "clean": clean, "noop": noop, "style_edit": incremental, "restore": restored,
        "style_edit_rebuilt_exe": changed_exe, "trace_sha256": digest(baseline), "style_edit_trace_sha256": digest(modified),
    }, paths


def distribution(samples):
    values = sorted(value for value in samples if value is not None)
    if not values:
        return None
    return {"median": median(values), "p95": values[math.ceil(len(values) * .95) - 1], "samples": len(values)}


def benchmark(args):
    output = args.output.resolve()
    output.mkdir(parents=True)
    builds, runtime, summary = {}, {}, {}
    for workload, node_count, iterations in (("settings", 10, 160), ("scale", 500, 32)):
        builds[workload], runtime[workload], summary[workload] = {}, [], {}
        paths = {}
        for mode in MODES:
            print(f"Building {workload}/{mode}", flush=True)
            builds[workload][mode], paths[mode] = measure_build(args, output, workload, mode, node_count)
        for key in ("trace_sha256", "style_edit_trace_sha256"):
            if len({builds[workload][mode][key] for mode in MODES}) != 1:
                raise RuntimeError(f"Cross-candidate {key} differs in {workload}")
        for repeat in range(args.repeats):
            for mode in MODES[repeat % len(MODES):] + MODES[:repeat % len(MODES)]:
                loaded, _, startup_ns = candidate(paths[mode], "--load")
                if int(loaded) != node_count:
                    raise RuntimeError("Unexpected deployed node count")
                data, _, _ = candidate(paths[mode], "--bench", str(iterations))
                measurement = json.loads(data)
                if len(measurement["samples_ns"]) != iterations:
                    raise RuntimeError("Unexpected per-process sample count")
                runtime[workload].append({"mode": mode, "repeat": repeat, "startup_load_process_ns": startup_ns, **measurement})
        for mode in MODES:
            runs = [entry for entry in runtime[workload] if entry["mode"] == mode]
            samples = [row for entry in runs for row in entry["samples_ns"]]
            results = {name: distribution(row[index] for row in samples) for index, name in enumerate(METRICS)}
            results["file_read_ns"] = distribution(entry["file_read_ns"] for entry in runs) if mode != "cpp" else None
            results["first_materialize_to_frame_ns"] = distribution(sum(entry["first_ns"][:3]) for entry in runs)
            results["process_cpu_ns_per_scenario"] = distribution(
                entry["process_cpu_ns"] / iterations if entry["process_cpu_ns"] is not None else None for entry in runs)
            for name in ("startup_load_process_ns", "peak_working_set_bytes"):
                results[name] = distribution(entry[name] for entry in runs)
            summary[workload][mode] = results
    write_json(output / "builds.json", builds)
    write_json(output / "runtime.json", runtime)
    write_json(output / "summary.json", {"system": platform.platform(), "processor": platform.processor(),
               "toolchain": args.generator, "config": "Release", "repeats": args.repeats,
               "workloads": {"settings": 10, "scale": 500}, "runtime_metrics": summary})


def main():
    parser = ArgumentParser(description=__doc__)
    parser.add_argument("--check", type=Path, help="Verify an existing CMake manifest")
    parser.add_argument("--inputs", type=Path, default=DESIGN)
    parser.add_argument("--output", type=Path, help="New output directory for the full study")
    parser.add_argument("--prefix", type=Path, help="Path to the installed GraphicsUI Core")
    parser.add_argument("--cmake", default="cmake")
    parser.add_argument("--generator", default="Ninja Multi-Config")
    parser.add_argument("--ninja", type=Path)
    parser.add_argument("--repeats", type=int, default=4)
    args = parser.parse_args()
    if args.check and not args.output and not args.prefix:
        print(json.dumps(check(manifest(args.check), args.inputs)))
    elif args.output and args.prefix and not args.check and 1 <= args.repeats <= 16:
        args.prefix = args.prefix.resolve()
        benchmark(args)
    else:
        parser.error("Use --check [--inputs] or --output --prefix [--repeats 1..16]")


if __name__ == "__main__":
    main()
