# P1-07 최초 설치·학습·구현 계측

Qt Quick, Slint, Dear ImGui, RmlUi에서 빈 프로젝트부터 같은 카운터를 구현한다. 기존 Settings·Dashboard의 첫 구현에는 사전 시작 시각이 없으므로 세 시간은 `null`로 보존한다. 새 과제의 관찰 기록은 기존 앱의 런타임 실행 시간과 별도로 집계한다. [과제와 통과 조건](../../fixtures/first-implementation.json) · [의존성 버전](../../dependencies.lock.json) · [P1-07 상세 상태](../ROADMAP_STATUS.md#p1-07)

## 과제와 계측 경계

창 제목은 `Counter`, 최초 값은 `0`이다. `Increase`를 누를 때마다 1씩 늘어나고 `Reset`은 값을 `0`으로 되돌린다. 두 컨트롤을 키보드로 찾아 실행할 수 있고 클라이언트 폭을 320px로 줄여도 두 컨트롤이 잘리지 않는다. 앱을 나갔다 시작하면 `0`으로 돌아온다. 설정 파일과 프레임워크 아키텍처는 작성자가 정한다. 기존 구현과 다른 참가자의 답안을 열지 않고 고정 버전의 공식 문서와 API를 이용한다.

| 순서 | 관찰 시점 | 함께 보존할 근거 |
|---|---|---|
| `begin` | 과제 공개와 대상 의존성 설치·준비 직전 | 실행자 별칭, 대상, 실제/리허설, `clean`/`cached` |
| `install-ready` | 고정 의존성을 준비하고 작은 도구 체인 예제를 빌드·실행한 경계 | 버전과 설치·빌드·실행 로그, 시작 환경. 공통 컴파일러·편집기는 실험 전 준비하고 설치 관찰 기록에 OS와 도구 조건을 적는다. |
| `learning-ready` | 시작·입력·상태를 다루는 공식 문서를 읽고 빈 프로젝트의 구현을 시작하기 직전 | 사용한 문서와 학습 기록. 구현 중 추가 문서 조회는 구현 시간에 포함된다. |
| `first-display` | 작성자가 실행한 창에서 제목과 초기 값 `0`을 직접 확인한 첫 시점 | 표시 상태와 해당 빌드 ID가 포함된 화면 캡처 또는 관찰 기록 |
| `first-interaction` | 포인터로 `Increase`를 눌러 표시가 `0`에서 `1`로 변한 첫 시점 | 입력과 결과, 해당 빌드 ID가 들어 있는 화면 또는 관찰 기록 |
| `feature-complete` | 초기 상태에서 포인터 2회, 초기화, 키보드 양쪽 실행, 320px 폭, 다시 시작을 모두 확인한 첫 시점 | 최종 소스 스냅샷, 빌드 ID와 로그, 각 기능의 관찰 기록 |

`begin`→`install-ready`는 대상 환경 준비 시간, 그 다음부터 `learning-ready`까지는 사전 학습 시간이다. 구현 시간 TTFA·TTFI·TFC는 각각 `learning-ready`→첫 표시·첫 상호작용·기능 완료다. `observe`는 체크포인트를 확인한 때 실행한다. 수동 관찰과 명령을 입력하는 시간이 포함되므로 디스플레이 하드웨어 타임스탬프로 사용하지 않는다. 실패한 검사는 실패 기록을 먼저 남긴 뒤 새 증거로 재검사할 수 있다. 중단된 실행의 도달하지 않은 milestone은 `null`이다.

`clean`은 처음 사용하는 격리된 설치 환경이다. 캐시나 기존 의존성을 사용하는 경우 `cached`로 기록하며 `clean_install_s`는 `null`이다. 각 실험에서 실제 사용한 설치 방식, 도구 버전, OS 스케일, 프레임워크 경험과 지원 조건을 함께 비교한다. 다른 모드나 설치 조건의 표본을 같은 분포에 합치지 않는다. 리허설은 모든 단계를 검증해도 연구용 시간 세 개가 `null`이다. [공정성 규약](07-FAIRNESS-AND-MEASUREMENT.md)

## 기록과 감사

매 실행에 새 디렉터리를 선택하고 시작 명령을 먼저 실행한다. 다음 예시는 기존 의존성을 쓰는 도구 리허설이다. 실제로 직접 관찰할 때 `--mode prospective`를 지정한다.

```powershell
python tools/first_implementation.py --directory out/p107-trial-01 begin --framework qt-quick --mode rehearsal --setup cached --operator operator-01
python tools/first_implementation.py --directory out/p107-trial-01 observe evidence/install-ready.json
python tools/first_implementation.py --directory out/p107-trial-01 summary
```

`observe` 전에 실행 디렉터리의 `evidence/`에 증빙 파일과 관찰 JSON을 작성한다. 체크포인트별 이름은 과제 fixture에 있다. 실패한 체크도 `false`로 기입해 보존한다.

```json
{
  "checkpoint": "install-ready",
  "checks": {"locked_dependency_ready": true, "toolchain_smoke_passed": true},
  "note": "단계별 결과와 빌드 식별자를 기록한다.",
  "files": ["evidence/setup.log"]
}
```

관찰 파일과 첨부는 실행 디렉터리 안에 보존한다. 같은 관찰 JSON을 다음 시도에 재사용하면 거부된다. 각 이벤트는 이전 이벤트의 SHA-256을 기록하며 `summary`는 순서, 환경 시계, 관찰과 첨부 해시를 다시 확인한다. 이 도구는 사람이 기록한 체크와 파일의 일치 여부를 감사한다. 화면이나 소스의 의미 검토는 운영자가 수행한다. 중단 시 `abandon "사유"`를 남긴다. [실행 도구](../../tools/first_implementation.py) · [회귀 검사](../../tests/test_first_implementation.py)

## 준비 검증 결과

2026-11-23 CLI 리허설에서 모의 관찰로 다섯 체크포인트를 통과하고 실패한 설치 준비 관찰 한 건을 보존했다. 연구용 TTFA·TTFI·TFC는 모두 `null`이었다. 전용 검사 7개에서 시간을 분리하는 계산과 실패·중단 상태, 순서·시계 오류, 첨부 변경, 중복 실행 거부를 검증했다. 다음 명령으로 전용 검사와 기존 시험 기록 도구의 회귀를 실행할 수 있다.

```powershell
ctest --test-dir out/authoring-contract -C Release -R '^(first_implementation_contracts|change_trial_contracts|cohort_trial_contracts|research_tools_contracts)$' --output-on-failure
```

기존 Release C++ 바이너리와 현재 Python 소스의 전체 회귀에서 CTest 141개 중 140개가 통과했고 Python 검사 501개가 통과했다. 나머지 한 항목은 제한된 환경에서 Windows 격리 데스크톱 생성이 거부된 입력 검사였다. 해당 항목을 격리 데스크톱 생성이 허용된 환경에서 실행해 코어 6개와 Windows 입력 시나리오 7개를 검증했다. CMake 구성에는 성공했고, 전체 재빌드는 파일 목록 확인 단계에서 멈춰 중단했다.

새 카운터의 실제 설치·작성·창 관찰은 아직 실행하지 않았다. 실제 시작부터 기능 증거까지 기록한 뒤 P1-07 결과를 작성한다.

## 도구 체인 준비 검증

Windows x64에서 MSVC 19.44.35228.0·CMake 4.3.1·Ninja 1.13.2로 대상마다 새 Release 빌드를 구성했다. 네 대상에서 실제 빌드와 CTest 한 건씩 통과했다. 각 리허설 기록은 `install-ready`에서 마쳤고 `summary`로 첨부 해시를 재검증했다. [실행 요약과 CTest 원문](../../benchmarks/results/first-implementation/2026-11-23/readiness-01/summary.json)

| 대상 | 새 실행에서 확인한 동작 |
|---|---|
| Qt Quick 6.8.3 | 화면 밖 플랫폼에서 QML 모듈을 불러와 `Item`을 만들고 속성 값을 읽었다. 실행 시 Qt 버전도 확인했다. |
| Slint 1.13.1 | CMake의 정확한 버전 패키지로 `.slint`를 C++로 생성하고 컴포넌트를 만들어 속성 값을 읽었다. |
| Dear ImGui 1.92.1 | 잠금 커밋의 소스로 빌드하고 버전·자료구조 검사를 거쳐 컨텍스트를 만들고 해제했다. |
| RmlUi 6.1 | 잠금 커밋의 FreeType과 RmlUi를 빌드하고 기본 폰트 엔진과 함께 초기화·종료했다. |

앞선 실행은 제한된 환경에서 MSVC ABI 탐지 단계가 진행되지 않아 중단했다. MSVC 실행이 허용된 환경에서 새 폴더로 검증을 수행했다. 공용 의존성 검사 경로를 바꾼 뒤 기존 상위 프로젝트에서 Dear ImGui·RmlUi 옵션을 함께 켜 CMake 구성을 확인했고, 잘못된 커밋은 거부됐다. 기록 도구의 Python 검사 7개도 통과했다.

MSVC x64 개발자 셸에서 Ninja가 실행 가능해야 한다. 독립 프로젝트는 기본으로 저장소의 `.deps`를 사용한다. 동일 구조의 별도 의존성 경로는 `GUI_READINESS_DEPS`로 지정할 수 있다. 빌드 경로는 대상별로 새 이름을 사용한다. [도구 체인 검사 소스](../../prototypes/first-implementation-readiness/CMakeLists.txt)

```powershell
foreach ($framework in 'qt-quick', 'slint', 'dear-imgui', 'rmlui') {
    $build = "out/p107-readiness-new-$framework"
    cmake -S prototypes/first-implementation-readiness -B $build -G Ninja -DCMAKE_BUILD_TYPE=Release "-DGUI_READINESS_FRAMEWORK=$framework"
    if ($LASTEXITCODE) { throw "Configure failed for $framework" }
    cmake --build $build --parallel 4
    if ($LASTEXITCODE) { throw "Build failed for $framework" }
    ctest --test-dir $build -V --output-on-failure
    if ($LASTEXITCODE) { throw "Readiness check failed for $framework" }
}
```

검증 대상은 기존 의존성을 사용한 환경 준비다. 새 설치 시간과 실제 카운터의 TTFA·TTFI·TFC는 `null`이다. 새 과제는 별도 실행 디렉터리에서 사전 시작 마커를 기록하고, 실제 창 관찰이 가능한 조건에서 진행한다.
