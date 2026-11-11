# P2-01 독립 작성 후보 공통 계약 v1

등록일: **2026-11-11 · Asia/Seoul**. 선행: [G1 내부 검토](PHASE1_REPORT.md).
목표는 같은 Settings와 Dashboard 부분 과제를 최소 두 독립 엔진에서 실행할 수 있게 하는 것이다.
현재는 입력·기대 관찰·직렬화·검증 도구를 구현했다. Builder/DSL/Hybrid 후보 자체는 미착수다.
이 문장은 계약 등록 당시의 상태다. 후속 [C++ Builder 후보](../../prototypes/cpp-builder/README.md)는
자체 엔진으로 같은 17단계를 구현한다. `verify_authoring_candidate.py`는 새 프로세스를 실행하고
source/binary/fixture/recording 해시와 구조 검증이 일치해야 run summary에
`candidate_execution_verified=true`를 기록한다. supplied-recording validator의 판정은 그대로 유지한다.
후속 [DSL 후보](../../prototypes/declarative-dsl/README.md)도 독립 parser/type checker/AST interpreter로
같은 과제를 수행한다. raw DSL 소스를 포함하는 생성기는 AOT UI compiler가 아니며,
두 후보는 domain 입력과 DTO/writer 외에 엔진 코드를 공유하지 않는다.

## 공유 가능한 코드와 후보의 책임

- 공유: domain JSON, 이벤트 순서, 기대 결과 검사기, 논리 관찰 DTO와 기록 직렬화.
- 각 후보에서 구현: UI 작성 방식, component 조합, state 갱신/의존성, 객체/구독 수명, 조건/반복,
  stable ID 연결, 반응형 layout, theme 적용과 그리기 명령 생성.
- 공유하지 않음: tree 보관·reconciliation·binding·layout·style 해석·render traversal 엔진.

후보 간 출력 일치는 엔진 독립성을 자동 증명하지 않는다. 실제 후보 source와 공통 코드 의존을
검토하고 후보별 구현·진단·빌드·실행 비용을 기록한다. 이 경계는 최종 공개 API가 아니다.

## 입력과 관찰 단계

[기계 판독 규약](../../fixtures/authoring-prototypes.json)은 기존
[Settings](../../fixtures/settings.json), [Dashboard](../../fixtures/dashboard.json),
[tokens](../../fixtures/tokens.json)를 사용한다. 각 기록은 네 파일의 SHA-256을 포함한다.

| 과제 | 순서 | 관찰 프레임 |
|---|---|---:|
| Settings | 초기→volume 75→notifications false→한국어→빈 username→거부된 Save→홍길동→light→성공 Save | 9 |
| Dashboard 부분 | loading→ready→Projects +1→카드 역순→800px→light→error→Retry/ready | 8 |

Settings는 slider/toggle/combo/input/button의 값·문자열·enabled, Save 횟수와 조건부 오류 노드를
검사한다. Dashboard는 세 metric의 stable ID와 값, 순서 변경 뒤 동일 ID의 값 보존,
1440px 3열/800px 1열, loading/error의 카드 제거와 Retry 복귀를 검사한다.
카드 값은 12/3/48에서 Projects만 13이 되고 역순과 오류 복귀 뒤에도 13을 유지한다.
100k 목록·chart·전체 Dashboard·Editor·OS 입력은 이 부분 과제에 포함하지 않는다.

## 기록 형식

`prototypes/common/recording.hpp`는 C++23 DTO와 JSON writer만 제공한다. 정수 논리 픽셀을
사용하고 그래픽 API·GPU 리소스를 알지 못한다. 필드는 다음과 같다.

| 범위 | 필드·의미 |
|---|---|
| Trace | `schema_version=1`, `case_id=p2-authoring-recording-v1`, `artifact_kind`, `candidate`, `fixture_sha256`, `frames` |
| Frame | `workload`, workload별 0부터 시작하는 `sequence`, `event`, `viewport=[width,height]`, `nodes`, `paint` |
| Node | 안정된 논리 `id`, `role`, `bounds=[x,y,width,height]`, `text`, scalar `value`, `enabled` |
| Paint | painter 순서의 `op=fill_rect/text`, 논리 `node` ID, `bounds`, hex `color`, `text` |

Node는 비교를 위한 **논리 관찰 지점**이다. 후보 내부의 widget/tree 구조·객체 수를 강제하거나
그 수와 동일시하지 않는다. Paint도 GPU draw 호출이 아니라 그리려는 사각형/문자열의 기록이다.
글꼴 shaping·glyph 배치·실제 픽셀·clip·GPU 성능은 여기서 검증하지 않는다.
후보는 자신의 상태와 배치 결과를 DTO로 복사해야 한다. oracle 파일을 로드해 제출하면 안 된다.

전체 프레임·노드·paint 순서와 필드를 타입까지 대조한다. bool/int/float/null은 서로 대체하지
않으며 값·문자열·enabled·조건부 노드·좌표·색·명령이 다르면 실패한다. 정수 논리 픽셀 규약의
오차 허용치는 0이다. 실제 renderer의 픽셀·문자 배치는 별도 규약으로 추가할 예정이다.
공통 DTO에 기록한 `value`와 표시 문자열의 일치는 실제 후보의 원본 모델 관찰까지 보장하지 않으므로
후속 실행 harness가 source 검토와 원본 상태 검사를 함께 수행해야 한다.

## 도구와 증거 구분

```powershell
python tools/authoring_prototypes.py --plan --output out/my-authoring-plan.json
python tools/authoring_prototypes.py --reference --output out/my-authoring-reference.json
python tools/authoring_prototypes.py --validate out/cpp-builder-recording.json --candidate cpp-builder --output out/my-authoring-validation.json
```

계획은 `status=not_run`, 세 후보 각각 `not_run`이다. reference는
`artifact_kind=contract-reference`, `candidate=null`이며 validator가 후보 결과로 받지 않는다.
실제 후보는 `artifact_kind=candidate-recording`과 자신의 ID를 써야 한다.
`--validate`는 supplied recording의 내용 검사다. 성공해도 `candidate_execution_verified=false`,
`gpu_verified=false`, `architecture_selected=false`, `ranking_allowed=false`를 유지한다.
reference의 이름만 바꾼 기록은 실제 실행 증거가 될 수 없다. 구조 검사만으로 그 출처를 인증하지 않는다.
reference/검사기 자료는 생산성·runtime 표본에 넣지 않는다. 기존 출력 파일은 덮어쓰지 않는다.

P2-02/03에서는 실제 후보 실행 receipt와 source/binary/fixture/관찰 해시를 연결하고,
callback 해제·수명·이동/복사·반복 재사용·실패 진단을 각 엔진에 맞춰 부정 검사한다.
최소 두 실행 후보가 확보되기 전에는 작성 방식이나 내부 아키텍처를 결정하지 않는다.
