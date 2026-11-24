# P3-09 선택 API 통합 수명과 실패 복구

기존 Editor Shell의 C++ Builder·XML 문서와 명령을 P2의 retained 수명 엔진에 연결했다. Windows x64 MSVC 19.44에서 두 작성 경로를 각각 Release와 Release + AddressSanitizer로 실행했다. 네 실행의 **24개 프레임 체크포인트**에서 선택 상태·Viewport 배치·개정·구독 수가 일치했다. [통합 예제](../../prototypes/phase3-markup/integrated_lifetime.cpp) · [실행 원자료](../../benchmarks/results/phase3/2026-11-24/integrated-lifetime-01/verified/summary.json)

| 확인할 계약 | 결과 |
|---|---|
| 상태와 수명 게시 | 후보 Editor 세션을 먼저 평가한 후, 화면과 retained 트리를 같은 개정에서 게시했다. 제거 콜백에서 Viewport가 없는 화면과 구독 8개를 확인했고 이전 입력 핸들과 수명 lease를 거부했다. |
| 재진입 | 제거 콜백이 요청한 도킹 명령은 현재 커밋 뒤 별도 개정에서 실행됐다. Viewport 제거 시점에는 Inspector가 오른쪽에 있었고, 지연된 명령 실행 후 왼쪽으로 이동했다. Camera 선택은 유지됐다. |
| 실패 보존 | 잘못된 Viewport 너비를 `E_LAYOUT`으로 거부했다. 제거·재생성의 스테이징 실패는 마지막 유효 화면, 개정, 활성 셀·구독을 보존했다. 재생성 실패는 후보 구독을 만든 뒤 주입해 정리 경로를 확인했다. 네 실행에서 문서 거부 4건과 롤백 8건을 기록했다. |
| 작업자 메시지 | 활성 Viewport 작업 결과만 화면의 너비를 480에서 512로 바꿨다. 제거 전에 큐에 들어간 완료와 재생성 뒤 도착한 이전 세대 완료를 각각 거부했다. 총 8건에서 화면과 수명 상태가 유지됐다. |
| 종료 | 작업자 메시지 한 건을 폐기하고 효과를 취소했다. 종료 뒤 작업자 게시와 이전 명령은 거부됐으며 구독 0개와 lease 만료를 확인했다. |

새 세션을 설치한 뒤 이전 세션을 해제하고 제거 효과의 콜백을 실행한다. 이 순서의 회귀 검출을 확인하려고 격리 사본에서 이전 세션 해제 한 줄을 제거했다. 해당 변형은 빌드됐고 제거 콜백이 이전 핸들을 거부해야 한다는 검사에서 종료 코드 1로 실패했다. [원래 수명 엔진](../../prototypes/lifecycle-study/lifecycle.hpp) · [실패 검출 원자료](../../benchmarks/results/phase3/2026-11-24/integrated-lifetime-01/negative-control/summary.json)

Release 회귀 CTest **16개**와 ASan 통합 CTest **1개**가 통과했다. 수명 실험 옵션을 끈 별도 마크업 단독 빌드에서도 기존 선택 API 테스트가 통과했다. 통합 예제의 두 번역 단위를 ASan 및 디버그 정보로 빌드했다. 별도로 실행한 두 작성 경로의 Release·ASan 출력 해시가 일치했고 sanitizer 진단은 없었다. 최초 빌드의 동명 `app.hpp` 선택 오류는 DSL 헤더 경로를 명시해 수정했다. [ASan 빌드 근거](../../benchmarks/results/phase3/2026-11-24/integrated-lifetime-01/verified/asan-compile-evidence.json)

**P3-09 완료.** 검증 범위는 등록된 Editor Shell 및 단일 UI 소유 스레드다. 제품 Core의 스레드 경쟁·설치·ABI, 실제 GPU 자원과 멀티윈도우·표시는 추가 검증이 필요하다. **G3는 차단 상태**이며 이 결과를 P3-08의 Architecture 근거에 반영했다. [로드맵](../ROADMAP_STATUS.md#p3-09) · [G3 잔여 조건](../PHASE3_DESIGN_BASELINE_DRAFT.md#g3-판정과-남은-검증)

## 재현

MSVC x64 개발자 셸에서 새로운 출력 폴더를 사용한다. 두 구성은 같은 Release 최적화를 사용하고 ASan 구성에 계측과 디버그 정보를 추가한다.

```powershell
$b = 'out/p3-integrated-lifetime-repro'
$a = 'out/p3-integrated-lifetime-asan-repro'
$opts = @('-DBUILD_TESTING=ON', '-DGUI_BUILD_P3_MARKUP_STUDY=ON', '-DGUI_BUILD_LIFECYCLE_STUDY=ON')
cmake -S . -B $b -G 'Ninja Multi-Config' @opts -DGUI_BUILD_DSL_AOT=ON
cmake --build $b --config Release --target gui_phase3_integrated_lifetime gui_phase3_selected_api `
  gui_phase3_markup gui_phase3_designer gui_phase3_nested_editor gui_lifecycle_counts gui_lifecycle_timing `
  gui_dsl_component_tests gui_declarative_dsl_tests gui_authoring_declarative_dsl gui_dsl_aot_tests gui_authoring_dsl_aot
ctest --test-dir $b -C Release --no-tests=error --output-on-failure `
  -R '^(phase3_(integrated_lifetime|selected_api|markup|designer|nested_editor|assessment|sensitivity|quality_gates)_contracts|lifecycle_native_contracts|dsl_aot_(equivalence|codegen|source_mapping)_contracts|dsl_aot_recording_acceptance|dsl_named_component_contracts|declarative_dsl_(language_contracts|recording_acceptance))$'
cmake -S . -B $a -G 'Ninja Multi-Config' @opts -DCMAKE_EXPORT_COMPILE_COMMANDS=ON `
  '-DCMAKE_CXX_FLAGS=/fsanitize=address /Zi' '-DCMAKE_EXE_LINKER_FLAGS=/INCREMENTAL:NO /DEBUG'
cmake --build $a --config Release --target gui_phase3_integrated_lifetime
ctest --test-dir $a -C Release --no-tests=error --output-on-failure -R '^phase3_integrated_lifetime_contracts$'
$exe = 'prototypes/phase3-markup/Release/gui_phase3_integrated_lifetime.exe'
python tools/run_phase3_integrated_lifetime.py --executable "$b/$exe" --output out/p3-integrated-native-repro
python tools/run_phase3_integrated_lifetime.py --executable "$a/$exe" --output out/p3-integrated-asan-native-repro
```
