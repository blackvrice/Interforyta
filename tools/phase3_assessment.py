"""Assess only same-condition Phase 3 observations and vary each weight pair by 5 pp."""
import argparse
from itertools import permutations
import json
import math
from pathlib import Path


ROOT = Path(__file__).resolve().parents[1]
AXES = {"productivity": (25, "lower"), "api": (20, "higher"), "runtime": (20, "lower"),
        "design": (15, "higher"), "maintenance": (10, "higher"), "tooling": (10, "higher")}
CANDIDATES = tuple("ABCDEFG")


def evaluate(data):
    if data.get("case_id") != "p3-assessment-v1" or set(data["observations"]) != set(CANDIDATES):
        raise ValueError("Assessment must contain the registered candidate set")
    observations = data["observations"]
    if any(set(cells) != set(AXES) for cells in observations.values()):
        raise ValueError("Assessment must name every registered axis")

    normalized = {name: {} for name in CANDIDATES}
    axis_status = {}
    for axis, (_, direction) in AXES.items():
        cells = {candidate: observations[candidate][axis] for candidate in CANDIDATES}
        available = {candidate: cell for candidate, cell in cells.items() if cell is not None}
        for cell in available.values():
            value = cell["value"]
            if (type(value) not in (int, float) or not math.isfinite(value) or value < 0
                    or any(not isinstance(cell[key], str) or not cell[key].strip()
                           for key in ("condition", "source", "confidence"))):
                raise ValueError(f"Invalid measured observation for {axis}")
        missing = [candidate for candidate in CANDIDATES if candidate not in available]
        conditions = sorted({cell["condition"] for cell in available.values()})
        comparable = not missing and len(conditions) == 1
        axis_status[axis] = dict(comparable=comparable, missing=missing, conditions=conditions)
        if comparable:
            low = min(cell["value"] for cell in available.values())
            high = max(cell["value"] for cell in available.values())
            for candidate, cell in available.items():
                distance = high - cell["value"] if direction == "lower" else cell["value"] - low
                normalized[candidate][axis] = 100 * (distance / (high - low)) if low != high else 100
        else:
            for candidate in CANDIDATES:
                normalized[candidate][axis] = None

    weights = {axis: weight for axis, (weight, _) in AXES.items()}
    scenarios = [("baseline", weights)]
    for gain, loss in permutations(AXES, 2):
        scenarios.append((f"{gain}+5/{loss}-5", {**weights, gain: weights[gain] + 5, loss: weights[loss] - 5}))
    complete = all(status["comparable"] for status in axis_status.values())
    results = []
    for name, scenario in scenarios:
        scores = None
        leaders = None
        if complete:
            scores = {candidate: round(sum(normalized[candidate][axis] * weight / 100
                                           for axis, weight in scenario.items()), 6) for candidate in CANDIDATES}
            leaders = [candidate for candidate in CANDIDATES if scores[candidate] == max(scores.values())]
        results.append(dict(scenario=name, weights=scenario, scores=scores, leaders=leaders))
    return dict(case_id=data["case_id"], ranking_available=complete, axes=axis_status, normalized=normalized, scenarios=results)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--input", type=Path, default=ROOT / "fixtures/phase3-assessment.json")
    parser.add_argument("--output", type=Path, required=True)
    args = parser.parse_args()
    try:
        result = evaluate(json.loads(args.input.read_text(encoding="utf-8")))
        args.output.parent.mkdir(parents=True, exist_ok=True)
        with args.output.open("x", encoding="utf-8", newline="\n") as stream:
            json.dump(result, stream, indent=2)
            stream.write("\n")
    except (OSError, ValueError, KeyError, TypeError) as error:
        parser.exit(1, f"{error}\n")
    print(f"{len(result['scenarios'])} scenarios, ranking available: {result['ranking_available']}")


if __name__ == "__main__":
    main()
