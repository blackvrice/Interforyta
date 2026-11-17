# GraphicsUI 작업별 상세 현황

기준일: **2026-11-17 · Asia/Seoul**. [전체 로드맵](ROADMAP.md)과 함께 갱신한다.

현재 90개 작업은 **완료20 · 진행중11 · 미진행59**다. 완료는 각 행에 명시한 실험 범위의 완료다.
제품용 GraphicsUI Core·GPU UI·IME·접근성이 완성됐다는 뜻이 아니다.
진행중은 실제 구현 부족, 검증 부족, 비교 조건 부족, 사용자 환경 대기를 아래에서 구분한다.

<a id="current"></a>
## 현재 작업과 다음 작업

| 구분 | 작업 | 실제 상태 |
|---|---|---|
| ▶ 현재 개발 포커스 | [P2-12 후보 정확성·비용·변경 비교](#p2-12) | 상위 작업 진행중. 정확성·계수·값/구조 대안·비보존/보존 비용·메모리3회 pilot 완료, 중첩 규약/oracle·Builder native 완료·DSL/Hybrid 중첩·layout/대안·통제 비교 잔여 |
| 이번 요청에서 수행한 작업 | Builder 중첩 state/lifecycle 구현·검증 | **완료**.40checkpoint/76action·native Frame76·logical47/47/live0·실제 owner3 해제·전체 CTest106개/Python390개 통과 |
| 다음 구현 단위 | DSL AST 중첩 state/lifecycle 구현·검증(copy/shared) | **착수대기**. 독립 private state/schema·실제 AST 평가/현재 binding·전체 Frame/수명 대조 |
| 별도 환경 대기 | P1-12의 R3 idle 본 재측정 | PC 사용을 계속한다는 사용자 선택을 유지. 전경 유지 가능한 구간을 확보한 뒤 재개 |

`▶`는 우선 관리 중인 상위 작업을 표시한다. 개별 후속 구현의 착수 여부는 반드시 별도로 적는다.
작업을 시작·전환·완료할 때 이 표와 로드맵의 포커스 행을 함께 갱신한다.

## 진행중11개 — 끝난 부분과 미완료 이유

<a id="p1-08"></a>
### P1-08 변경·버그 수정·재사용 계측

- **끝난 부분:** 네 경쟁 대상의 M1 변경과 D1 주입 오류 검출/복구를 실행했다. M1의 사전 시작/종료·실패 시도와 D1 build/검사 기록이 있다.
- **완료하지 못한 이유:** D1은 오류 위치와 답을 알고 진행했다. 기록한 자동 cycle 경과는 사람이 원인을 찾는 TTD가 아니다. 동일 조건의 blind 진단·반복 변경 trial이 없다.
- **남은 작업:** 새 변경/오류 과제를 먼저 등록하고, 원인을 알려주지 않는 진단 절차·시작/종료 기준·실패 판정을 정한다. 순서 교차·반복 실행과 수정 파일 수/build/preview 지표를 모은다.
- **완료 판정:** 사전 등록 과제의 원시 시간·시도·diff·완료 검사와 반복 결과가 연결되고, TTM/TTD/자동 실행 시간을 구분한 비교 보고서가 있어야 한다.
- **지금 가능한 일:** 새 과제와 계측 도구 설계. 사람의 실제 진단·참여가 필요한 부분은 별도로 모집/실행해야 한다.
- **근거:** [M1](research/M1_REPORT.md), [D1](research/DEBUG_BINDING_REPORT.md), [G1 결측](research/PHASE1_REPORT.md).

<a id="p1-09"></a>
### P1-09 코드 복잡도·진단 품질 비교

- **끝난 부분:** 실제 후보/경쟁 구현과 M1 diff, Slint compiler 오류 사례, D1 검출/복구 자료를 확보했다.
- **완료하지 못한 이유:** 실제 코드가 있다는 것만으로 복잡도 비교가 끝나지는 않는다. generated/vendor 제외 범위, 같은 기능의 수동 작성량·개념 수·진단 품질을 통일한 최종 비교가 없다.
- **남은 작업:** 동일 기준선에서 수동/생성/외부 코드를 분리해 통계와 재사용 경계를 정리한다. 오류 메시지가 가리키는 위치·수정 가능성·추가 학습 부담을 같은 과제로 기록한다.
- **완료 판정:** source 범위와 재현 명령이 있는 비교표, 진단 원문/수정 근거, 한계 보고서가 있어야 한다. LOC 하나만으로 우열을 내리지 않는다.
- **지금 가능한 일:** 소스 범위 분류·정적 통계·진단 자료 정리. 전경 유지가 필요 없다.
- **근거:** [M1의 diff·진단 한계](research/M1_REPORT.md), [D1 진단 범위](research/DEBUG_BINDING_REPORT.md), [공정성 규약](research/07-FAIRNESS-AND-MEASUREMENT.md).

<a id="p1-10"></a>
### P1-10 AI·사람군과 순서 편향 통제

- **끝난 부분:** 단일 AI 실행의 과제/시도/순서·실패 기록과 해석 한계를 남겼다. 반복·warmup·공정성 규약도 있다.
- **완료하지 못한 이유:** 실제 사람군과 독립된 여러 실행자가 없다. 고정 순서 n=1 자료로 학습 효과·순서 효과·실행자 차이를 분리할 수 없다.
- **남은 작업:** 참여군·경험 수준·도구/모델/프롬프트 조건과 과제 배정/순서를 등록하고 교차·반복 trial을 수행한다. 사람군 미실행을 AI 결과로 대체하지 않는다.
- **완료 판정:** 등록한 군/순서/반복의 실제 기록이 있고, 누락·실패·경험 차이를 포함한 분석이 있어야 한다.
- **지금 가능한 일:** 실험 설계와 기록 도구. 실제 사람군 결과는 참여자가 있어야 확보할 수 있다.
- **근거:** [공정성 규약](research/07-FAIRNESS-AND-MEASUREMENT.md), [M1](research/M1_REPORT.md), [G1](research/PHASE1_REPORT.md).

<a id="p1-11"></a>
### P1-11 시작·생성·배치·상태 구간 계측

- **끝난 부분:** R1 새 process40개의 시작→상태 관찰 자료와 R4의 100/1k/10k 생성·배치·갱신·제거 관찰을 확보했다.
- **완료하지 못한 이유:** 시작 marker나 request→RGB 시간에는 host·adapter·관찰·렌더 준비 비용이 섞인다. 이를 순수 생성/layout/state 비용이나 실제 첫 표시/상호작용 시간으로 쓸 수 없다. 표시 경로의 구간 확정도 남았다.
- **남은 작업:** 각 구간의 시작/종료 지점을 명시하고 대상별 지원/미지원 관찰을 대응시킨다. 실제 표시 경로와 화면 밖 경로를 나누어 pilot·반복 검증한다.
- **완료 판정:** 등록된 구간별 raw sample·warmup·정확성·경로/환경 정보와 재계산 가능한 통계가 있어야 한다. 다른 범위의 시간을 같은 지표로 합치지 않는다.
- **지금 가능한 일:** 계측 경계/도구 보강과 화면 밖 검증. 실제 창 표시 검증은 별도 desktop 구간이 필요하다.
- **근거:** [R1](research/RUNTIME_STARTUP_REPORT.md), [R4](research/RUNTIME_COMPONENTS_REPORT.md), [R4 규약](research/RUNTIME_COMPONENTS_PROTOCOL.md).

<a id="p1-12"></a>
### P1-12 목록·animation·idle 측정

- **끝난 부분:** R2의 10k/100k 목록 요청36,000개와 native/custom bounded row 구분을 검증했다. R3 idle 계측 구현과 pilot-06의12개 window 검증도 끝났다.
- **완료하지 못한 이유:** R3 본 실행은 전경 이탈·중간 종료·gate timeout으로 실패해 세 회차를 갖춘 조합이0개다. 사용자가 PC 사용을 계속하기로 하여 재측정을 보류했다. 연속 animation/스크롤 ANIM 과제도 남았다.
- **남은 작업:** 전경 유지 가능한 구간에서 새 pilot을 통과하고 새 ID로12-process/36-window 본 실행을 한다. 이후 별도 ANIM 과제의 경로·pacing·검사/통계 기준을 고정하고 실행한다.
- **완료 판정:** 전체 상태·관찰 시간·정상 종료가 검증된 본 자료와 목록/ANIM/idle 각각의 통계·지원 차이·결측 사유가 있어야 한다. 과거 부분 성공을 모아 본 실행 완료로 만들지 않는다.
- **환경 대기:** R3에는 약20분의 전경 유지 구간이 필요하다. 현재 그 구간을 자동 확보하거나 다른 앱을 제어하지 않는다. ANIM 설계·코드는 별도로 진행 가능하다.
- **근거:** [R2](research/RUNTIME_LIST_REPORT.md), [R3 실패·재개 조건](research/RUNTIME_IDLE_REPORT.md).

<a id="p1-13"></a>
### P1-13 CPU·GPU·메모리·draw/upload·표시 지연

- **끝난 부분:** R3 CPU/메모리 계측과 R4 process CPU/private memory/working set 기록이 있다. ImGui/RmlUi OpenGL 경로의 GPU query·draw/texture upload와 지원 상태를 연결했다.
- **완료하지 못한 이유:** 네 대상 모두 같은 GPU/표시 경로를 쓰지 않는다. 소프트웨어 경로의 미지원 GPU 값, 실제 input-to-display·driver 내부 전송량 등은 확보하지 못했다. 기존 값을 실제 표시 지연으로 해석할 수 없다.
- **남은 작업:** 대상·backend·구간별 지표 지원표를 확정하고 실제 표시 경로의 계측/외부 관찰 방법을 준비한다. GPU query 범위와 observer 비용을 확인하고 필수 결측을 해결한다.
- **완료 판정:** 같은 의미의 지표만 비교하며 raw query/지원 상태/환경과 결과가 연결돼야 한다. 미지원은 null과 이유로 유지하고, 필수 결측은 해결되기 전 완료로 바꾸지 않는다.
- **지금 가능한 일:** 지원표·계측 경계·화면 밖 회귀. 실제 표시/입력 지연은 해당 장비·desktop 관찰이 필요하다.
- **근거:** [R3 지표 한계](research/RUNTIME_IDLE_REPORT.md), [R4 GPU·upload·반복 결과](research/RUNTIME_COMPONENTS_REPORT.md).

<a id="p1-14"></a>
### P1-14 반복 실행·통계 자동 집계

- **끝난 부분:** R1/R2 반복과 warmup 제외·분위수·분산 집계가 있다. R4 새 process36개와552개 집계의 오프라인 재계산·해시 대조도 검증했다.
- **완료하지 못한 이유:** 통계 도구가 완성된 구간과 전체 실험 완료는 다르다. R3 본 실행, ANIM, 표시/입력 등 남은 과제는 유효 반복 자료가 부족하다. 경로·부하가 다른 자료를 하나의 순위로 합칠 수 없다.
- **남은 작업:** 미완료 workload별 반복 계획·환경/VSYNC/cap 기록을 고정하고 유효 표본을 수집한다. 실패·제외 근거를 보존하고 process별/전체 통계를 다시 대조한다.
- **완료 판정:** 대상 workload의 계획된 반복 coverage와 검증된 통계·원시 자료가 일치해야 한다. 실패/결측을 숨기거나 n=3을 요청 표본 수와 혼동하지 않는다.
- **지금 가능한 일:** 집계·coverage 도구와 보관 자료 검증. 새 자료 수집은 각 workload의 환경 조건에 따른다.
- **근거:** [R2 통계](research/RUNTIME_LIST_REPORT.md), [R4 반복·오프라인 대조](research/RUNTIME_COMPONENTS_REPORT.md), [R3](research/RUNTIME_IDLE_REPORT.md).

<a id="p1-15"></a>
### P1-15 비교 결과·설계 가설 종합

- **끝난 부분:** Phase1 종합 보고서로 G1 내부 검토를 통과했다. 기능·변경·runtime 자료와 제한을 연결하고 Phase2에서 검증할 가설을 적었다.
- **완료하지 못한 이유:** G1은 미측정의 구체적인 사유가 있어도 독립 후보 실험을 시작할 수 있다는 판정이다. 생산성·표시 성능의 결측까지 해결한 최종 비교 보고서나 순위가 아니다.
- **남은 작업:** P1-08~14의 남은 실험/결측 결과를 종합표에 반영하고 비교 가능한 구간과 제외 범위를 확정한다. 가설별 지지/반례와 다음 설계 결정을 연결한다.
- **완료 판정:** 최신 근거·기능/경로 차이·결측·불확실성을 연결한 비교 결론이 있어야 한다. G1 통과를 개별 미완료 과제나 최종 아키텍처 선정으로 확대하지 않는다.
- **지금 가능한 일:** 현 근거/결측 표 정리와 가설 갱신. 최종 종합은 남은 측정 자료에 의존한다.
- **근거:** [Phase1 검토·G1 범위](research/PHASE1_REPORT.md).

<a id="p2-06"></a>
### P2-06 retained/immediate와 component 상태·수명

- **끝난 부분:** 세 후보의 동적 목록14단계×4경로와 native host local state21단계×6경로를 검증했다. 재정렬·reset·삭제/재삽입·종료와 중간 render 없는 삭제/재삽입을 다뤘다.
- **완료하지 못한 이유:** local state는 현재 세 후보의 고정 두 scope native host 실험이다. 임의 component 내부의 자동 상태, 중첩 path·숨김 유지/폐기·일반 수명 계약과 비용 비교가 아직 확정되지 않았다.
- **남은 작업:** 중첩 component path/stable key, 조건부 숨김·재등장, 상태 초기화/폐기 정책을 고정해 후보별로 검증한다. retained/immediate가 같은 정확성을 유지하는지와 수명/복사 비용을 구분한다.
- **완료 판정:** 등록한 공통 lifecycle/state 과제와 부정 검사·상태 유지/폐기·event 소유권·비용 근거가 있어야 한다. 일반 문법/제품 API는 별도 선택이다.
- **지금 가능한 일:** 전경 없이 native 과제·구현·회귀 검사 가능.
- **근거:** [동적 목록](research/AUTHORING_DYNAMIC_LIST_REPORT.md), [local state](research/AUTHORING_LOCAL_STATE_REPORT.md), [scope 경계](research/DSL_SCOPE_BOUNDARY_REPORT.md).

<a id="p2-11"></a>
### P2-11 Mock→SDK adapter→geometry/text

- **끝난 부분:** 안정 SDK snapshot의 public API로 D3D12 hardware/WARP/validation quad·scissor4,096 pixel과 fence/readback·자원 해제 후 count0을 검증했다.
- **완료하지 못한 이유:** 고정 quad probe는 UI renderer가 아니다. 실제 UI geometry/text/texture atlas의 연결, painter order·일반 resource 수명·표시/복구 경로는 남아 있다.
- **남은 작업:** UI command→geometry adapter의 최소 실험, glyph/texture 경로와 readback 기준, 제출 중 자원 해제/resize/실패 복구를 단계별로 검증한다. 실제 미지원 API/플랫폼은 명시한다.
- **완료 판정:** public API만 사용한 geometry/text의 정확성·동기화·소유권과 지원/미지원 범위가 증거로 연결돼야 한다. 제품 GPU renderer 완성은 Phase5에서 별도로 판정한다.
- **지금 가능한 일:** 원본 SDK를 변경하지 않는 별도 snapshot 기반 adapter 설계/실험. GPU 검증은 해당 장비·backend가 필요하다.
- **근거:** [SDK 계약](GRAPHICSSDK_CONTRACT.md), [검증한 호환 범위](GRAPHICSSDK_COMPATIBILITY.md), [Phase0 실행 근거](research/PHASE0_REPORT.md).

<a id="p2-12"></a>
### ▶ P2-12 후보 정확성·비용·변경 비교 — 현재 개발 포커스

- **끝난 부분:** 기준/local host·규모/계수·모델 대안·비용/메모리 반복, 일반 중첩 규약/oracle·도메인 입력을 검증했다. 이번에는 Builder 독립 native 중첩 state/lifecycle이40checkpoint/76action·전체76Frame에서 일치했다. 논리47/47/live0, 실제 owner3 해제·과거 Frame 불변과 기존6경로126Frame 회귀를 확인했다. 최신 전체 회귀는 CTest106개/Python390개다.
- **완료하지 못한 이유:** 새 중첩 native는 Builder1경로만 완료했다. DSL AST/AOT copy/shared4경로와 Hybrid1경로의 독립 구현·실제 평가/prepare·Frame/owner 수명 대조가 없다. 순수 layout·일반 engine 대안·통제 작성/진단 비교도 남아 기본 정책/G2를 판정하지 않는다.
- **이번 수행 — 완료:** Builder `State<Model>`의 structured path cells와 성공 commit reconciliation, weak owner/generation/visibility lease를 실제 `View::Handle.send`·typed callback에 연결했다. prepare98/실제 rebuild43과 checkpoint Frame76을 구분했다. callback22 중20성공·bool/overflow2거부, native View instance92/92/live0·owner witness3 만료를 검증했다. 한/두 commit·reparent/retype/remount·rollback·move/recreate와 제한/overflow 검사를 통과했다. 논리/화면 instance 수를 heap bytes로 취급하지 않는다.

| 하위 작업 | 상태 | 완료/미완료 이유 |
|---|---|---|
| 세 후보 기준17단계 | 완료 | 전체 node/paint·값·순서 대조 |
| 세 후보 C1 18단계 | 완료 | callback·반응형·오류 복구·수명과 Settings9 frame 불변 |
| 세 후보 동적 목록14단계 | 완료 | 삽입/삭제/같은 ID 재삽입·clear·과거 event 거부 |
| 세 후보 host local state21단계 | 완료 | 두 scope/key별 count/generation·props·논리 통계·전체 화면6경로 대조 |
| 규모별 비용 비교에 Hybrid 추가 | 완료 | 네 경로8/32/128·36 process/1,404 frame·구간 통계/CSV 검증 |
| 모델 transaction 복사 계수 | 완료 | 네 경로counts/control24 process·168 frame·copy39·부분 변경 rollback·빌드 분리 검증 |
| Hybrid 입력 사전 검사 대안 | 완료 | 전후12 process/84 frame·typed copy1→0·정상/거부·수명·기본 target 분리 검증 |
| 정상 모델 복사 축소 대안 | 완료 | whole/shared12 process/96 frame·행N→1/포인터 목록N·불변 root/rollback·수명 |
| 공유 행 모델 구조 변경 | 완료 | 전후12 process/252 trace frame·fresh/참조 계수·history/identity·해제·rollback·수명 |
| 전체/공유 모델 비용 비교 | 완료 | counter-free36 process/2,340 frame·sample360 cycle·생성/갱신/frame/해제 구간·통계/CSV 보존 |
| 공유 모델 보존 root 비용 | 완료 | 한도0/1/4·108 process/7,020 current frame·check replay540 frame·FIFO/capture/제거/해제·과거 화면/실제 수명 |
| 초기/보존 모델 메모리 계측 규약 | 완료 | requested-byte 범위·72조건/216process 계획·독립 데이터/수지14검사의 규약/합성 검증 단계 |
| native 할당 관측자·수지 검증 probe | 완료(저수준) | 3process/66canary·양성27/기대fault39·실제 이벤트/수지·링크 분리. 모델 연결은 아래 gate로 분리 |
| 모델 메모리 probe 연결·정확성 검증 | 완료 | 72조건144process·현재360/과거540 Frame·reference360·실제 요청/최종0 수지·관측/control 링크 분리 |
| 초기/보존 모델 메모리 pilot | 완료 | 72조건×3회216process·수치/event/profile72조건 일치·최종0 수지·원시/집계 CSV 보존 |
| 일반 중첩 state/lifecycle 공통 규약 | 완료(규약/oracle) | 40checkpoint/76action·reference Frame76·도메인 C++ 입력/14검사. 이후 native 증거는 아래 분리 |
| Builder 중첩 state/lifecycle 구현·검증 | 완료 | 독립 State/path·commit reconcile·실제 callback·40checkpoint/76Frame·logical47/47/live0·owner3 해제·과거 Frame 불변 |
| DSL AST 중첩 state/lifecycle(copy/shared) | 착수대기 — 다음 구현 | 두 실행 경로의 독립 private state/schema·실제 AST 평가/현재 binding·Frame/수명 대조가 없음 |
| DSL AOT 중첩 state/lifecycle(copy/shared) | 착수대기 | AST 이후 생성 renderer·action/schema에 독립 state를 연결하고 실제 compiled 경로·Frame/수명 대조 필요 |
| Hybrid 중첩 state/lifecycle | 착수대기 | 독립 typed path/state와 snapshot binding refresh·generation/수명·전체 기록 대조가 없음 |
| 일반 중첩 state/lifecycle | 진행중 | 규약/oracle·Builder1경로 native는 완료. DSL/Hybrid5경로와 일반 수명·대안 비교는 남음 |
| 통제된 작성/진단/비용 비교 | 진행중 | 고정 history의 요청 바이트3회 pilot은 있지만 다른 PC 작업/affinity/cache·일반 layout/engine 대안·생산성 trial은 통제되지 않음 |

- **다음 구현 단위 — 착수대기:** DSL AST copy/shared의 독립 private state/schema·commit reconciliation을 구현한다. 실제 interpreter 평가/현재 native binding과 연구 lease를 연결하고40checkpoint의 props/cells/journal·전체 Frame·rollback/owner 수명을 두 경로에서 대조한다. 입력 header에 기대 결과를 넣지 않는다.
- **그다음:** AOT copy/shared와 Hybrid를 독립 구현해 계획6경로456 checkpoint Frame과 실제 prepare/평가·수명을 비교한다. 현재 native는 Builder1경로76Frame이다. 범용 자동 state 문법·effect/async·pure layout·일반 engine 대안/통제 작성·진단은 별도 후속이다.
- **완료 판정:** native 증거를 후보별로 구분한다. CTest106개나 logical47/47 수지를 heap bytes/실제 GPU·상위 비교/G2 완료로 바꾸지 않는다.
- **지금 가능한 일:** 다음 DSL AST headless 구현과 상태/Frame/수명 검증은 전경 없이 진행할 수 있으며 아직 착수 전이다.
- **근거:** [이번 Builder 중첩 native](research/BUILDER_NESTED_STATE_REPORT.md), [이전 규약/oracle](research/AUTHORING_NESTED_STATE_REPORT.md), [중첩 규약](research/AUTHORING_NESTED_STATE_PROTOCOL.md), [기존 local state](research/AUTHORING_LOCAL_STATE_REPORT.md), [메모리3회 pilot](research/MODEL_MEMORY_PILOT_REPORT.md).

<a id="not-started"></a>
## 미진행59개 — 착수하지 않은 이유

각 작업의 고유한 구현 부족·다음 행동은 [로드맵의 사유 컬럼](ROADMAP.md)에 적었다. 공통 선행 조건은 다음과 같다.

| 작업 | 선행 조건과 현재 이유 |
|---|---|
| P1-07 | 최초 설치/학습/첫 구현의 사전 시간 기록이 없어 과거 TTFA/TTFI/TFC는 null. 새 초기 과제와 시작 기록으로 측정해야 함 |
| P2-07~10 | prototype의 현재 explicit update/고정 layout/paint recording은 있으나 각 State/Layout/Rendering/Platform 대안을 독립 비교하는 과제는 아직 착수 전 |
| P3-01~08 | G2 미판정. 같은 변경 과제·비용·플랫폼 지원 자료를 보강하기 전 최종 점수/민감도/gate/ADR/API 선택을 시작하지 않음 |
| P4-01~07 | G3의 제품 Core 설계 미확정. Research helper와 후보 엔진을 제품 Core로 간주하지 않음 |
| P5-01~07 | 선택된 Core/RenderCommand 계약이 없음. SDK quad probe는 제품 UI renderer·텍스트·복구 구현을 대신하지 않음 |
| P6-01~07 | 제품 Core와 선택된 layout/style/state 계약이 없음. 후보/경쟁 화면을 제품 컴포넌트 구현으로 계산하지 않음 |
| P7-01~06 | UTF-8 표시/검사 일부만 확보. 제품 text editing/shaping·OS IME·semantics/접근성 bridge 구현과 실제 장비 검증이 없음 |
| P8-01~06 | 제품 tree/binding/layout/render 계약과 이를 관찰하는 devtools가 없음. CLI 검사 도구를 제품 Inspector/Profiler로 세지 않음 |
| P9-01~06 | 제품 API·컴포넌트·플랫폼 품질 선행. 경쟁 Editor의 고정3-pane는 제품 docking/media/game 통합 데모가 아님 |
| P10-01~07 | 제품 baseline·안정 API·출시 범위가 없음. Research install/helper·SDK pin 정책은 제품 배포/성능/장시간 gate 완료를 뜻하지 않음 |

선행 gate 대기는 환경 오류나 사용자 승인 대기와 다르다. 독립 위험 실험은 진행할 수 있지만,
그것으로 아직 선택되지 않은 제품 설계의 전체 구현 상태를 바꾸지 않는다.

<a id="completed"></a>
## 완료20개 — 어디까지 완료인가

| 작업 | 완료 근거 | 포함하지 않는 범위 |
|---|---|---|
| P0-01~09 | 조사·보호 경계·fixture·계측 규약·SDK 제한 probe와 [G0 검토](research/PHASE0_REPORT.md) | 제품 UI/GPU·플랫폼 기능·최종 설계 승인 |
| P1-01~06 | 네 경쟁 대상 설치/공통 Settings·Dashboard·고정 Editor·시각 기준·M1 과제의 제한 범위 검증 | 전체 native 기능·OS IME/a11y·docking·생산성 순위·모든 runtime 측정 |
| P2-01~05 | 공통 headless 계약과 Builder/DSL/Hybrid 기준 과제, DSL AOT 제한 검증·진단·증분 계약 | 제품 Core·일반 local state·전체 State/Layout/Rendering 비교 |

완료한 작은 과제가 많아져도 상위 비교·제품 gate의 필수 근거가 부족하면 그 상위 작업은 계속 진행중이다.
한편 완료 범위 밖의 후속 기능 때문에 이미 통과한 고정 과제를 다시 미완료로 바꾸지는 않는다.

## 상태 갱신 규칙

1. 진행중 작업은 **끝난 부분 → 미완료 이유 → 다음 작업 → 완료 판정 → 환경/참여 조건 → 근거**를 함께 갱신한다.
2. `▶`는 현재 포커스1개에만 붙이고, 다음 구현의 착수/검증/완료 상태를 별도로 기록한다.
3. 새 보고서가 생기면 옛 보고서의 당시 상태를 덮어쓰지 않고 현재 현황에서 최신 근거로 연결한다.
4. 새 구현/실험 없이 상태 설명만 보완한 경우 검증 수나 완료 작업 수를 늘리지 않는다.
5. PC 전경이나 실제 참여/장비가 필요한 작업은 조건을 적고, 조건 충족 전 자동 실행하거나 완료 처리하지 않는다.
