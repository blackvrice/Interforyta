# P18-13 Core 증분 레이아웃(Dirty-Subtree Cache) 최적화 및 오라클·벤치마크 실측

- **작업 ID:** `P18-13` (상위 `P18-03` Core/Windows 범위)
- **기준일:** 2026-12-01
- **핵심 구현:** [layout.hpp](../include/graphics-ui/core/layout.hpp) · [layout.cpp](../src/core/layout.cpp)
- **테스트·벤치마크:** [core_incremental_layout_tests.cpp](../tests/core_incremental_layout_tests.cpp) · [run_p18_windows_incremental_layout.py](../tools/run_p18_windows_incremental_layout.py)
- **원시 증거:** [incremental_layout_manifest.json](../benchmarks/results/phase18/2026-12-01/win-incremental-layout-01/incremental_layout_manifest.json) · [SUMMARY.md](../benchmarks/results/phase18/2026-12-01/win-incremental-layout-01/SUMMARY.md)

## 1. 설계 및 최적화 범위

1. **`LayoutCache::measureIncremental(...)` 및 `LayoutIncrementalStats` 공개 API 추가:**
   - **No-op Fast-Path:** 트리 리비전·뷰포트·스타일·`intrinsic_revision`이 모두 동일하면 `remeasured_nodes == 0`, `intrinsic_calls == 0`으로 이전 `LayoutMeasurement`를 즉시 반환한다.
   - **Dirty-Subtree 증분 재측정 (명시 힌트 & 자동 감지):**
     - `dirty_components` 힌트 제공 시 정렬된 `generation_index` 이진 탐색으로 변경 노드와 조상 체인만 마킹한다.
     - `dirty_components` 미제공 시 전체 스타일/`intrinsic_revision`을 선형 스캔해 변경 노드를 자동 감지한다.
     - 컨테이너 `content` 제약 또는 `grid` 열/gap 변경 시 `child_offer_changed`를 감지해 자손 서브트리까지 Top-Down 전파하고, Dirty 집합만 Bottom-Up 재측정한다.
   - **자동 무효화 및 오류 롤백:**
     - `tree.revision` 변경(노드 추가/삭제/가시성 변경), `viewport` 리사이즈, `style.kind` 변경, `flex` 컨테이너 포함, 비결정적(미버전) intrinsic 리프 포함 시 자동으로 전체 `measureLayout()`으로 폴백한다.
     - 잘못된 스타일 또는 intrinsic 오류 발생 시 임시 후보 버퍼를 폐기해 직전 캐시 무결성을 100% 보존한다.
     - 기존 `LayoutCache::measure(...)` 호출 시 `clearSubtreeCache()`로 캐시 정합성을 유지한다.

## 2. 실측 결과 (Windows 11, MSVC Release `out/p15-18-sdk-win`)

| 씬 | 노드 수 | 재측정 노드 | 오라클 일치 | Full P50 (ms) | Dirty Hint P50 (ms) | Auto-Detect P50 (ms) | No-op P50 (ms) | Hint 배속 | Auto 배속 | No-op 배속 |
|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| `ide_designer_529` | 529 | 3 | 30/30 | 0.2403 | 0.1074 | 0.0678 | 0.0095 | **2.24x** | **3.54x** | **25.29x** |
| `large_tree_4161` | 4161 | 3 | 30/30 | 1.8816 | 0.6032 | 0.8935 | 0.0952 | **3.12x** | **2.11x** | **19.76x** |
| `xlarge_tree_10101` | 10101 | 3 | 20/20 | 4.0672 | 1.0163 | 1.3505 | 0.6294 | **4.00x** | **3.01x** | **6.46x** |

## 3. 회귀 및 설치 소비자 검증

- **Core 레이아웃 CTest:** `core_layout_contracts`, `core_incremental_layout_contracts` **2/2 PASS** (50회 대형 트리 무작위 편집 오라클, offer 자손 전파, viewport/visibility 무효화, 오류 롤백 포함)
- **D3D12 신규 제품 3종 WARP 회귀:** `ctest -R "sdk_(ide|designer|game_hud)"` **4/4 PASS**
- **설치 `find_package(GraphicsUI)` 소비자 (non-`/utf-8` MSVC CP949):** `core_learning_counter_snapshot_contracts` **1/1 PASS**
- **상위 `P18-03` 잔여:** 상위 `P18-01` 크로스 플랫폼 기준선 및 IDE/Designer GPU 프레임 이미지 단위 전·후 비교는 별도 범위로 남아 `P18-03`은 `planned` 상태를 유지한다.
