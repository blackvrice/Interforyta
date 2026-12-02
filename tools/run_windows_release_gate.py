#!/usr/bin/env python3
"""P19-12: Windows 사전 릴리스 게이트 종합 체크리스트 실행기.

Windows 로컬 환경에서 실행 가능한 모든 회귀·API/ABI·문서/튜토리얼·GXML·D3D12 WARP·
포터블 배포 번들 9종 클린 검증을 단일 명령으로 직렬 실행하고,
실제 아티팩트 SHA-256 체크섬 및 미충족 크로스 플랫폼/차단 게이트 목록을 포함한
불변 종합 리시트(release_gate_receipt.json, RELEASE_CHECKLIST.md)를 생성한다.
"""

from __future__ import annotations

import argparse
import datetime as dt
import json
import platform
import subprocess
import sys
import time
from pathlib import Path

DEFAULT_CTEST = r"C:\Users\black\AppData\Local\Programs\CLion\bin\cmake\win\x64\bin\ctest.exe"


def git_head_sha(repo_root: Path) -> str:
    try:
        r = subprocess.run(
            ["git", "rev-parse", "HEAD"],
            cwd=repo_root,
            capture_output=True,
            text=True,
            timeout=10,
            check=True,
        )
        return r.stdout.strip()
    except Exception:
        return "unknown"


def run_gate(name: str, cmd: list[str], cwd: Path, timeout_sec: int = 180) -> dict:
    t0 = time.perf_counter()
    proc = subprocess.run(
        cmd,
        cwd=cwd,
        capture_output=True,
        text=True,
        encoding="utf-8",
        errors="replace",
        timeout=timeout_sec,
    )
    elapsed_ms = round((time.perf_counter() - t0) * 1000.0, 2)
    return {
        "gate": name,
        "command": cmd,
        "pass": proc.returncode == 0,
        "returncode": proc.returncode,
        "elapsed_ms": elapsed_ms,
        "stdout_tail": proc.stdout.strip()[-300:],
        "stderr_tail": proc.stderr.strip()[-300:],
    }


def collect_blocked_tasks(repo_root: Path) -> list[dict]:
    data = json.loads((repo_root / "docs" / "DEVELOPMENT_TASKS.json").read_text(encoding="utf-8"))
    out: list[dict] = []
    for t in data.get("tasks", []):
        if t.get("status") == "blocked" or t.get("blocked_conditions"):
            out.append(
                {
                    "id": t["id"],
                    "status": t["status"],
                    "title": t["title"],
                    "blocked_conditions": t.get("blocked_conditions", ""),
                }
            )
    return out


def main() -> int:
    parser = argparse.ArgumentParser(description="Run P19-12 Windows pre-release gate checklist")
    parser.add_argument("--build-dir", default="out/p15-18-sdk-win")
    parser.add_argument("--out-dir", default="benchmarks/results/phase19/2026-12-02/win-release-gate-01")
    parser.add_argument("--bundle-out-dir", default="out/p19-12-dist")
    parser.add_argument("--ctest", default=DEFAULT_CTEST)
    args = parser.parse_args()

    repo_root = Path(__file__).resolve().parent.parent
    out_dir = (repo_root / args.out_dir).resolve()
    out_dir.mkdir(parents=True, exist_ok=True)
    bundle_receipt_path = out_dir / "bundle_receipt.json"

    gates_spec: list[tuple[str, list[str], int]] = [
        ("roadmap_registry_check", [sys.executable, "tools/development_roadmap.py", "--check"], 30),
        ("roadmap_unit_tests", [sys.executable, "tests/test_development_roadmap.py"], 30),
        ("public_api_boundary_audit", [sys.executable, "tools/audit_public_api.py", "--check"], 30),
        ("public_api_unit_tests", [sys.executable, "tests/test_p19_public_api_audit.py"], 30),
        ("offline_docs_link_audit", [sys.executable, "tools/generate_api_docs.py", "--check"], 30),
        ("docs_and_clean_tutorial_tests", [sys.executable, "tests/test_p19_docs_and_tutorial.py"], 180),
        ("gxml_incremental_aot_unit", [sys.executable, "tests/test_p18_incremental_aot_hot_reload.py"], 60),
        ("bundle_manifest_unit", [sys.executable, "tests/test_p19_windows_bundle.py"], 30),
        (
            "core_layout_abi_large_doc_ctests",
            [args.ctest, "--test-dir", args.build_dir, "-R", "^core_(layout_contracts|incremental_layout_contracts|api_compat_probe|large_doc_dataview_contracts)$", "--output-on-failure"],
            120,
        ),
        (
            "gxml_ctests",
            [args.ctest, "--test-dir", args.build_dir, "-R", "gxml", "--output-on-failure"],
            120,
        ),
        (
            "sdk_d3d12_3apps_warp_ctests",
            [args.ctest, "--test-dir", args.build_dir, "-R", "sdk_(ide|designer|game_hud)", "--output-on-failure"],
            120,
        ),
        (
            "portable_bundle_9checks_clean",
            [
                sys.executable,
                "tools/package_windows_bundle.py",
                "--build-dir",
                args.build_dir,
                "--out-dir",
                args.bundle_out_dir,
                "--receipt-out",
                str(bundle_receipt_path),
                "--verify-clean",
            ],
            240,
        ),
    ]

    gate_results: list[dict] = []
    for name, cmd, timeout_sec in gates_spec:
        print(f"[P19-12] Running gate: {name}...", flush=True)
        res = run_gate(name, cmd, repo_root, timeout_sec)
        gate_results.append(res)
        print(f"  -> {'PASS' if res['pass'] else 'FAIL'} ({res['elapsed_ms']} ms)", flush=True)

    windows_gates_passed = all(g["pass"] for g in gate_results)
    blocked_tasks = collect_blocked_tasks(repo_root)

    bundle_info = None
    if bundle_receipt_path.is_file():
        bundle_info = json.loads(bundle_receipt_path.read_text(encoding="utf-8")).get("bundle")

    # 명시적 릴리스 지원 판정: Windows 프리뷰 번들은 준비 완료, 3 OS GA는 외부 차단 해제가 필요함을 정직하게 명시.
    release_decision = (
        "windows_preview_ready_only__3os_ga_blocked_by_external_gates"
        if windows_gates_passed
        else "blocked_windows_gate_failure"
    )

    receipt = {
        "schema_version": 1,
        "task_id": "P19-12",
        "parent_task_id": "P19-08",
        "recorded_at_utc": dt.datetime.now(dt.timezone.utc).isoformat(),
        "git_head": git_head_sha(repo_root),
        "environment": {
            "os": platform.platform(),
            "machine": platform.machine(),
            "python": sys.version.split()[0],
            "build_dir": args.build_dir,
        },
        "windows_gates_passed_count": sum(1 for g in gate_results if g["pass"]),
        "windows_gates_total_count": len(gate_results),
        "windows_all_passed": windows_gates_passed,
        "release_decision": release_decision,
        "bundle_artifact": bundle_info,
        "gates": gate_results,
        "unmet_cross_platform_or_blocked_gates": blocked_tasks,
    }

    receipt_path = out_dir / "release_gate_receipt.json"
    receipt_path.write_text(json.dumps(receipt, indent=2, ensure_ascii=False) + "\n", encoding="utf-8")

    lines = [
        "# P19-12 Windows 사전 릴리스 게이트 종합 체크리스트",
        "",
        f"- **기록 시각(UTC):** `{receipt['recorded_at_utc']}`",
        f"- **Git HEAD:** `{receipt['git_head']}`",
        f"- **Windows 게이트 통과:** `{receipt['windows_gates_passed_count']}/{receipt['windows_gates_total_count']}` (`{'PASS' if windows_gates_passed else 'FAIL'}`)",
        f"- **명시적 릴리스 판정:** `{release_decision}`",
    ]
    if bundle_info:
        lines.append(
            f"- **검증된 배포 아티팩트:** `{bundle_info['name']}.zip` "
            f"(`{bundle_info['zip_bytes']:,}` bytes, SHA-256 `{bundle_info['zip_sha256']}`)"
        )

    lines.extend(
        [
            "",
            "## 1. Windows 자동 게이트 실행 결과",
            "",
            "| 게이트 | 결과 | 소요 시간 (ms) |",
            "|---|---:|---:|",
        ]
    )
    for g in gate_results:
        lines.append(f"| `{g['gate']}` | **{'PASS' if g['pass'] else 'FAIL'}** | {g['elapsed_ms']:.2f} |")

    lines.extend(
        [
            "",
            "## 2. 미충족 크로스 플랫폼 / 외부 차단 게이트 (3 OS GA 보류 사유)",
            "",
            "| ID | 상태 | 제목 | 차단/환경 조건 |",
            "|---|---|---|---|",
        ]
    )
    for b in blocked_tasks:
        cond = str(b["blocked_conditions"]).replace("|", "/")
        lines.append(f"| `{b['id']}` | `{b['status']}` | {b['title']} | {cond} |")

    checklist_path = out_dir / "RELEASE_CHECKLIST.md"
    checklist_path.write_text("\n".join(lines) + "\n", encoding="utf-8")
    print(f"[P19-12] Wrote {receipt_path} and {checklist_path} (decision={release_decision})", flush=True)
    return 0 if windows_gates_passed else 1


if __name__ == "__main__":
    raise SystemExit(main())
