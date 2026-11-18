# P2-06 retained/immediate 컴포넌트 상태·수명 비교 결과

2026-11-18에 retained와 immediate의 구조를 동일한 상태·구독·비동기 효과 계약에 연결했다. 이전 Builder·DSL·Hybrid 중첩 6경로의 456개 프레임에 이어, 이번에는 32·128·512개 카드에서 같은 17개 구조 이벤트를 실행했다. 독립 Python 모델로 상태·세대·프레임 순서·가시성·구독을 대조했다. 32개 카드 조건의 프레임 원문과 전체 조건의 프레임 지문이 일치했다. [검증 규약](LIFECYCLE_STUDY_PROTOCOL.md) · [이전 작성 후보 검증](NESTED_STATE_COMPARISON_REPORT.md)

## 상태·구독·비동기 효과

- 형식과 키를 포함한 부모 경로로 컴포넌트를 식별했다. 순서·속성·가시성 변경에서 기존 상태와 구독을 보존했다. 제거 후 재삽입, 형식 변경, 부모 이동은 해당 경로의 새 세대를 만들었다. 512개 카드에서 각 구조는 사이클 동안 1,294개 상태를 만들고 모두 해제했다.
- 중복 형식·키, 범위를 벗어난 선언, 다른 소유자·이전 revision의 스테이지를 거부했다. 유효한 삽입의 스테이징 뒤 실패를 주입했을 때 프레임과 구독을 보존했다. 재시도는 기준 프레임과 예정된 세대 번호에 도달했다. 이전에 캡처한 프레임은 소유자 변경 이후에도 같은 값을 유지했다.
- 실제 작업자 스레드의 완료를 FIFO로 적용했다. 교체된 효과의 stop token이 작업자에게 전달됐고, 중복 완료·이전 세대·다른 소유자·잘못된 값을 거부했다. 숨김 상태의 효과는 정상 완료됐고, 제거된 상태의 stop 콜백은 구독이 정리된 새 프레임을 읽었다. 큐는 32개 포화 뒤 회복했고, 명시 종료와 자동 소멸 모두 활성 구독과 효과를 해제하고 늦은 게시를 거부했다.

## 구조 변경 비용

계수 6개와 비계측 18개 독립 프로세스를 실행했다. 비계측 프로세스에서 워밍업 2회 뒤 5회씩 수행해 1,530개 이벤트와 **4,500개 구간 표본**을 기록했다. 유효하지 않은 선언은 커밋 전에 거부하므로 해당 커밋 구간은 수집 대상에서 빠진다. 표는 512개 카드에서 각 프로세스 중앙값 3개의 중앙값이며 시간 단위는 µs다. [300개 집계와 실행 간 범위](../../benchmarks/results/authoring-prototypes/2026-11-18/lifecycle-study-01/phase_stats.csv)

| 이벤트 | 새 구조 수 retained / immediate | 구조 준비 retained / immediate | 상태 반영 retained / immediate | 프레임 작성 retained / immediate |
|---|---:|---:|---:|---:|
| 최초 마운트 | 1,029 / 1,029 | 117.7 / 115.8 | 332.7 / 315.1 | 98.4 / 91.4 |
| 구조 변경 없음 | 0 / 1,029 | 64.1 / 127.4 | 261.8 / 281.5 | 87.3 / 85.4 |
| 카드 속성 변경 | 3 / 1,029 | 63.3 / 93.4 | 243.6 / 275.2 | 89.4 / 79.8 |
| 그룹 내 재정렬 | 2 / 1,031 | 76.1 / 92.7 | 236.0 / 260.7 | 88.0 / 81.0 |
| 다른 부모로 이동 | 5 / 1,031 | 75.3 / 101.4 | 247.4 / 269.9 | 88.5 / 82.9 |

retained의 재사용은 구조 준비에서 효과가 컸다. 두 방식 모두 전체 선언을 검증하고 상태 레지스트리와 프레임을 순회하므로 이 순회의 비용도 함께 관찰됐다. 값은 단일 Windows/MSVC Release의 헤드리스 결과다. 제품 Core 적용, 전체 렌더 비용, 실제 사용자 지연, 최종 구조 선택은 후속 과제다.

## 재현과 근거

전체 Release CTest 133개와 Python 430개가 통과했다. Release 전처리 정의에서 계수와 비계측 바이너리의 분리를 확인했다. [실행 요약](../../benchmarks/results/authoring-prototypes/2026-11-18/lifecycle-study-01/summary.json) · [전체 회귀 원문](../../benchmarks/results/authoring-prototypes/2026-11-18/lifecycle-study-contracts-01.json) · [SHA-256 감사](../../benchmarks/results/authoring-prototypes/2026-11-18/lifecycle-study-audit-01.json)

```powershell
cmake -S . -B out/lifecycle-review -G "Visual Studio 17 2022" -A x64 -DBUILD_TESTING=ON -DGUI_BUILD_LIFECYCLE_STUDY=ON
cmake --build out/lifecycle-review --config Release --target gui_lifecycle_counts gui_lifecycle_timing
ctest --test-dir out/lifecycle-review -C Release -R '^lifecycle_native_contracts$' --output-on-failure
```
