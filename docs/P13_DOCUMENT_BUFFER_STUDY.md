# P13-01 — 대용량 문서 버퍼 후보 비교

## 사전 확정 실험 설계

제품 Core 및 GraphicsSDK와 독립적인 선택형 `GUI_BUILD_DOCUMENT_BUFFER_STUDY` 연구 실행물이다. P13-02의 제품 문서/행/Unicode 편집 계약은 후보 결정 이후 별도 수용한다. 아래 비교 정책은 본 측정 전에 코드로 고정했다.

| 후보 | 실제 구현 |
|---|---|
| flat | std::pmr::string, 연속 메모리 / 표준 문자열 교체 |
| gap | 연속 byte vector + 4KiB 초기 gap, 필요 시 이동 및 확장 (최소 4KiB/필요량/현재 길이 1/2) |
| rope | 최대 4KiB chunk, implicit randomized treap, subtree byte weights, split/merge; chunk 분할 시 기존 priority 상속 |
| piece | 불변 original/append-only add 문자열, coalescing piece descriptor vector. balanced piece tree는 이번 후보와 다름. |

모두 byte storage이며 삽입/삭제 경계는 trace generator가 UTF-8 scalar 경계로 보정한다. 임의 byte read 허용. 실제 grapheme 단위 편집·line index·viewports·search는 P13-02 이후다. 모든 후보가 같은 inverse-edit undo/redo history (삭제/삽입 bytes, 위치)와 read API를 사용한다. 후보별 영속 snapshot을 섞지 않는다. 후보의 연구용 allocator는 제품 OOM strong exception guarantee의 수용이 아니다.

## 실험·채택 정책 (측정 전)

- 정확한 1/10/100 MiB, ASCII code, 한글/일본어/중국어, 결합문자, supplementary emoji, RTL, 개행의 동일 deterministic valid UTF-8 corpus.
- 각 크기 3 seed (0x12345678, 0x9E3779B9, 0xD1B54A32). Seed별 local edit 128 (중앙 caret ±96 byte 스칼라 정렬), distributed edit 128, 각 edit 뒤 local/distributed byte read 1회(64/4096/65536 byte, 문서 끝 절단), Undo 64, Redo 32. 삽입/삭제/교체 혼합. 후보당 608 timed op, 3 full byte checkpoints; 각 mutation 뒤 exact probe 및 모든 읽기 전체 비교.
- 기준 oracle는 독립 std::string + history로 trace를 먼저 생성한다. 후보별 별도 fresh process, serial, size/round별 순서를 회전한다. 실제 timed payload, 결과 검증, 각 sample ns 원자료, trace/final fingerprints 보존. 범위/전체 reference byte 비교가 수용 기준이며 fingerprint만으로 정확성을 대신하지 않는다.
- Clock steady_clock, 개별 operation 포함 common history capture/storage 및 후보 allocator 계측; reference 생성, full checkpoint 비교, probe, raw log, 샘플 정렬은 timed scope 밖. nearest-rank P50/P95/P99, 반복간 중앙값으로 비교. Init 별도, read/undo/redo 분리. 매우 작은 ns는 clock 분해능·호출비가 포함된다.
- PMR allocation requested bytes, candidate capacity/nodes/metadata 및 common history 실제 allocation 분리, 동시에 live한 combined peak, 종료 0. Oracle/trace/scratch/sample arrays/allocator overhead/OS RSS 및 stack은 제외. 메모리 값은 process working set이 아니다.
- Correctness: 모든 matrix run의 정확성/개수/동일 trace fingerprints, fixed seed differential 및 structure/lifetime tests(실제 bytes), 실패 보존. 모든 seed×size의 combined peak가 input 3.5배+1MiB 이하인 후보만 채택 가능.
- 성능/메모리 선택: platform별·크기별·operation별 반복 P95 중앙값을 해당 cell 최소값으로 나눈 ratio, 크기별 combined peak 중앙값도 최소값으로 나눈 ratio. 모든 cell 동등 가중 기하평균 score(낮을수록 좋음). 최선 score 5% 이내 후보 중 100MiB peak 비율 평균이 작은 후보. Native Windows와 Linux Docker 결과는 각각 표시하고 서로 다른 환경의 절대 시간을 직접 합치지 않는다. 둘 다 수용되면 정규화 cell들로 통합 선택한다. 초기 구축, P50/P99, 구조/fragment 깊이도 별도 기록; 선택 범위는 이 고정 trace/구현에 한정한다.

## 재현

```sh
cmake -S . -B out/document-buffer -G Ninja -DCMAKE_BUILD_TYPE=Release \
  -DGUI_BUILD_DOCUMENT_BUFFER_STUDY=ON -DBUILD_TESTING=ON
cmake --build out/document-buffer --target gui_document_buffer_study
ctest --test-dir out/document-buffer -R '^document_buffer_contracts$' -V
python tools/document_buffer_study.py run --exe out/document-buffer/gui_document_buffer_study --output out/document-matrix --platform linux
```

본 benchmark는 모드별 36개 실행이므로 unit CTest에는 작은 correctness fixture만 넣고 정식 matrix는 별도 실행한다.

## 실행 환경과 정확성

- Native Windows 11 Pro(10.0.26300), MSVC 19.44, Release /O2; Intel Core i7-14700K, 20 physical cores / 28 logical processors, 64GiB급 RAM.
- Linux Ubuntu 24.04.5 Docker/WSL2, GCC 13.3, Release -O3 -DNDEBUG, 같은 물리 host CPU, guest에 28 logical CPUs. 기존 검증 이미지 sha256:530995c6f8d74393fd40c3824be800d30166d37be3bb268497e17b2adbda2df7, network none 및 source read-only. GPU/SDK/UI 미사용.
- OS/컴파일러/표준 라이브러리별 timing은 별도. 두 matrix는 서로 겹치지 않게 직렬로 실행했고 process affinity/power setting은 변경하지 않았다. Windows는 사용자 PC scheduler/부하, Linux는 WSL2/컨테이너 환경의 영향을 받을 수 있다.

| 실행 | 실제 결과 |
|---|---|
| 초기 Windows/Linux correctness | 각 1/1, 25,764 checkpoints 및 129,979,880 exact bytes, 기존 작은 trace가 지나치게 줄어드는 것을 확인 |
| 최종 Windows/Linux Release | 각각 2/2, 4후보·3 seed, 25,764 full checkpoints, 539,610,560 exact bytes, 25,728 edit/undo/redo probes, 24,576 range reads, retired bytes 0 |
| Linux ASan/UBSan/LeakSanitizer | 최종 동일 correctness 1/1, sanitizer error 없음 |
| Native Windows benchmark | 36/36, 21,888 timed operations, 108 full checkpoints, 4,400,802,944 exact bytes |
| Linux GCC benchmark | 36/36, 21,888 timed operations, 108 full checkpoints, 4,400,802,944 exact bytes |
| 비교 driver | 각 환경 4 Python tests / trace 9개 size-seed ID의 양 플랫폼 exact equality |
| 연구 옵션 OFF | study target/CTest 미노출, 기존 Core text/Host 2/2(Unicode 766 / Host 56) |

전체 benchmark 72/72 runs, 43,776 timing samples, 216 full document checkpoints, 8,801,605,888 exact oracle bytes. 첫 fixture보다 작은 verification trace에서 삭제 상한을 8 byte로 낮춰 문서가 빠르게 비는 것을 방지했고, 정식 1/10/100MiB trace의 64-byte 상한과 측정 정책은 변경하지 않았다. 초기 correctness·warning과 최종 검증 raw logs를 별개 보존했다.

## 실제 선택

| 후보 | Windows score | Linux score | 통합 score | resource gate |
|---|---:|---:|---:|---|

| flat | 99.2646 | 87.5083 | 93.2012 | pass |
| gap | 27.8990 | 24.4035 | 26.0928 | pass |
| rope | 2.3675 | 2.6662 | 2.5124 | pass |
| piece | 1.0375 | 1.1256 | 1.0807 | pass |


**Piece Table (coalescing vector descriptor) 채택 후보 선정.** Native Windows와 Linux에서 각각 1위이며, 통합 선택 score도 최저다. 동일한 trace의 결과가 완전히 일치했고, 100MiB median combined peak는 input과 거의 동일한 범위였다. 이 선택은 1/10/100MiB, 각 256 edits+256 reads+64 undo+32 redo의 관측값에 한정한다. P13-02 제품 구현으로 자동 승격하지 않는다.

## 반복 P95 결과

각 표는 3개 seed run의 per-run P95 중앙값(µs), combined peak의 중앙값(MiB)이다. 동일 size/seed에서 후보별 document trace가 일치한다.

### Windows native MSVC

| MiB | 후보 | Local P95 µs | Distributed P95 µs | Read P95 µs | Undo P95 µs | Redo P95 µs | Peak MiB |
|---:|---|---:|---:|---:|---:|---:|---:|
| 1 | flat | 14.40 | 27.40 | 2.60 | 27.50 | 25.50 | 1.050 |
| 1 | gap | 1.10 | 19.50 | 2.30 | 18.40 | 19.10 | 1.054 |
| 1 | rope | 2.20 | 8.60 | 3.70 | 0.90 | 0.70 | 1.083 |
| 1 | piece | 1.30 | 1.00 | 3.00 | 0.80 | 0.70 | 1.056 |
| 10 | flat | 1715.20 | 2003.60 | 11.20 | 1588.70 | 1951.60 | 10.050 |
| 10 | gap | 1.10 | 1100.30 | 8.90 | 1204.20 | 1290.70 | 10.054 |
| 10 | rope | 3.20 | 9.00 | 8.90 | 2.40 | 2.00 | 10.294 |
| 10 | piece | 1.30 | 1.30 | 8.60 | 1.20 | 0.70 | 10.056 |
| 100 | flat | 13390.60 | 21030.80 | 24.20 | 20485.90 | 23225.00 | 100.050 |
| 100 | gap | 1.70 | 15974.90 | 16.40 | 16019.90 | 16029.50 | 100.054 |
| 100 | rope | 3.60 | 15.90 | 26.70 | 4.40 | 4.40 | 102.403 |
| 100 | piece | 1.80 | 1.20 | 8.80 | 1.10 | 1.10 | 100.056 |

### Linux GCC Docker/WSL2

| MiB | 후보 | Local P95 µs | Distributed P95 µs | Read P95 µs | Undo P95 µs | Redo P95 µs | Peak MiB |
|---:|---|---:|---:|---:|---:|---:|---:|
| 1 | flat | 6.98 | 12.12 | 1.20 | 11.24 | 12.23 | 3.000 |
| 1 | gap | 0.38 | 9.72 | 1.04 | 9.23 | 9.70 | 1.039 |
| 1 | rope | 1.60 | 1.70 | 1.79 | 0.48 | 0.74 | 1.065 |
| 1 | piece | 0.83 | 0.51 | 2.24 | 0.24 | 0.29 | 1.039 |
| 10 | flat | 118.99 | 274.40 | 2.90 | 294.41 | 287.44 | 30.000 |
| 10 | gap | 1.84 | 158.54 | 2.37 | 145.95 | 145.51 | 10.039 |
| 10 | rope | 2.43 | 3.64 | 5.94 | 1.14 | 0.95 | 10.243 |
| 10 | piece | 1.19 | 0.86 | 3.88 | 0.48 | 0.50 | 10.039 |
| 100 | flat | 9663.19 | 18229.63 | 19.43 | 18255.21 | 19642.47 | 300.000 |
| 100 | gap | 1.65 | 13906.32 | 16.87 | 14149.06 | 13546.32 | 100.039 |
| 100 | rope | 3.10 | 9.37 | 10.16 | 6.96 | 8.29 | 102.023 |
| 100 | piece | 1.77 | 1.21 | 5.45 | 0.77 | 0.56 | 100.039 |

## 선택된 후보 P50/P95/P99

각 cell은 µs (P50 / P95 / P99)로, per-run nearest-rank의 seed별 중앙값이다.
| 환경 | MiB | Local | Distributed | Read | Undo | Redo |
|---|---:|---|---|---|---|---|
| Windows | 1 | 0.30 / 1.30 / 5.80 | 0.50 / 1.00 / 1.90 | 0.20 / 3.00 / 4.50 | 0.50 / 0.80 / 1.10 | 0.40 / 0.70 / 0.80 |
| Windows | 10 | 0.30 / 1.30 / 2.50 | 0.60 / 1.30 / 10.30 | 0.30 / 8.60 / 9.80 | 0.60 / 1.20 / 5.90 | 0.50 / 0.70 / 1.10 |
| Windows | 100 | 0.30 / 1.80 / 8.70 | 0.60 / 1.20 / 3.20 | 0.50 / 8.80 / 10.20 | 0.60 / 1.10 / 7.40 | 0.50 / 1.10 / 1.80 |
| Linux | 1 | 0.16 / 0.83 / 2.84 | 0.20 / 0.51 / 0.90 | 0.13 / 2.24 / 3.54 | 0.18 / 0.24 / 0.55 | 0.16 / 0.29 / 0.34 |
| Linux | 10 | 0.15 / 1.19 / 1.73 | 0.31 / 0.86 / 1.99 | 0.31 / 3.88 / 4.32 | 0.21 / 0.48 / 2.27 | 0.18 / 0.50 / 0.73 |
| Linux | 100 | 0.17 / 1.77 / 4.32 | 0.60 / 1.21 / 3.17 | 0.61 / 5.45 / 6.08 | 0.24 / 0.77 / 4.43 | 0.19 / 0.56 / 0.97 |


## 해석과 한계

- 100MiB에서 Windows Piece Table distributed edit P95 1.20µs, Rope 15.90µs, Flat 21,030.80µs, Gap 15,974.90µs. Linux Piece Table 1.21µs, Rope 9.37µs, Flat 18,229.63µs, Gap 13,906.32µs. Gap은 local edit에서 근소하게 더 빠르지만 분산 편집/Undo의 이동 비용으로 전체 선택 score가 높다.
- Piece Table의 100MiB peak 중앙값 Windows 100.056MiB/Linux 100.039MiB, 최종 조각 수 중앙값 237. Rope는 25,846 nodes(최대 관측 final depth 33), Windows 102.403MiB/Linux 102.023MiB. Flat Linux 300.000MiB peak는 std::string capacity의 transient 재할당 정책에 따른 실제 계측이며 Windows와 동일하다고 가정하지 않는다.
- Piece Table descriptor 탐색은 O(piece count), append-only add storage도 장기간 커질 수 있다. 수백 번 편집은 장시간 편집기 장수명/대량 분산 edit/query의 상한이 아니다. P13-02에서는 versioned TextDocument, line index, UTF-8 grapheme boundary, grouped/bounded undo 및 history/compaction 정책을 실제 correctness·메모리로 수용한다. 필요하면 indexed piece tree 등 별도 후보를 같은 trace로 평가한다.
- Init 및 각 후보 P50/P95/P99, raw samples, requested allocation counts, history·document live/peak는 결과 JSON에 있다. OS RSS, allocator overhead, grapheme/line index, syntax highlighting, search 등 제품 부하와 frame latency는 측정하지 않았다. 시간 결과는 CPU 관측이며 GPU 가속이나 전체 IDE FPS 향상을 뜻하지 않는다.

증거:
- [통합 판정](../benchmarks/results/phase13/2026-11-29/document-buffer-comparison-01/selection.json)
- [Windows 세부 지표](../benchmarks/results/phase13/2026-11-29/document-buffer-comparison-01/windows-final/matrix-summary.json)
- [Linux 세부 지표](../benchmarks/results/phase13/2026-11-29/document-buffer-comparison-01/linux-final/matrix-summary.json)
- [manifest 및 raw archive 해시](../benchmarks/results/phase13/2026-11-29/document-buffer-comparison-01/manifest.json)
