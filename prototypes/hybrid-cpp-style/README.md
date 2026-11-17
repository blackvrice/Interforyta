# Candidate C — C++ + external Style/Theme

P2-05의 독립 headless 실험 후보다. C++ model·component composition·state·layout·event 수명을
자체 구현하고 [default.gstyle](default.gstyle)을 실행 시 읽는다. Builder/DSL의 엔진을 사용하지 않는다.
[공통 17단계·외부 스타일 규약](../../docs/research/HYBRID_CPP_STYLE_PROTOCOL.md)에 명령과 경계를 정리했다.

`GUI_BUILD_HYBRID=ON`으로 켠다. 기본 실행은 Settings9/Dashboard8단계 JSON과 실제 style/frame
카운터를 출력한다. `--style file.gstyle`로 입력 경로를 바꿀 수 있다. 자동 파일 감시·OS UI·GPU는 후속이다.

[style.hpp](style.hpp)는 제한된 metric/palette/role parser와 검사 후 교체를, [engine.hpp](engine.hpp)는
typed transactional model·description 검증·snapshot event·paint 준비를 담당한다.
[app.hpp](app.hpp)에 화면 구조·binding·재사용 field/card·domain event와 고정 viewport preflight를 둔다.
사용하는 공유 헤더는 domain input과 wire DTO/writer다. fixture oracle은 실행 프로그램에 넣지 않는다.

실패한 reload는 이전 style/revision/frame/handle을 유지한다. 유효한 변경은 이전 handle과 prepared
frame을 무효화하고 다시 prepare해야 한다. 주석만 바뀐 동일 선언은 revision을 유지한다.
이 동작은 명시적 API이며 파일 watcher·임의 viewport의 일반 reload 안전성·멀티스레드 보증은 아니다.

C1은 [동일 component 변경 규약](../../docs/research/HYBRID_COMPONENT_CHANGE_PROTOCOL.md)에 따라
`GUI_BUILD_COMPONENT_CHANGE=ON`의 별도 target으로 실행한다. 실제 Latency button과 외부
[component_change.gstyle](component_change.gstyle)의 배치/재읽기·실패 보존을 검증한다.

[동적 목록14단계](../../docs/research/HYBRID_DYNAMIC_LIST_PROTOCOL.md)는 `GUI_BUILD_DYNAMIC_LIST=ON`으로
켜고 별도 `gui_dynamic_list_hybrid`를 실행한다. [dynamic_list.hpp](dynamic_list.hpp)의 native model/row와
[dynamic_list.gstyle](dynamic_list.gstyle)의 geometry를 사용해 삽입/삭제/재삽입·실패 보존·event 수명을 확인한다.

[host local state21단계](../../docs/research/HYBRID_LOCAL_STATE_PROTOCOL.md)는 `GUI_BUILD_LOCAL_STATE=ON`의
별도 `gui_local_state_hybrid`에서 실행한다. [local_state.hpp](local_state.hpp)의 props/private cells와
[외부 local_state.gstyle](local_state.gstyle)을 사용하며 scope/key별 유지·reset·폐기와 style 갱신의 상태 보존을 검사한다.

[8/32/128개 규모 비교](../../docs/research/HYBRID_SCALE_PROTOCOL.md)는 `gui_authoring_scale_hybrid`와
`tools/authoring_scale.py --include-hybrid`로 실행한다. 네 경로의 같은 전체 frame을 대조하고
prepare+record 합계를 보존한다. Hybrid construct는 매 cycle 외부 dynamic style 읽기/parse/preflight를
포함하며, 실제 style/native frame 통계를 기록한다. 메모리 바이트·모델 사본 수·순수 layout은 미계측이다.

[별도 모델 staging 복사 계수](../../docs/research/MODEL_TRANSACTION_COPY_PROTOCOL.md)는
`GUI_BUILD_MODEL_COPY_STUDY=ON`에서 counts/control 실행 파일로 수집한다. 실제 copy 표현식의
도달/완료와 모델의 논리 payload만 관찰하며, timing·heap/바이트 통계는 제공하지 않는다.

[입력 형식 사전 검사 대안](../../docs/research/HYBRID_INPUT_PREFLIGHT_PROTOCOL.md)은
GUI_BUILD_HYBRID_INPUT_STUDY의 callback/preflight 연구 target에서 비교한다. typed_input으로
명시한 event metadata를 사용해 잘못된 형식을 staging 전에 거부한다. 일반 target의 callback-time
정책과 metadata 없는 callback은 유지한다. 정상 입력·domain 오류·rollback·수명은 별도로 대조한다.

[정상 변경의 행 staging 복사 축소](../../docs/research/HYBRID_ROW_STAGING_PROTOCOL.md)는
GUI_BUILD_ROW_STAGING_STUDY에서 별도 whole/shared 모델을 비교한다. shared 모델은 불변 행을
공유하고 변경 행1개와 포인터 목록 N개를 복사하며, 실패한 stage·과거 root/Frame을 보존한다.
값 변경 전용 pilot이며 일반 DynamicList/API와 기본 정책은 유지한다. 구조 변경은 아래 별도 연구에서 검증하고 비용 비교는 후속이다.

[공유 행 구조 변경](../../docs/research/HYBRID_ROW_STRUCTURE_PROTOCOL.md)은
GUI_BUILD_ROW_STRUCTURE_STUDY에서 whole/shared의 삽입/삭제/reverse/clear·재삽입을 비교한다.
새 Table과 fresh Row 생성·유지 행 참조 복사를 분리하고, 과거 root/행 identity·실패 rollback·해제와
이벤트 수명을 확인한다. 기존 값 변경 v1과 일반 target의 계약은 유지한다. 시간/메모리는 별도 미계측이다.

[counter-free 비용 비교](../../docs/research/HYBRID_ROW_COST_PROTOCOL.md)는 GUI_BUILD_ROW_COST_STUDY에서
전용 whole/shared 실행 파일로 수집한다. 과거 root history를 만들지 않고 스타일/모델 생성·값/구조 갱신·
Frame 산출/해제·owner/weak handle 해제를 나눈다. 초기 style은 별도 준비 후 소유권을 넘기며 일반 경로는 유지한다.

[과거 모델 보존 비용](../../docs/research/HYBRID_ROW_HISTORY_PROTOCOL.md)은 GUI_BUILD_ROW_HISTORY_STUDY에서
같은 FIFO로 Model 복사본0/1/4개를 보존한다. 캡처/오래된 버전 제거/owner 종료/최종 history 해제를
분리하며, 과거 모델 재생·weak Row/Table 해제 검사는 정확성 실행에만 둔다. 실제 memory는 별도 미계측이다.

일반 중첩 state/lifecycle와 세 후보의 통제된 변경/비용 비교는 남아 있다. 제품 Core나 최종 작성
문법을 선택한 결과로 해석하지 않는다.

[초기·보존 모델 메모리 규약](../../docs/research/HYBRID_ROW_MEMORY_PROTOCOL.md)은
isolated Model/input/validation/history의 C++ 요청 바이트와 실제 할당 이벤트 수지를 정의한다.
이 규약의 native 단계는 아래 저수준 관측자와 모델 연결 gate로 구분한다.

[native 관측자 규약](../../docs/research/ALLOCATION_OBSERVER_PROTOCOL.md)은 별도 실행 파일에서
new/delete family·실패/정렬/수지·배열/문자열/control block·제외 범위의 저수준 canary를 검증한다.
모델/History 메모리 연결과 반복 pilot은 아래 별도 단계로 구분한다. 기존 시간 실행에는 관측자를 연결하지 않는다.

[모델 메모리 연결 gate](../../docs/research/MODEL_MEMORY_GATE_PROTOCOL.md)는 관측 두 target과
관측 없는 control 두 target을 사용한다. 기존 Model/input/validation/History의 실제 수지와72조건의
현재/과거 데이터·전체 Frame·최종 해제를 검사하며216process 메모리 pilot과 별도 단계다.

[모델 메모리 반복 pilot](../../docs/research/MODEL_MEMORY_PILOT_PROTOCOL.md)은 성공한 같은 소스/바이너리의
gate를 선행 검증하고72조건×새 process3회=216개를 순차 수집한다. 원시 요청/free/live/peak와 세 회차의
수치/이벤트/profile 일치·차이를 따로 보존하며 일반 allocator/프로세스 메모리 순위로 해석하지 않는다.

[중첩 state/lifecycle 공통 규약](../../docs/research/AUTHORING_NESTED_STATE_PROTOCOL.md)은 구조화된 path/key와
owner/generation·retained visibility/conditional presence·transaction·연구용 lease를 정의한다.
현재는40 checkpoint의 reference oracle/도메인 입력 단계이며 새 native 중첩 후보 구현은 후속이다.
