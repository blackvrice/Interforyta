"""Analyze Phase 3 weight changes without imputing unobserved scores."""
import argparse
from itertools import combinations
import json
import math
from pathlib import Path

from compare_complexity_diagnostics import read, require, sha, write
from phase3_assessment import AXES, CANDIDATES, ROOT, evaluate
from run_phase3_assessment_evidence import p95


DEFAULT_EVIDENCE = ROOT / "benchmarks/results/phase3/2026-11-23/assessment-evidence-01"
CASE_ID = "p3-weight-sensitivity-v1"


def rounded(value):
    return round(value, 6) + 0.0


def order(left, right):
    return (left > right) - (left < right)


def analyze(data):
    assessment = evaluate(data)
    normalized = assessment["normalized"]
    comparable = [axis for axis, status in assessment["axes"].items() if status["comparable"]]
    unobserved = [axis for axis in AXES if axis not in comparable]
    scenarios = []
    baseline_order = None
    for original in assessment["scenarios"]:
        weights = original["weights"]
        observed_weight = sum(weights[axis] for axis in comparable)
        missing_weight = sum(weights[axis] for axis in unobserved)
        known = original["scores"] or {
            name: math.fsum(normalized[name][axis] * weights[axis] / 100 for axis in comparable)
            for name in CANDIDATES
        }
        pairs, observed_order = [], []
        for left, right in combinations(CANDIDATES, 2):
            difference = known[left] - known[right]
            observed_order.append(order(rounded(difference), 0))
            lower, upper = rounded(difference - missing_weight), rounded(difference + missing_weight)
            relations = []
            if lower < 0:
                relations.append("right-higher")
            if lower <= 0 <= upper:
                relations.append("tie")
            if upper > 0:
                relations.append("left-higher")
            pairs.append(dict(
                left=left, right=right, observed_difference_points=rounded(difference),
                possible_difference_points=[lower, upper], possible_relations=relations,
                right_minus_left_to_tie_if_only_axis_differs={
                    axis: rounded(100 * difference / weights[axis]) for axis in unobserved
                },
            ))
        if baseline_order is None:
            baseline_order = observed_order
        scenarios.append(dict(
            scenario=original["scenario"], weights=weights, observed_weight_pp=observed_weight,
            unobserved_weight_pp=missing_weight, observed_order_changes=sum(
                now != before for now, before in zip(observed_order, baseline_order, strict=True)
            ),
            candidates={name: dict(observed_points=rounded(value),
                                   possible_total_points=[rounded(value), rounded(value + missing_weight)])
                        for name, value in known.items()},
            pairwise=pairs, scores=original["scores"], leaders=original["leaders"],
        ))
    return dict(
        case_id=CASE_ID, comparable_axes=comparable, unobserved_axes=unobserved,
        ranking_available=assessment["ranking_available"],
        observed_weight_range_pp=[min(row["observed_weight_pp"] for row in scenarios),
                                  max(row["observed_weight_pp"] for row in scenarios)],
        unobserved_weight_range_pp=[min(row["unobserved_weight_pp"] for row in scenarios),
                                    max(row["unobserved_weight_pp"] for row in scenarios)],
        pairwise_cases=sum(len(row["pairwise"]) for row in scenarios),
        pairwise_reversal_possible_cases=sum(
            {"left-higher", "right-higher"}.issubset(pair["possible_relations"])
            for row in scenarios for pair in row["pairwise"]
        ),
        scenarios=scenarios,
    )


def load_evidence(folder):
    index = read(folder / "evidence.json")
    require(index["protocol"] == "p3-assessment-evidence-v1", "Unknown assessment evidence")
    artifacts = index["artifacts_sha256"]
    actual = {path.relative_to(folder).as_posix() for path in folder.rglob("*") if path.is_file()} - {"evidence.json"}
    require(actual == set(artifacts), "Assessment evidence files differ")
    for name, digest in artifacts.items():
        require(sha((folder / name).read_bytes()) == digest, f"Assessment evidence digest differs: {name}")
    data = read(folder / "observations.json")
    require(evaluate(data) == read(folder / "assessment.json"), "Archived assessment does not match its observations")
    return index, data


def runtime_process_variation(folder, evidence, observations):
    condition = evidence["runtime_condition"]
    count, warmup = condition["samples_per_process"], condition["warmup_updates"]
    rounds = {number: {} for number in range(1, condition["process_rounds"] + 1)}
    pooled = {}
    for name in CANDIDATES:
        runtime = evidence["candidates"][name]["runtime"]
        raw = []
        require([run["round"] for run in runtime["runs"]] == list(rounds), "Unexpected process rounds")
        for run in runtime["runs"]:
            receipt_name = run["receipt"]
            require(receipt_name in evidence["artifacts_sha256"], "Runtime receipt is absent from the verified evidence")
            receipt = read(folder / receipt_name)
            output = json.loads(receipt["stdout"])
            values = output["samples_ns"]
            require(receipt["exit_code"] == 0 and not receipt["stderr"] and output["warmup_updates"] == warmup
                    and len(values) == count and all(type(value) is int and value > 0 for value in values),
                    "Runtime process differs from its measurement contract")
            measured = p95(values)
            require(measured == run["p95_ns"], "Runtime process P95 differs from its receipt")
            raw.extend(values)
            rounds[run["round"]][name] = measured
        pooled[name] = p95(raw)
        observed = observations[name]["runtime"]
        require(observed["condition"] == condition["condition"] and
                pooled[name] == runtime["p95_ns"] == observed["value"] and len(raw) == runtime["samples"],
                "Pooled P95 differs from the evaluated observation")

    results = []
    for number, values in rounds.items():
        changed = [[left, right] for left, right in combinations(CANDIDATES, 2)
                   if order(values[left], values[right]) != order(pooled[left], pooled[right])]
        fastest = min(values.values())
        results.append(dict(round=number, p95_ns=values,
                            lowest_cpu_p95=[name for name in CANDIDATES if values[name] == fastest],
                            orders_differing_from_pooled=changed))
    ranges = {name: [min(values[name] for values in rounds.values()), max(values[name] for values in rounds.values())]
              for name in CANDIDATES}
    return dict(condition=condition["condition"], pooled_p95_ns=pooled, process_p95_ranges_ns=ranges, rounds=results)


def run(folder):
    evidence, data = load_evidence(folder)
    result = analyze(data)
    result["source_sha256"] = {name: sha((folder / name).read_bytes())
                               for name in ("observations.json", "assessment.json", "evidence.json")}
    result["runtime_process_variation"] = runtime_process_variation(folder, evidence, data["observations"])
    return result


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--evidence", type=Path, default=DEFAULT_EVIDENCE)
    parser.add_argument("--output", type=Path, required=True)
    args = parser.parse_args()
    try:
        result = run(args.evidence.resolve(strict=True))
        args.output.parent.mkdir(parents=True, exist_ok=True)
        write(args.output, result)
    except (OSError, ValueError, KeyError, TypeError) as error:
        parser.exit(1, f"{error}\n")
    print(f"{len(result['scenarios'])} scenarios, {result['pairwise_cases']} pairwise cases, "
          f"ranking available: {result['ranking_available']}")


if __name__ == "__main__":
    main()
