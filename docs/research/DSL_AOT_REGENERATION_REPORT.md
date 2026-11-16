# P2-04 AOT 생성 계약 변경·증분 재생성 결과

실행일: **2026-11-16 · Asia/Seoul**. 구현 소스: `9417e0b`.
생성 schema/action metadata의 변경 전파·오류 보존·복구를 **격리한 실제 빌드 14회**로 검증했다.
의도한 실패4회, 정상 실행10개·30 frame과 별도 기준 probe1개·3 frame이 통과했다.
전체 회귀는 **CTest 56개·Python 231개**다.
[규약·실행 명령](DSL_AOT_REGENERATION_PROTOCOL.md) · [출처 감사](../../benchmarks/results/authoring-prototypes/2026-11-16/regeneration-audit-01.json)

## 구현과 검증 대상

새 native probe는 생성 `compiled_empty_schema()`와 실제 C++ schema/action 선언으로 Session을 만든다.
초기 빈 목록 → load_entries → 실제 Alpha 버튼 갱신의 3 frame, 전체 생성 metadata,
frontend0/compiled3/interpreted0, 종료 후 handle 거부를 출력한다.
Python oracle이 metadata key/type·action 이름/인자 타입과 node/paint 전체를 대조한다.
tags가 비어 있어 화면이 같아도 이전 field 타입이나 action metadata를 반환하면 거부한다.

도구는 source manifest의 입력을 `out/`의 새로운 snapshot에 복사하고 CMake target을 빌드한다.
실제 사용자 source를 편집하지 않는다. 단계별 입력, 명령/진단, object/exe/header/map/stamp의
SHA-256·수정 시각·bytes를 보존한다. 전체 14단계는 명시적 도구 실행으로, 기준 probe와
도구의 부정 검사는 CTest로 재실행할 수 있다.

## 고정 변경 행렬 결과

| 단계 | 확인한 결과 |
|---|---|
| bootstrap / no-op | 최초 생성·실행 성공; 같은 입력의 native/생성 파일 변화 없음 |
| schema-type / schema-no-op | 빈 tags.title의 string→bool과 소비 표현식 변환 반영; 이후 무변경 build 유지 |
| schema-add | C++ 선언에만 tags.priority:int를 추가해 frontend·metadata·host 갱신 |
| action-type-error | C++ action을 null 인자로 바꾸고 DSL string 인자를 유지해 `E_TYPE` |
| action-recovery / action-no-op | DSL argument 생략으로 새 null signature와 실제 버튼 동작 복구; 이후 무변경 유지 |
| action-missing-error / action-missing-retry | C++ action 이름 변경 후 두 연속 build에서 `E_NAME` |
| action-rename | DSL 참조도 새 이름으로 변경해 metadata와 실제 갱신 복구 |
| syntax-error | 마지막 DSL 입력의 구분자 오류를 `E_PARSE`로 거부 |
| restore / restore-no-op | 최초 C++·DSL로 복귀해 실행 복구; 최종 무변경 유지 |

**무변경 build4회** 모두 불필요한 재컴파일·재생성이 없었다. C++ domain 선언을 바꾼5개 단계는
실제 frontend object/exe가 갱신됐다. DSL만 고친 복구·이름 변경에서는 frontend가 유지됐다.
성공한 변경은 생성 header/map과 host object/exe를 갱신했다.
[14단계 요약·원시 파일 해시](../../benchmarks/results/authoring-prototypes/2026-11-16/regeneration-incremental-01/summary.json)

## 실패 보존과 복구

의도한 실패4회에서 **마지막 정상 header/map·host object/exe가 모두 불변**이었다.
원문 `empty_schema.gui:line:column`과 E_TYPE/E_NAME/E_PARSE를 확인했다.
같은 잘못된 action 참조를 두 번 빌드해도 오류가 재검출됐고 성공한 것으로 처리되지 않았다.
실패한 build의 이전 실행 파일은 실행하지 않았다.

인자 생략·참조 이름 수정·최초 원본 복귀 뒤에는 실제 새 실행 파일로 frame과 버튼 갱신을 확인했다.
마지막 snapshot manifest는 최초 입력과 바이트 단위로 일치했고 사용자 source도 유지됐다.
stamp는 빌드 도구가 실패 때 제거할 수 있어 오류 시 보존 보증에 포함하지 않는다.
[인자 오류](../../benchmarks/results/authoring-prototypes/2026-11-16/regeneration-incremental-01/05-action-type-error/build.json) ·
[반복 이름 오류](../../benchmarks/results/authoring-prototypes/2026-11-16/regeneration-incremental-01/09-action-missing-retry/build.json) ·
[원본 복구 실행](../../benchmarks/results/authoring-prototypes/2026-11-16/regeneration-incremental-01/12-restore/recording.json)

## 회귀와 출처

전체 회귀에는 기존 Builder/AST/AOT·schema/rollback·scope/수명·source mapping과 새 검사10개가
포함된다. 별도 기준 probe도 새 process로3 frame을 기록했다. 이번에 따로 보존한 native 실행은
snapshot10개와 기준1개로 **11개·33 frame**이다. CTest 내부 실행과 중복 합산하지 않았다.

MSVC19.44/Windows·Release·parallel2, SDK/경쟁 프레임워크 OFF로 진행했고 창을 열지 않았다.
parent source commit/manifest와 실제 변경 snapshot manifest·exe/recording/validation·생성물/map을
해시로 연결했다. 보존한 각 map은 같은 단계의 원문과 생성 header로 다시 검증했다.
기존 사용자 로드맵 수정은 보존했다.
[구성](../../benchmarks/results/authoring-prototypes/2026-11-16/regeneration-configure-01.json) ·
[빌드](../../benchmarks/results/authoring-prototypes/2026-11-16/regeneration-build-01.json) ·
[전체 회귀](../../benchmarks/results/authoring-prototypes/2026-11-16/regeneration-contracts-01.json) ·
[기준 probe](../../benchmarks/results/authoring-prototypes/2026-11-16/regeneration-probe-01/recording.json)

## 한계와 다음 작업

한 번의 고정 변경 시퀀스이며 성능 비교 표본이 아니다. frontend의 parse/type/name 실패에서
기존 결과를 보존하는 범위다. OS crash·디스크 쓰기 실패·동시 writer의 publication 원자성이나
일반 compiler/IDE·cross compile을 보증하지 않는다. 생성 metadata의 신뢰 경계와 callback 내부
정확성·동시성·migration·런타임 hot reload는 별도다.

다음은 P2-06의 component local state를 위한 공통 계약과 최소 실험이다. 반복 항목의 stable ID,
재정렬·삭제·재삽입·명시 초기화에서 상태 유지/폐기와 종료 후 event 수명을 정하고 Builder/DSL에서
대조한다. Hybrid 독립 후보·model copy·pure layout·통제 생산성/비용 비교·실제 input/픽셀/GPU도
남아 있다. G2와 최종 Core/문법은 미판정이다.
