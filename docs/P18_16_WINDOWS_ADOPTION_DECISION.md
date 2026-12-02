# P18-16 Windows D3D12 성능 후보 최종 채택 판정 보고서

## 1. 판정 범위 및 `P18-09`와의 경계
- **`P18-16` (완료 — Windows D3D12 범위):** `P10-02`, `P11-09`, `P18-10`~`P18-15`에서 봉인된 **8개 불변 실측 매니페스트**를 기반으로 **10개 성능 후보의 최종 채택/기각 판정**을 확정하고 자동 검증 도구([verify_p18_windows_adoption.py](../tools/verify_p18_windows_adoption.py))와 봉인 판정 매니페스트([adoption_decision_manifest.json](../benchmarks/results/phase18/2026-12-02/win-adoption-decision-01/adoption_decision_manifest.json))를 생성했다.
- **`P18-09` (미진행 유지):** Linux 물리 Vulkan GPU 및 macOS 물리 Metal GPU 성능 기준선·후보 비교(`P11-05`/`P11-06`/`P18-01`~`P18-08`)는 미측정 추정 없이 `planned` 상태로 보존한다.

## 2. 최종 후보 채택 / 기각 판정표 (Windows D3D12)

| 후보 ID | 출처 | 후보 내용 | 최종 판정 | 정확성 / 엄격 게이트 근거 | 실측 효과 (미합산, 각 독립 측정) |
|---|---|---|---|---|---|
| `CAND-01` | `P18-11` | Win32 `GetMessageW` 이벤트 구동 + 유휴 0-present/0-CPU | **기본 채택 (`adopt_default`)** | 기동 18/18 + 20s 유휴 6/6 + WARP 4/4 PASS | 20s wakeup `1292/1291/627 → 2`, Game HUD idle present `626 → 0`, idle CPU `2656.25ms → 0.00ms` |
| `CAND-02` | `P18-12` | `gxmlc.py` 해시 캐시 + `--serve-jsonl` 상주 워커 | **기본 채택 (`adopt_default`)** | SHA-256 동치 72/72 + last-good 18/18 + CTest 4/4 PASS | Clean CLI 대비 P50 `5.59x ~ 38.74x` 단축, 워커 WS `23.96 MiB` |
| `CAND-03` | `P18-13` | Core `LayoutCache::measureIncremental` Dirty-Subtree Cache | **선택 채택 (`adopt_opt_in`)** | 529/4161/10101 오라클 80/80 + 설치 1/1 + WARP 4/4 PASS | Full 대비 P50 Hint `2.24x~4.00x`, Auto `2.11x~3.54x`, No-op `6.46x~25.29x` |
| `CAND-04` | `P18-14` | 100 MiB `TextDocument` + 100k 행 유계 가상화 | **기본 채택 (`adopt_default`)** | `core_large_doc_dataview_contracts` PASS (문서 `<=38`행, 뷰 `<=28`행) | 100 MiB 스크롤 P50 `6.10 µs`, 100k 행 스크롤 `0.60 µs` / 히트 `0.10 µs` |
| `CAND-05` | `P10-02` | `Options::reuse_composition_targets` (Settings) | **선택 채택 (`adopt_opt_in`)** | Settings WARP/GTX 8쌍 + Release 120/120 + ASan 16/16 | GTX recording P50 `53.50~55.11%`, CPU P50 `38.07~39.57%` 단축 (`+3.19 MiB`) |
| `CAND-06` | `P10-02` | `Options::reuse_upload_buffers` | **부분 선택 채택 (`adopt_opt_in_partial`)** | Settings/Game 20쌍 PASS; Media strict USER 실패로 **Media 보류 보존** | Settings GTX upload P50 `96.70~96.92%`, CPU P50 `14.08~16.82%` 단축 |
| `CAND-07` | `P10-02` | `Options::reuse_prepared_geometry` | **부분 선택 채택 (`adopt_opt_in_partial`)** | Settings PASS; Game CPU 후퇴로 **Game 미채택 보존** | Settings prepare P50 `97.75~98.28%`, CPU P50 `10.63~13.88%` 단축 |
| `CAND-08` | `P10-02` | `Options::reuse_command_lists` | **기각 유지 (`rejected`)** | Settings popup/WARP 미달 + Game WARP CPU `+23.57%` 초과 | 재실측 없이 채택 금지 (과거 기각 보존) |
| `CAND-09` | `P10-02` | `Options::batch_clipped_glyphs` | **기각 유지 (`rejected`)** | 제품 no-op + 독립 GTX 게이트 미달 | 재실측 없이 채택 금지 (과거 기각 보존) |
| `CAND-10` | `P10-02` | 구 Settings Layout Reuse | **기각 유지 (`rejected`)** | 전체 CPU 기준 미달 (`CAND-03` Core Dirty-Subtree Cache로 대체) | 재실측 없이 채택 금지 (과거 기각 보존) |

## 3. 장시간 안정성 게이트 요약
- **`P18-15` 신규 3종 60초 Soak + 10초 유휴:** 물리 GPU 3/3 PASS (`1,111`프레임, GDI `4→4`, 유휴 wakeup `1`회).
- **`P11-09` Media/Game 300+20초 이중 게이트 Full-Churn:** GTX 1660 SUPER 2/2 PASS (`2,314`사이클, `25,450` Present, `756,641,712`px, Peak `+6.06/+8.11 MiB`, 유휴 Present `0`, GDI `0`).

## 4. 자동 검증 결과
- `py tools/verify_p18_windows_adoption.py --check benchmarks/results/phase18/2026-12-02/win-adoption-decision-01/adoption_decision_manifest.json` — **PASS** (`sources=8`, `candidates=10`)
- `py tests/test_p18_windows_adoption.py` — **3/3 PASS**
