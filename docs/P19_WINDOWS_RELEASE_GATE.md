# P19-12 Windows 사전 릴리스 게이트 종합 체크리스트 및 판정

- **작업 ID:** `P19-12` (상위 `P19-08` Windows 사전 릴리스 게이트 자동화 범위)
- **기준일:** 2026-12-02
- **실행기:** [run_windows_release_gate.py](../tools/run_windows_release_gate.py)
- **불변 종합 리시트:** [release_gate_receipt.json](../benchmarks/results/phase19/2026-12-02/win-release-gate-01/release_gate_receipt.json) · [RELEASE_CHECKLIST.md](../benchmarks/results/phase19/2026-12-02/win-release-gate-01/RELEASE_CHECKLIST.md) · [bundle_receipt.json](../benchmarks/results/phase19/2026-12-02/win-release-gate-01/bundle_receipt.json)

## 1. 명시적 릴리스 지원 판정

- **Windows 자동 게이트 결과:** **12/12 PASS** (총 소요 약 26.2초)
- **판정 코드:** `windows_preview_ready_only__3os_ga_blocked_by_external_gates`
  - **Windows 프리뷰 포터블 배포:** 준비 완료 (`GraphicsUI-0.0.1-win64.zip`, `6,223,395` bytes, SHA-256 `95ff161994f4c558fd32ea2bdb8f997477fac7aae3904148df2176999f15603f`)
  - **3 OS 정식 릴리스(GA):** Linux 물리 GPU Vulkan(`P11-05`), macOS Metal/AppKit(`P11-06`/`P11-11`), 물리 GPU surface churn(`P11-09`), libX11 no-string XIM(`P11-18`), 3 OS CI matrix(`P19-04`), 3 OS 실기 수용(`P19-05`)이 외부 환경/권한 사유로 미충족이므로 **정직하게 보류**(`P19-08`은 `planned` 유지).

## 2. 12개 Windows 자동 게이트 통과 요약

1. `roadmap_registry_check` — PASS (`88.32 ms`)
2. `roadmap_unit_tests` — PASS (`117.34 ms`, 11/11)
3. `public_api_boundary_audit` — PASS (`116.06 ms`, 41 headers / 428 symbols / 0 violations)
4. `public_api_unit_tests` — PASS (`226.80 ms`, 3/3)
5. `offline_docs_link_audit` — PASS (`89.32 ms`, 4 docs / 0 broken links)
6. `docs_and_clean_tutorial_tests` — PASS (`4599.19 ms`, 4/4, 튜토리얼 스니펫 클린 빌드·실행 포함)
7. `gxml_incremental_aot_unit` — PASS (`429.61 ms`, 1/1)
8. `bundle_manifest_unit` — PASS (`138.82 ms`, 4/4)
9. `core_layout_abi_large_doc_ctests` — PASS (`250.63 ms`, 4/4)
10. `gxml_ctests` — PASS (`4256.98 ms`, 4/4)
11. `sdk_d3d12_3apps_warp_ctests` — PASS (`4177.91 ms`, 4/4)
12. `portable_bundle_9checks_clean` — PASS (`11818.00 ms`, 9/9 클린 격리 검증 + 물리 GPU SwapChain 스모크 + 재배치 SDK 소비자 1/1)

## 3. 재현 명령

```sh
py tools/run_windows_release_gate.py --build-dir out/p15-18-sdk-win --out-dir benchmarks/results/phase19/2026-12-02/win-release-gate-01 --bundle-out-dir out/p19-12-dist
```
