# P2-12 Hybrid 규모별 구간 비교 규약

등록일: **2026-11-16 · Asia/Seoul**.
[기존 입력·구간](AUTHORING_SCALE_PROTOCOL.md)과 [확장 기계 규약](../../fixtures/authoring-hybrid-scale.json)을 함께 적용한다.
기존 `authoring-scale.json`과 기본 세 경로 실행은 유지한다. `--include-hybrid`는 Builder·DSL AST·DSL AOT·
Hybrid 네 경로를 모두 요구하며 누락된 실행 파일을 건너뛰지 않는다. SDK/경쟁 framework·전경 창은 사용하지 않는다.

## 동일 입력과 정확성

8/32/128개의 `item-i` metric/button row와 root/title을 생성한다. initial→마지막 ID 실제 callback→
updated→idle의 세 frame은 기존 oracle과 같아야 한다. 모든 row를 생성하며 viewport 밖도 포함한다.
process 첫 cycle의 전체3개 witness, 모든 cycle의 UTF-8 JSON 길이/FNV-1a64·node2N+2/paint4N+3개를 검사한다.
Hybrid는 기존 독립 `DynamicList`/transactional `View`를 사용하며 Builder/DSL의 layout/state 구현을 재사용하지 않는다.

네 실행 파일 모두 `--comparison`을 받으면 확장 규약 hash·execution_policy·allocation_bytes:null을 출력한다.
Builder는 retained, DSL 두 경로는 **shared-environment**, Hybrid는 snapshot-style이어야 한다.
다른 DSL 정책을 섞으면 실패한다. 기본 세 경로와 별도 scope 연구의 기존 profile 모양은 유지한다.

## 측정 경계와 지원 정보

| 항목 | 실제 범위·제한 |
|---|---|
| construct | N개 입력/모델/view 생성. AST는 frontend1회. Hybrid는 cycle마다 독립 Styles를 만들며 외부 파일 읽기·parse·등록 fixture preflight 포함 |
| dispatch | 마지막 ID handle 조회와 callback, transaction 모델 복사·검색·검사·갱신 포함. 순수 값 대입 시간이 아님 |
| prepare | Builder는 description/layout/reconcile. DSL/Hybrid는 평가·node/paint 생성·handler/snapshot 설치 포함 |
| record | Builder는 node 복사/paint 생성, DSL/Hybrid는 준비한 Frame 복사 |
| serialize | Frame JSON 문자열 생성만; process profile와 파일 I/O 제외 |
| idle | Builder는 rebuild 생략. DSL/Hybrid는 새 snapshot을 평가/구성 |
| 수명·노드 통계 | Builder rebuild2/created=destroyed=2N+2/live0. DSL/Hybrid의 해당 통계는 null이며 0으로 대체하지 않음 |
| 실행 통계 | AST frontend1/interpreted3, AOT frontend0/compiled3. Hybrid native_frames3·style revision1·읽기 시도/성공1을 실제 객체에서 확인 |
| 메모리·복사 | allocation_bytes와 independent_layout_ms는 null. peak memory·heap allocation·모델 transaction 사본 수·순수 layout 분리는 미계측 |

Hybrid도 모든 cycle에서 owner 해제 후 저장한 event가 거부돼야 한다. 준비된 snapshot 검증과 callback/
style 오류 복구는 기존 Hybrid 회귀에 포함한다. teardown·hash·정확성 검사는 시간 밖이다.
prepare/record 안의 allocator·문자열/컨테이너 복사·이전 snapshot 해제는 해당 시간에 포함한다.
**전체 frame 산출은 표본별 prepare+record 합계**로 집계하며 prepare만의 우열을 공통 layout 성능으로 해석하지 않는다.
construct에 든 style I/O 비용을 숨기거나 parser0으로 간주하지 않는다. shared style cache는 이번 대안이 아니다.

## 반복과 재현

3 sizes×4 modes의 쌍을3회 반복하고 짝수 회차 전체 순서를 뒤집는다. **새 process36개**를 순차 실행한다.
process마다 warmup3+sample10: 총468 cycle/1,404 frame 중 measured360 cycle/1,080 frame이다.
각 process의 measured10개 중앙값을 먼저 구하고, 그 중앙값3개의 min/median/max를 집계한다.
`--check`는 별도 새 process12개·24 cycle·72 frame이며 성능 통계와 섞지 않는다.

```powershell
cmake -S . -B out/authoring-contract -DGUI_BUILD_CPP_BUILDER=ON -DGUI_BUILD_HYBRID=ON -DGUI_BUILD_DECLARATIVE_DSL=ON -DGUI_BUILD_DSL_AOT=ON -DGUI_BUILD_DYNAMIC_LIST=ON -DGUI_DSL_USE_SHARED_SCOPES=ON
cmake --build out/authoring-contract --config Release --parallel 2
python tools/authoring_scale.py --build out/authoring-contract --include-hybrid --check --output out/hybrid-scale-check
python tools/authoring_scale.py --build out/authoring-contract --include-hybrid --output out/hybrid-scale-pilot
```

source manifest/commit·실제 command·exe/profile/receipt SHA-256과 재계산 통계를 보존한다.
다른 PC 작업·affinity/cache·CPU scheduler는 통제하지 않은 로컬 pilot이다. 전경은 필요하지 않다.
가상화·GPU/pixel·메모리/할당 우열·통제 작성성·최종 architecture/G2는 이 결과로 판정하지 않는다.
기존8/32/128 보고서의 DSL copy 구현과 이번 shared 구현의 수치를 같은 반복군으로 합치지 않는다.
