# M1 사전 등록 — Dashboard 변경 통합 trial v1

등록 대상은 `fixtures/m1-dashboard.json`이다. 원래 Settings/Dashboard/Editor fixture는 보존한다.
이번 구현군은 **단일 에이전트의 AI-assisted exploratory integration**이며 사람군·독립 평가자·반복 run이 없다.
프로토콜 검토·공통 도구/acceptance 준비·기존 학습 시간은 계측하지 않았고 per-framework 시간에서 제외한다.
따라서 전체 변경 개발 시간이나 프레임워크 생산성 순위를 나타내지 않는다.

변경 요구는 accent #a778ed(두 theme), medium gap 16→20, body 16→18,
재사용 MetricCard, 네 번째 Latency card(24ms→실제 버튼으로 C++ 값 42ms→표시 갱신)다.
1440px 4열, 800px 2열로 모든 card와 400px list viewport가 보이게 한다.
800px 반응형·Connection lost/Retry는 기존에 있으므로 신규 구현으로 세지 않고 회귀 확인한다.
Slint/RmlUi의 custom virtualization과 native control skin은 기존과 같이 별도 variant다.

실행 순서는 **Qt Quick → Slint → Dear ImGui → RmlUi**, 각 한 번이다.
공통 준비를 먼저 commit하고 baseline 검사를 통과한 뒤 framework별 시작 marker를 기록한다.
해당 framework 파일만 변경하며, shared oracle/protocol 수정이 필요하면 그 trial을 abandon하고 새로 등록한다.
완료한 framework는 commit한 다음 다음 trial을 시작한다. 실패 build/acceptance도 삭제하지 않는다.

`change_trial.py begin`은 source가 commit된 상태에서 monotonic/UTC clock과 source/binary/protocol hash를 기록한다.
`attempt`는 실제 build/acceptance process의 시작/종료·출력·wall time·source hash를 남긴다.
`verify_m1.py`는 19개 UI assertion, 서로 다른 6장 capture의 크기/색상, extracted component source를 확인한다.
캡처 시각 검토 후 `finish`는 최종 source·실행 파일·acceptance hash·event chain을 다시 확인한다.
추가 edit 후 옛 acceptance를 제출하거나 범위 밖 source를 바꾸면 완료를 거부한다.

TTM은 begin에서 finish validation marker까지의 **monotonic 경과 시간**이다.
reasoning, tool 대기, 수정, 실패, build, 검사, review를 포함하며 active typing time은 null이다.
공유 준비·과거 최초 구현·설치·학습 시간은 null이고 소급 계산하지 않는다.
clock/host가 끊기거나 기록이 미완료면 TTM을 만들지 않는다. process wall time은 UI frame/TTFI/GPU time이 아니다.
명목상 source LOC/file count는 변화량이며 복잡도나 생산성의 단독 점수가 아니다.

완료 조건은 M1 mode·18px font·20px gap·4개 component/card·24→42 binding,
bounded 100k list 선택·800px 배치·dark/light·오류/Retry·wide 복구와 캡처 probe다.
각 host는 `--verify-m1 <새 prefix>`, 수동 모드는 `--m1-dashboard`를 제공한다.
trial marker와 attempt receipt는 고유 경로에 저장하며 덮어쓰지 않는다.

계획된 결과는 P1-06의 한 변경 trial과 P1-08/09/10의 제한된 근거다.
TTFA/TTFI/TFC, 통제된 사람군/반복/순서 교차, 별도 버그 주입·수정 trial, 런타임 benchmark는 남는다.
