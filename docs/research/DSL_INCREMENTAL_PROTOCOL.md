# P2-04 증분 빌드·native 진단 연결 규약

등록일: **2026-11-16 · Asia/Seoul**. [시나리오 규약](../../fixtures/dsl-incremental.json).
원본 `.gui`와 사용자 파일을 수정하지 않고 `out`의 source snapshot에서 AST/AOT 빌드 동작을 검증한다.
G2·최종 구조 선정이나 일반적인 빌드 속도 순위를 판정하지 않는다.

## 의존성 경계

domain 입력과 원문 DSL embed header를 분리한다. native frontend는 domain/schema/action만 필요하고,
AOT 실행 파일은 생성 함수만 필요하다. 원문 embed는 AST 경로만 사용한다.
성공한 생성 단계는 stamp를 갱신하되 C++ header는 실제 내용이 다를 때만 쓴다.
source map은 원본 DSL/생성 header SHA-256과 DSL 행·바이트 열·표현식 문맥·생성 C++ 범위를 기록한다.
주석 추가 실험은 **view 뒤의 trailing comment**이며 기존 DSL 위치를 바꾸지 않는다.
기존 표현식 앞에 줄을 넣어 위치가 바뀌면 `#line`도 갱신되므로 동일한 결과를 약속하지 않는다.

## native compiler 진단

생성 C++의 각 표현식에는 DSL `#line`을 넣고 나머지 scaffolding은 실제 generated C++ 행으로 되돌린다.
`tools/dsl_source_map.py`는 header/map/source SHA-256과 marker를 대조한 뒤 MSVC/GNU 형식 진단을 읽는다.
compiler의 C++ column을 DSL column으로 쓰지 않는다. 고유 source anchor면 DSL 열을 출력하고,
같은 DSL 행에 여러 anchor가 있으면 `ambiguous`, source=null, 후보 위치 목록을 반환한다.
관련 없는 C++/runtime header 오류는 `unmapped`로 원문을 유지한다. 원시 진단도 항상 보존한다.
실제 native compiler 검증은 현재 Windows/MSVC만 수행한다. GNU 형식은 parser unit test 범위다.

별도 probe에서 유효한 DSL을 생성한 뒤 C++ API lookup 이름만 macro로 바꿔 native compile 실패를 유도한다.
DSL 4행 11열의 text 표현식으로 연결되는지 확인하고, 별도 `probe.cpp` static_assert는 DSL에 연결하지 않는다.
정상 C++ probe도 빌드한다. 두 실패는 **의도한 부정 검사**이며 자연 발생한 DSL/frontend 결함이라고 보고하지 않는다.

## 세 회차 증분 시나리오

snapshot은 현재 source manifest의 파일만 byte 그대로 복사하고, 별도 AST/AOT build 디렉터리를 구성한다.
SDK·경쟁 프레임워크·Builder·BUILD_TESTING은 OFF다. bootstrap 각 1회 뒤 다음 여섯 단계를 3회 반복하며,
회차마다 mode 순서를 뒤집는다. 총 build process 38개다.

| 단계 | 변경·기대 검증 |
|---|---|
| no-op | 원본 내용 그대로. object/exe/frontend/generated header/stamp가 바뀌지 않음 |
| comment | view 뒤에 주석만 추가. AOT frontend 재컴파일·native host/header 변경 없음 |
| comment-no-op | 그 상태 그대로 재빌드. 생성 단계도 다시 실행하지 않음 |
| text | 제목만 `Settings incremental N`으로 변경. 양쪽 object 재빌드, 17단계의 변경된 제목까지 대조 |
| syntax-error | 제목 expression에 구문 오류. AOT는 build-time 거부·기존 유효 header/object/exe 보존·그 exe 실행 금지. AST는 build 후 runtime 거부 |
| recovery | snapshot을 원래 소스로 복구하고 양쪽 재빌드·기존 17단계 대조 |

성공한 recording은 32개다. AOT build 실패 3개와 AST runtime 실패 3개는 사전에 기대한 결과다.
성공 여부뿐 아니라 object/exe/header/frontend/stamp의 hash·mtime, 실제 실행 경로 카운터를 확인한다.
과정 중 원본 source manifest가 바뀌면 실험을 실패 처리한다.

각 receipt는 `workspace=snapshot`의 실제 source manifest를 기록한다. snapshot은 원본 repo의 `out` 아래에
있으므로 Git commit은 부모 repo의 anchor이며, 변이 입력의 정확한 내용은 receipt의 source hash와 보존한
`.gui`/recording/생성 header/map 및 case 정보로 판단한다. commit만으로 변이 내용을 추정하지 않는다.

```powershell
python tools/verify_dsl_incremental.py --output out/my-incremental-evidence
python tools/verify_dsl_source_mapping.py --generator out/authoring-contract/prototypes/declarative-dsl/Release/gui_dsl_codegen.exe --workspace out/my-map-probe --output out/my-map-evidence
```

시간은 CMake/MSBuild process 경과 시간으로 configure·bootstrap·각 case를 나누어 보존한다.
3회 값의 min/median/max만 탐색적으로 보고한다. OS/cache·다른 PC 작업을 통제하지 않았고, native UI
성능·GPU·사람의 편집/진단 시간으로 해석하지 않는다. 실패/이전 출력은 새 ID로 남기며 덮어쓰지 않는다.
