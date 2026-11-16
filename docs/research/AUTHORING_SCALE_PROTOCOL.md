# P2-12 목록 규모별 구간 계측 규약

등록일: **2026-11-16 · Asia/Seoul**. [기계 규약](../../fixtures/authoring-scale.json).
Builder·DSL AST·DSL AOT의 정확성을 먼저 확인하고 작은 headless 비용 pilot을 진행한다.
Hybrid를 포함한 네 경로 실행은 [별도 확장 규약](HYBRID_SCALE_PROTOCOL.md)의 `--include-hybrid`로 요청한다.
기존 기본 실행과 copy/shared scope 연구의 세 경로 규약은 유지한다.
SDK·경쟁 프레임워크는 OFF이고 전경 창을 사용하지 않는다. G2·최종 구조·일반 성능 순위는 판정하지 않는다.

## 입력과 구간

동적 목록의 같은 metric/button row를 **8·32·128개** 만든다. ID는 `item-i`, title은 `Item i`,
초기 값은 i다. viewport는 1440×900이며 마지막 ID의 실제 Increment button을 한 번 누른다.
initial → updated → idle의 3 frame에서 updated/idle의 마지막 값은 N, 다른 값은 그대로여야 한다.
root/title 포함 node는 2N+2, paint는 4N+3개다. 화면 아래의 row도 모두 생성·기록한다.
이는 가상화나 보이는 항목만의 rendering 실험이 아니다. 128개 row도 기존 DSL 위치/node 제한 안에 있다.

각 cycle마다 새 모델·view/Session을 생성한다. 다음 steady-clock wall 구간을 측정한다.

| 구간 | 포함하는 동작 |
|---|---|
| construct | N개 초기 입력 생성, 모델·view/Session 구성, AST이면 frontend 1회 |
| dispatch | 마지막 ID의 handle 조회·실제 callback, 모델 transaction copy·조회·갱신·검사·통지 |
| initial/updated/idle prepare | 아래 엔진별 준비 경계 |
| initial/updated/idle record | 준비한 결과에서 caller 소유 Frame 생성 |
| initial/updated/idle serialize | Frame의 JSON 문자열 변환·문자열 확보 |

Builder의 `prepare`는 description 생성·bounds 계산·retained reconcile이고, `record`는 node 복사와
paint 생성이다. DSL의 `prepare`는 AST/native 평가·bounds/node/paint 생성과 snapshot 설치까지이며,
`record`는 그 snapshot의 Frame 복사다. 이 때문에 **prepare 단독을 엔진 공통 layout 시간으로
비교하지 않는다**. 전체 frame 산출은 각 cycle의 prepare+record 합계로 비교한다.
`independent_layout_ms`는 계속 **null**이다. 합산은 표본마다 먼저 하고 그 뒤 중앙값을 구한다.
record는 stale/unprepared 모델을 거부하며 기존 `frame()`은 prepare→record의 동일 동작을 유지한다.

idle에서 Builder는 추가 rebuild 없이 기존 노드로 Frame을 만들고, DSL은 새 snapshot을 평가한다.
따라서 cycle당 Builder rebuild는 2회, 생성/종료 파괴는 각각 2N+2개, 종료 live0이어야 한다.
DSL은 AST frontend1/해석3 또는 AOT frontend0/native3이어야 한다. DSL의 retained 수치는 null이다.

각 구간은 순차적이고 중첩하지 않는다. teardown, fingerprint와 correctness 검사, 프로필 JSON/CSV
출력·파일 I/O는 별도이며 구간에 더하지 않는다. prepare/record 안의 allocator·복사·이전 snapshot
해제는 포함한다. 시간은 순수 CPU/GPU 시간이나 process 시작/최초 상호작용 지연이 아니다.

## 정확성과 반복

각 process 첫 cycle의 세 Frame 전체를 보존해 Python oracle과 대조한다. 모든 cycle은 세 Frame의
UTF-8 JSON bytes 길이·FNV-1a64와 node/paint 수, 실행 경로·rebuild/수명 카운터를 검사한다.
fingerprint는 오류 검사용이며 암호학적 출처 증명이 아니다. source/exe/원시 receipt SHA-256과
전체 witness를 함께 보존한다. 변경된 값·label·순서·좌표·색·누락된 paint가 있으면 실패다.

본 pilot은 size×mode 쌍을 3회차 반복하며 짝수 회차에 전체 쌍의 순서를 뒤집는다.
동시에 다른 측정 process를 돌리지 않는다. **27개 새 process**, 각 warmup3+sample10 cycle이다.
총351 cycle/1,053 frame 중 measured270 cycle/810 frame을 집계한다.
각 process의 measured10개로 min/median/max를 구하고, 그 process 중앙값3개를 별도로 집계한다.
270개 표본을 독립 process270개로 취급하지 않는다.

`--check`는 size×mode마다 warmup1+sample1, 새 process9개/18 cycle/54 frame의 정확성 검사다.
CTest에서는 이 검사만 실행하며 pilot과 구별한다. 한 회차의 check 통계를 성능 결론에 쓰지 않는다.
negative/nonfinite/bool 시간, 누락·중복·재정렬 cycle/process, 잘못된 실행 카운터·null 대체와
검사/pilot 혼용은 거부한다. source나 executable이 실행 중 바뀌어도 실패다.

```powershell
cmake -S . -B out/authoring-contract -DGUI_BUILD_CPP_BUILDER=ON -DGUI_BUILD_DECLARATIVE_DSL=ON -DGUI_BUILD_DSL_AOT=ON -DGUI_BUILD_COMPONENT_CHANGE=ON -DGUI_BUILD_DYNAMIC_LIST=ON
cmake --build out/authoring-contract --config Release --parallel 2
ctest --test-dir out/authoring-contract -C Release --output-on-failure --parallel 2
python tools/authoring_scale.py --build out/authoring-contract --check --output out/my-scale-check
python tools/authoring_scale.py --build out/authoring-contract --output out/my-scale-pilot
```

다른 PC 작업·OS/cache·CPU affinity를 통제하지 않는 로컬 pilot이다. 작은 값은 clock/allocator와
scheduler 영향을 받으며 process 간 분산을 보존한다. module/local component state·가상화·일반 layout,
실제 input·픽셀/GPU·memory/할당 수·통제 생산성은 범위 밖이다. scope 복사 등 의심 비용의 원인은
이 구간 시간만으로 확정하지 않는다. 결과를 보고 별도 원인 계측·동등한 전후 실험을 정한다.
