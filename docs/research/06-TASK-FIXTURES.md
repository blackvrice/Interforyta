# 공통 과제 v1

기계 판독 원본: `fixtures/settings.json`, `dashboard.json`, `editor.json`, `tokens.json`.
C++ fixture 모델은 실험의 domain helper이며 최종 GraphicsUI state/component API가 아니다.
`tools/fixture_codegen.py`가 네 fixture의 핵심 규약을 검사하고 Settings initial/events/expected를
C++ acceptance case로 생성한다. `fixture_tests.cpp`는 그 event 순서를 실제 domain 모델에 적용한다.
수동으로 복제한 기대 결과를 JSON의 성공 근거로 사용하지 않는다. 각 UI host의 전체 입력 검증은 별도다.

## Settings 1000×700

volume 0..100, notifications toggle, language combo, username UTF-8 1..32 codepoints,
dark/light, Save와 validation. 처음 Guest/50/English/dark. fixture의 8개 순서 이벤트 실행 후
75/false/한국어/홍길동/light/save_count=1. 빈 username Save는 모델을 저장하지 않고 오류 표시.
UI의 실제 클릭/typing 시험과 model callback 시험을 따로 표시한다. OS IME 별도.

후속 `settings-presentation.json` revision 1은 logical geometry와 공통 panel/theme token 기준이다.
`settings_contract.hpp`의 framework 입력 단계는 S1~S7의 19개 assertion을 실행한다.
[실제 결과와 native skin variant](09-COMPETITOR-IMPLEMENTATIONS.md)는 Phase 0의 domain fixture 검사와 구분한다.

## Dashboard 1440×900

sidebar 220, header, 3 cards, 8-point chart, 100k list, loading/ready/error, theme.
너비 900 미만 sidebar collapse와 카드 재배치. row 40px, viewport 400px, overscan 2.
최대 스크롤에서 마지막 항목 선택/업데이트 후 선택 보존, Retry로 ready 복구.
프레임마다 100k 위젯을 만드는 구현은 가상화 통과가 아니다.

## Editor Shell

동일 최소 split 3 panel + toolbar + tree + inspector + console + GPU placeholder.
Cube 선택 시 좌표 inspector 표시. Ctrl+S로 save receipt 증가. Cube→Scene drag/drop에서 parent 확인.
실제 texture/3D/video 렌더링과 placeholder를 명확히 분리한다. docking은 기본 합격과 별도 채점.

## 변경 과제 M1

accent 변경, spacing 16→20, font 16→18, Latency card 추가, 값 바인딩, 800px 배치,
Connection lost 상태/Retry, card component 추출. 변경 전/후 commit, edit 파일 수, LOC,
빌드 시간, 기능 receipt와 screenshot 저장. 시작/종료를 계측하지 않았으면 TTM=null.

## 합격 증거

S1 실제 각 control 존재, S2 event→model, S3 model→label, S4 invalid save,
S5 UTF-8 문자열 표시, S6 두 theme, S7 keyboard focus. D1 cards/chart, D2 가상화,
D3 두 크기, D4 state transitions. E1 split/tree/inspector, E2 shortcut, E3 drag/drop.
각 항목은 pass/fail/not-run/blocked와 증거 경로를 기록한다. 설정 모델 unit test는 S1 전체를 대신하지 않는다.
