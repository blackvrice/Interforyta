**2026-11-23 G2 CONDITIONAL 및 Phase 3 독립 검증** · A~C를 재검증하고 마크업·혼합 경로 300프레임을 비교했다. 민감도 31개 시나리오의 순위는 결측이다.
[G2 판정](../../docs/research/G2_REVIEW.md) · [Phase 3 평가](../../docs/research/PHASE3_ASSESSMENT.md) · [감사와 해시](phase3/2026-11-23/review-01/audit.json)

**2026-11-23 P1-13 D3D12 메모리 예산 검증** · 하드웨어와 WARP 대조·계측 12프로세스에서 세그먼트 조회 60개와 동일 픽셀 결과를 검증했다.
[결과](../../docs/research/D3D12_MEMORY_BUDGET_REPORT.md) · [원자료 요약](runtime-memory-budget/2026-11-23/budget-01/summary.json)

**2026-11-23 P1-14 격리 데스크톱 통계 통합** · GDI와 입력→GDI 보관본을 별도 파일럿으로 재검증했다. 전체 프로세스 기록은 320개다.
[결과](../../docs/research/RUNTIME_COVERAGE_REPORT.md#격리-데스크톱-반복-집계) · [요약과 해시](runtime-coverage/2026-11-23/coverage-preview-01/summary.json) · [격리 반복 통계](runtime-coverage/2026-11-23/coverage-preview-01/preview-repeat-statistics.csv)

**2026-11-23 P1-13 격리 데스크톱 입력→GDI 검증** · 새 프로세스 12개·단계 전환 36개에서 앱 내부 입력 경계를 확인했다. 실제 입력→표시는 결측이다.
[보고서](../../docs/research/RUNTIME_PREVIEW_INPUT_REPORT.md) · [원자료 요약](runtime-preview/2026-11-23/isolated-input-gdi-01/summary.json)

**2026-11-23 P1-11 격리 데스크톱 GDI 검증** · 새 프로세스 12개와 GDI 완료 48개를 검증했다. 실제 표시 장치의 시간은 결측이다.
[보고서](../../docs/research/RUNTIME_PREVIEW_GDI_REPORT.md) · [원자료 요약](runtime-preview/2026-11-23/isolated-gdi-01/summary.json)

**2026-11-23 P1-07 캐시 기반 도구 체인 준비 검증** · 네 대상의 독립 Release 구성·빌드·실행과 `install-ready` 기록을 확인했다. 실제 작성 실험은 착수 전이다.
[검증 절차](../../docs/research/FIRST_IMPLEMENTATION_PROTOCOL.md#도구-체인-준비-검증) · [실행 요약과 CTest 원문](first-implementation/2026-11-23/readiness-01/summary.json)

**2026-11-23 P1-14 런타임 보관본 통합 검증** · 원자료 8개 보관본·296개 프로세스 기록과 CTest 140개·Python 494개를 검증했다.
[보고서](../../docs/research/RUNTIME_COVERAGE_REPORT.md) · [실행 범위](runtime-coverage/2026-11-23/coverage-01/coverage.csv) · [감사](runtime-coverage/2026-11-23/coverage-audit-01.json)

**2026-11-23 P1-13 화면 밖 계측 설정 비교** · 120개 프로세스·요청 5,280개, 96개 대응 차이와 CTest 139개·Python 483개를 검증했다.
[결과](../../docs/research/RUNTIME_OBSERVER_REPORT.md) · [요청별 원자료](runtime-components/2026-11-23/observer-01/requests.csv) · [감사](runtime-components/2026-11-23/observer-audit-01.json)

**2026-11-23 P1-12 화면 밖 연속 스크롤·애니메이션 검증** · 24개 새 프로세스, 준비 2,880개·측정 14,400개, CTest 138개·Python 474개 통과.
[결과](../../docs/research/RUNTIME_ANIMATION_REPORT.md) · [프레임별 원자료](runtime-list/2026-11-23/anim-01/frames.csv) · [감사](runtime-list/2026-11-23/anim-audit-01.json)

**2026-11-23 P1-11 화면 밖 단계별 계측 검증** · 네 대상의 새 프로세스 36개·요청 432개와 기존 모드 12개를 확인했다. CTest 137개·Python 466개 통과.
[결과](../../docs/research/RUNTIME_COMPONENT_PHASES_REPORT.md) · [요청별 원자료](runtime-components/2026-11-23/phases-01/requests.csv) · [감사](runtime-components/2026-11-23/phases-audit-01.json)

**2026-11-23 P1-10 참여군 운영 파일럿 검증** · 네 대상에서 8슬롯 통과와 실패 2건을 확인했다. 본 실험 실행은 0/96슬롯이다. CTest 136개·Python 457개 통과.
[운영 결과](../../docs/research/COHORT_TRIAL_PILOT_REPORT.md) · [파일럿 요약](authoring-prototypes/2026-11-23/cohort-operator-pilot-01/summary.json) · [회귀 감사](authoring-prototypes/2026-11-23/cohort-contract-audit-02.json)

**2026-11-18 P1-08 반복 변경·원인을 가린 자동 진단 완료** · 네 대상 × 네 라운드에서 동일 변경·오류 검출·복구와 원본 복귀를 검증했다. CTest 135개·Python 448개 통과.
[보고서](../../docs/research/REPEATED_CHANGE_REPORT.md) · [실행 요약](authoring-prototypes/2026-11-18/repeated-change-01/summary.json) · [감사](authoring-prototypes/2026-11-18/repeated-change-audit-01.json)

**2026-11-18 P1-09 코드 복잡도·진단 품질 비교 완료** · 네 구현의 공통 카드와 Latency 경로, M1 변경 diff, 실제 도구 진단·복구 8건과 이전 D1 오류 기록 4건을 검증했다. CTest 134개·Python 439개 통과.
[보고서](../../docs/research/COMPLEXITY_DIAGNOSTICS_REPORT.md) · [진단 원문 요약](authoring-prototypes/2026-11-18/complexity-diagnostics-01/summary.json) · [감사](authoring-prototypes/2026-11-18/complexity-diagnostics-audit-01.json)

**2026-11-18 P2-06 컴포넌트 상태·수명 연구 완료** · retained/immediate 두 구조의 자동 상태·구독·작업자 효과와 17개 구조 이벤트를 검증했다. 계수 6개·비계측 18개 프로세스의 CPU 구간 표본 4,500개, CTest 133개·Python 430개 통과.
[보고서](../../docs/research/LIFECYCLE_STUDY_REPORT.md) · [구간 집계 CSV](authoring-prototypes/2026-11-18/lifecycle-study-01/phase_stats.csv) · [감사와 원시 기록](authoring-prototypes/2026-11-18/lifecycle-study-audit-01.json)

**2026-11-18 P2-07 상태 모델 비교 연구 완료** · explicit update, observable, computed, signal/slot의 출력·구독·작업자 FIFO를 검증했다. 계수 12개·비계측 36개 프로세스, 2,700개 시간 표본, CTest 132개·Python 430개 통과.
[보고서](../../docs/research/STATE_MODEL_REPORT.md) · [집계 CSV](authoring-prototypes/2026-11-18/state-model-01/event_stats.csv) · [감사와 원시 기록](authoring-prototypes/2026-11-18/state-model-audit-01.json)

**2026-11-18 P2-11 GraphicsSDK 렌더러 어댑터 연구 완료** · D3D12 하드웨어·WARP·하드웨어 validation·WARP 복구의 25프레임에서 RGBA 픽셀 2,962,721개가 CPU 기준과 일치했다. 자원·pending 제출·validation 오류 0건. CTest 131개·Python 430개 통과.
[보고서](../../docs/research/SDK_RENDERER_REPORT.md) · [실행 기록과 SHA-256 감사](authoring-prototypes/2026-11-18/sdk-renderer-01/audit.json)

**2026-11-18 P2-10 플랫폼 입력·접근성 의미 구조 연구 완료** · 독립 실행 3회에서 공통 6개·Windows 7개 항목을 매번 통과했다. 실제 User32 포커스·캡처·UI Automation 조회, 재현 가능한 Win32 IME 메시지 경로와 Unicode 결과를 검증했다. CTest 127개·Python 430개 통과.
[보고서](../../docs/research/PLATFORM_INPUT_REPORT.md) · [원시 실행과 SHA-256 감사](authoring-prototypes/2026-11-18/platform-input-01/audit.json)

**2026-11-18 P2-09 렌더링 구조 연구 완료** · 네 렌더링 경로의 픽셀·순서·clip·배치·부분 갱신·복구 검증. 독립 픽셀 대조 128개 frame 및 비용 표본 3,024건. CTest 126개·Python 430개 통과.
[보고서](../../docs/research/RENDERING_STRUCTURE_REPORT.md) · [원시 실행 및 통계](authoring-prototypes/2026-11-18/render-structure-01/summary.json) · [감사](authoring-prototypes/2026-11-18/render-structure-audit-01.json)

**2026-11-18 P2-08 Flex 레이아웃 연구 완료** · Flex·양축 제약·DirectWrite·캐시 무효화 검증. 유리수 기준 516건과 전체 배치 204개 일치. 비계측 18개 process의 1,836개 event와 CTest 125개·Python 430개 통과.
[보고서](../../docs/research/FLEX_LAYOUT_REPORT.md) · [원시 실행 및 통계](authoring-prototypes/2026-11-18/flex-layout-01/summary.json) · [감사](authoring-prototypes/2026-11-18/flex-layout-audit-01.json)

**2026-11-18 P2-12 등록 연구 비교 완료** — 중첩6경로/456Frame·순수 layout/전체·캐시·C2 새12snapshot/60build/864Frame·예상 compile9/startup3거부/복구·종합 비교를 완료했다. 최신124CTest/430Python, source별 감사10개의2,418파일 hash 항목을 검증했다. 과거 실행과 새 sample을 합산하지 않았으며 G2/제품·실제 사람군/blind TTD는 미완료다.
[최종 완료 감사](authoring-prototypes/2026-11-18/p2-12-completion-audit-01.json) · [C2 감사](authoring-prototypes/2026-11-18/controlled-c2-audit-01.json) · [C2 raw/통계](authoring-prototypes/2026-11-18/controlled-c2-trial-01/summary.json) · [종합 보고서](../../docs/research/P2_12_COMPARISON_REPORT.md)

**2026-11-18 P2-12 순수 layout/전체·캐시 대안** — 독립 원본 tree/box·12process gate/168witness·비계측18process/252witness·warmup 제외2,520 sample event. source staging/prune/measure/전체 place·계측 분리/affinity/수명·CSV 감사. 전체 CTest123개/Python418개 통과. C2 통제 변경/진단·종합 비교는 연속 진행 중이다.
[감사](authoring-prototypes/2026-11-18/pure-layout-audit-01.json) · [통계/원시](authoring-prototypes/2026-11-18/pure-layout-pilot-01/summary.json) · [보고서](../../docs/research/PURE_LAYOUT_REPORT.md)

**2026-11-18 P2-12 중첩 state/lifecycle6경로** — Builder·DSL AST/AOT copy/shared·Hybrid가40checkpoint/76action·76Frame씩, 총456Frame에서 oracle과 일치했다. 각 logical47/47/live0·실제 owner3 해제·과거 Frame 불변·독립 실행 경로와 외부 style 검증. 전체 CTest117개/Python404개 통과. P2-12의 layout·통제 변경/진단·종합 비교는 연속 진행 중이다.
[감사](authoring-prototypes/2026-11-18/nested-all-audit-01.json) · [여섯 경로/실행](authoring-prototypes/2026-11-18/nested-all-execution-01.json) · [보고서](../../docs/research/NESTED_STATE_COMPARISON_REPORT.md)

**2026-11-17 P2-12 Builder 중첩 state/lifecycle native** — 독립 typed state/structured path·commit reconcile·weak owner/generation lease를 실제 Builder callback에 연결했다.40checkpoint/76action·native76Frame·logical47/47/live0·owner3 해제·과거 Frame 불변을 검증했다. 전체 CTest106개/Python390개 통과. DSL/Hybrid5경로는 후속이며 heap/timing/GPU 검증은 추가하지 않았다.
[감사](authoring-prototypes/2026-11-17/nested-builder-audit-01.json) · [native 기록](authoring-prototypes/2026-11-17/nested-builder-native-01/recording.json) · [보고서](../../docs/research/BUILDER_NESTED_STATE_REPORT.md)

**2026-11-17 P2-12 중첩 state/lifecycle 규약·oracle** — structured path/owner/generation·숨김/조건부 제거·atomic/renderless commit·lease 규약을40checkpoint/76action으로 고정했다. reference Frame76·도메인 전용 C++ 입력·14검사와 전체 CTest103개/Python382개 통과. 기존6경로126Frame 회귀는 별도이며 새 native 중첩 후보 실행은0개,6경로456Frame은 계획이다.
[감사](authoring-prototypes/2026-11-17/nested-state-protocol-audit-01.json) · [reference 기록](authoring-prototypes/2026-11-17/nested-state-protocol-validation-01.json) · [보고서](../../docs/research/AUTHORING_NESTED_STATE_REPORT.md)

**2026-11-17 P2-12 초기/보존 모델 메모리3회 pilot** — 등록72조건×새 process3회216개, 수치/event/profile72조건 모두 일치·최종0 수지·원시 metric34,560행/집계11,520행을 보존했다. 전체 CTest101개/Python368개와 별도 선행 gate/관측자 회귀 통과. 생성 구간과 전체 task 요청량을 구분하며 일반 heap/프로세스 메모리·시간/정책 순위는 미판정이다.
[감사](authoring-prototypes/2026-11-17/model-memory-pilot-audit-01.json) · [216process/통계](authoring-prototypes/2026-11-17/model-memory-pilot-native-01/summary.json) · [보고서](../../docs/research/MODEL_MEMORY_PILOT_REPORT.md)

**2026-11-17 P2-12 모델 메모리 연결·정확성 gate** — 72조건144process(관측72/control72), 현재/과거 Frame witness900·기존 List reference360·실제 Model/input/validation/history 요청 도달/최종0 수지와 링크 분리를 검증했다. 전체 CTest100개/Python356개 통과. CTest 원본을 bytes 그대로 보관했으며 재실행하지 않았다. 등록3회216process 메모리 pilot은 후속이고 process memory/timing은null이다.
[감사](authoring-prototypes/2026-11-17/model-memory-gate-audit-01.json) · [gate 기록](authoring-prototypes/2026-11-17/model-memory-gate-native-01/summary.json) · [보고서](../../docs/research/MODEL_MEMORY_GATE_REPORT.md)

**2026-11-17 P2-12 저수준 native 할당 관측자** — 전용 new/delete·고정 ledger, 22canary×3process·양성27/기대fault39·raw 이벤트/통계 재계산·링크 분리. 전체 CTest98개/Python344개 통과. 실제 Model/History 메모리 host/216process pilot은 미구현/미실행이며 canary bytes를 모델 실측으로 취급하지 않는다.
[감사](authoring-prototypes/2026-11-17/allocation-observer-audit-01.json) · [native 기록](authoring-prototypes/2026-11-17/allocation-observer-native-01/summary.json) · [보고서](../../docs/research/ALLOCATION_OBSERVER_REPORT.md)

**2026-11-17 P2-12 모델 메모리 규약·합성 수지** — requested-byte 범위·할당/해제/live/peak 정의·72조건/216process 계획을 고정했다. 합성 ledger14검사·전체 CTest96개/Python332개 통과. native 메모리 실행0·관측자 미구현·실측/시간 값null. 합성64/32 canary는 모델 실측값이 아니다.
[감사](authoring-prototypes/2026-11-17/hybrid-memory-protocol-audit-01.json) · [합성 검증](authoring-prototypes/2026-11-17/hybrid-memory-protocol-validation-01.json) · [보고서](../../docs/research/HYBRID_ROW_MEMORY_REPORT.md)

**2026-11-17 P2-12 과거 모델 보존 비용** — 같은 FIFO 한도0/1/4·counter OFF, 108 process/1,404 cycle/7,020 current frame 중sample1,080 cycle/5,400 frame을 집계했다. check current360/replay540 frame·unit2개, 전체 CTest95개/Python318개 통과. capture/제거/owner 종료/최종 history 해제 분리; 실제 메모리·일반 성능 순위 미판정.
[감사](authoring-prototypes/2026-11-17/hybrid-history-audit-01.json) · [pilot](authoring-prototypes/2026-11-17/hybrid-history-pilot-01/summary.json) · [보고서](../../docs/research/HYBRID_ROW_HISTORY_REPORT.md)

**2026-11-17 P2-12 counter-free 전체/공유 모델 비용** — 외부 history0·copy counter OFF, 값/구조36 process·468 cycle·2,340 frame 중sample360 cycle/1,800 frame을 집계했다. 전체 CTest91개/Python308개 통과. 별도 check120/구조252 frame과 style ownership unit2개 보존. 일반 성능 순위와 메모리는 미판정.
[감사](authoring-prototypes/2026-11-17/hybrid-cost-audit-01.json) · [pilot](authoring-prototypes/2026-11-17/hybrid-cost-pilot-01/summary.json) · [보고서](../../docs/research/HYBRID_ROW_COST_REPORT.md)

**2026-11-17 P2-12 공유 행 모델 구조 변경** — 전후12 process·252 trace frame·별도 종료 probe12 frame·rollback/stale 각48회, fresh/값 clone/구조 참조 계수·21 history root·행 identity/해제를 검증했다. 전체 CTest89개/Python298개 통과. 값96/입력84 frame 회귀 포함trace432 frame과 unit2개 보존. 비용·메모리는 후속이다.
[감사](authoring-prototypes/2026-11-17/hybrid-structure-audit-01.json) · [전후 비교](authoring-prototypes/2026-11-17/hybrid-structure-comparison-01/summary.json) · [보고서](../../docs/research/HYBRID_ROW_STRUCTURE_REPORT.md)

**2026-11-17 P2-12 정상 값 변경 행 staging 복사 축소** — whole/shared의 counts/control12 process·96 frame·행N→1/포인터 목록N·rollback36회·불변 root/Frame을 검증했다. 전체 CTest85개/Python290개 통과. 입력84/copy168 frame 회귀 포함348 frame과 두 native unit 보존. 구조 변경·시간/메모리 비용은 후속이다.
[감사](authoring-prototypes/2026-11-17/hybrid-row-audit-01.json) · [전후 비교](authoring-prototypes/2026-11-17/hybrid-row-comparison-01/summary.json) · [보고서](../../docs/research/HYBRID_ROW_STAGING_REPORT.md)

**2026-11-16 P2-12 Hybrid 입력 사전 검사 대안** — 전후counts/control12 process·84 frame·typed 거부copy1→0·rollback36회, 기본 copy168/scale72 frame과 두 native unit을 검증했다. 전체 CTest81개/Python282개 통과. 기본 target은 metadata/사전 검사 OFF이며 시간/메모리 비용은 미계측.
[감사](authoring-prototypes/2026-11-16/hybrid-input-audit-01.json) · [전후 비교](authoring-prototypes/2026-11-16/hybrid-input-comparison-01/summary.json) · [보고서](../../docs/research/HYBRID_INPUT_PREFLIGHT_REPORT.md)

**2026-11-16 P2-12 모델 staging 복사 계수** — 네 경로8/32/128의 counts/control24 process·168 frame·copy39·rollback72회, 일반 scale 회귀72 frame과 계측 빌드 분리를 확인했다. 전체 CTest77개/Python274개 통과. 시간/메모리 통계는 미계측.
[감사](authoring-prototypes/2026-11-16/model-copy-audit-01.json) · [계수](authoring-prototypes/2026-11-16/model-copy-counts-01/summary.json) · [보고서](../../docs/research/MODEL_TRANSACTION_COPY_REPORT.md)

**2026-11-16 P2-12 네 경로 규모 비교** — Builder/DSL AST(shared)/DSL AOT(shared)/Hybrid의8/32/128 전체 frame·실행 정책·구간을 검증했다. 순차 pilot36 process/1,404 frame, 별도 check12 process/72 frame, 전체 CTest75개/Python264개 통과.
[감사](authoring-prototypes/2026-11-16/hybrid-scale-audit-01.json) · [pilot](authoring-prototypes/2026-11-16/hybrid-scale-pilot-01/summary.json) · [보고서](../../docs/research/HYBRID_SCALE_REPORT.md)

**2026-11-16 P2-06/12 Hybrid host local state** — props/private cells와 두 scope/key별 유지/reset/폐기·외부 style 상태 보존을 검증했다. 여섯 경로126 frame·기존 과제/회귀 포함339 frame, 전체 CTest74개/Python257개 통과.
[감사](authoring-prototypes/2026-11-16/hybrid-local-audit-01.json) · [상태6경로](authoring-prototypes/2026-11-16/hybrid-local-state-01/summary.json) · [보고서](../../docs/research/HYBRID_LOCAL_STATE_REPORT.md)

**2026-11-16 P2-06/12 Hybrid 동적 목록** — 외부 행 geometry와 transactional ID 갱신으로 삽입/삭제/reverse/재삽입/clear·과거 handle 거부를 검증했다. 세 후보 동적56 frame·기준/C1 포함196 frame·style 회귀17 frame, 전체 CTest72개/Python255개 통과.
[감사](authoring-prototypes/2026-11-16/hybrid-dynamic-audit-01.json) · [Hybrid 동적](authoring-prototypes/2026-11-16/hybrid-dynamic-dynamic-hybrid-01/summary.json) · [보고서](../../docs/research/HYBRID_DYNAMIC_LIST_REPORT.md)

**2026-11-16 P2-12 Hybrid C1 component 변경** — 외부 button geometry·실제 Latency24→42 callback과 수명/실패 style 보존을 검증했다. 세 후보 네 경로의 기준/C1 140 frame·style 회귀17 frame, 전체 CTest70개/Python253개 통과.
[감사](authoring-prototypes/2026-11-16/hybrid-c1-audit-01.json) · [Hybrid C1](authoring-prototypes/2026-11-16/hybrid-c1-change-hybrid-01/summary.json) · [보고서](../../docs/research/HYBRID_COMPONENT_CHANGE_REPORT.md)

**2026-11-16 P2-05 Hybrid 독립 후보** — C++ model/composition과 외부 style을 분리했다. Builder/DSL AST/AOT/Hybrid 기준68 frame·외부 reload17 frame, 스타일 오류10종의 마지막 정상 결과 보존을 검증했다. CTest67개/Python251개 통과.
[감사](authoring-prototypes/2026-11-16/hybrid-audit-01.json) · [reload](authoring-prototypes/2026-11-16/hybrid-reload-01/summary.json) · [보고서](../../docs/research/HYBRID_CPP_STYLE_REPORT.md)

**2026-11-16 P2-06 component local state pilot** — Builder와 DSL AST/AOT copy/shared의 native host 소유 상태를 검증했다. 새 process5개·105 frame, stale20건/update10건 거부, 최종 논리 live0. CTest63개/Python241개 통과.
[감사](authoring-prototypes/2026-11-16/local-state-audit-01.json) · [기록](authoring-prototypes/2026-11-16/local-state-native-01/summary.json) · [보고서](../../docs/research/AUTHORING_LOCAL_STATE_REPORT.md)

**2026-11-16 P2-04 AOT 생성 계약 변경·증분 복구** — 별도 source snapshot에서 build14회/의도한 실패4회·무변경4회, 정상 native 실행11개·33 frame을 검증했다. CTest56개/Python231개 통과.
[감사](authoring-prototypes/2026-11-16/regeneration-audit-01.json) · [변경 행렬](authoring-prototypes/2026-11-16/regeneration-incremental-01/summary.json) · [보고서](../../docs/research/DSL_AOT_REGENERATION_REPORT.md)

**2026-11-16 P2-04 AOT 생성 스키마·실행 계약** — 생성 CompiledView로 일반 AOT 경로를 연결했다. 계약45개/데이터3개 거부에서 renderer 호출0, 새 실행21개·248 frame 검증. CTest54개/Python221개 통과.
[감사](authoring-prototypes/2026-11-16/binding-audit-01.json) · [선행 거부](authoring-prototypes/2026-11-16/binding-contract-01/summary.json) · [보고서](../../docs/research/DSL_AOT_BINDING_REPORT.md)

**2026-11-16 P2-03/06 명시 schema·초기 빈 목록** — 초기 entries/tags0개에서 채우기·비우기·재채우기, 8종 잘못된 shape 갱신의 rollback을 검증했다. 새 실행18개·236 frame, CTest52개/Python213개 통과.
[감사](authoring-prototypes/2026-11-16/schema-audit-01.json) · [빈 목록](authoring-prototypes/2026-11-16/schema-empty-01/summary.json) · [보고서](../../docs/research/DSL_EXPLICIT_SCHEMA_REPORT.md)

**2026-11-16 P2-06/12 공유 scope 경계·기본 승격** — CMake DSL 기본을 shared로 전환했다. 복구 경계72 frame, 별도 OFF 빌드24 frame, 기본 기존 과제98 frame을 검증했다. CTest48개/Python205개 통과. 초기 빈 collection의 명시 schema는 후속이다.
[감사](authoring-prototypes/2026-11-16/promotion-audit-01.json) · [복구](authoring-prototypes/2026-11-16/promotion-boundary-01/summary.json) · [되돌림](authoring-prototypes/2026-11-16/promotion-fallback-01/summary.json) · [보고서](../../docs/research/DSL_SCOPE_BOUNDARY_REPORT.md)

**2026-11-16 P2-12 DSL 환경 복사 계수·공유 대안** — 계수 전용12개와 시간 전용36개 process에서 1,476 frame, 공유 정책의 기존 과제98 frame을 검증했다. CTest46개/Python197개 통과. 기본은 copy 정책이며 shared는 선택 실험이다.
[감사](authoring-prototypes/2026-11-16/scope-audit-01.json) · [pilot](authoring-prototypes/2026-11-16/scope-pilot-01/summary.json) · [보고서](../../docs/research/DSL_SCOPE_REPORT.md)

**2026-11-16 P2-12 목록 규모별 구간 계측** — 세 크기×세 경로×세 회차의 새 process27개·1,053 frame을 검증하고 warmup 제외270 cycle을 집계했다. CTest34개/Python189개 통과. pure layout은 null이며 scope 복사는 원인 후보로 남겼다.
[감사](authoring-prototypes/2026-11-16/scale-audit-01.json) · [pilot](authoring-prototypes/2026-11-16/scale-pilot-01/summary.json) · [보고서](../../docs/research/AUTHORING_SCALE_REPORT.md)

**2026-11-16 P2-06/12 동적 목록·ID·수명** — 세 경로의 동적14단계·42 frame 일치와 삭제/재삽입 callback 거부를 검증했다. 기준/C1 포함 새 실행9개·147 frame, CTest32개/Python181개 통과. 상태 보존은 ID별 모델 값에 한정한다.
[감사](authoring-prototypes/2026-11-16/dynamic-audit-01.json) · [회귀](authoring-prototypes/2026-11-16/dynamic-contracts-01.json) · [보고서](../../docs/research/AUTHORING_DYNAMIC_LIST_REPORT.md)

**2026-11-16 P2-12 컴포넌트 재사용·동일 변경 C1** — DSL named component와 Builder/DSL 같은 기능 변경을 검증했다. 새 recording 6개·105 frame, CTest 28개/Python 173개 통과. 생산성/성능 비교는 미실행이다.
[출처·일치 감사](authoring-prototypes/2026-11-16/components-audit-01.json) · [회귀](authoring-prototypes/2026-11-16/components-contracts-01.json) · [보고서](../../docs/research/AUTHORING_COMPONENT_REPORT.md)

**2026-11-16 P2-04 증분 빌드·native 진단 연결** — AOT의 불필요한 source embed 의존성을 분리했다. 원본을 보존한 복사본에서 38개 build·32개 recording과 오류/복구를 검증했고 MSVC 진단을 DSL 4행 11열에 연결했다. CTest 20개/Python 164개 통과. 열이 모호한 진단은 후보 목록을 남긴다.
[증분 결과](authoring-prototypes/2026-11-16/incremental-01/summary.json) · [native 진단](authoring-prototypes/2026-11-16/source-map-01/summary.json) · [회귀](authoring-prototypes/2026-11-16/incremental-contracts-01.json) · [보고서](../../docs/research/DSL_INCREMENTAL_REPORT.md)

**2026-11-11 P2-04 DSL AOT와 비용 pilot** — DSL→C++ native 함수 생성과 frontend 0회/17단계 일치를 확인했다. 새 process 6개·측정 180개에서 준비 구간은 0.114→0.014ms, 전체 과제 구간은 약 0.225ms로 비슷했다. 별도 새 디렉터리의 target build n=1과 배포 exe bytes도 보존했다. headless CTest 19개/Python 155개 통과, 일반 성능 순위는 미판정이다.
[실행 비용](authoring-prototypes/2026-11-11/aot-cost-pilot-01/summary.json) · [배포 검증](authoring-prototypes/2026-11-11/aot-native-deployed-01/summary.json) · [검사](authoring-prototypes/2026-11-11/aot-contracts-01.json) · [보고서](../../docs/research/DSL_AOT_REPORT.md)

**2026-11-11 P2-03 독립 DSL 후보** — 별도 parser/type checker/AST interpreter로 17단계를 실행했다. 같은 소스의 Builder와 논리 노드 110개·paint 명령 203개가 일치했다. headless CTest 16개/Python 145개·DSL 시나리오 10개가 통과했다. AOT·생산성/성능 순위는 후속이다.
[DSL 결과](authoring-prototypes/2026-11-11/declarative-dsl-02/summary.json) · [Builder 재실행](authoring-prototypes/2026-11-11/cpp-builder-dsl-baseline-02/summary.json) · [대조](authoring-prototypes/2026-11-11/dsl-comparison-02.json) · [보고서](../../docs/research/DECLARATIVE_DSL_REPORT.md)

**2026-11-11 P2-02 C++ Builder 후보** — 자체 상태·수명·배치·stable ID 엔진으로 Settings/Dashboard 부분 과제 17단계를 실제 실행했다. headless CTest 14개/Python 144개·C++ 엔진 시나리오 9개가 통과했다. 한 후보의 결과이며 최종 아키텍처는 미선정이다.
[실행 결과](authoring-prototypes/2026-11-11/cpp-builder-01/summary.json) · [실제 기록](authoring-prototypes/2026-11-11/cpp-builder-01/recording.json) · [검사](authoring-prototypes/2026-11-11/cpp-builder-contracts-01.json) · [보고서](../../docs/research/CPP_BUILDER_REPORT.md)

**2026-11-11 P2-01 공통 계약** — Settings/Dashboard 부분 과제의 17단계 관찰과 C++ JSON 기록기를 구현했다. SDK·외부 프레임워크 OFF에서 CTest 12개/Python 141개가 통과했다. 세 후보의 계획은 모두 `not_run`이고 reference 예제는 후보 실행 자료가 아니다.
[계획](authoring-prototypes/2026-11-11/plan-01.json) · [reference](authoring-prototypes/2026-11-11/reference-01.json) · [검사 기록](authoring-prototypes/2026-11-11/contracts-01.json) · [보고서](../../docs/research/AUTHORING_PROTOTYPES_REPORT.md)

**2026-11-11 R4 보관 반복 실행 오프라인 대조** — 보관 실행 두 개를 검증해 관찰 432개·PNG 144개의 일치와 지표 552개의 전후 차이를 재생성했다. Python 39개/CTest 1개가 통과했다. 새 네이티브 측정은 실행하지 않았다.
[비교 결과](runtime-components/2026-11-11/archive-comparison-01.json) · [실행 기록](runtime-components/2026-11-11/archive-comparison-controller-01.json) · [보고서](../../docs/research/RUNTIME_COMPONENTS_REPORT.md#2026-11-11-보관-반복-실행-오프라인-대조)

**2026-11-11 R4 RmlUi 뷰포트 geometry 검사** — 10,000개 생성의 draw 호출이 10,044회에서 88회로 줄었다. 반복 프로세스 36개와 CTest 14개가 통과했고, 기존 관찰 432개와 캡처 144개가 일치했다.
[반복 실행](runtime-components/2026-11-11/offscreen-rml-viewport-01/summary.json) · [변경 전후 대조](runtime-components/2026-11-11/rml-viewport-comparison-01.json) · [보고서](../../docs/research/RUNTIME_COMPONENTS_REPORT.md#2026-11-11-rmlui-뷰포트-geometry-검사)

**2026-11-11 R4 새 프로세스 세 회차 반복** — 36개 프로세스에서 측정 요청 288개와 준비 요청 144개를 수집했다. 실행 간 중앙값 집계 552개를 검증했고, 캡처 144장은 이전 결과와 일치했다.
[반복 실행 결과](runtime-components/2026-11-11/offscreen-replicates-01/summary.json) · [원시 CSV](runtime-components/2026-11-11/offscreen-replicates-01/requests.csv) · [보고서](../../docs/research/RUNTIME_COMPONENTS_REPORT.md#2026-11-11-새-프로세스-세-회차-반복)

**2026-11-11 R4 OpenGL draw·texture upload** — 12개 조합이 통과했다. Dear ImGui·RmlUi에서 측정 48개와 준비 24개의 백엔드 draw 호출·인덱스·텍스처 payload를 기록했다.
[실행 결과](runtime-components/2026-11-11/offscreen-renderer-work-01/summary.json) · [원시 CSV](runtime-components/2026-11-11/offscreen-renderer-work-01/requests.csv) · [보고서](../../docs/research/RUNTIME_COMPONENTS_REPORT.md#2026-11-11-opengl-백엔드-drawtexture-upload-계측)

**2026-11-11 R4 OpenGL GPU 타이머** — 12개 조합이 통과했다. Dear ImGui·RmlUi의 GPU 쿼리 72개 중 측정 표본은 48개다. 소프트웨어 렌더러의 지원 상태와 null 값도 보존했다.
[실행 결과](runtime-components/2026-11-11/offscreen-gpu-query-01/summary.json) · [원시 CSV](runtime-components/2026-11-11/offscreen-gpu-query-01/requests.csv) · [보고서](../../docs/research/RUNTIME_COMPONENTS_REPORT.md#2026-11-11-opengl-gpu-타이머-계측)

**2026-11-11 R4 프로세스 CPU·메모리 계측** — 화면 밖 예비 측정의 12개 조합이 통과했다. 측정 96개와 준비 48개의 원시 CPU 카운터, private memory, working set을 보존했다.
[실행 결과](runtime-components/2026-11-11/offscreen-process-resources-01/summary.json) · [원시 CSV](runtime-components/2026-11-11/offscreen-process-resources-01/requests.csv) · [보고서](../../docs/research/RUNTIME_COMPONENTS_REPORT.md#2026-11-11-windows-프로세스-cpu메모리-계측)

**2026-11-11 R4 미리보기 입력 검증** — 숨긴 창에서 입력 검사 36개가 통과했다. 별도 Windows 데스크톱에서 그리기와 단계 전환 16개를 확인했다.
[숨긴 창 검증](runtime-components/2026-11-11/native-preview-input-01/summary.json) · [별도 데스크톱 실행](runtime-components/2026-11-11/isolated-preview-input-01.json) · [보고서](../../docs/research/RUNTIME_COMPONENTS_REPORT.md#2026-11-11-미리보기-입력-검증과-실행-기록)

**2026-11-10 R4 Slint 화면 밖 캡션 최적화** — 기존 5초 한도에서 12개 조합이 모두 통과했다. Slint 10,000개의 준비 단계 첫 생성에서 RGB 구간은 15.563초에서 0.433초로 줄었다. 세 크기의 변경 전후 캡처 12개가 일치했다.
[채택한 구현](runtime-components/2026-11-10/offscreen-pilot-slint-viewport-captions-01/summary.json) · [첫 시도](runtime-components/2026-11-10/offscreen-pilot-slint-visibility-01/summary.json) · [픽셀 대조](runtime-components/2026-11-10/slint-viewport-captions-pixel-parity-01.json) · [보고서](../../docs/research/RUNTIME_COMPONENTS_REPORT.md#2026-11-10-slint-화면-밖-캡션-최적화)

**2026-11-10 R4 화면 밖 RGB 예비 측정** — 각 실행에서 12개 중 11개 조합이 통과해 측정 표본 88개와 캡처 44개를 남겼다. Slint 10,000개는 두 번 모두 첫 생성의 RGB 반환이 시간 한도를 넘었다.
[첫 실행](runtime-components/2026-11-10/offscreen-pilot-01/summary.json) · [재실행](runtime-components/2026-11-10/offscreen-pilot-02/summary.json) · [원시 CSV](runtime-components/2026-11-10/offscreen-pilot-02/requests.csv) · [보고서](../../docs/research/RUNTIME_COMPONENTS_REPORT.md#2026-11-10-화면-밖-rgb-성능-예비-측정)

**2026-11-10 R4 Windows 미리보기** — 숨긴 창에서 원본과 일치하는 메모리 출력 16개를 검증했다.
[숨긴 창 검증 결과](runtime-components/2026-11-10/native-preview-01/summary.json) · [사용 방법](../../docs/research/RUNTIME_COMPONENTS_REPORT.md#2026-11-10-windows-단계별-미리보기)

**2026-11-10 R4 화면 밖 렌더링** — 4개 프로세스와 16개 캡처가 픽셀 검증을 통과했다.
[캡처와 검증 결과](runtime-components/2026-11-10/native-frames-01/summary.json) · [보고서](../../docs/research/RUNTIME_COMPONENTS_REPORT.md)

**2026-11-10 R4 프레임워크 연결** — 창 없는 실행 12개와 관찰 144개가 통과했다.
Slint·ImGui 수동 배치 변형과 초기 실패 기록을 함께 보존했다.
[검증 결과](runtime-components/2026-11-10/native-headless-01/summary.json) · [보고서](../../docs/research/RUNTIME_COMPONENTS_REPORT.md)

**2026-10-29 R4 headless 준비:** [보고서](../../docs/research/RUNTIME_COMPONENTS_REPORT.md), [headless CTest](runtime-components/2026-10-29/contracts-01.json).
C++ domain 모델·관찰 trace 계약·본/예비 계획을 구현했다. CTest 10개/Python 104개 통과.
계획의 36 jobs/14,400개 요청은 미실행 계획이며 native 성능 표본이 아니다.

**2026-10-29 R3 계측 구현·본 비교 보류:** [보고서](../../docs/research/RUNTIME_IDLE_REPORT.md), [실패 본 실행](runtime-idle/2026-10-28/matrix-01/summary.json).
pilot-06은 4 process/12 window 통과했으나 30초×세 회차 본 실행은 실패했다. 이전 실패/중단을 보존했다.
최신 전체 UI 회귀는 source 5a1cc73의 CTest 12개/Python 89개/UI 304개이며 후속 R4는 headless 검사와 구분한다.
PC 사용 중 전경 계측은 보류한다. OS wakeups/GPU/일반 framework 순위를 측정한 것으로 주장하지 않는다.

**2026-10-28 R2 목록 계측:** [보고서](../../docs/research/RUNTIME_LIST_REPORT.md), [본 실행](runtime-list/2026-10-28/matrix-01/summary.json).
10k/100k의 다섯 요청을 24 process에서 측정해 36,000개와 warmup 3,600개를 분리했다.
최초 pilot 실패/진단/준비 보강을 보존했고 본 실행은 24/24 통과했다. CTest 11개(Python 74개), UI 304개도 통과했다.
순수 CPU/GPU/표시 시간이나 framework 순위를 뜻하지 않는다.

**2026-10-28 R1 시작 과정 측정:** [보고서](../../docs/research/RUNTIME_STARTUP_REPORT.md),
[규약](../../docs/research/RUNTIME_STARTUP_PROTOCOL.md), [본 실행 40개](runtime-startup/2026-10-28/matrix-01/summary.json).
새 process→버튼 갱신 상태 관찰 marker를 네 대상 10회씩 수집했다. pilot 4개는 통계에서 제외했다.
TTFI/실제 표시/GPU/CPU frame 시간과 다르다. 전체 CTest 10개(Python 64개), UI 304개가 통과했다.

**2026-10-28 D1 후속 결과:** [보고서](../../docs/research/DEBUG_BINDING_REPORT.md), [사전 등록](../../docs/research/DEBUG_BINDING_PROTOCOL.md),
[종합 결과](debug-binding/2026-10-28/summary.json). 네 대상의 C++ 42/card 24 실패를 정확히 검출하고 원본을 복구했다.
최종 CTest 9개(Python 54개), UI 304개가 통과했다. 알려진 주입의 자동 복구이며 TTD/생산성 순위는 없다.

**2026-10-28 M1 후속 결과:** [보고서](../../docs/research/M1_REPORT.md), [사전 등록](../../docs/research/M1_PROTOCOL.md),
[원시 기록](m1/2026-10-28). 변경 전/후 source·binary hash, 사전 begin/finish와 실패 시도를 보존했다.
M1 76개와 기존 UI 228개, CTest 8개(Python 46개 포함)가 통과했다. 단일 AI 순차 실험의 경과 시간이며 순위를 산출하지 않는다.

# Initial exploratory observations — 2026-10-27

**2026-10-28 Editor 후속 결과:** [Editor 종합 결과](editor/2026-10-28/matrix-01/summary.json)와
[보고서](../../docs/research/EDITOR_REPORT.md). 세 화면의 UI 검사 총 228개, CTest 6개(Python 38개 포함)가 통과했다.
Editor 내부 drag/drop의 실제 전달 횟수와 source/target, Inspector 최종 값도 원시 결과에 보존했다.

**2026-10-28 후속 결과:** [Dashboard 종합 결과](dashboard/2026-10-28/matrix-02/summary.json)와
[보고서](../../docs/research/DASHBOARD_REPORT.md). Dashboard 76개·Settings 회귀 76개 검사,
CTest 5개(Python 34개 회귀 검사 포함)가 통과했다. 첫 실행의 Windows 파일 작업 실패도 보존했다.

후속 Settings 입력 검증은 [settings/2026-10-27/matrix-01/summary.json](settings/2026-10-27/matrix-01/summary.json)에 있다.
네 대상 총 76개 검사와 8장 캡처, 16개 공통 색상 지점을 통과했다. CTest 4개(Python 회귀 검사 26개 포함)도 통과했다.
[구현 기록](../../docs/research/09-COMPETITOR-IMPLEMENTATIONS.md)에 framework 입력 범위와 native skin 차이를 명시했다.
아래는 그 이전 탐색 smoke 기록이며 동일한 검증 범위로 해석하지 않는다.

후속 Phase 0 준비 gate 결과는 [phase0/2026-10-27](phase0/2026-10-27)에 있다.
`contracts-03.json`은 CTest 4개(22개 도구 회귀 검사 포함)의 실제 성공 기록이다.
`compatibility-mode-01.json`은 같은 고정 SHA를 명시적 호환성 모드로 export했을 때의 변경 거부 검사다.
새 schema 2 source/binary provenance와 기존 schema 1 초기 실험 기록은 구분한다.

`runtime/2026-10-27/*.json` contains real process executions, outputs and missing-metric fields.
`environments/*hardware.json` records the actual local machine. The earlier environment receipt preserves
the restricted inventory failure; it is not silently replaced.

| Experiment | Result | Scope |
|---|---|---|
| ImGui Settings attempt 01 | failed | synthetic mouse release lost the button position; failure preserved |
| ImGui Settings attempt 02 | passed | invalid/valid Save through injected ImGui mouse events, model changes, readback |
| Qt Settings 01 | passed | QML UI properties, clicked signal, validation and screenshot |
| RmlUi Settings 01 | passed | data model/dirty updates, dispatched Save event, validation and readback |
| Slint Settings 01 | passed | generated C++ properties/callback, validation and snapshot; stdout unavailable in this receipt |
| SDK hardware/WARP/validation | passed | opaque quad, scissor, full image/reference, fence and release |

Initial implementation receipts precede the first GraphicsUI commit, so `source_commit` is null.
They are exploratory observations, not release certification or controlled productivity trials.
The source, fixtures and lock are preserved in the initial repository commit; exact at-run source hashing
and repeated comparable runs remain in the roadmap.

ImGui samples time NewFrame + UI authoring + Render (CPU, excludes GL backend).
RmlUi samples time Context::Update only. These are **different intervals** and cannot establish a ranking.
Process wall times include startup, fixed smoke timers and shutdown; they are not TTFA/TTFI or frame times.
Productivity milestones, OS IME, accessibility, GPU UI timings and display latency remain unmeasured.
No general framework performance or productivity superiority claim is made.

PPM screenshots stay local and have lossless PNG counterparts when converted for repository viewing.
Source-controlled PNGs preserve actual rendered pixels; font files and external dependencies are excluded.
Settings/Dashboard/Editor baseline and M1 limited-scope checks are now available above.
Controlled repeated productivity/debugging trials, matched runtime intervals and product-level parity remain open.
