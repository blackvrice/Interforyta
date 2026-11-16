# P2-05 C++ + 외부 Style/Theme 독립 후보 규약

[공통 17단계](AUTHORING_PROTOTYPES_PROTOCOL.md)의 세 번째 작성 후보다.
`prototypes/hybrid-cpp-style/`는 C++ typed model·flat widget composition·transactional update·
snapshot event 수명·layout·paint 준비를 자체 구현한다. Builder/DSL의 엔진이나 renderer를 가져오지 않는다.
공유 대상은 domain 입력 생성기와 recording DTO/writer·oracle/실행 도구다.

## 구조와 외부 스타일

C++에 화면 구조·ID·표시 문자열·조건/반복·C++ callback·재사용 `setting_field`/`metric_card`를 둔다.
[default.gstyle](../../prototypes/hybrid-cpp-style/default.gstyle)에 배치 metric, dark/light palette,
role별 fill/ink 규칙을 둔다. parser·runtime이 실제 파일을 읽고 컴파일된 palette/layout 상수는 사용하지 않는다.
viewport·초기 model·domain event는 공통 fixture에서 받는다.

```text
style 1;
layout { margin: 24; }
theme dark { background: #151922; }
rule button { fill: accent; ink: text; }
```

위는 구조 설명용 발췌이며 완전한 입력은 `.gstyle` 파일이다. 실제 문법의 comment는 `//`다.
metric은 이름과 범위를 고정하고 theme는 dark/light, palette는 background/surface/text/accent/error다.
기본 role과 canvas/button/error 규칙을 필수로 요구한다. 일반 CSS cascade·selector specificity·import·
font/shaping 언어를 구현하지 않는다. 입력은64KiB/4096 token으로 제한한다.
진단은 `file:line:column: E_STYLE_*: message`, 위치는1부터 시작하는 UTF-8 byte column이다.

## 교체와 수명

`Styles::reload_file`은 새 파일 전체 parse/type/name/range 검사를 완료하고 C++ 화면의 배치를
사전 확인한 뒤 immutable Sheet를 교체한다. preflight는 고정 Settings 정상/오류와 Dashboard의
넓은/좁은 viewport·loading/ready/error 구조를 검사한다. 다른 임의 viewport·가변 데이터까지 보증하지 않는다.
읽기/문법/정의/범위/색상/배치 오류는 마지막 정상 Sheet와 revision을 보존한다.
주석만 바뀌어 동일한 선언 map을 만들면 revision을 바꾸지 않는다.

유효 스타일 변경은 revision을 증가시켜 이전 prepared frame/handle을 무효화한다.
`prepare` 뒤 새 handle을 받아야 한다. 실패한 reload는 기존 frame/handle을 유지한다.
model과 style 갱신을 한 transaction으로 묶거나 파일을 자동 감시하지 않는다. 명시적 reload API다.
모델 update는 사본의 타입/도메인 검사가 성공할 때만 반영한다. frame은 값으로 소유한다.
단일 UI thread 계약이며, composer는 외부 owner를 변경하지 않는 순수한 함수로 사용한다.

## 검증 행렬

1. 기본 파일로 Settings9/Dashboard8단계를 실행해 독립 oracle의 node/paint 전체와 대조한다.
2. 별도 native process에서 [고정 reload 규약](../../fixtures/hybrid-style-reload.json)을 실행한다.
3. 문법·알 수 없는 metric·중복/필수 metric·색상·palette 참조·범위·버전·배치·파일 읽기의
   **10개 부정 입력**에서 정확한 code/file/line/column/message와 정상 frame/handle 보존을 확인한다.
4. margin32/gap20/dark accent 변경을 적용해 다섯 Settings control과 세 MetricCard에 반영되는지 검사한다.
5. 주석만 달라진 같은 선언과 원본 복구를 검사해 model 유지·event 유효 기간·과거 frame 소유를 확인한다.

reload process는17 frame, 읽기 시도14회/성공4회/최종 revision3이다. 부정 입력은 사전에 정의한
검사이며 자연 발생 결함 수가 아니다. native 단위 검사는 추가로 UTF-8·byte/token 상한·중복 theme/rule·
typed input·실패 model update·disabled Save·overflow·owner 이동/종료·실패 composition 보존을 다룬다.
실제 자동 표시·키보드·포커스·GPU 픽셀 결과를 의미하지 않는다.

```powershell
cmake -S . -B out/authoring-contract -DGUI_BUILD_HYBRID=ON
cmake --build out/authoring-contract --config Release --parallel 2
ctest --test-dir out/authoring-contract -C Release -R hybrid_ --output-on-failure
python tools/verify_authoring_candidate.py --executable out/authoring-contract/prototypes/hybrid-cpp-style/Release/gui_authoring_hybrid_cpp_style.exe --candidate hybrid-cpp-style --output out/my-hybrid-baseline
python tools/verify_hybrid_style.py --build out/authoring-contract --output out/my-hybrid-reload
```

reload collector는 새 디렉터리에 입력 파일을 만들고 실제 exe/명령/source manifest와 process receipt,
입력 SHA-256 전후·recording·validation 해시를 묶는다. 기본 collector는 baseline과 후속
[C1 변경](HYBRID_COMPONENT_CHANGE_PROTOCOL.md)·[동적 목록](HYBRID_DYNAMIC_LIST_PROTOCOL.md)을 구분해 지원한다.
Hybrid의 DSL variant는 거부한다. 이 결과로 성능·생산성 순위나 G2를 판정하지 않는다.
