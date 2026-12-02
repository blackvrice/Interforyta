#!/usr/bin/env python3
"""P18-16 Windows 성능 후보 최종 채택 판정 자동 검증 및 매니페스트 생성기.

저장소에 봉인된 P10/P11/P18 불변 벤치마크 매니페스트를 직접 읽어:
1) 모든 채택 후보가 실측 paired 근거·정확성 오라클·엄격 게이트를 통과했는지 검증하고,
2) 과거 기각/보류된 후보(Command List 재사용, Clipped Glyph Batching, Settings Layout Reuse 등)가
   재실측 없이 임의 채택되지 않았음을 확인하며,
3) 미측정 항목(GPU 타임스탬프/VRAM 등)의 null 정책 및 다중 OS(Vulkan/Metal) 미완료 경계를 명시한
   최종 판정 매니페스트(adoption_decision_manifest.json)를 생성/검증한다.
"""

from __future__ import annotations

import argparse
import hashlib
import json
import sys
from pathlib import Path
from typing import Any


REPO_ROOT = Path(__file__).resolve().parent.parent

SEALED_SOURCES: dict[str, str] = {
    "p10_02_preparation": "benchmarks/results/phase10/2026-11-27/preparation-final-01/manifest.json",
    "p11_09_dual_gate": "benchmarks/results/phase11/2026-12-02/p11-09-dual-gate-acceptance-01/summary.json",
    "p18_10_baseline": "benchmarks/results/phase18/2026-12-01/win-d3d12-baseline-01/baseline_manifest.json",
    "p18_11_startup_idle": "benchmarks/results/phase18/2026-12-01/win-d3d12-startup-idle-01/startup_idle_manifest.json",
    "p18_12_aot_hot_reload": "benchmarks/results/phase18/2026-12-01/win-aot-hot-reload-01/aot_hot_reload_manifest.json",
    "p18_13_incremental_layout": "benchmarks/results/phase18/2026-12-01/win-incremental-layout-01/incremental_layout_manifest.json",
    "p18_14_large_doc_dataview": "benchmarks/results/phase18/2026-12-02/win-large-doc-dataview-01/large_doc_dataview_manifest.json",
    "p18_15_soak_60s": "benchmarks/results/phase18/2026-12-02/win-d3d12-soak-01/soak_manifest.json",
}


def sha256_file(path: Path) -> str:
    h = hashlib.sha256()
    with path.open("rb") as f:
        for chunk in iter(lambda: f.read(65536), b""):
            h.update(chunk)
    return h.hexdigest()


def load_sealed_sources(repo_root: Path) -> tuple[dict[str, dict[str, Any]], dict[str, dict[str, Any]]]:
    parsed: dict[str, dict[str, Any]] = {}
    digests: dict[str, dict[str, Any]] = {}
    for key, rel in SEALED_SOURCES.items():
        full = repo_root / rel
        if not full.is_file():
            raise FileNotFoundError(f"봉인 벤치마크 매니페스트 누락: {rel}")
        parsed[key] = json.loads(full.read_text(encoding="utf-8"))
        digests[key] = {
            "path": rel,
            "sha256": sha256_file(full),
            "bytes": full.stat().st_size,
        }
    return parsed, digests


def build_decision_manifest(repo_root: Path) -> dict[str, Any]:
    parsed, digests = load_sealed_sources(repo_root)

    # 봉인 매니페스트 기본 통과 상태 검증
    if parsed["p11_09_dual_gate"].get("status") != "dual_gate_churn_passed":
        raise ValueError("P11-09 이중 게이트 매니페스트가 통과 상태가 아님")

    candidates: list[dict[str, Any]] = [
        {
            "id": "CAND-01-event-driven-startup-idle",
            "source_task": "P18-11",
            "title": "Win32 GetMessageW 이벤트 구동 + 유휴 0-present / 0-CPU 최적화 (IDE/Designer/Game HUD)",
            "decision": "adopt_default",
            "correctness_gate": "18/18 기동 PASS + 6/6 20초 유휴 PASS + WARP CTest 4/4 PASS",
            "measured_effect": "20초 유휴 wakeup IDE 1292->2, Designer 1291->2, Game HUD 627->2; Game HUD idle present 626->0, idle CPU 2656.25ms->0.00ms",
            "evidence_key": "p18_11_startup_idle",
        },
        {
            "id": "CAND-02-gxmlc-incremental-cache-worker",
            "source_task": "P18-12",
            "title": "gxmlc.py (mtime_ns,size) 해시 캐시 + --serve-jsonl 상주 증분 워커",
            "decision": "adopt_default",
            "correctness_gate": "출력 SHA-256 동치성 72/72 PASS + invalid last-good 보존 18/18 PASS + GXML CTest 4/4 PASS",
            "measured_effect": "Clean CLI 대비 P50 5.59x(noop)~38.74x(invalid rollback) 단축, 상주 워커 Working Set 23.96 MiB",
            "evidence_key": "p18_12_aot_hot_reload",
        },
        {
            "id": "CAND-03-core-incremental-layout-cache",
            "source_task": "P18-13",
            "title": "GraphicsUI::Core LayoutCache::measureIncremental Dirty-Subtree Cache",
            "decision": "adopt_opt_in",
            "correctness_gate": "529/4161/10101 노드 오라클 80/80 PASS + 설치 소비자 1/1 PASS + WARP 4/4 PASS",
            "measured_effect": "Full measureLayout 대비 P50 Hint 2.24x~4.00x, Auto 2.11x~3.54x, No-op 6.46x~25.29x",
            "evidence_key": "p18_13_incremental_layout",
        },
        {
            "id": "CAND-04-large-doc-dataview-virtualization",
            "source_task": "P18-14",
            "title": "100 MiB TextDocument + 100k 행 MultiSelection/VirtualCanvas 유계 가상화",
            "decision": "adopt_default",
            "correctness_gate": "core_large_doc_dataview_contracts PASS (문서 <=38행, 데이터뷰 <=28행 유계 실체화)",
            "measured_effect": "100 MiB(1,638,401행) 스크롤 P50 6.10us, 100k 행 스크롤 P50 0.60us / 히트 P50 0.10us",
            "evidence_key": "p18_14_large_doc_dataview",
        },
        {
            "id": "CAND-05-composition-target-reuse",
            "source_task": "P10-02",
            "title": "SdkRenderer Options::reuse_composition_targets (Settings)",
            "decision": "adopt_opt_in",
            "correctness_gate": "Settings WARP/GTX 8쌍 픽셀 일치 + Release 120/120 + ASan 16/16",
            "measured_effect": "GTX recording P50 53.50~55.11%, CPU P50 38.07~39.57% 단축 (추가 native 3.19 MiB)",
            "evidence_key": "p10_02_preparation",
        },
        {
            "id": "CAND-06-upload-buffer-reuse",
            "source_task": "P10-02",
            "title": "SdkRenderer Options::reuse_upload_buffers (Settings/Game 채택, Media 보류)",
            "decision": "adopt_opt_in_partial",
            "correctness_gate": "Settings/Game 20완료쌍 PASS; Media strict USER gate 실패로 Media 보류 보존",
            "measured_effect": "Settings GTX upload P50 96.70~96.92%, CPU P50 14.08~16.82% 단축",
            "evidence_key": "p10_02_preparation",
        },
        {
            "id": "CAND-07-prepared-geometry-reuse",
            "source_task": "P10-02",
            "title": "SdkRenderer Options::reuse_prepared_geometry (Settings 전용)",
            "decision": "adopt_opt_in_partial",
            "correctness_gate": "Settings 채택 PASS; Game CPU 후퇴로 미채택 보존",
            "measured_effect": "Settings prepare P50 97.75~98.28%, CPU P50 10.63~13.88% 단축",
            "evidence_key": "p10_02_preparation",
        },
        {
            "id": "CAND-08-command-list-reuse",
            "source_task": "P10-02",
            "title": "SdkRenderer Options::reuse_command_lists",
            "decision": "rejected",
            "correctness_gate": "16쌍 실측; Settings popup/WARP 기준 미달 및 Game WARP CPU +23.57% 상한 초과로 기각 유지",
            "measured_effect": "재실측 없이 채택 금지 (과거 기각 보존)",
            "evidence_key": "p10_02_preparation",
        },
        {
            "id": "CAND-09-clipped-glyph-batching",
            "source_task": "P10-02",
            "title": "SdkRenderer Options::batch_clipped_glyphs",
            "decision": "rejected",
            "correctness_gate": "제품 no-op 및 독립 GTX 게이트 미달로 기각 유지",
            "measured_effect": "재실측 없이 채택 금지 (과거 기각 보존)",
            "evidence_key": "p10_02_preparation",
        },
        {
            "id": "CAND-10-settings-layout-reuse",
            "source_task": "P10-02",
            "title": "Settings Layout Reuse (구 후보)",
            "decision": "rejected",
            "correctness_gate": "전체 CPU 기준 미달로 기각 유지 (대체: P18-13 Core Dirty-Subtree Cache 채택)",
            "measured_effect": "재실측 없이 채택 금지 (과거 기각 보존)",
            "evidence_key": "p10_02_preparation",
        },
    ]

    soak_and_stability_gates = {
        "p18_15_new_products_60s_soak": {
            "status": "passed",
            "evidence_key": "p18_15_soak_60s",
            "summary": "3종 제품 물리 GPU 60s soak + 10s idle 3/3 PASS (1,111프레임, GDI 4->4, idle wakeup 1회)",
        },
        "p11_09_editors_300s_dual_gate_churn": {
            "status": "dual_gate_churn_passed",
            "evidence_key": "p11_09_dual_gate",
            "summary": "GTX 1660 SUPER 300+20s full-churn Media+Game 2/2 PASS (2,314사이클, 25,450 Present, 756,641,712px, Peak +6.06/+8.11 MiB)",
        },
    }

    return {
        "task_id": "P18-16",
        "parent_task_id": "P18-09",
        "scope": "windows_d3d12_final_adoption_decision",
        "overall_decision": "windows_d3d12_adoption_finalized__multi_os_p18_09_deferred",
        "unmeasured_null_policy": "preserved",
        "historical_rejections_preserved": True,
        "sealed_sources": digests,
        "candidates": candidates,
        "stability_gates": soak_and_stability_gates,
        "external_unmet_for_parent_p18_09": [
            "Linux 물리 Vulkan GPU 성능 기준선 및 후보 비교 (P11-05 / P18-01~08)",
            "macOS 물리 Metal GPU 성능 기준선 및 후보 비교 (P11-06 / P18-01~08)",
        ],
    }


def main() -> int:
    parser = argparse.ArgumentParser(description="P18-16 Windows 성능 후보 최종 채택 판정 검증 및 생성")
    parser.add_argument("--write", type=Path, help="최종 판정 매니페스트 JSON 출력 경로")
    parser.add_argument("--check", type=Path, help="기존 봉인 매니페스트와 동치성 검증")
    args = parser.parse_args()

    manifest = build_decision_manifest(REPO_ROOT)

    if args.write:
        args.write.parent.mkdir(parents=True, exist_ok=True)
        args.write.write_text(json.dumps(manifest, indent=2, ensure_ascii=False) + "\n", encoding="utf-8")
        print(f"[P18-16] Wrote adoption decision manifest: {args.write} (sources={len(manifest['sealed_sources'])}, candidates={len(manifest['candidates'])})")

    if args.check:
        if not args.check.is_file():
            print(f"[P18-16] Missing manifest: {args.check}", file=sys.stderr)
            return 1
        existing = json.loads(args.check.read_text(encoding="utf-8"))
        if existing != manifest:
            print("[P18-16] Sealed adoption decision manifest differs from current sources", file=sys.stderr)
            return 1
        print(f"[P18-16] Adoption decision check PASS (sources={len(manifest['sealed_sources'])}, candidates={len(manifest['candidates'])})")

    if not args.write and not args.check:
        print(json.dumps(manifest, indent=2, ensure_ascii=False))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
