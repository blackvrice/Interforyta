# P2-06/12 Hybrid host local state 결과

실행일: **2026-11-16 · Asia/Seoul**. 구현 소스: `a79e534`.
Hybrid에 독립적인 native host local state를 추가했다. 세 후보의 **6경로·새 process6개·126 frame**에서
props·scope/key/count/generation·논리 통계·node/paint가 일치했다.
기존 기준/C1/동적 목록196 frame과 style 회귀17 frame까지 **총19 process·339 frame**을 보존했다.
전체 **CTest74개·Python257개**가 통과했다.
[규약·명령](HYBRID_LOCAL_STATE_PROTOCOL.md) · [출처 감사](../../benchmarks/results/authoring-prototypes/2026-11-16/hybrid-local-audit-01.json)

## 구현 경계와 공통 결과

Hybrid는 자체 transactional `View<LocalModel>` 안에서 domain props와 private typed cell vector를
분리한다. `(scope,key)`로 cell을 찾고 재정렬/prop 변경 시 유지하며 삭제·reset에서는 폐기/새 세대를
할당한다. 다른 후보의 state 저장/조정 알고리즘은 공유하지 않는다. 공통 domain DTO·입력·oracle/검사
host를 사용한다. C++ callback은 snapshot revision 외에도 scope/key/generation을 확인한다.

| 과제 | 확인한 결과 |
|---|---|
| 같은 key를 좌우에 표시 | 서로 독립된 counter, domain props 불변 |
| 별도 owner | 같은 scope/key라도 상태가 공유되지 않음 |
| reverse·title prop 변경 | count/generation 유지, 순서·표시만 변경 |
| 특정 scope/key reset | 해당 cell만 count0·새 generation, 다른 scope 유지 |
| 삭제/같은 key 재삽입·clear | 이전 cell 폐기, 새 count0·새 generation, 예전 event 거부 |
| render 없는 삭제/재삽입 | 이전 상태/handle이 새 cell에서 부활하지 않음 |
| 실패한 갱신·typed input | props/cell/generation과 prepared frame/current handle 보존 |
| 이동·종료·과거 Frame | 이동한 owner에 현재 handle 유지, 이동 원본/종료 접근 거부, Frame은 값 소유 |

정상21단계의 마지막 clear는 각 process에서 **created9/released9/live0**이다.
이 값은 논리적인 local instance 세대 수이며 실제 heap allocation/메모리/객체 사본 수가 아니다.
recording별 stale4·invalid update2를 확인해6개 실행 합계는24/12건이다.
[여섯 경로 요약](../../benchmarks/results/authoring-prototypes/2026-11-16/hybrid-local-state-01/summary.json) ·
[Hybrid 원시 기록](../../benchmarks/results/authoring-prototypes/2026-11-16/hybrid-local-state-01/hybrid/recording.json)

## 외부 스타일·상태 검증

[local_state.gstyle](../../prototypes/hybrid-cpp-style/local_state.gstyle)의 선택 metric8개로 배치를 지정한다.
필수 field가 없는 style, pitch0, 범위 밖 좌표는 교체 전에 거부해 state/style/frame을 유지했다.
유효 right x744→768·counter width400→420은 예전 handle/prepared frame을 무효화했지만 count/
generation/통계/props를 바꾸지 않았다. 다시 prepare한 geometry, 주석만 다른 동일 선언과 원본 복구,
과거 Frame 보존도 확인했다.

별도 Hybrid native 검사에서 중복 generation·음수 count·틀린 released/live accounting·cell 누락을
거부했다. count/generation overflow, props64개 제한, 잘못된 UTF-8 title도 확인했다.
공통 native 수명 검사6개와 Hybrid 추가 검사 내부 frame은126 frame에 중복 합산하지 않았다.

## 기존 실행 호환과 생성 입력

collector의 기존 기본 실행은5경로를 유지한다. `--include-hybrid`는 여섯 번째 경로를 필수로 요구한다.
현재 CMake는 Hybrid target이 있을 때 그 옵션을 등록한다. Hybrid의 `snapshot-style` 정책,
실제 native_frames21·style 읽기1회/성공1회/revision1과 DSL 카운터0을 검증했다.
DSL 카운터0은 style parser 실행이 없다는 뜻이 아니다.

입력 bytes가 같을 때 output timestamp가 바뀌지 않아 생성 명령이 반복되던 경로는 성공 stamp와
content를 분리했다. 전체 빌드 후 같은 Hybrid target을 다시 빌드해 domain/source header·두 stamp·
native object/exe의 SHA-256/mtime/bytes가 모두 그대로임을 확인했다. 빌드 성능 비교는 아니다.
[무변경 증거](../../benchmarks/results/authoring-prototypes/2026-11-16/hybrid-local-no-op-01.json) ·
[실제 재빌드 명령](../../benchmarks/results/authoring-prototypes/2026-11-16/hybrid-local-no-op-build-01.json)

## 회귀와 출처

| 과제 | 새 process | frame |
|---|---:|---:|
| local state21단계 × 6경로 | 6 | 126 |
| 기준17/C1 18/동적14단계 × 4경로 | 12 | 196 |
| 기존 style reload 회귀 | 1 | 17 |

Windows/MSVC19.44·Release·parallel2, SDK/경쟁 프레임워크 OFF이며 창을 열지 않았다.
고정 source manifest/commit과 실제 exe·명령·process stdout/recording/validation hash를 연결했다.
외부 style4개와 domain header3개를 보존했고 기존 사용자 로드맵 수정도 유지했다.
[전체 회귀](../../benchmarks/results/authoring-prototypes/2026-11-16/hybrid-local-contracts-01.json) ·
[구성](../../benchmarks/results/authoring-prototypes/2026-11-16/hybrid-local-configure-01.json) ·
[빌드](../../benchmarks/results/authoring-prototypes/2026-11-16/hybrid-local-build-01.json)

## 남은 범위와 현재 작업

고정 두 scope의 native host counter pilot이다. 범용 중첩 path·조건부 숨김/keep-alive·effect·async·
state migration·OS input/GPU는 후속이다. style preflight는 등록된 모양을 검사하며 임의 viewport/
큰 데이터 전체를 보증하지 않는다. 성능/작성성 우열이나 최종 제품 API는 선택하지 않았다.

[상세 로드맵](../ROADMAP_STATUS.md#p2-12)에 Hybrid 상태21단계를 **완료**로 표시했다.
다음은 **규모별 비용 비교에 Hybrid 추가(8/32/128) — 착수대기**다. 일반 수명/State/Layout/Rendering
대안과 통제 비용 근거가 남아 있으므로 P2-06/P2-12 전체와 G2/최종 Core는 계속 미완료다.
