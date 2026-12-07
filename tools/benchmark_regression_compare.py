#!/usr/bin/env python3
"""P35-00: P26-03 Offscreen 성능 기준선 불변 무결성 검증 및 조건별 분리 회귀 대조 도구."""

from __future__ import annotations

import argparse
import hashlib
import json
from pathlib import Path
import sys
from typing import Any

ROOT = Path(__file__).resolve().parent.parent
DEFAULT_SEAL = ROOT / "benchmarks" / "results" / "phase35" / "p26_baseline_seal.json"


def verify_seal(seal_path: Path) -> tuple[bool, list[str]]:
    errors: list[str] = []
    if not seal_path.is_file():
        return False, [f"Seal file missing: {seal_path}"]
    seal = json.loads(seal_path.read_text(encoding="utf-8"))
    for entry in seal.get("files", []):
        rel = entry["path"]
        target = ROOT / rel
        if not target.is_file():
            errors.append(f"Missing sealed file: {rel}")
            continue
        raw = target.read_bytes()
        actual_bytes = len(raw)
        actual_sha = hashlib.sha256(raw).hexdigest()
        if actual_bytes != entry["bytes"]:
            errors.append(f"Byte length mismatch for {rel}: expected {entry['bytes']}, got {actual_bytes}")
        if actual_sha != entry["sha256"]:
            errors.append(f"SHA-256 mismatch for {rel}: expected {entry['sha256']}, got {actual_sha}")
    return len(errors) == 0, errors


def extract_condition(doc: dict[str, Any]) -> dict[str, Any]:
    return {
        "adapter": doc.get("adapter", "unknown"),
        "validation": bool(doc.get("validation", False)),
        "measurement_mode": doc.get("measurement_mode", "offscreen_with_readback"),
    }


def compare_reports(
    baseline: dict[str, Any],
    candidate: dict[str, Any],
    max_regression_pct: float = 25.0,
) -> dict[str, Any]:
    base_cond = extract_condition(baseline)
    cand_cond = extract_condition(candidate)
    same_condition = (base_cond == cand_cond)

    rows: list[dict[str, Any]] = []
    regressions: list[str] = []

    all_keys = sorted(set(baseline.keys()) | set(candidate.keys()))
    for key in all_keys:
        if key in ("task", "adapter", "validation", "measurement_mode", "soak"):
            continue
        bv = baseline.get(key)
        cv = candidate.get(key)
        if not isinstance(bv, dict) and not isinstance(cv, dict):
            continue
        b_p50 = bv.get("p50") if isinstance(bv, dict) else None
        c_p50 = cv.get("p50") if isinstance(cv, dict) else None
        delta_pct: float | None = None
        status = "unmeasured"
        if b_p50 is not None and c_p50 is not None:
            if b_p50 > 0.0:
                delta_pct = ((c_p50 - b_p50) / b_p50) * 100.0
            else:
                delta_pct = 0.0
            if not same_condition:
                status = "separated_condition"
            elif delta_pct > max_regression_pct:
                status = "regression"
                regressions.append(f"{key}: +{delta_pct:.2f}% (> {max_regression_pct:.2f}%)")
            else:
                status = "ok"
        rows.append({
            "metric": key,
            "baseline_p50": b_p50,
            "candidate_p50": c_p50,
            "delta_pct": round(delta_pct, 2) if delta_pct is not None else None,
            "status": status,
        })

    return {
        "baseline_condition": base_cond,
        "candidate_condition": cand_cond,
        "same_condition": same_condition,
        "max_regression_pct": max_regression_pct,
        "rows": rows,
        "regressions": regressions,
        "passed": len(regressions) == 0,
    }


def format_markdown(result: dict[str, Any]) -> str:
    lines = [
        "# Benchmark Regression Comparison Report",
        "",
        f"- **Baseline Condition:** `{result['baseline_condition']}`",
        f"- **Candidate Condition:** `{result['candidate_condition']}`",
        f"- **Condition Parity:** `{'SAME' if result['same_condition'] else 'SEPARATED (cross-mode comparison disabled)'}`",
        f"- **Status:** `{'PASS' if result['passed'] else 'FAIL'}`",
        "",
        "| Metric | Baseline P50 (ms) | Candidate P50 (ms) | Delta (%) | Status |",
        "| --- | ---: | ---: | ---: | --- |",
    ]
    for r in result["rows"]:
        bp = "null" if r["baseline_p50"] is None else f"{r['baseline_p50']:.4f}"
        cp = "null" if r["candidate_p50"] is None else f"{r['candidate_p50']:.4f}"
        dp = "null" if r["delta_pct"] is None else f"{r['delta_pct']:+.2f}%"
        lines.append(f"| `{r['metric']}` | {bp} | {cp} | {dp} | `{r['status']}` |")
    return "\n".join(lines) + "\n"


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description="P35-00 benchmark baseline seal & regression comparator")
    parser.add_argument("--verify-seal", action="store_true", help="Verify immutable P26-03 baseline SHA-256 seal")
    parser.add_argument("--seal", type=Path, default=DEFAULT_SEAL)
    parser.add_argument("--compare", nargs=2, metavar=("BASELINE_JSON", "CANDIDATE_JSON"))
    parser.add_argument("--max-regression-pct", type=float, default=25.0)
    parser.add_argument("--out-md", type=Path, default=None)
    args = parser.parse_args(argv)

    if args.verify_seal:
        ok, errs = verify_seal(args.seal)
        if not ok:
            for e in errs:
                print(f"[FAIL] {e}", file=sys.stderr)
            return 1
        print(f"[P35-00] Seal verified OK ({args.seal.name})")

    if args.compare:
        base_doc = json.loads(Path(args.compare[0]).read_text(encoding="utf-8"))
        cand_doc = json.loads(Path(args.compare[1]).read_text(encoding="utf-8"))
        res = compare_reports(base_doc, cand_doc, args.max_regression_pct)
        md = format_markdown(res)
        if args.out_md:
            args.out_md.parent.mkdir(parents=True, exist_ok=True)
            args.out_md.write_text(md, encoding="utf-8")
        else:
            print(md)
        if not res["passed"]:
            return 2

    return 0


if __name__ == "__main__":
    raise SystemExit(main())
