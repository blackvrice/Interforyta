# R4 headless 준비 구현 결과

실행일 **2026-10-29 · Asia/Seoul**. 구현 source는 `04a8140`이다.
[사전 규약](RUNTIME_COMPONENTS_PROTOCOL.md)과 [JSON 과제](../../fixtures/runtime-components.json)를 고정했다.
**공통 C++ 작업 모델과 관찰 기록 검사, 실행 계획 생성까지 구현·검증했다.**
네 native host의 CREATE/LAYOUT/STATE 성능 수집은 아직 실행하지 않았다.

## 구현

`include/graphics-ui/research/runtime_components.hpp`의 `ComponentWorkload`는
100/1,000/10,000개 domain 객체, stable ID/label/version, 4열→2열의 예상 bounds, state update와
destroy 이후 접근 거부를 제공한다. 생성한 domain 객체 전체의 배치/label을 C++ 검사에서 확인했다.
update version 재사용·범위 밖 ID·잘못된 폭/count와 제거 후 조작은 거부한다.
이는 제품 Core나 native layout engine이 아니며 headless 실행 시간을 framework 성능으로 사용하지 않는다.
destroy는 domain 원소 제거이며 allocator capacity나 OS working set 감소를 주장하지 않는다.

`tools/runtime_components.py`는 다음을 제공한다.

- 고정 JSON의 타입/값 검사와 C++ fixture header 생성. generated header 재생성은 멱등이다.
- 회차별 framework 회전과 크기 순서 교차를 적용한 본/예비 계획. 계획은 항상 `status=not_run`이다.
- 미래 native trace의 순서·개수·warmup·유한 시간·deadline, 관찰 count/geometry와 갱신 label/version 검사.
- 갱신 target과 첫/중간/마지막 probe의 stale/누락/중복·잘못된 배치·제거 잔존을 거부하는 계약.
- warmup을 원시에 남기면서 설명 통계에서 제외하는 run별 집계.

주어진 JSON의 구조 검사가 실제 native 실행을 인증하지는 않는다.
`--validate`의 성공 출력도 `native_execution_verified=false`와 `ranking_allowed=false`다.
테스트에서 만든 가상 trace는 임시 디렉터리에서만 사용했으며 벤치마크 표본으로 보관하지 않았다.
native unit/frame 조회·source/binary/exit·capture·실제 renderer 확인은 후속 collector에서 연결해야 한다.

## 검증과 증거

네 competitor와 SDK probe를 모두 OFF로 지정한 별도 Windows/Release/MSVC 19.44 build다.
창을 띄우는 검사와 성능 수집은 실행하지 않았다.

| 항목 | 결과 | 근거 |
|---|---|---|
| headless configure/build | 통과 | [configure](../../benchmarks/results/runtime-components/2026-10-29/configure-01.json), [build](../../benchmarks/results/runtime-components/2026-10-29/build-01.json) |
| CTest | **10/10 통과** | [receipt](../../benchmarks/results/runtime-components/2026-10-29/contracts-01.json), [로그](../../benchmarks/results/runtime-components/2026-10-29/contracts-01.log) |
| Python | **104개 통과** | 위 CTest에 등록된 도구 검사, R4 추가 15개 포함 |
| C++ R4 계약 | 통과 | `runtime_components_model_contracts`: 세 크기의 전체 domain 원소·배치·갱신·수명 검사 |
| 본 계획 생성 | 36 jobs, 측정 요청 14,400개/준비 요청 2,880개 **계획** | [계획](../../benchmarks/results/runtime-components/2026-10-29/plan-01.json) |
| pilot 계획 생성 | 12 jobs, 측정 요청 96개/준비 요청 48개 **계획** | [pilot 계획](../../benchmarks/results/runtime-components/2026-10-29/pilot-plan-01.json) |

계획의 요청 개수는 실행한 측정 개수가 아니다.
[보관 감사](../../benchmarks/results/runtime-components/2026-10-29/validation-01.json)에 receipt/source와
출력 파일 hash, GUI OFF 설정 및 계획 개수 확인을 남겼다.

이전 source `5a1cc73`의 전체 CTest 12/12와 UI 304개는 [R3 기록](RUNTIME_IDLE_REPORT.md)에 있다.
현재 source의 최신 결과는 위 headless 10개이며 네 host의 UI 회귀를 새로 실행했다고 주장하지 않는다.
GraphicsSDK와 Sandbox는 수정하지 않았고 사용자 ROADMAP 수정도 보존했다.

## 재현과 다음 단계

```powershell
cmake -S . -B out/r4-headless -G "Visual Studio 17 2022" -A x64 -DGUI_BUILD_QT=OFF -DGUI_BUILD_SLINT=OFF -DGUI_BUILD_IMGUI=OFF -DGUI_BUILD_RMLUI=OFF -DGUI_BUILD_SDK_PROBE=OFF
cmake --build out/r4-headless --config Release --parallel 2
ctest --test-dir out/r4-headless -C Release --output-on-failure
python tools/runtime_components.py --plan --output out/my-new-r4-plan.json
python tools/runtime_components.py --plan --pilot --output out/my-new-r4-pilot-plan.json
```

계획/검사 결과는 새 output만 허용한다. generated C++ header만 build 입력으로 재생성한다.
다음은 네 native host의 실제 구성 요소 생성·배치·state 관찰 adapter와 collector 연결이다.
관찰 source/count/bounds를 oracle 입력과 분리해 검토하고 UI 정확성을 검증한 뒤 pilot/본 측정을 수행한다.
R3의 긴 전경 재측정은 사용자가 PC를 비울 수 있는 구간에 별도로 재개한다.
P1-11/13/14 및 G1, 제품 Core/최종 아키텍처는 계속 미완료다.
