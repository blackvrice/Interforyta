# P3-07 선택 API 최소 실행과 사용성 검토

2026-11-24에 C++ Builder와 XML + 제한 CSS로 작성한 Settings·Dashboard·Editor Shell을 같은 문서 검사기, typed 명령, 레이아웃 및 기록 경로에서 검증했다. Windows x64 MSVC 19.44 Release에서 기준과 CSS 수정 각각의 두 경로를 실행했다. **실행당 34프레임, 총 136프레임**의 노드·paint 기록을 비교했다. 기준 실행의 18프레임은 기존 독립 Settings·Dashboard 기대값과 일치했고 관련 Release CTest 17개가 통과했다. [설계 결정](../adr/README.md) · [실행 인덱스](../../benchmarks/results/phase3/2026-11-24/selected-api-01/summary.json)

| 예제 | 실행 결과 |
|---|---|
| Settings | 값이 비면 Save를 거부한다. 합성 중과 취소·포커스 상실 후 모델이 유지된다. 재생성 전 입력은 거부하고 UTF-16 확정 `한글🙂`만 UTF-8 상태로 반영했다. 잘못된 명령 인자와 Save 횟수도 검사했다. |
| Dashboard | 같은 `MetricCard`로 네 카드를 그렸다. 역순 재배치, Latency 제거·재삽입, 너비 800의 그리드, 테마 전환 뒤 키·값·순서를 확인했다. CSS light 텍스트 토큰 변경은 양쪽 경로에서 각각 텍스트 기록 34개에만 영향을 줬다. |
| Editor Shell | 같은 `InspectorRow` 두 개가 Camera 선택을 유지하며 우측에서 좌측으로 이동했다. Viewport 크기 변경, 제거, 재생성을 실행했다. 좌표를 받아 D3D12 하드웨어와 WARP에서 각 5단계를 실행해 자식과 합성 픽셀 6,358,528개를 정확 비교했다. 모드별 이전 대상 거부 3건과 자원·대기 제출 0개를 확인했다. |

## 작성과 편집

| 문서 | C++ Builder 비공백 줄 | XML 비공백 줄 | 작성 시 확인한 점 |
|---|---:|---:|---|
| Settings | 27 | 15 | C++은 다섯 컨트롤의 레이아웃·바인딩 연결을 공용 루프에서 구성한다. XML은 각 설정의 필드와 명령을 한 줄에서 추적할 수 있다. |
| Dashboard | 29 | 19 | 양쪽에서 카드 템플릿 하나와 키가 있는 반복을 사용했다. XML의 버튼 레이아웃 변경 지점은 CSS 클래스에 있다. |
| Editor Shell | 26 | 20 | C++은 도킹 버튼 생성을 공유한다. XML은 두 Inspector 인스턴스와 Viewport의 조건을 문서에서 찾을 수 있다. |

위 수치는 최소 예제 작성 파일만 센다. 공유 C++ 문서 빌더 부분은 47줄, 외부 CSS는 3줄이다. C++의 `ref`와 명령 이름은 현재 문자열로 표현하며 공통 검사기에서 타입을 확인한다. 각 화면의 해석과 수정 위치를 검토했고 독립 작성자 작업 시간은 측정하지 않았다. [C++ Builder 예제](../../prototypes/phase3-markup/selected_api_views.cpp) · [Settings XML](../../prototypes/phase3-markup/settings.xml) · [Dashboard XML](../../prototypes/phase3-markup/dashboard-style.xml) · [Editor XML](../../prototypes/phase3-markup/editor_docked.xml)

- **진단.** 정수 슬라이더를 문자열에 연결한 문서는 두 경로 모두 첫 프레임 전에 `E_TYPE`으로 거부됐다. XML의 생성 위치는 `settings.xml:5`, C++은 `selected_api_views.cpp:81:24`에 매핑됐다.
- **Designer.** 기존에 등록한 고정 Editor 문서에서 XML/C++ 의미 왕복, Undo/Redo와 충돌 거부를 다시 실행했다. 7프레임, 잘못된 편집 5건, 마지막 유효 Preview를 보존한 후보 거부 2건, 이전 입력 핸들 거부 4건을 확인했다. 중첩 Editor의 공유 클래스 변경과 실패 복구도 회귀 검사에 포함했다. [Designer 검증 방식](PHASE3_DESIGNER_ROUNDTRIP.md) · [중첩 Editor](PHASE3_NESTED_EDITOR_STYLE.md)
- **증분 빌드.** 격리 사본에서 CSS 수정 전후의 네이티브 작업은 0건이었다. C++의 `Resize Viewport` 문구 편집과 원복은 각각 문서 오브젝트 1개 컴파일과 실행 파일 1개 링크를 수행했다. 호스트 오브젝트와 생성한 공용 입력 헤더의 상태는 동일했다. 변경·원복 결과는 4회 실행의 136프레임으로 확인했다. [증분 빌드 원자료](../../benchmarks/results/phase3/2026-11-24/selected-api-01/incremental/summary.json)

두 경로는 최소 실행의 제품 API 후보로 유지한다. P3-08에는 작성 문서와 명령 타입, Preview·오류·증분 의존성 경계를 반영할 수 있다. Designer의 편집 범위는 등록한 고정 문서다. 도킹은 한 창 안의 위치 변경과 명령에 의한 크기 선택을 다루며, Viewport는 UI 좌표를 전달해 readback과 업로드로 합성했다. 실제 멀티윈도우 도킹·외부 GPU 자원 공유·표시, 라이브 IME·보조기기, 실제 IDE 및 XML/CSS 배포 AOT, 네 제품 품질 게이트에는 후속 검증이 필요하다. **G2 CONDITIONAL · G3 BLOCKED**다. [기준선 초안](../PHASE3_DESIGN_BASELINE_DRAFT.md) · [품질 게이트](PHASE3_QUALITY_GATES.md)

## 재현

MSVC x64 개발자 셸에서 새 출력 경로를 지정한다. 검증에는 고정 GraphicsSDK source snapshot을 사용했다. Viewport 검증 도구는 hardware와 WARP를 직렬로 실행한다.

```powershell
$b = 'out/p3-selected-api-repro'
$sdk = (Resolve-Path -LiteralPath .deps/sdk-stable-verified).Path
python tools/verify_sdk_snapshot.py $sdk
cmake -S . -B $b -G 'Ninja Multi-Config' "-DGUI_SDK_SOURCE=$sdk" `
  -DBUILD_TESTING=ON -DGUI_BUILD_P3_MARKUP_STUDY=ON -DGUI_BUILD_CPP_BUILDER=ON `
  -DGUI_BUILD_DSL_AOT=ON -DGUI_BUILD_SDK_RENDERER_STUDY=ON -DGUI_BUILD_PLATFORM_INPUT_STUDY=ON
cmake --build $b --config Release --target gui_phase3_selected_api gui_phase3_viewport `
  gui_phase3_markup gui_phase3_designer gui_phase3_nested_editor gui_dsl_component_tests `
  gui_declarative_dsl_tests gui_authoring_declarative_dsl gui_dsl_aot_tests gui_authoring_dsl_aot `
  gui_platform_input_study gui_sdk_renderer_study
$p = "$b/prototypes/phase3-markup/Release"
python tools/run_phase3_selected_api.py --executable "$p/gui_phase3_selected_api.exe" `
  --viewport "$b/prototypes/renderer-adapter/Release/gui_phase3_viewport.exe" `
  --output out/p3-selected-api-repro-results
python tools/run_phase3_designer.py --executable "$p/gui_phase3_designer.exe" --output out/p3-selected-api-repro-designer
ctest --test-dir $b -C Release --no-tests=error --output-on-failure `
  -R '^(phase3_(selected_api|markup|designer|nested_editor|assessment|sensitivity|quality_gates)_contracts|dsl_aot_(equivalence|codegen|source_mapping)_contracts|dsl_aot_recording_acceptance|dsl_named_component_contracts|declarative_dsl_(language_contracts|recording_acceptance)|platform_input_native_contracts|sdk_renderer_(warp|recover-warp))$'
```

증분 검증은 동일 입력의 소스 사본에서 위 빌드 명령의 대상을 `gui_phase3_selected_api`로 좁혀 확인했다. 빌드 직후와 CSS의 `#182235`를 `#51416f`로 바꾼 뒤에는 작업이 없었다. CSS 원복 후 C++의 `Resize Viewport`를 `Resize Scene Viewport`로 바꾸고 빌드했다. C++ 원복 직후 한 번 더 빌드하고 이어진 무변경 실행을 확인했다. 네 Preview 기록의 팔레트·문서 입력과 실행 명령을 증분 원자료에 포함했다.
