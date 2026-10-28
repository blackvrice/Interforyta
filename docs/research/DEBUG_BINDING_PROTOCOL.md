# D1 사전 등록 — stale Latency binding 검출·복구

기준 기능은 M1 완료 commit `4b59475`다. 실행 날짜는 2026-10-28, 시간대는 Asia/Seoul이다.
기계 판독 과제/주입 문자열은 `fixtures/debug-binding.json`에 먼저 고정한다.
실행 순서는 Qt Quick → Slint → Dear ImGui → RmlUi, 각 n=1이다.
한 AI 에이전트가 주입 위치와 올바른 코드를 알고 수행하는 자동 mutation/recovery 실험이다.
원인 탐색을 가린 사람군/AI군 디버깅 비교, 순서 교차나 반복군은 없다.

동일한 관찰 실패는 **Update latency 버튼 후 C++=42ms, card=24ms**다.
Qt는 notify를 생략하고 Slint는 model row 갱신을 생략한다.
ImGui/RmlUi는 presentation이 초기 값 24를 계속 읽게 한다.
동일 현상과 acceptance를 사용하나 내부 결함 메커니즘이 같은 것은 아니다.
syntax/compiler 오류가 아니라 정상 빌드되는 동작 오류를 검사한다.

공통 준비와 이 문서를 commit한 다음 다음 절차를 대상별로 수행한다.

1. source clean 여부와 protocol/source/binary hash, clock을 기록한다. 문서의 기존 사용자 수정은 허용한다.
2. 대상 baseline을 build하고 기존 M1 19개/6장 acceptance를 통과시킨다.
3. 정확히 한 번 일치하는 등록 문자열만 주입하고 전/후 바이트 hash와 patch를 보존한다.
4. build 성공 후 실제 M1 pointer 입력을 실행한다. process exit 1, stage 2의 유일한 실패
   `M.render-update`, 성공한 `M.model-update`, C++ 42/관찰 card 24와 실패 캡처를 모두 요구한다.
   다른 원인 실패/timeout/미실행은 mutation 검출로 인정하지 않는다.
5. source가 여전히 주입된 바이트와 일치할 때만 원래 바이트로 복구한다.
   외부에서 수정한 파일은 덮어쓰지 않고 중단한다. 실패 경로에서도 조건부 복구를 시도하고 기록한다.
6. 다시 build 후 M1 19개/6장 acceptance를 통과시키고 source가 baseline과 정확히 같은지 검사한다.
7. 실패/복구 캡처와 진단을 검토하고 raw receipt를 보존한다. 최종 통합 회귀는 별도로 실행한다.

공통 oracle은 M1의 기존 판정을 유지하고 실패 시 관찰 card와 캡처를 추가 기록한다.
frame/font/viewport 검사와 native/custom list variant는 M1과 같다. Slint 관찰은 public model/layout
입력과 캡처이며 private Text 객체 직접 계측이 아니다.

event chain은 소급 시간을 만들지 않는다. 전체 자동 cycle 경과와 각 build/UI process wall만 기록한다.
`ttd_s`, `human_debug_s`, `active_edit_s`는 null이다. 자동 복구 시간은 진단/수정 능력 지표가 아니다.
공통 준비/사전 학습은 제외·미측정이고 OS/GPU/TTFI 지표도 측정하지 않는다.
raw 기록은 고유 경로에 보존하고 덮어쓰지 않는다. local hash chain은 독립 timestamp 서명이 아니다.

완료 범위는 P1-08~10의 **하나의 알려진 binding 결함에 대한 검출/복구 근거**다.
생산성 비교 전체/G1 통과 또는 최종 아키텍처 선정으로 확대하지 않는다.
다음 작업은 P1-11~15의 runtime workload/계측 구간을 사전 고정하는 것이다.
