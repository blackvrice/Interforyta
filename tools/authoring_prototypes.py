"""P2-01 fixture oracle and supplied-recording checks; does not run a UI candidate."""
import argparse
import copy
import json
from pathlib import Path
import sys

import fixture_codegen
import run_experiment as runner
from runtime_components import same_typed

ROOT = Path(__file__).resolve().parents[1]
CASE = "p2-authoring-recording-v1"
FIXTURES = ("authoring-prototypes", "settings", "dashboard", "tokens")
CANDIDATES = ("cpp-builder", "declarative-dsl", "hybrid-cpp-style")


def require(condition, message):
    if not condition:
        raise ValueError(message)


def load_inputs(directory=None):
    directory = Path(directory or ROOT / "fixtures")
    cases = fixture_codegen.load_fixtures(directory)
    spec = json.loads((directory / "authoring-prototypes.json").read_text(encoding="utf-8"))
    expected = dict(schema_version=1, case_id=CASE, candidates=list(CANDIDATES), minimum_independent_candidates=2,
                    settings=dict(margin=24, first_control_y=80, control_pitch=56),
                    dashboard=dict(card_ids=["projects", "active-jobs", "completed"], margin=24, card_top=100,
                                   card_height=80, gap=16, narrow_width=800,
                                   events=["loading_to_ready", "update_projects", "reverse_cards", "resize_800", "switch_light", "connection_error", "retry"]),
                    geometry_unit="integer-logical-pixel", renderer="recording-only", ranking_allowed=False)
    require(same_typed(spec, expected), "P2 versioned authoring protocol differs")
    require(len(cases["dashboard"]["cards"]) == len(spec["dashboard"]["card_ids"]), "P2 dashboard card count differs")
    hashes = {f"fixtures/{name}.json": runner.sha256(directory / f"{name}.json") for name in FIXTURES}
    return spec, cases, hashes


def node(identity, role, rect, text="", value=None, enabled=True):
    return dict(id=identity, role=role, bounds=rect, text=text, value=value, enabled=enabled)


def frame(workload, sequence, event, width, height, dark, nodes, tokens):
    theme = tokens["dark" if dark else "light"]
    paint = []
    for item in nodes:
        color = theme["background"] if item["role"] == "canvas" else theme["surface"]
        if item["role"] == "button":
            color = theme["accent"]
        paint.append(dict(op="fill_rect", node=item["id"], bounds=list(item["bounds"]), color=color, text=""))
        if item["text"]:
            paint.append(dict(op="text", node=item["id"], bounds=list(item["bounds"]),
                              color=theme["error"] if item["role"] == "error" else theme["text"], text=item["text"]))
    return dict(workload=workload, sequence=sequence, event=event, viewport=[width, height], nodes=nodes, paint=paint)


def settings_frames(spec, cases):
    settings, tokens = cases["settings"], cases["tokens"]
    model = copy.deepcopy(settings["initial"])
    width, height = settings["size"]
    layout = spec["settings"]
    result = []
    for sequence, event in enumerate([dict(action="initial"), *settings["events"]]):
        action = event["action"]
        if action.startswith("set_"):
            model[action[4:]] = event["value"]
        valid = 1 <= len(model["username"]) <= 32 and 0 <= model["volume"] <= 100
        if action == "save":
            require(valid == event["expected_accepted"], "P2 settings Save expectation differs")
            if valid:
                model["save_count"] += 1
        margin, pitch = layout["margin"], layout["control_pitch"]
        nodes = [node("settings.root", "canvas", [0, 0, width, height]),
                 node("settings.title", "label", [margin, 24, width - margin * 2, 32], "Settings")]
        for index, (field, role, label) in enumerate((("volume", "slider", "Volume"),
                ("notifications", "toggle", "Notifications"), ("language", "combo", "Language"),
                ("username", "input", "Username"), ("dark", "toggle", "Dark theme"))):
            value = model[field]
            text = str(value).lower() if type(value) is bool else str(value)
            nodes.append(node(f"settings.{field}", role, [margin, layout["first_control_y"] + index * pitch,
                                                         width - margin * 2, tokens["control_height"]], f"{label}: {text}", value))
        nodes.append(node("settings.save", "button", [margin, 360, 160, 32], "Save", model["save_count"], valid))
        if not valid:
            nodes.append(node("settings.validation", "error", [margin, 416, width - margin * 2, 32],
                              "Username must contain 1 to 32 characters"))
        result.append(frame("settings", sequence, action, width, height, model["dark"], nodes, tokens))
    require(same_typed(model, settings["expected"]), "P2 final Settings model differs")
    return result


def dashboard_frames(spec, cases):
    source, tokens, layout = cases["dashboard"], cases["tokens"], spec["dashboard"]
    width, height = source["size"]
    cards = [dict(id=identity, **copy.deepcopy(card)) for identity, card in zip(layout["card_ids"], source["cards"], strict=True)]
    state, dark, result = "loading", True, []
    for sequence, event in enumerate(["initial", *layout["events"]]):
        if event in ("loading_to_ready", "retry"):
            state = "ready"
        elif event == "update_projects":
            next(card for card in cards if card["id"] == "projects")["value"] += 1
        elif event == "reverse_cards":
            cards.reverse()
        elif event == "resize_800":
            width = layout["narrow_width"]
        elif event == "switch_light":
            dark = False
        elif event == "connection_error":
            state = "error"
        margin = layout["margin"]
        nodes = [node("dashboard.root", "canvas", [0, 0, width, height], value=dark),
                 node("dashboard.status", "label", [margin, 24, width - margin * 2, 32], state.title(), state)]
        if state == "ready":
            columns = 3 if width >= source["responsive_breakpoint"] else 1
            card_width = (width - margin * 2 - (columns - 1) * layout["gap"]) // columns
            for index, card in enumerate(cards):
                rect = [margin + (index % columns) * (card_width + layout["gap"]),
                        layout["card_top"] + (index // columns) * (layout["card_height"] + layout["gap"]),
                        card_width, layout["card_height"]]
                nodes.append(node(f"dashboard.card.{card['id']}", "metric", rect,
                                  f"{card['title']}: {card['value']}", card["value"]))
        elif state == "error":
            nodes.extend([node("dashboard.error", "error", [margin, 100, width - margin * 2, 32], source["error"]),
                          node("dashboard.retry", "button", [margin, 156, 160, 32], "Retry")])
        result.append(frame("dashboard", sequence, event, width, height, dark, nodes, tokens))
    return result


def reference(directory=None):
    spec, cases, hashes = load_inputs(directory)
    return dict(schema_version=1, case_id=CASE, artifact_kind="contract-reference", candidate=None,
                fixture_sha256=hashes, frames=[*settings_frames(spec, cases), *dashboard_frames(spec, cases)])


def plan():
    expected = reference()
    return dict(schema_version=1, case_id=CASE, artifact_kind="authoring-prototype-plan", status="not_run",
                candidates=[dict(id=candidate, status="not_run") for candidate in CANDIDATES],
                minimum_independent_candidates=2, fixture_sha256=expected["fixture_sha256"],
                planned_frames_per_candidate=len(expected["frames"]),
                planned_settings_frames=sum(frame["workload"] == "settings" for frame in expected["frames"]),
                planned_dashboard_frames=sum(frame["workload"] == "dashboard" for frame in expected["frames"]),
                candidate_execution_verified=False, gpu_verified=False, ranking_allowed=False)


def validate_recording(data, candidate):
    require(candidate in CANDIDATES, "P2 unknown candidate")
    expected = reference()
    expected.update(artifact_kind="candidate-recording", candidate=candidate)
    require(type(data) is dict and data.keys() == expected.keys(), "P2 recording fields differ")
    for key in ("schema_version", "case_id", "artifact_kind", "candidate", "fixture_sha256"):
        require(same_typed(data[key], expected[key]), f"P2 recording {key} differs")
    require(type(data["frames"]) is list and len(data["frames"]) == len(expected["frames"]), "P2 frame count differs")
    for index, (actual, wanted) in enumerate(zip(data["frames"], expected["frames"], strict=True)):
        require(type(actual) is dict and actual.keys() == wanted.keys(), f"P2 frame {index} fields differ")
        for key in wanted:
            require(same_typed(actual[key], wanted[key]), f"P2 frame {index} {key} differs")
    return dict(schema_version=1, case_id=CASE, artifact_kind="supplied-recording-validation", status="passed",
                candidate=candidate, fixture_sha256=expected["fixture_sha256"], verified_frames=len(expected["frames"]),
                recording_contract_verified=True, candidate_execution_verified=False, gpu_verified=False,
                architecture_selected=False, ranking_allowed=False)


def write_json(path, data):
    with path.open("x", encoding="utf-8", newline="\n") as stream:
        json.dump(data, stream, ensure_ascii=False, indent=2, allow_nan=False)
        stream.write("\n")


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__)
    modes = parser.add_mutually_exclusive_group(required=True)
    modes.add_argument("--plan", action="store_true")
    modes.add_argument("--reference", action="store_true", help="emit the oracle, never candidate execution evidence")
    modes.add_argument("--validate", type=Path, metavar="RECORDING")
    parser.add_argument("--candidate", choices=CANDIDATES)
    parser.add_argument("--output", required=True, type=Path)
    args = parser.parse_args(argv)
    if bool(args.validate) != bool(args.candidate):
        parser.error("--candidate is required only with --validate")
    try:
        result = (validate_recording(json.loads(args.validate.read_text(encoding="utf-8")), args.candidate)
                  if args.validate else reference() if args.reference else plan())
        if args.validate:
            result["recording_sha256"] = runner.sha256(args.validate)
        write_json(args.output, result)
    except (ValueError, KeyError, TypeError, OSError) as error:
        print(f"P2 authoring contract failed: {error}", file=sys.stderr)
        return 1
    print(json.dumps(dict(artifact_kind=result["artifact_kind"], output=str(args.output))))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
