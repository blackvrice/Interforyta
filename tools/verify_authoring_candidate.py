"""Run a headless authoring candidate and bind validated recordings to a fresh process receipt."""
import argparse
import datetime
import json
from pathlib import Path
import sys
import uuid

import authoring_prototypes as contract
import run_experiment as runner
import authoring_component_change as component_change
import authoring_dynamic_list as dynamic_list

ROOT = Path(__file__).resolve().parents[1]


def validate_process(record, executable, source, command=None):
    for key, expected in dict(schema_version=2, status="passed", exit_code=0, failure=None,
                              source_changed_during_run=False, executable_changed_during_run=False).items():
        contract.require(contract.same_typed(record[key], expected), f"P2 process {key} differs")
    contract.require(record["command"] == (command or [str(executable)]), "P2 executed command differs")
    contract.require(record["source_sha256"] == source, "P2 process source manifest differs")
    contract.require(record["fixture_sha256"] == {key: value for key, value in source.items() if key.startswith("fixtures/")},
                     "P2 process fixture manifest differs")
    contract.require(record["executable"] == dict(path=str(executable), sha256=runner.sha256(executable)),
                     "P2 process executable differs")


def collect(executable, candidate, output, configuration="Release", variant=None, change=False, dynamic=False):
    contract.require(not (change and dynamic), 'Choose one authoring task')
    contract.require(candidate != 'hybrid-cpp-style' or (not dynamic and variant is None), 'Hybrid supports baseline/C1 only, without a DSL variant')
    source = runner.source_manifest(ROOT)
    receipt = output / "process.json"
    code = runner.main(["--id", f"p2-{candidate}", "--framework", "graphics-ui", "--workload", "p2-headless-authoring",
                        "--configuration", configuration, "--timeout", "20", "--output", str(receipt), "--", str(executable)])
    record = json.loads(receipt.read_text(encoding="utf-8"))
    contract.require(code == 0, "P2 candidate process failed; see process.json")
    validate_process(record, executable, source)
    data = json.loads(record["stdout"])
    evidence = dynamic_list.validate_recording(data, candidate) if dynamic else component_change.validate_recording(data, candidate) if change else contract.validate_recording(data, candidate)
    execution = None
    if dynamic:
        execution = json.loads(record['stderr'])['dynamic_execution']
        dynamic_list.validate_execution(execution, candidate, variant)
    elif candidate == "declarative-dsl":
        variant = variant or "ast-interpreter"
        execution = json.loads(record["stderr"])["dsl_execution"]
        frames = 18 if change else 17
        expected = dict(mode=variant, frontend_calls=0 if variant == "cpp-aot" else 2,
                        interpreted_frames=0 if variant == "cpp-aot" else frames, compiled_frames=frames if variant == "cpp-aot" else 0)
        contract.require(contract.same_typed(execution, expected), "P2 observed DSL execution mode/counters differ")
    elif candidate == 'hybrid-cpp-style':
        execution = json.loads(record['stderr'])['hybrid_execution']
        contract.require(contract.same_typed(execution, dict(mode='hybrid-cpp-style', frames=18 if change else 17, style_revision=1, style_load_attempts=1, style_load_successes=1)),
                         'P2 observed Hybrid frame/style execution differs')
    for name, value in data["fixture_sha256"].items():
        contract.require(source[name] == value, "P2 compiled input hash differs")
    contract.require(runner.source_manifest(ROOT) == source, "P2 source changed while validating")
    with (output / "recording.json").open("x", encoding="utf-8", newline="\n") as stream:
        stream.write(record["stdout"])
    evidence["recording_sha256"] = runner.sha256(output / "recording.json")
    contract.write_json(output / "validation.json", evidence)
    return dict(schema_version=1, artifact_kind="authoring-candidate-run", status="passed", candidate=candidate,
                verified_frames=evidence["verified_frames"], source_commit=record["source_commit"],
                process_receipt_sha256=runner.sha256(receipt), executable_sha256=record["executable"]["sha256"],
                recording_sha256=evidence["recording_sha256"], validation_sha256=runner.sha256(output / "validation.json"),
                fixture_sha256=data["fixture_sha256"], candidate_execution_verified=True, recording_contract_verified=True,
                task_case_id=dynamic_list.load_protocol()['case_id'] if dynamic else component_change.load_protocol()['case_id'] if change else contract.CASE,
                renderer="recording-only", dsl_execution=execution if candidate == 'declarative-dsl' and not dynamic else None,
                dynamic_execution=execution if dynamic else None, gpu_verified=False, architecture_selected=False, ranking_allowed=False,
                **({'hybrid_execution': execution} if candidate == 'hybrid-cpp-style' else {}),
                limitations=["Fresh-process evidence covers this headless fixture only; it does not measure OS input or GPU pixels.",
                             "Model/engine independence and assertions require source review; the JSON schema does not prove provenance on its own.",
                             "This run alone cannot establish an authoring comparison or final architecture."])


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--executable", required=True, type=Path)
    parser.add_argument("--candidate", required=True, choices=contract.CANDIDATES)
    parser.add_argument("--configuration", default="Release")
    parser.add_argument("--variant", choices=["ast-interpreter", "cpp-aot"])
    parser.add_argument("--component-change", action='store_true')
    parser.add_argument("--dynamic-list", action='store_true')
    parser.add_argument("--output", required=True, type=Path)
    parser.add_argument("--unique-run", action="store_true")
    args = parser.parse_args(argv)
    if args.component_change and args.dynamic_list:
        parser.error('Choose only one task variant')
    if args.variant and args.candidate != "declarative-dsl":
        parser.error("--variant applies only to the DSL candidate")
    output = args.output.resolve()
    if args.unique_run:
        output /= datetime.datetime.now(datetime.timezone.utc).strftime("%Y%m%dT%H%M%S-") + uuid.uuid4().hex[:12]
    created = False
    try:
        executable = args.executable.resolve(strict=True)
        contract.require(executable.is_file(), "P2 executable must be a file")
        output.mkdir(parents=True, exist_ok=False)
        created = True
        summary = collect(executable, args.candidate, output, args.configuration, args.variant, args.component_change, args.dynamic_list)
    except (ValueError, KeyError, TypeError, OSError) as error:
        if not created:
            print(f"P2 candidate verification failed: {error}", file=sys.stderr)
            return 1
        summary = dict(schema_version=1, artifact_kind="authoring-candidate-run", status="failed", candidate=args.candidate,
                       failure=str(error), candidate_execution_verified=False, gpu_verified=False,
                       architecture_selected=False, ranking_allowed=False)
    contract.write_json(output / "summary.json", summary)
    print(json.dumps(dict(status=summary["status"], summary=str(output / "summary.json"))))
    return 0 if summary["status"] == "passed" else 1


if __name__ == "__main__":
    raise SystemExit(main())
