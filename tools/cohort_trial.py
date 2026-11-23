"""Prepare, issue and verify P1-10 trials on a coordinator's isolated Windows build."""

import argparse
from collections import Counter
from contextlib import contextmanager
import json
import os
from pathlib import Path
import re
import shutil
import statistics
import sys

import change_trial as journal
from compare_complexity_diagnostics import capture, read, require, sha, write
from diagnose_component_labels import MANUAL
import run_experiment as runner
import run_repeated_change as repeated
import runtime_components as contract
import verify_runtime_components as rgb


ROOT = Path(__file__).resolve().parents[1]
FIXTURE = ROOT / "fixtures/cohort-trial.json"
FRAMEWORKS = tuple(rgb.HOSTS)
KINDS = ("change", "diagnose")
EXPERIENCE = ("none", "occasional", "regular")
ACTOR = re.compile(r"(?:human-under-two|human-two-plus|ai)-0[1-4]|pilot-01")
FINDING_KEYS = {"file", "line", "actual_fragment", "expected_fragment"}


def registration():
    cfg = read(FIXTURE)
    require(cfg["schema_version"] == 1 and cfg["count"] == 100, "Unrecognized study definition")
    prior = read(FIXTURE.with_name(cfg["supervisor_fixture"]))
    repeated.validate_schedule(prior)
    require(len(cfg["change_first_positions"]) == 4
            and all(len(set(row)) == len(row) == 2 and set(row) <= {1, 2, 3, 4}
                    for row in cfg["change_first_positions"]), "Each sequence needs two change-first positions")
    require(all(rules["participants"] == 4 for rules in cfg["groups"].values())
            and sum(rules["participants"] for rules in cfg["groups"].values()) == cfg["required_independent_samples"],
            "Invalid participant allocation")
    schedules = [schedule(cfg, prior, index) for index in range(4)]
    for index, framework in enumerate(zip(*(r[::2] for r in schedules))):
        require({task["framework"] for task in framework} == set(FRAMEWORKS), f"Position {index} is unbalanced")
    for pos in range(0, 8, 2):
        require(Counter(row[pos]["kind"] for row in schedules) == {"change": 2, "diagnose": 2},
                "Task order is unbalanced by position")
    for target in FRAMEWORKS:
        require(Counter(task["kind"] for row in schedules for task in row[::2] if task["framework"] == target)
                == {"change": 2, "diagnose": 2}, "Task order is unbalanced by framework")
    return cfg, prior


def schedule(cfg, prior, index):
    tasks = []
    for position, framework in enumerate(prior["rounds"][index]["order"], 1):
        order = KINDS if position in cfg["change_first_positions"][index] else KINDS[::-1]
        for kind in order:
            tasks.append(dict(slot=len(tasks) + 1, position=position, framework=framework, kind=kind,
                              expected_prefix=cfg["prefixes"][kind]))
    return tasks


def native_config(cfg, prior):
    return {**prior, **{key: cfg[key] for key in ("baseline_commit", "count", "state_update_text_half_width")}}


def label_source(original, prior, patch, prefix):
    for old, new in patch["replacements"]:
        replacement = new.replace(json.dumps(prior["prefix"]), json.dumps(prefix))
        original = repeated.replace_once(original, old, replacement)
    return original


def manual_names(folder):
    return tuple(p.name for p in sorted(folder.iterdir()) if p.is_file() and p.suffix in MANUAL)


def view(stage, prepared):
    files = tuple(prepared)
    require(not stage.is_symlink() and stage.resolve().parent == stage.parent.resolve(), "Invalid source directory")
    actual = {p.name for p in stage.iterdir()}
    require(actual == set(files), "Participant source must contain the issued files only")
    require(all((stage / name).is_file() and not (stage / name).is_symlink()
                and (stage / name).resolve().parent == stage.resolve() for name in files), "Invalid source copy")
    return {name: (stage / name).read_bytes() for name in files}


def frame_hashes(frames):
    return {operation: runner.sha256(frames / (operation + ".ppm")) for operation in contract.OPERATIONS}


def competitor_path(source, framework):
    return source / "benchmarks/competitors" / framework


def native_env(deps):
    qt = deps / "Qt/6.8.3/msvc2022_64"
    return {**os.environ, "VSLANG": "1033", "QT_PLUGIN_PATH": str(qt / "plugins"), "QML2_IMPORT_PATH": str(qt / "qml"),
            "PATH": str(qt / "bin") + os.pathsep + os.environ["PATH"]}


class Study:
    def __init__(self, home):
        self.home = home.resolve()
        self.private = self.home / "private"
        self.work = self.private / "native"
        self.source = self.work / "source"
        self.receipts = self.private / "preparation"
        self.cfg, self.prior = registration()

    @contextmanager
    def exclusive(self):
        token = self.private / "coordinator.lock"
        with token.open("x", encoding="utf-8") as stream:
            stream.write(str(os.getpid()))
        try:
            yield
        finally:
            token.unlink()

    def prepare(self, deps):
        self.home.mkdir(parents=True)
        self.private.mkdir()
        self.work.mkdir()
        self.receipts.mkdir()
        base = repeated.Trial(self.work, self.receipts, deps, native_config(self.cfg, self.prior))
        references = {}
        for framework in FRAMEWORKS:
            output = self.receipts / rgb.HOSTS[framework][0]
            output.mkdir()
            folder = competitor_path(self.source, framework)
            patch = self.prior["changes"][framework]
            subject = folder / patch["file"]
            original = subject.read_bytes()
            references[framework] = dict(files={name: runner.sha256(folder / name) for name in manual_names(folder)})
            for kind in KINDS:
                prefix = self.cfg["prefixes"][kind]
                desired = label_source(original.decode("utf-8"), self.prior, patch, prefix)
                subject.write_bytes(desired.encode("utf-8"))
                verified = base.stage(output, kind, framework, prefix)
                reference = {op: info["ppm_sha256"] for op, info in verified["frames"].items()}
                references[framework][kind] = dict(frames=reference)
            prefix = self.cfg["prefixes"]["diagnose"]
            desired = label_source(original.decode("utf-8"), self.prior, patch, prefix)
            fault = self.cfg["prefixes"]["diagnostic_fault"]
            broken = repeated.replace_once(desired, json.dumps(prefix), json.dumps(fault))
            subject.write_bytes(broken.encode("utf-8"))
            fault_build = base.build(output, "fault", framework)
            require(fault_build["exit_code"] == 0, "Registered diagnostic fault did not build")
            observed, _ = base.preview(output, "fault", framework, prefix)
            witness = repeated.observed_mismatch(observed)
            require(witness == dict(actual=fault + "Item 0", expected=prefix + "Item 0", model="Item 0"),
                    "Diagnostic preparation produced another failure")
            references[framework]["diagnose"].update(
                symptom=witness, finding={"file": subject.name, "line": broken[:broken.index(json.dumps(fault))].count("\n") + 1,
                                          "actual_fragment": fault.rstrip(), "expected_fragment": prefix.rstrip()})
            subject.write_bytes(original)
            base.stage(output, "restore", framework, "")
            require(runner.source_manifest(self.source) == base.overlay_manifest, "Native preparation leaked changes")
        result = dict(protocol_sha256=runner.sha256(FIXTURE), prior_sha256=runner.sha256(FIXTURE.with_name(self.cfg["supervisor_fixture"])),
                      deps=str(deps), references=references, source_manifest=base.overlay_manifest)
        write(self.private / "setup.json", result)
        return dict(prepared=True, frameworks=list(references), baseline_commit=self.cfg["baseline_commit"])

    def setup(self):
        setup = read(self.private / "setup.json")
        require(setup["protocol_sha256"] == runner.sha256(FIXTURE)
                and setup["prior_sha256"] == runner.sha256(FIXTURE.with_name(self.cfg["supervisor_fixture"])),
                "Study protocol changed after preparation")
        require(runner.source_manifest(self.source) == setup["source_manifest"], "Isolated source was modified")
        return setup

    def actor_file(self, actor):
        require(ACTOR.fullmatch(actor), "Invalid assigned participant ID")
        return self.private / (actor + ".json")

    def enroll(self, actor, metadata, *, pilot=False):
        setup = self.setup()
        path = self.actor_file(actor)
        require(not path.exists(), "Participant already enrolled")
        group, index = actor.rsplit("-", 1)
        require((group == "pilot") == pilot, "Operator pilot must use pilot-01")
        require(set(metadata) == {"confirmed_independent", "prior_packet_access", "framework_experience",
                                 "professional_ui_years", "environment", "ai_config"}, "Unexpected enrollment metadata")
        require(type(metadata["confirmed_independent"]) is bool and type(metadata["prior_packet_access"]) is bool,
                "Independence and prior access require explicit declarations")
        if not pilot:
            require(metadata["confirmed_independent"] and not metadata["prior_packet_access"],
                    "Independent participant with no prior answer access required")
        expected_experience = metadata["framework_experience"]
        require(set(expected_experience) == set(FRAMEWORKS) and all(v in EXPERIENCE for v in expected_experience.values()),
                "Framework experience must be declared for each target")
        require(isinstance(metadata["environment"], str) and metadata["environment"].strip(), "Record editor and tools")
        years, ai = metadata["professional_ui_years"], metadata["ai_config"]
        if group == "ai":
            require(years is None and isinstance(ai, dict) and set(ai) == {"model", "tool_version", "prompt_revision", "settings"}
                    and all(isinstance(v, str) and v.strip() for v in ai.values())
                    and ai["prompt_revision"] == self.cfg["common_prompt_revision"], "Record fixed AI conditions")
            for peer in sorted(self.private.glob("ai-0?.json")):
                require(read(peer)["metadata"]["ai_config"] == ai, "AI participants must use the registered configuration")
        elif not pilot:
            require(ai is None and type(years) in (int, float) and 0 <= years <= 80
                    and ((years < 2) == (group == "human-under-two")), "Human experience stratum does not match")
        tasks = schedule(self.cfg, self.prior, int(index) - 1)
        record = dict(actor=actor, group=group, operator_pilot=pilot, metadata=metadata,
                      protocol_sha256=setup["protocol_sha256"], tasks=tasks)
        write(path, record)
        return record

    def assignment(self, actor, slot):
        enrolled = read(self.actor_file(actor))
        require(1 <= slot <= len(enrolled["tasks"]), "Slot is outside the participant schedule")
        return enrolled, enrolled["tasks"][slot - 1]

    def paths(self, actor, slot):
        return self.private / actor / f"{slot:02d}", self.home / "packets" / actor / f"{slot:02d}"

    def begin(self, actor, slot):
        setup = self.setup()
        enrolled, task = self.assignment(actor, slot)
        if slot > 1:
            prior_dir, _ = self.paths(actor, slot - 1)
            previous = journal.events(prior_dir)
            require(previous and previous[-1]["kind"] in ("finish", "abandon"), "Previous slot is open or missing")
        directory, packet = self.paths(actor, slot)
        require(not directory.exists() and not packet.exists(), "Slot already started")
        folder = competitor_path(self.source, task["framework"])
        ref = setup["references"][task["framework"]]
        staged = directory / "packet-staging"
        (staged / "source").mkdir(parents=True)
        for name in ref["files"]:
            shutil.copyfile(folder / name, staged / "source" / name)
        public = dict(framework=task["framework"], task=task["kind"], required_prefix=task["expected_prefix"],
                      requirements=["Preserve the 100-card grid, resizing, state updates and destruction.",
                                    "Edit the existing source files under source/ and request the same supervisor check."])
        if task["kind"] == "diagnose":
            public["symptom"] = ref["diagnose"]["symptom"]
            public["finding_format"] = sorted(FINDING_KEYS)
            public["requirements"].append("Before repairing, report the suspected file, one-based line and actual/expected text fragments.")
            patch = self.prior["changes"][task["framework"]]
            subject = staged / "source" / patch["file"]
            desired = label_source(subject.read_bytes().decode("utf-8"), self.prior, patch, task["expected_prefix"])
            own = repeated.replace_once(desired, json.dumps(task["expected_prefix"]), json.dumps(self.cfg["prefixes"]["diagnostic_fault"]))
            subject.write_bytes(own.encode("utf-8"))
        write(staged / "task.json", public)
        initial = {name: runner.sha256(staged / "source" / name) for name in ref["files"]}
        baseline = self.build(setup, task["framework"], directory, "baseline-build")
        require(baseline["exit_code"] == 0, "Baseline warm build failed before task release")
        packet.parent.mkdir(parents=True, exist_ok=True)
        journal.append(directory, "begin", {"task": task, "pilot": enrolled["operator_pilot"], "initial": initial,
                                             "task_sha256": runner.sha256(staged / "task.json"),
                                             "baseline_build_sha256": runner.sha256(directory / "baseline-build.json")})
        staged.rename(packet)
        return dict(packet=str(packet), task=public)

    def report(self, actor, slot, finding):
        _, task = self.assignment(actor, slot)
        directory, _ = self.paths(actor, slot)
        history = journal.active(directory)
        require(task["kind"] == "diagnose" and history[-1]["kind"] not in ("attempt-start",),
                "Finding must precede a repair attempt")
        require(set(finding) == FINDING_KEYS and type(finding["line"]) is int and finding["line"] > 0
                and all(isinstance(finding[key], str) and 0 < len(finding[key]) <= 128 for key in FINDING_KEYS - {"line"}),
                "Invalid finding format")
        elapsed = journal.elapsed_seconds(history[0]["clock"], journal.stamp())
        journal.append(directory, "finding", {"finding": finding, "elapsed_s": elapsed})
        return {"recorded": True}

    def attempt(self, actor, slot):
        setup = self.setup()
        _, task = self.assignment(actor, slot)
        directory, packet = self.paths(actor, slot)
        history = journal.active(directory)
        require(history[-1]["kind"] != "attempt-start", "Resolve the interrupted attempt with abandon")
        require(runner.sha256(packet / "task.json") == history[0]["task_sha256"], "Task brief changed")
        framework, kind, prefix = (task[key] for key in ("framework", "kind", "expected_prefix"))
        ref = setup["references"][framework]
        copies = view(packet / "source", ref["files"])
        changes = {name: data for name, data in copies.items() if sha(data) != history[0]["initial"][name]}
        attempt = 1 + sum(row["kind"] == "attempt-start" for row in history)
        evidence = directory / f"attempt-{attempt:03d}"
        evidence.mkdir()
        journal.append(directory, "attempt-start", {"attempt": attempt, "source_sha256": {n: sha(d) for n, d in copies.items()}})
        result = self.check(setup, framework, kind, prefix, copies, evidence) if changes else dict(status="unmodified")
        artifacts = ("build.json", "preview.json")
        result["process_sha256"] = {name: runner.sha256(evidence / name) for name in artifacts if (evidence / name).is_file()}
        write(evidence / "result.json", result)
        journal.append(directory, "attempt-end", {"attempt": attempt, "status": result["status"],
                                                   "result_sha256": runner.sha256(evidence / "result.json")})
        if result["status"] == "passed":
            now = journal.stamp()
            elapsed = journal.elapsed_seconds(history[0]["clock"], now)
            findings = [row["elapsed_s"] for row in history if row["kind"] == "finding"
                        and ref[kind].get("finding") == row["finding"]]
            journal.append(directory, "finish", {"clock": now, "attempt": attempt, "elapsed_s": elapsed,
                                                  "verified_finding_s": min(findings, default=None)})
        return result

    def check(self, setup, framework, kind, prefix, copies, output):
        folder = competitor_path(self.source, framework)
        originals = {name: (folder / name).read_bytes() for name in copies}
        for name, content in copies.items():
            (output / name).write_bytes(content)
        env = native_env(Path(setup["deps"]))
        protocol = contract.load_protocol()
        try:
            for name, content in copies.items():
                if content != originals[name]:
                    (folder / name).write_bytes(content)
            compiled = self.build(setup, framework, output, "build")
            if compiled["exit_code"] != 0:
                return dict(status="build-failed", feedback=self.feedback(compiled), build_ms=compiled["wall_ms"])
            frames = output / "frames"
            run = capture(output, "preview", [rgb.host_binary(self.work / "build", "Release", framework), self.cfg["count"],
                          "--offscreen-pilot", frames], self.source, {**env, "GUI_M2_EXPECT_PREFIX": prefix}, timeout=150)
            try:
                native = repeated.native_witness(run, framework, prefix, self.cfg["count"], protocol, rgb.load_rgb_protocol())
                received = frame_hashes(frames)
                require(received == setup["references"][framework][kind]["frames"], "Rendered pixels differ from reference")
            except (ValueError, OSError) as error:
                return dict(status="preview-failed", reason=str(error), feedback=self.feedback(run),
                            build_ms=compiled["wall_ms"], preview_ms=run["wall_ms"])
            return dict(status="passed", **native, frames=received, build_ms=compiled["wall_ms"], preview_ms=run["wall_ms"])
        finally:
            for name, original in originals.items():
                if (folder / name).read_bytes() != original:
                    (folder / name).write_bytes(original)
            require(runner.source_manifest(self.source) == setup["source_manifest"], "Attempt changed the shared source")

    def build(self, setup, framework, directory, stage):
        target = "gui_components_" + rgb.HOSTS[framework][0]
        return capture(directory, stage, ["cmake", "--build", self.work / "build", "--config", "Release",
                       "--target", target, "--parallel", "4"], self.source, native_env(Path(setup["deps"])), timeout=900)

    def feedback(self, receipt):
        output = receipt["stderr"] + "\n" + receipt["stdout"]
        for name in (str(self.home), self.home.as_posix()):
            output = output.replace(name, "<study>")
        return output.strip()[-6000:]

    def abandon(self, actor, slot, reason):
        self.assignment(actor, slot)
        directory, _ = self.paths(actor, slot)
        journal.active(directory)
        require(reason in ("time-limit", "participant-stopped", "environment-failure", "interrupted-attempt"),
                "Use a registered stop reason")
        journal.append(directory, "abandon", {"reason": reason})
        return dict(status=reason)

    def summarize(self):
        rows = []
        groups = {}
        for group, rules in self.cfg["groups"].items():
            for index in range(1, rules["participants"] + 1):
                actor = f"{group}-{index:02d}"
                for task in schedule(self.cfg, self.prior, index - 1):
                    rows.append(self.outcome(actor, group, task))
            subset = [row for row in rows if row["group"] == group]
            coverage = Counter(row["status"] for row in subset)
            by_position = {str(position): dict(Counter(row["status"] for row in subset if row["position"] == position))
                           for position in range(1, 5)}
            cells = {}
            for framework in FRAMEWORKS:
                for kind in KINDS:
                    cell = [row for row in subset if row["framework"] == framework and row["kind"] == kind]
                    times = [row["elapsed_s"] for row in cell if row["status"] == "passed"]
                    blind = [row["verified_finding_s"] for row in cell if row["verified_finding_s"] is not None]
                    cells[f"{framework}/{kind}"] = dict(coverage=dict(Counter(row["status"] for row in cell)),
                                                         elapsed_s=distribution(times), blind_ttd_s=distribution(blind))
            profiles = [read(self.actor_file(row))["metadata"] for row in dict.fromkeys(item["actor"] for item in subset)
                        if self.actor_file(row).is_file()]
            experience = {framework: dict(Counter(p["framework_experience"][framework] for p in profiles))
                          for framework in FRAMEWORKS}
            groups[group] = dict(enrolled=len(profiles), coverage=dict(coverage), experience=experience,
                                 by_position=by_position, cells=cells)
        pilot = [self.outcome("pilot-01", "pilot", task) for task in schedule(self.cfg, self.prior, 0)]
        return dict(case_id=self.cfg["case_id"], groups=groups, rows=rows, pilot=pilot, ranking_allowed=False,
                    planned_slots=len(rows), real_passed_slots=sum(row["status"] == "passed" for row in rows),
                    collection_closed=all(row["status"] in ("passed", "abandoned") for row in rows))

    def outcome(self, actor, group, task):
        directory, _ = self.paths(actor, task["slot"])
        history = journal.events(directory)
        profile = self.actor_file(actor)
        result = dict(actor=actor, group=group, **task, elapsed_s=None, verified_finding_s=None,
                      status="not-started" if profile.is_file() else "unassigned", attempts=0)
        if history:
            result["status"] = "active"
            require(history[0]["kind"] == "begin"
                    and runner.sha256(directory / "baseline-build.json") == history[0]["baseline_build_sha256"],
                    "Baseline build proof changed")
            for event in history:
                if event["kind"] == "attempt-end":
                    proof = directory / f"attempt-{event['attempt']:03d}" / "result.json"
                    require(runner.sha256(proof) == event["result_sha256"], "Attempt result changed")
                    for name, digest in read(proof)["process_sha256"].items():
                        require(name in ("build.json", "preview.json") and runner.sha256(proof.with_name(name)) == digest,
                                "Attempt process output changed")
                    result["attempts"] += 1
            final = history[-1]
            if final["kind"] == "finish":
                result.update(status="passed", elapsed_s=final["elapsed_s"], verified_finding_s=final["verified_finding_s"])
            if final["kind"] == "abandon":
                result.update(status="abandoned", reason=final["reason"])
        return result


def distribution(values):
    return dict(n=len(values), median=statistics.median(values), minimum=min(values), maximum=max(values)) if values else None


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--study", type=Path, required=True)
    actions = parser.add_subparsers(dest="action", required=True)
    prepare = actions.add_parser("prepare")
    prepare.add_argument("--deps", type=Path, default=ROOT / ".deps")
    enroll = actions.add_parser("enroll")
    enroll.add_argument("actor")
    enroll.add_argument("metadata", type=Path)
    enroll.add_argument("--operator-pilot", action="store_true")
    for action in ("begin", "finding", "attempt", "abandon"):
        sub = actions.add_parser(action)
        sub.add_argument("actor")
        sub.add_argument("slot", type=int)
        if action == "finding":
            sub.add_argument("finding_file", type=Path)
        if action == "abandon":
            sub.add_argument("reason")
    actions.add_parser("summary")
    args = parser.parse_args(argv)
    study = Study(args.study)
    if args.action == "prepare":
        result = study.prepare(args.deps.resolve())
    else:
        with study.exclusive():
            if args.action == "enroll":
                result = study.enroll(args.actor, read(args.metadata), pilot=args.operator_pilot)
            elif args.action == "finding":
                result = study.report(args.actor, args.slot, read(args.finding_file))
            elif args.action == "abandon":
                result = study.abandon(args.actor, args.slot, args.reason)
            elif args.action == "summary":
                result = study.summarize()
            else:
                result = getattr(study, args.action)(args.actor, args.slot)
    print(json.dumps(result, ensure_ascii=False, indent=2))
    return int(args.action == "attempt" and result["status"] != "passed")


if __name__ == "__main__":
    sys.exit(main())
