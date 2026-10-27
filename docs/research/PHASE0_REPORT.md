# Phase 0 Report — 비교 연구 준비 기준선

기준일: 2026-10-27 · 판정: **G0 내부 준비 gate 통과**.
이는 Phase 1 비교를 진행할 수 있다는 판정이다. 제품 기능, 성능 우위 또는 최종 아키텍처를 승인하는 판정이 아니다.
검토 방식은 이 작업을 수행한 에이전트의 source 검토와 자동 검사다. 독립된 사람 평가자는 아직 배정하지 않았다.

## 완료 작업

- P0-03: 네 핵심 대상의 작성·상태·렌더링 구조에 고정 source와 공식 변경 이력/선정 이슈 근거를 보강했다.
- P0-04: 기능 분류의 범위를 정리했다. RmlUi 6.1 CSS Grid는 기본 미지원으로,
  Slint winit 접근성은 공식 선택 기능으로 수정했다. 실제 OS 성공은 별도 미검증이다.
- P0-08: SDK 안정 pin의 30개 build 입력을 내용 해시로 고정하고 export/검증/빌드 경계를 구현했다.
- P0-09: JSON에서 직접 생성한 Settings acceptance case, 연구 도구 회귀 검사와 CMake negative control을 실행했다.

P0-01/02/05/06/07의 기존 보호 정책·버전 lock·요구표·공통 fixture·측정 규약과 함께 G0 기준을 검토했다.

## 구현·분석 산출물

| 구분 | 산출물 |
|---|---|
| 구조·기능 근거 | [FEATURE-EVIDENCE.md](FEATURE-EVIDENCE.md), [수정한 기능표](03-FEATURE-MATRIX.md) |
| 변경 이력·선정 이슈 | [UPSTREAM-REVIEW.md](UPSTREAM-REVIEW.md), [metadata](UPSTREAM-REVIEW.json) |
| 공통 과제 | `fixtures/*.json`, [과제 정의](06-TASK-FIXTURES.md) |
| 실제 domain 검사 | `tools/fixture_codegen.py`, `tests/fixture_tests.cpp` |
| SDK export/내용 검증 | `tools/{prepare_sdk,sdk_snapshot,verify_sdk_snapshot}.py` |
| 재현 가능한 실행 기록 | `tools/run_experiment.py` schema 2 |
| 회귀 검사 | `tests/test_research_tools.py`, `tests/reject_modified_sdk.py` |
| 실제 결과 | [phase0 실행 기록](../../benchmarks/results/phase0/2026-10-27) |

Fixture 생성기는 테스트 데이터를 C++에 전달하는 도구다. GraphicsUI의 UI 작성 언어나 DSL compiler를 선정한 것이 아니다.

## 검증한 사실

### 공통 fixture

Settings의 initial/events/expected를 JSON에서 읽어 C++ 테스트를 생성한다. 실제 C++ domain 모델에
각 event를 적용하고 invalid Save/valid Save 및 최종 모든 모델 필드를 확인한다.
기존 malformed UTF-8·문자 길이·virtual-list 경계 검사를 유지한다.
네 fixture의 핵심 필드/type/state/color 형식을 사전 검사하며, version 없이 validation 규약을 바꾸면 거부한다.
이는 모든 UI control과 OS 입력에 대한 검증은 아니다.

### SDK 내용 고정

안정 commit은 `9ae01bb7cd7d5dae23f1064b20ee6641e0117848`로 유지한다.
SDK 원본의 working tree를 사용하지 않고 Git commit의 build 입력만 새 디렉터리에 export한다.
정렬된 `경로|SHA-256` manifest의 SHA-256을 lock에 기록하고, receipt뿐 아니라 실제 파일 전체와 대조한다.

고정 manifest SHA-256: `02086f5212a09856d2714645f796a0367da74791c5dd8eb0e94acb07160fa07a`.

변경/누락/추가 파일, 잘못된 pin/mode, receipt를 함께 고친 변경, 경로 탈출,
기존 destination 덮어쓰기 및 SDK source 내부 export를 거부하는 회귀 검사를 통과했다.
CMake에서도 복사본의 Device.hpp를 변경한 negative control이 예상한 이유로 실패하는 것을 확인했다.
실험의 source와 export가 겹치면 거부하고, 실패한 export는 요청한 destination에 부분 SDK를 남기지 않는다.

### 실제 검사 결과

`contracts-03.json`의 CTest 4개가 모두 통과했다.

1. `fixture_contracts`: JSON 기반 Settings + UTF-8/list 경계.
2. `research_tools_contracts`: **22개** Python 회귀 검사.
3. `sdk_pin_rejection`: 실제 CMake configure의 SDK 변경 거부.
4. `sdk_quad_warp`: Quad/Scissor의 4,096 pixel reference 및 fence 후 자원 해제.

`build-01.json`은 Windows/MSVC Release 빌드 기록이다. `contracts-01.json`은 source/destination overlap
검사 추가 이전의 21개 도구 검사 버전이다. `contracts-02.json`은 overlap 검사 추가 후,
`contracts-03.json`은 negative control의 안정/호환성 모드 전달 보완 후의 기록이며 모두 보존했다.
원시 CTest 세부 로그는 `ctest-details-03.log`에 보존했다.
`compatibility-mode-01.json`은 명시적 호환성 모드의 CMake negative control 성공을 추가 기록한다.
이 모드 시험도 동일한 고정 SHA를 사용했으며 최신 SDK 커밋의 API 호환성 검증을 뜻하지 않는다.

새 실행 기록은 명령 실행 전 source manifest와 실행 파일 SHA-256, commit/dirty 상태, 환경 기록 hash,
compiler/configuration 선언을 저장한다. 실행 중 source 또는 실행 파일이 바뀌면 성공 exit도 invalid로 처리한다.
timeout 출력의 UTF-8을 보존하고 기존 결과 파일을 덮어쓰지 않는다.
선언한 backend와 실제 backend 관찰은 구분하며, 미측정 GPU/입력 지연/생산성 값은 null로 남긴다.

## 핵심 비교 결과

Qt binding, Slint generated API/선택 accessibility, ImGui immediate API/clipper, RmlUi data model/host renderer는
서로 다른 책임 배분을 가진다. 기본 API의 존재와 제품 시험의 성공을 같은 표식으로 합치면 비교가 왜곡된다.
공식 변경 이력에서도 text selection, composition API, preview 패키지, texture 동기화가 별개 문제로 나타난다.
이 사실은 Phase 1의 세부 시험을 나눌 근거이며, 특정 GraphicsUI 작성 방식을 채택할 근거는 아니다.

## G0 판정

| 기준 | 판정 | 근거 |
|---|---|---|
| 핵심 네 대상 구조 비교 | 통과 | architectures + feature evidence + upstream review |
| 작성 방식 평가 항목 정의 | 통과 | benchmark/fairness 문서; 생산성/성능 분리 |
| 동일 UI 과제·데이터·이벤트 고정 | 통과 | JSON fixture + generated C++ acceptance |
| 실제 측정/정성 평가/미측정 구분 | 통과 | 초기 결과의 한계와 schema 2 null/provenance |
| 현재 SDK 공개 API 조사 | 통과 | 계약/호환성/추가 요구, 고정 내용 검증과 Quad probe |
| 재현 가능한 다음 단계 | 통과 | CMake/CTest, 외부 consumer 절차, 고정 dependencies, 실패 기록 |

## 미검증·새 위험

- 전체 Settings control/keyboard/focus/양방향 C++ model 연결·두 theme의 동일 디자인 검증은 Phase 1에 남아 있다.
- Dashboard/Editor 동등성, 생산성 통제 trial, 동일 구간 runtime 통계는 미완료다.
- Qt issue tracker 본문은 접근 불가여서 공식 commit의 참조만 확인했다. 이를 해결 상태 추정에 사용하지 않는다.
- 고정 버전 자료가 부족한 feature는 Unknown으로 남겼다. 온라인 최신 문서를 오래된 pin의 실행 증거로 쓰지 않는다.
- Linux/macOS 실행, 한글 IME composition와 접근성 보조 기술은 미검증이다.
- 실행 source hash는 빌드 재현 그 자체나 설치된 모든 외부 binary의 attestation을 의미하지 않는다.
  Phase 1에서 framework 배포본·font/backend·compile flag와 actual runtime backend를 더 정확히 연결해야 한다.
- 최초 schema 1 SDK snapshot은 이제 stable configure에 사용할 수 없다. 원본을 지우지 않고 새 schema 2 경로로 export한다.

## 다음 Phase와 보류 결정

다음 작업은 **P1-02/P1-05**다. 네 Settings에 같은 control/binding/focus 체크리스트와 dark/light 시각 기준을 적용한다.
그 다음 RmlUi의 Dashboard/Editor를 보완하고 공통 변경 과제와 통제 계측으로 진행한다.
작성 방식·lifecycle·state·layout·rendering·최종 API 선택은 계속 보류한다.
