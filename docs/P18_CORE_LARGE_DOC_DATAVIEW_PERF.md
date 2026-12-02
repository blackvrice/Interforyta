# P18-14 대용량 문서(1/10/100 MiB) 및 100k 행 데이터 뷰 성능·가상화 실측

- **작업 ID:** `P18-14` (상위 `P18-06` Core/Windows 범위)
- **기준일:** 2026-12-02
- **벤치마크·계약 하네스:** [core_large_doc_dataview_bench.cpp](../tests/core_large_doc_dataview_bench.cpp) · [run_p18_windows_large_doc_dataview.py](../tools/run_p18_windows_large_doc_dataview.py)
- **원시 증거:** [large_doc_dataview_manifest.json](../benchmarks/results/phase18/2026-12-02/win-large-doc-dataview-01/large_doc_dataview_manifest.json) · [SUMMARY.md](../benchmarks/results/phase18/2026-12-02/win-large-doc-dataview-01/SUMMARY.md)

## 1. 대용량 문서 (`TextDocument` + `CodeEditorModel`) 실측 결과

- **조건:** 결정적 UTF-8 64B/행 멀티라인 문서 1/10/100 MiB, 분산 삽입 + 바이트 길이/Undo 정확성 검증 50회 + 랜덤 스크롤 + 가시 레이아웃 + 클리핑 DisplayList 빌드 (Windows 11, MSVC Release `out/p15-18-sdk-win`).

| 문서 크기 | 전체 행 수 | 최대 실체화 행 | 로드 (ms) | 편집 P50 (µs) | 편집 P95 (µs) | 편집 P99 (µs) | 스크롤+레이아웃 P50 (µs) | 스크롤+레이아웃 P99 (µs) | 클리핑 빌드 P50 (µs) | Working Set (MiB) |
|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| 1 MiB | 16,385 | **38** | 1.51 | 10.30 | 13.40 | 70.80 | 3.60 | 10.10 | 4.80 | 5.50 |
| 10 MiB | 163,841 | **38** | 15.54 | 34.00 | 66.10 | 407.50 | 5.40 | 10.20 | 7.10 | 15.62 |
| 100 MiB | 1,638,401 | **38** | 150.42 | 323.00 | 1,375.10 | 4,566.70 | **6.10** | **21.80** | **5.90** | 116.91 |

- **가상화 상한 검증:** 1,638,401행(100 MiB) 문서에서도 뷰포트+overscan 기준 **최대 38행만 실체화**되어 스크롤·클리핑 비용이 문서 크기에 무관하게 수 마이크로초(`6.10 µs`) 수준을 유지한다.

## 2. 100,000행 데이터 뷰 (`VirtualCanvasModel` + `MultiSelectionModel`) 실측 결과

- **조건:** 가변 높이(24/36/48px) 100,000행 Fenwick 가상화, 50,000행 범위 선택 + 역순 재정렬 + 50% 필터링(안정 키 선택 50,000 전체 / 25,000 가시 정확성 검증), 200회 랜덤 스크롤+가시 실체화+히트테스트.

| 전체 행 수 | 최대 실체화 행 | 초기화 (ms) | 50k 범위 선택 (ms) | 50k 역순+필터 (ms) | 스크롤+실체화 P50 (µs) | 스크롤+실체화 P99 (µs) | 히트테스트 P50 (µs) | 히트테스트 P99 (µs) | Working Set (MiB) |
|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| 100,000 | **28** | 26.44 | 2.04 | 25.58 | **0.60** | **1.40** | **0.10** | **0.20** | 18.75 |

## 3. 회귀 검증 및 한계

- **CTest:** `ctest --test-dir out/p15-18-sdk-win -R core_large_doc_dataview_contracts` **1/1 PASS** (0.09 sec)
- **상위 `P18-06` 잔여:** 상위 `P18-01` 크로스 플랫폼 기준선 및 `P13-08` 네이티브 앱 UI 프레임(GPU 렌더 포함) 통합 비교는 별도 범위로 남아 `P18-06`은 `planned` 상태를 유지한다.
