"""Compare a pinned M1 source slice and native text-input diagnostics without opening windows."""

import argparse
from collections import Counter
import hashlib
from io import BytesIO
import json
import locale
import os
from pathlib import Path
import re
import subprocess
import time
from zipfile import ZipFile

import run_experiment as runner


ROOT = Path(__file__).resolve().parents[1]
FIXTURE = ROOT / "fixtures/complexity-diagnostics.json"
PARTS = ("CMakeLists.txt", "dependencies.lock.json", "cmake", "tools", "fixtures", "include", "tests", "prototypes", "benchmarks/competitors")
TOKEN = re.compile(r'''(?P<comment>//[^\n]*|/\*[\s\S]*?\*/)|"(?:\\[\s\S]|[^"\\])*"|'(?:\\[\s\S]|[^'\\])*'|[^\W\d]\w*|\d+(?:\.\d+)?|[^\s]''')
ANSI = re.compile(r"\x1b\[[0-9;]*m")
MSVC = re.compile(r"^\s*(?P<path>.+?)\((?P<line>\d+)(?:,(?P<column>\d+))?\): error (?P<code>C\d+): (?P<message>.+?)(?: \[[^\n]+\.vcxproj\])?$", re.M)
SLINT = re.compile(r"^error: (?P<message>[^\n]+)\n\s*--> (?P<path>.+):(?P<line>\d+):(?P<column>\d+)\s*$", re.M)


def require(condition, message):
    if not condition:
        raise ValueError(message)


def read(path):
    return json.loads(path.read_text(encoding="utf-8"))


def write(path, value):
    with path.open("x", encoding="utf-8", newline="\n") as stream:
        json.dump(value, stream, ensure_ascii=False, indent=2)
        stream.write("\n")


def sha(data):
    return hashlib.sha256(data).hexdigest()


def decode_output(data, system_encoding=None):
    choices = dict.fromkeys(("utf-8", system_encoding or locale.getencoding(), "latin-1"))
    for encoding in choices:
        try:
            return data.decode(encoding), encoding
        except UnicodeDecodeError:
            continue


def git(*args):
    return subprocess.check_output(["git", "-C", str(ROOT), *args], timeout=90)


def measure(lines):
    body = "\n".join(lines)
    code_lines, tokens = set(), 0
    for token in TOKEN.finditer(body):
        if token.lastgroup == "comment":
            continue
        tokens += 1
        start = body.count("\n", 0, token.start())
        code_lines.update(range(start, start + token.group().count("\n") + 1))
    return dict(physical_lines=len(lines), code_lines=len(code_lines), lexical_items=tokens)


def surface(case, load):
    base = Path("benchmarks/competitors") / case["framework"]
    component = base / case["component"]
    sources = {component: load(component)}
    totals = Counter()
    used = set()
    rows = []
    for file, start, end, role in case["spans"]:
        path = base / file
        if path not in sources:
            sources[path] = load(path)
        lines = sources[path].decode("utf-8").splitlines()
        indices = {(path, index) for index in range(start, end + 1)}
        require(path != component and 1 <= start <= end <= len(lines) and not used & indices, f"Invalid or overlapping scope {path}")
        used.update(indices)
        counts = measure(lines[start - 1:end])
        totals.update(counts)
        rows.append(dict(path=path.as_posix(), start=start, end=end, role=role, **counts))
    concepts = case["concepts"]
    require(len(concepts) == len(set(concepts)), "Duplicate concept label")
    return dict(component=dict(path=component.as_posix(), **measure(sources[component].decode("utf-8").splitlines())),
                registered_path_spans=rows, path_totals=dict(totals), files=len(sources),
                concepts=concepts, concept_count=len(concepts), source_sha256={path.as_posix(): sha(data) for path, data in sources.items()})


def inject(original, before, mutation):
    require(original.count(before) == 1 and mutation["after"].count(mutation["token"]) == 1, "Ambiguous diagnostic injection")
    require("\n" not in before and "\n" not in mutation["after"], "Injection must preserve line numbering")
    start = original.index(before)
    token_start = start - original.rfind("\n", 0, start) + mutation["after"].index(mutation["token"])
    return original.replace(before, mutation["after"], 1), original.count("\n", 0, start) + 1, token_start


def native(tool, process):
    if tool == "qmllint":
        data = json.loads(process["stdout"])
        return [dict(path=file["filename"], code=entry["id"], line=entry["line"], column=entry["column"], message=entry["message"],
                     level=entry["type"], suggestions=entry["suggestions"])
                for file in data["files"] for entry in file["warnings"]]
    text = ANSI.sub("", (process["stdout"] + "\n" + process["stderr"]).replace("\r\n", "\n"))
    regex = SLINT if tool == "slint-compiler" else MSVC
    return [dict(path=row["path"], line=int(row["line"]), column=int(row["column"]) if row["column"] else None,
                 code=row.get("code"), message=row["message"], level="error", suggestions=None)
            for item in regex.finditer(text) if (row := item.groupdict())]


def assess(case, fault, process, source, line, column):
    tool = case["tool"]
    mutation = case["mutations"][fault]
    reports = native(tool, process)
    require(process["exit_code"] != 0 and reports, f"Fault was not diagnosed by {tool} for {fault}")
    first = reports[0]
    require(Path(first["path"]).resolve() == source.resolve() and first["line"] == line and first["column"] is not None,
            f"{tool} diagnosed a different source or location for {fault}: {first}")
    require(all(Path(report["path"]).resolve() == source.resolve() and report["line"] == line for report in reports),
            f"{tool} emitted another primary error outside the injected line")
    if "code" in mutation:
        require(first["code"] == mutation["code"], f"Unexpected diagnostic category for {tool}: {first}")
    msg = first["message"].lower()
    raw = (process["stdout"] + process["stderr"]).lower()
    expected_type = {"qmllint": r"qstring", "slint-compiler": r"string", "msvc-release": r"const char \*|rml::string|std::basic_string"}[tool]
    typed = fault == "wrong-type"
    if typed:
        require(re.search(r"\bbool\b", raw) and re.search(expected_type, raw), f"No type evidence from {tool}")
    else:
        missing = first["code"] == "C2065" or re.search(r"undeclared|not found|does not have", msg)
        require(mutation["token"].lower() in msg and missing, f"No missing-input evidence from {tool}")
    suggests = bool(first["suggestions"]) if first["suggestions"] is not None else bool(re.search(r"did you mean|fix-it|suggested correction", raw))
    return dict(primary=first, diagnostic_count=len(reports), exact_token_span=column <= first["column"] < column + len(mutation["token"]),
                injected_line=line, injected_column=column, injected_token=mutation["token"],
                type_pair_in_primary=bool(typed and re.search(r"\bbool\b", msg) and re.search(expected_type, msg)),
                type_pair_in_output=typed, offers_fix_suggestion=suggests)


def snapshot(work, revision):
    source = work / "source"
    source.mkdir()
    package = git("archive", "--format=zip", revision, *PARTS)
    with ZipFile(BytesIO(package)) as archive:
        for item in archive.infolist():
            path = source / item.filename
            require(path.resolve().is_relative_to(source.resolve()), "Snapshot contains an escaping path")
        archive.extractall(source)
    return source


def historical(case):
    short, framework = case["short"], case["framework"]
    old_m1 = ROOT / f"benchmarks/results/m1/2026-10-28/{short}-01"
    old_d1 = ROOT / f"benchmarks/results/debug-binding/2026-10-28/{short}-01"
    files = sorted(old_m1.glob("event-*.json"))
    previous = None
    for sequence, file in enumerate(files):
        event = read(file)
        require(event["sequence"] == sequence and event["previous_sha256"] == previous, "Broken historical journal chain")
        previous = runner.sha256(file)
    require(files and event["kind"] == "finish", "Missing M1 finish event")
    m1_evidence = old_m1 / "acceptance-01/evidence.json"
    require(runner.sha256(m1_evidence) == event["evidence_sha256"], "M1 evidence changed from its journal")
    revision = case["m1_commit"]
    diff = git("diff", "--numstat", revision + "^", revision, "--", f"benchmarks/competitors/{framework}").decode("utf-8")
    change = []
    for row in diff.splitlines():
        added, removed, name = row.split("\t")
        change.append(dict(path=name, added_lines=int(added), removed_lines=int(removed)))
    require(change == event["files"], "Historical M1 diff does not match scoped commit")
    d1 = read(old_d1 / "summary.json")
    checks = old_d1 / f"broken-ui/{short}-checks.json"
    repair = old_d1 / "repaired-ui/evidence.json"
    require(runner.sha256(checks) == d1["failure_checks_sha256"] and runner.sha256(repair) == d1["repaired_evidence_sha256"],
            "D1 reference receipt changed")
    bad = read(checks)
    good = read(repair)
    fixed_checks = old_d1 / f"repaired-ui/{short}-checks.json"
    require(runner.sha256(fixed_checks) == good["checks_path_sha256"], "D1 repaired checks changed")
    fixed = read(fixed_checks)
    broken_build = read(old_d1 / "mutated-build.json")
    broken_run = read(old_d1 / "broken-ui-process.json")
    failed = [check["id"] for check in bad["checks"] if not check["passed"]]
    require(d1["status"] == "passed" and d1["expected_rejection"] and d1["restored_exact_bytes"] and broken_build["exit_code"] == 0
            and broken_run["exit_code"] == 1 and failed == ["M.render-update"] and not bad["complete"] and bad["failure_capture_ok"]
            and bad["final"]["latency_ms"] == 42 and bad["observed_cards"][-1] == "Latency: 24 ms"
            and good["status"] == "passed" and d1["repaired_checks"] == len(fixed["checks"]) == 19
            and fixed["complete"] and fixed["observed_cards"][-1] == "Latency: 42 ms"
            and all(check["passed"] for check in fixed["checks"]), "Unexpected D1 evidence")
    return dict(m1_commit=revision, files=change, added=sum(row["added_lines"] for row in change),
                removed=sum(row["removed_lines"] for row in change),
                runtime=dict(detector="shared M1 observation contract", failed=failed[0], model=bad["final"]["latency_ms"],
                             observed=bad["observed_cards"][-1], repaired_checks=d1["repaired_checks"], ttd_s=None),
                references={path.relative_to(ROOT).as_posix(): runner.sha256(path) for path in
                            (files[-1], m1_evidence, old_d1 / "summary.json", checks, repair, fixed_checks,
                             old_d1 / "mutated-build.json", old_d1 / "broken-ui-process.json")})


def capture_process(name, command, cwd, env, *, timeout=180):
    arguments = [str(item) for item in command]
    start = time.monotonic()
    run = subprocess.run(arguments, cwd=cwd, env=env, capture_output=True, timeout=timeout)
    stdout, stdout_encoding = decode_output(run.stdout)
    stderr, stderr_encoding = decode_output(run.stderr)
    return dict(stage=name, command=arguments, cwd=str(cwd), exit_code=run.returncode, wall_ms=(time.monotonic() - start) * 1000,
                 stdout=stdout, stderr=stderr, stdout_encoding=stdout_encoding, stderr_encoding=stderr_encoding,
                 stdout_bytes_sha256=sha(run.stdout), stderr_bytes_sha256=sha(run.stderr))


def capture(output, name, command, cwd, env, *, timeout=180):
    entry = capture_process(name, command, cwd, env, timeout=timeout)
    write(output / f"{name}.json", entry)
    return entry


def run_study(work, output, deps):
    registration = read(FIXTURE)
    require(registration["schema_version"] == 1 and registration["faults"] == ["missing-input", "wrong-type"], "Unknown fixture")
    work.mkdir(parents=True, exist_ok=False)
    output.mkdir(parents=True, exist_ok=False)
    source = snapshot(work, registration["baseline_commit"])
    original_manifest = runner.source_manifest(source)
    root_before = runner.source_manifest(ROOT)
    qt = deps / "Qt/6.8.3/msvc2022_64"
    qt_exe = qt / "bin/qmllint.exe"
    slint_exe = deps / "slint-portable/bin/slint-compiler.exe"
    env = {**os.environ, "VSLANG": "1033"}
    for tool, exe, version in (("qt", qt_exe, "6.8.3"), ("slint", slint_exe, "1.13.1")):
        info = capture(output, f"{tool}-version", [exe, "--version"], source, env)
        require(info["exit_code"] == 0 and version in info["stdout"], f"Unexpected {tool} version")
    build = work / "build"
    setup = capture(output, "configure-msvc", ["cmake", "-S", source, "-B", build, "-G", "Visual Studio 17 2022", "-A", "x64",
                    "-DBUILD_TESTING=OFF", "-DGUI_BUILD_IMGUI=ON", "-DGUI_BUILD_RMLUI=ON",
                    "-DCMAKE_CXX_FLAGS=/DWIN32 /D_WINDOWS /EHsc /diagnostics:column",
                    f"-DIMGUI_SOURCE={deps / 'dear-imgui'}", f"-DRMLUI_SOURCE={deps / 'rmlui'}", f"-DFREETYPE_SOURCE={deps / 'freetype'}"], source, env)
    require(setup["exit_code"] == 0, "Isolated MSVC configure failed")
    compiler_file, = (build / "CMakeFiles").glob("*/CMakeCXXCompiler.cmake")
    compiler_config = compiler_file.read_text(encoding="utf-8")
    compiler = Path(re.search(r'set\(CMAKE_CXX_COMPILER "([^"]+)"\)', compiler_config)[1])
    require(compiler.name.lower() == "cl.exe", "Registered MSVC compiler not selected")
    compiler_info = dict(path=str(compiler), sha256=runner.sha256(compiler),
                         version=re.search(r'set\(CMAKE_CXX_COMPILER_VERSION "([^"]+)"\)', compiler_config)[1])
    results = {}
    for case in registration["targets"]:
        framework, short, tool = case["framework"], case["short"], case["tool"]
        original = surface(case, lambda path: (source / path).read_bytes())
        component = source / original["component"]["path"]
        raw = component.read_bytes()
        if tool == "qmllint":
            command = [qt_exe, "--ignore-settings", "-I", qt / "qml", "-W", "0", "--json", "-", component]
        elif tool == "slint-compiler":
            command = [slint_exe, "--format", "cpp", "-o", work / "slint-app.h", component.with_name(case["entry"])]
        else:
            command = ["cmake", "--build", build, "--config", "Release", "--target", case["target"], "--parallel", "4"]
        baseline = capture(output, f"{short}-baseline", command, source, env, timeout=660)
        require(baseline["exit_code"] == 0 and not native(tool, baseline), f"{short} baseline diagnostic failed")
        assessments = {}
        for fault in registration["faults"]:
            original_text = raw.decode("utf-8")
            modified, line, col = inject(original_text, case["before"], case["mutations"][fault])
            mutated = modified.encode("utf-8")
            component.write_bytes(mutated)
            try:
                failed = capture(output, f"{short}-{fault}", command, source, env, timeout=150)
                decision = assess(case, fault, failed, component, line, col)
                changed = {**original_manifest, component.relative_to(source).as_posix(): sha(mutated)}
                require(runner.source_manifest(source) == changed, "Unexpected source changes in isolated fault copy")
            finally:
                require(component.read_bytes() == mutated, "Isolated source changed before restore")
                component.write_bytes(raw)
            repaired = capture(output, f"{short}-{fault}-repaired", command, source, env, timeout=150)
            require(repaired["exit_code"] == 0 and not native(tool, repaired) and runner.source_manifest(source) == original_manifest,
                    f"{short} failed repair or source restoration")
            decision.update(before_sha256=sha(raw), fault_sha256=sha(mutated), restored_sha256=runner.sha256(component),
                            baseline_exit=baseline["exit_code"], fault_exit=failed["exit_code"], repaired_exit=repaired["exit_code"])
            assessments[fault] = decision
        results[framework] = dict(tool=tool, surface=original, historical=historical(case), faults=assessments)
        print(f"Verified {framework} scope, M1/D1 evidence and two native diagnostic repairs", flush=True)
    require(runner.source_manifest(ROOT) == root_before, "Working-tree source changed during study")
    write(output / "summary.json", dict(status="passed", case_id=registration["case_id"], baseline_commit=registration["baseline_commit"],
          fixture_sha256=runner.sha256(FIXTURE), tool_sha256={"qmllint": runner.sha256(qt_exe), "slint-compiler": runner.sha256(slint_exe)},
          msvc=compiler_info,
          target_count=len(results), native_faults=sum(len(target["faults"]) for target in results.values()), historical_runtime_faults=len(results),
          targets=results, receipt_sha256={file.name: runner.sha256(file) for file in sorted(output.glob("*.json"))}))


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--work", type=Path, required=True, help="New scratch directory")
    parser.add_argument("--output", type=Path, required=True, help="New archive directory")
    parser.add_argument("--deps", type=Path, default=ROOT / ".deps")
    args = parser.parse_args()
    run_study(args.work.resolve(), args.output.resolve(), args.deps.resolve())


if __name__ == "__main__":
    main()
