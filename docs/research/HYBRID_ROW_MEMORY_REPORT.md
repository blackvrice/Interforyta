# P2-12 모델 메모리 규약·합성 수지 검증 결과

실행일: **2026-11-17 · Asia/Seoul**. 구현 소스: `d0654e3`.
**초기/보존 모델 메모리 계측 규약을 완료**했다. 새 검증기14개를 포함한 전체 **CTest96개·Python332개**가
통과했다. 72개 조건과 후속216개 native process의 실행 순서를 등록했으며 **native 메모리 process는0개**다.
실제 할당 관측자/모델 메모리 probe는 미구현이다. `actual_memory_observed:false`, 메모리/시간 값은 null이다.
[전체 규약](HYBRID_ROW_MEMORY_PROTOCOL.md) · [기계 규약](../../fixtures/hybrid-row-memory.json) ·
[검증 원본](../../benchmarks/results/authoring-prototypes/2026-11-17/hybrid-memory-protocol-validation-01.json) ·
[출처 감사](../../benchmarks/results/authoring-prototypes/2026-11-17/hybrid-memory-protocol-audit-01.json)

## 이번에 고정한 내용

| 항목 | 결정 |
|---|---|
| 질문 | 동일 Model/input/validation/history의 초기 구성·staging·보존/제거 요청량과 live/peak |
| 지표 | 전용 new/delete 경로에서 관측할 C++ requested bytes. process/CRT heap 크기가 아님 |
| 포함 | 입력 버퍼·Whole Row vector/문자열·Shared Table/Row/control block·검증 임시 set·FIFO |
| 제외 | stack inline 저장소·관측자/출력·Style/View owner/Frame/handler·직접 malloc/OS·CRT rounding/metadata·GPU |
| 수지 | allocation ID별 원래 요청량으로 free를 연결, 각 이벤트의 live·transient peak 재계산, 최종 blocks/bytes0 |
| 조건 | 8/32/128×value/structure×보존0/1/4×short-ascii/long-utf8×whole/shared =72 |
| 후속 반복 | 새 process3회·process당1 cycle·짝수 회차 역순 =216개 계획. 이번에는 미실행 |
| 경계 | 입력 생성부터 owner→history 최종 해제까지. FIFO limit+1 순간 보존도 peak 포함 |
| 관측 영향 | 전용 native target에만 교체 allocator 연결. 기존 시간 target과 observer/자료를 분리 |

이 범위는 모델 연구다. 메모리 host는 기존 View owner를 생성하지 않는 isolated Model 경로를 계획하며,
그 결과를 UI 전체·제품 allocator의 메모리 점유량으로 해석하지 않는다. transaction은 기존 mutate의
copy→edit→validate→nothrow move 게시/임시 stage 소멸을 대응시켜 검증해야 한다.

로컬 MSVC STL에서 allocator의 전역 new 경로, 큰 vector의 추가 정렬 공간, make_shared의 control-block
객체 생성 경로를 확인했다. 따라서 vector capacity×sizeof나 pointer 수로 requested bytes를 대신할 수 없다.
객체와 control block이 같은 요청이면 한 블록이며 임의로 나누지 않는다. SSO 임계값도 고정하지 않는다.
이 소스 검토는 실제 hook coverage의 증명이 아니며 후속 native canary가 필요하다.
[로컬 STL 위치·버전·해시·참조 행](../../benchmarks/results/authoring-prototypes/2026-11-17/hybrid-memory-protocol-local-stl-01.json)

## 합성 검증의 실제 범위

[검증기](../../tools/hybrid_row_memory.py)는 operation 순서·타입과 allocation ID/family/alignment를 검사하고,
원시 이벤트로 할당/해제 누계·구간 진입 live·구간/session peak·블록 수를 다시 계산한다. optional sized-delete
인자가 있더라도 해제 바이트는 원래 ledger의 요청량에서 가져온다. 요청0인 블록도 최종 해제 전까지 live다.

등록 canary는 **64 요청→32 추가→64 해제→owner 종료→history32 해제**로 합성 peak96을 확인했다.
이는 실제 모델의64/32 byte를 측정했다는 뜻이 아니다. 같은 ledger의 double free·누락 free·가짜 peak·
bool 통계 네 변형을 거부했다. CLI는 synthetic-contract origin만 허용하며 native 실측 origin을 받지 않는다.

14개 unit은72개 조건/216개 계획 순서·독립 short/long 데이터·FIFO의 필요한 capture/evict만 존재함을
확인한다. 추가로 transient peak/진입 baseline·다른 구간에서의 해제·요청0·네 allocation family·단조 ID·
double free/최종 누락·alignment/비정수/overflow·잘못된 통계와 출력 덮어쓰기 방지를 검증했다.
직접 native hook의 alignment/실패/new-handler 동작을 검증한 테스트는 아니다.

## native 단계가 남은 이유와 완료 기준

현재 전역 new/delete 교체·고정 pointer registry/event buffer·실제 allocation profile 실행 파일이 없다.
따라서 SSO/heap 문자열·Row/Table/control-block의 실제 요청 바이트와 최종 수지는 아직 관측하지 않았다.
후속 단계의 완료 기준을 다음처럼 나눴다.

1. **관측자/수지 probe — 착수대기:** scalar/array/aligned/nothrow·sized/unsized delete 호환, 중복 계수 방지,
   zero-size/alignment/failure/new-handler·pointer reuse·재진입/thread/관측 밖 free·capacity/final balance canary 통과.
2. **모델 연결 정확성 — 미착수:** input·문자열 이동·기존 Model/History의 실제 도달 확인. 현재/과거 데이터·전체
   Frame·owner 종료/해제 동등성을 별도 correctness/control로 검증. probe/관측자 메모리의 제외 범위를 확인.
3. **메모리 pilot — 착수대기:** 위 gate 뒤 source/compiler/fixture/exe/명령/coverage receipt와 전체 이벤트를
   연결해72조건×3process를 실행. 수지를 다시 계산하고 각 회차 일치/차이를 보존. native timing은 순위에 사용하지 않음.

이 규약/합성 검증 완료와 native 구현/실측 완료를 로드맵에 별도 표시했다. 실제 메모리·순수 layout·일반
중첩 수명·State/Layout/Rendering 및 통제 작성/진단 비교가 남아 **P2-12/G2는 계속 진행중**이다.
[상세 상태](../ROADMAP_STATUS.md#p2-12) · [전체 로드맵](../ROADMAP.md)

## 재현 근거

MSVC19.44.35228.0·Windows x64·Release 빌드와 전체 회귀를 실행했다. SDK/경쟁 framework OFF, 전경 창을
사용하지 않았다. source manifest/commit·실제 도구·fixture/compiler 파일과 출력 SHA-256을 연결했다.
protocol validation JSON을 재생성해 비교했고 합성 ledger의 모든 값/실행 계획을 다시 검사했다.
[구성](../../benchmarks/results/authoring-prototypes/2026-11-17/hybrid-memory-protocol-configure-01.json) ·
[빌드](../../benchmarks/results/authoring-prototypes/2026-11-17/hybrid-memory-protocol-build-01.json) ·
[전체 회귀](../../benchmarks/results/authoring-prototypes/2026-11-17/hybrid-memory-protocol-contracts-01.json) ·
[규약 검증 실행](../../benchmarks/results/authoring-prototypes/2026-11-17/hybrid-memory-protocol-validation-controller-01.json)

```powershell
python tests/test_hybrid_row_memory.py
python tools/hybrid_row_memory.py --output out/memory-protocol-validation.json
```

출력은 덮어쓰지 않는다. 기존 [시간 비용 결과](HYBRID_ROW_HISTORY_REPORT.md)는 별도 반복군으로 보존했다.
이번216개 계획이나 합성 canary 숫자를 native 메모리 결과·절감률로 합치지 않는다.
