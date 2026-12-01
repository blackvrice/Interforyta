# P18-12 Windows GXML/GCSS 증분 AOT 빌드 및 Hot Reload 비용 최적화·실측

- **작업 ID:** `P18-12` (상위 `P18-07` Windows AOT/Hot Reload 컴파일러 범위)
- **기준일:** 2026-12-01
- **대상 도구:** [gxmlc.py](../tools/gxmlc.py) · [run_p18_windows_aot_hot_reload.py](../tools/run_p18_windows_aot_hot_reload.py)
- **단위 테스트:** [test_p18_incremental_aot_hot_reload.py](../tests/test_p18_incremental_aot_hot_reload.py)
- **원시 증거:** [aot_hot_reload_manifest.json](../benchmarks/results/phase18/2026-12-01/win-aot-hot-reload-01/aot_hot_reload_manifest.json) · [SUMMARY.md](../benchmarks/results/phase18/2026-12-01/win-aot-hot-reload-01/SUMMARY.md)

## 1. 최적화 구현 내용

1. **컴파일러 입력 해시 메모리 캐싱 (`compiler_identity`):**
   - `tools/gxmlc.py`의 `cache_path()`가 호출마다 컴파일러 파이썬 소스 6종을 디스크에서 재독·해싱하던 비용을 `(mtime_ns, size)` 기반 프로세스 내 캐시로 제거했다. 컴파일러 파일 변경 시 즉시 무효화된다.
2. **상주 증분 AOT/Hot Reload 워커 모드 (`--serve-jsonl`):**
   - `stdin`/`stdout` JSON-line 프로토콜로 반복 저장·리로드 요청을 처리하며, 기동 시 `gxml_core`와 `gxml_ir`을 1회만 import해 매 편집마다 발생하던 Python 기동/import 지연을 제거했다.
   - 구문 오류 GXML/GCSS/모델 입력 시 `publish_file()` 도달 전에 진단 오류(`ok: false`)를 반환해 직전 정상 출력 파일(`last good`)의 바이트와 `mtime_ns`를 100% 보존한다.

## 2. 실측 결과 (Windows 11 / Python 3.14.5, `start_screen.{gxml,gcss,model.json}`)

- **반복 조건:** 시나리오별 Warmup 3회 + 측정 15회
- **출력 SHA-256 동치성 (Clean CLI == Cached CLI == 상주 워커):** **72/72 PASS**
- **Invalid Source Last-Good 보존 (바이트 + `mtime_ns`):** **18/18 PASS**
- **상주 워커 메모리 (Working Set):** **23.96 MiB** (`25,128,960` bytes)

| 시나리오 | Clean CLI P50 (ms) | Cached CLI P50 (ms) | 상주 워커 P50 (ms) | 상주 워커 P95 (ms) | Clean 대비 배속 |
|---|---:|---:|---:|---:|---:|
| `noop_build` | 171.386 | 198.689 | 30.668 | 39.416 | **5.59x** |
| `style_change` | 176.053 | 187.166 | 16.028 | 58.403 | **10.98x** |
| `markup_change` | 172.993 | 187.976 | 15.298 | 20.755 | **11.31x** |
| `schema_model_change` | 176.633 | 182.571 | 16.627 | 41.433 | **10.62x** |
| `invalid_source_rollback` | 168.038 | 163.154 | 4.338 | 5.410 | **38.74x** |

## 3. 회귀 검증 및 한계

- **단위 테스트:** `py tests/test_p18_incremental_aot_hot_reload.py` **1/1 PASS**
- **기존 GXML CTest 회귀:** `ctest --test-dir out/p15-18-sdk-win -R "gxml"` **4/4 PASS** (`gxml_schema_extension_contracts`, `gxml_templates_resources_contracts`, `gxml_incremental_aot_contracts`, `gxml_lsp_sourcemap_contracts`)
- **재현 명령:**
  ```sh
  py tools/run_p18_windows_aot_hot_reload.py --out-dir benchmarks/results/phase18/2026-12-01/win-aot-hot-reload-01 --warmup 3 --repeats 15
  ```
- **상위 `P18-07` 잔여:** 상위 `P18-01` 및 `P14-07` 실행 중 런타임 핫 스왑(상태 보존) / 다중 OS 측정은 별도 범위로 남아 `P18-07`은 `planned` 상태를 유지한다.
