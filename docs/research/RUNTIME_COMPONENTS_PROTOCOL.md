# R4 사전 규약 — 구성 요소 생성·배치 변경·상태 갱신·제거

등록일 **2026-10-29 · Asia/Seoul**. 기준 기능 source `5a1cc73`.
[고정 JSON 과제](../../fixtures/runtime-components.json)와 headless domain 계약을 먼저 고정한다.
등록 시점의 범위는 headless domain 계약이었다. R3는 별도 desktop 조건 충족 후 재개한다.

## 작업과 관찰

각 대상에서 100/1,000/10,000개의 authored component unit을 가상화 없이 구성한다.
과제의 unit은 Qt live item, Slint live component, ImGui 해당 frame의 제출 단위, RmlUi live element다.
이는 서로 같은 native allocation/객체 수를 뜻하지 않는다. count는 C++ model 숫자를 복사하지 않고
해당 host의 실제 UI/frame에서 관찰해야 한다. 지원하지 못하면 unsupported/실패로 남긴다.

한 cycle은 다음 순서다. cycle마다 새 subtree/frame workload를 사용한다.

1. **create**: 1440px 폭, 4열의 구성 요소 N개를 만들고 초기 label `Item i`/version 0을 관찰한다.
2. **narrow_layout**: 폭을 800px로 바꾸고 2열과 실제 bounds/content height를 관찰한다.
3. **state_update**: index `(cycle * 997) % N`에 version `cycle + 1`을 적용한다.
   실제 label `Updated Item {index} #{version}`과 version을 함께 관찰한다.
4. **destroy**: 해당 subtree/제출 workload를 제거하고 관찰 unit 수 0과 probe 부재를 확인한다.

padding/gap은 20px, cell 높이는 64px, breakpoint는 1000px다.
cell width는 `(containerWidth - 2*padding - (columns-1)*gap) / columns`다.
content height는 `2*padding + rows*64 + (rows-1)*20`이며 제거 후 0이다.
native layout 엔진에 이 제약을 주고 나온 값을 조회한다. oracle 좌표를 그대로 그림에 복사하는
구현으로 native layout 성능을 주장하지 않는다. host가 수동 좌표 배치를 쓰면 별도 variant로 밝힌다.

전체 N개의 UI geometry를 검증하는 과제는 아니다. 첫 행/중간/마지막 ID `{0, floor(N/2), N-1}`를
중복 없이 정렬해 관찰하고, state_update에는 갱신 target도 추가한다. 오차는 0.5px 이하다.
unit count, probe ID/label/version, 폭/열/content height를 함께 확인한다.
UI로부터 읽지 않은 expected 값이나 model-only count는 completion evidence가 아니다.
root/label/bounds 관찰 경계와 adapter 구현은 후속 native 연결에서 검토해야 한다.

## 반복과 시간 범위

대상×세 크기×fresh process 세 회차 = 36개 process 계획이다.
각 process는 warmup 20 cycle과 측정 100 cycle, cycle당 네 요청이다.
계획은 측정 14,400개와 warmup 2,880개다. pilot은 12개 process, warmup 1/측정 2 cycle로 별도다.
framework 순서를 회차마다 좌회전하고 크기 순서를 회차마다 뒤집는다.
실패·timeout·unsupported는 보존하고 성공한 다른 run으로 채워 넣지 않는다.

dispatch는 native API 호출 직전→반환, observed는 같은 시작→검증된 관찰 완료다.
observed에는 dispatch, event/frame scheduling, adapter 조회 비용이 포함된다. 둘을 더하지 않는다.
request deadline은 5초다. 정확한 native CPU layout/creation partition은 별도 hook 검증 전에는 주장하지 않는다.
`layout_cpu_ms`, GPU time, input-to-display는 null이다. renderer/backend/VSYNC와 unit 구성 차이가
해소되지 않은 값을 framework 순위로 바꾸지 않는다.
run별 nearest-rank P50/P95/P99, min/max/mean/표본 표준편차를 계산하되 warmup을 제외한다.
같은 process의 연속 요청을 독립 fresh-process 표본으로 취급하지 않는다.

## 현재 구현과 허용되는 결론

- `ComponentWorkload`는 실제 C++ domain 객체의 label/version/수명과 **예상** bounds를 제공한다.
  UI 엔진·GraphicsSDK renderer·native component tree가 아니다. headless 실행 시간을 성능 표본으로 쓰지 않는다.
- `runtime_components.py --plan`은 `status=not_run`과 `native_execution_verified=false`인 실행 계획을 만든다.
- `--validate`는 주어진 JSON의 계약·순서·geometry·state·시간 값 형식과 설명 통계를 검사한다.
  `status=contract_passed`는 실제 native 실행, provenance, 화면 또는 source/binary 일치를 인증하지 않는다.
  출력은 계속 `native_execution_verified=false`다. 단위 검사에서 만든 가상 trace는 성능 자료로 저장하지 않는다.
- 실제 native 측정기는 source/binary/fixture hash, 실제 명령·exit, ready preflight, 관찰 출처와 capture를
  별도로 연결해야 한다. 같은 native source로 정확성과 실패 검출을 확인한 뒤 pilot/본 실행을 진행한다.

등록 도구와 C++ 계약은 GUI 없는 CTest에 포함한다.

2026-11-10 창 없는 실행 파일에서 네 프레임워크의 항목 수, 배치, 상태, 제거를 검사했다.
Slint와 ImGui는 수동 배치 변형을 사용한다. 검증 수집기는 pilot cycle 수를 재사용하고
`execution_mode=headless-correctness`로 기록한다. 표시 환경에서의 공통 화면 확인과 공식 성능 수집은
이 검증과 별도 단계로 유지한다. [프레임워크 연결 결과](RUNTIME_COMPONENTS_REPORT.md)

별도 `offscreen-correctness` 모드는 구성 요소 100개의 첫 cycle에서 네 상태의 렌더링을 저장한다.
viewport는 기존 폭과 900px 높이를 사용한다. 각 캡처는 관찰 시간 기록 뒤에 수행한다.
픽셀 검사 범위는 카드 경계, 글자 픽셀, 첫 카드의 상태 갱신, 제거 후 배경이다.
출력은 화면 밖 렌더링 검증으로 분류한다. [프레임 결과](RUNTIME_COMPONENTS_REPORT.md#2026-11-10-화면-밖-렌더링)

`window-preview`는 사람이 진행하는 한 cycle의 Windows 미리보기다. 실제 렌더러의 출력이 공통 창을
거치며 단계 사이에 사용자 입력을 기다린다. `win32-preview-correctness`는 숨긴 창으로 같은
그리기 코드를 실행하고 원본 RGB와 메모리 비트맵을 비교한다. 두 모드는 정확성 범위로 기록한다.
[미리보기 구현과 검증](RUNTIME_COMPONENTS_REPORT.md#2026-11-10-windows-단계별-미리보기)

숨긴 미리보기 입력 검증은 `PostMessageW`로 테스트 창의 메시지 큐에 `WM_KEYDOWN`과
`WM_CLOSE`를 보낸다. 최초 진행 키 세 가지, 반복 입력 세 가지, 무관한 키, Esc 및 창 닫기를
검사한다. 미리보기 실행 기록은 `WM_PAINT`와 `GdiFlush`가 완료된 단계의 종료 입력을 남긴다.
실제 화면의 입력 확인과 표시 지연 계측에는 별도 관찰이 필요하다.
[Windows 키 메시지](https://learn.microsoft.com/en-us/windows/win32/inputdev/wm-keydown) ·
[미리보기 입력 검증 결과](RUNTIME_COMPONENTS_REPORT.md#2026-11-11-미리보기-입력-검증과-실행-기록)

## 화면 밖 RGB 성능 예비 측정

추가 규약 `r4-offscreen-rgb-pilot-v1`은 기존 R4의 네 프레임워크, 세 크기, 요청 순서와
pilot cycle 수를 사용한다. 순서는 Qt Quick, Slint, Dear ImGui, RmlUi이며 각 대상에서
100 → 1,000 → 10,000개를 새 프로세스로 실행한다. 각 프로세스는 준비 1 cycle과 측정 2 cycle이다.
[추가 규약](../../fixtures/runtime-components-offscreen-pilot.json)

| 기록 | 구간 |
|---|---|
| `dispatch_ms` | 요청 직전부터 어댑터 요청 API의 반환까지 |
| `observed_ms` | 같은 시작점부터 항목 수·배치·상태 검증까지 |
| `render_readback_ms` | 관찰 검증 뒤 렌더러를 호출하기 직전부터 RGB 버퍼가 반환될 때까지 |
| `request_to_rgb_ms` | 요청 직전부터 같은 RGB 반환점까지의 전체 시간 |

간격은 `std::chrono::steady_clock`으로 잰다. 관찰과 RGB 반환의 각 구간 제한은 5초, 요청 전체
제한은 10초, 프로세스 제한은 150초다. 요청 구간은 반환 후 판정한다. 기준을 벗어난 RGB 요청은
관찰·렌더링·전체 시간을 실패 로그에 남긴다. `request_to_rgb_ms`에는 앞선 단계가 포함되므로
다른 열과 합산하지 않는다. Dear ImGui의 CPU draw list 구성은 관찰 단계에 포함된다. Qt와 Slint는
소프트웨어 렌더링과 버퍼 복사를, 두 OpenGL2 경로는 출력과 `glReadPixels`를 사용한다.
[C++ 단조 시계](https://eel.is/c++draft/time.clock.steady) · [OpenGL 픽셀 읽기](https://learn.microsoft.com/en-us/windows/win32/opengl/glreadpixels)

모든 요청에서 실제 RGB 크기와 배경·첫 카드·글자 표식을 검사한다. 제거 단계는 버퍼 전체가 배경인지
확인한다. 첫 준비 cycle의 네 프레임은 메모리에 두었다가 측정 후 저장하고 기존 이미지 계약으로
확인한다. 원시 시간과 별도로 준비를 제외한 각 프로세스의 최소·중앙값·최대를 제공한다. 요청당
측정 표본은 두 개다. 실패는 보존하고 다른 실행으로 표본을 채우지 않는다.

이 결과는 화면 밖 버퍼까지의 예비 진단으로 분류한다. 표시 환경의 성능 pilot, GPU 시간,
입력 후 실제 표시까지의 시간과 프레임워크 순위는 별도 범위다.

## Windows 프로세스 CPU와 메모리

2026-11-11 추가 규약 `r4-win32-process-resources-v1`은 화면 밖 예비 측정의 모든 요청 앞뒤에
프로세스 자원을 읽는다. 요청 직전 샘플과 RGB 버퍼 반환 직후 샘플을 `process_resources`에
보존한다. 메모리 API 호출은 `steady_clock`으로 기록하는 요청 시간의 바깥에서 실행한다.
[추가 규약](../../fixtures/runtime-components-process-resources.json)

`GetProcessTimes`의 kernel/user 누적 100ns 카운터 차이를 합산해 `cpu_ms`를 계산한다.
이 값은 모든 프로세스 스레드의 CPU 시간을 포함하며 두 카운터 조회 사이의 계측 비용도 포함한다.
여러 코어를 사용하면 같은 요청의 경과 시간을 넘을 수 있다. 원시 카운터의 단조성과 차이 계산을
검증하며 0인 차이도 보존한다.
[Windows CPU 시간 API](https://learn.microsoft.com/en-us/windows/win32/api/processthreadsapi/nf-processthreadsapi-getprocesstimes)

`K32GetProcessMemoryInfo`의 `PrivateUsage`와 `WorkingSetSize`를 바이트로 기록한다.
private memory는 프로세스에 커밋된 private memory이고 working set은 현재 물리 메모리에
상주한 페이지다. 요청 앞뒤의 두 값은 각 시점의 샘플이다. 프레임워크 캐시, 공통 host와 RGB 버퍼,
메모리에 보관한 준비 프레임도 포함한다. 제거 뒤의 수치는 같은 프로세스의 나머지 자원을 포함한다.
[Windows 메모리 카운터](https://learn.microsoft.com/en-us/windows/win32/api/psapi/ns-psapi-process_memory_counters_ex)

CSV에는 CPU 차이와 요청 앞뒤의 메모리 값을 추가한다. 준비 cycle을 제외하고 조합별 두 표본의
최소·중앙값·최대를 제공한다. API 실패 또는 잘못된 카운터는 실패로 보존한다.

## OpenGL 렌더링 구간의 GPU 시간

2026-11-11 추가 규약 `r4-opengl-time-elapsed-v1`은 Dear ImGui와 RmlUi의 화면 밖 렌더링에서
`GL_TIME_ELAPSED` 쿼리를 사용한다. OpenGL 3.3 또는 `GL_ARB_timer_query` 지원, 함수 포인터와
쿼리 카운터 비트 수를 확인한다. 장치의 vendor·renderer·version과 카운터 비트 수를 보존한다.
[추가 규약](../../fixtures/runtime-components-gpu-timing.json) ·
[Khronos 타이머 쿼리 규격](https://registry.khronos.org/OpenGL/extensions/ARB/ARB_timer_query.txt)

쿼리는 프레임버퍼의 생성·연결·지우기 뒤에 시작하고 각 프레임워크 렌더러의 명령 제출 뒤에
끝낸다. RGB readback 후 `GL_QUERY_RESULT`로 나노초 결과를 회수한다. GPU 값에는 이 구간의
OpenGL 명령 완료까지 경과한 시간이 들어가며 CPU 제출 사이의 대기 영향도 포함될 수 있다.
`render_readback_ms`에는 쿼리 설정과 결과 회수 비용이 포함된다.

Qt Quick과 Slint의 소프트웨어 렌더러는 `software-renderer` 상태와 null 값을 남긴다.
OpenGL 타이머를 지원하지 않는 장치는 `timer-query-unavailable` 상태와 null 값을 남긴다.
쿼리가 지원되는 장치의 생성·시작·종료·결과 조회 오류는 실패 처리한다.

각 요청의 `gpu_timing.elapsed_ns`와 `elapsed_ms`를 대조한다. CSV의 GPU 열에는 지원 상태와
시간을 기록하며 null 시간은 빈 칸으로 보존한다. 준비를 제외한 두 표본의 최소·중앙값·최대를
구한다. 실제 창 표시와 입력 후 표시까지의 시간은 후속 관찰 범위다.

## OpenGL 백엔드 draw·texture upload

2026-11-11 추가 규약 `r4-opengl-backend-work-v1`은 고정된 Dear ImGui·RmlUi OpenGL2
백엔드의 `glDrawElements`, `glTexImage2D`, `glTexSubImage2D` 호출을 기록한다. R4 대상은
원본 백엔드를 계측용 translation unit에서 컴파일한다. 일반 UI 대상은 원본 백엔드로 빌드한다.
[추가 규약](../../fixtures/runtime-components-renderer-work.json)

각 요청 직전 스레드별 카운터를 초기화하고, 요청·관찰·렌더링·RGB 반환까지의 백엔드 호출을
합산한다. `draw_calls`는 `glDrawElements` 호출 수이고 `submitted_indices`는 `count` 인자의
합계다. 같은 정점을 여러 번 참조하면 인덱스도 여러 번 집계된다.
[OpenGL draw API](https://learn.microsoft.com/en-us/windows/win32/opengl/gldrawelements)

고정된 백엔드의 텍스처 전송은 RGBA·UNSIGNED_BYTE 형식이다. 데이터 포인터가 있는 생성·부분
갱신 호출마다 `width × height × 4`를 `texture_upload_bytes`에 합산한다. 이 값은 API에 지정한
논리적 texel 데이터 크기다. 행 간격과 드라이버 내부 전송량을 평가하려면 추가 관찰이 필요하다.
프레임버퍼 할당과 RGB readback은 공통 host에서 실행한다.
[OpenGL 텍스처 생성](https://learn.microsoft.com/en-us/windows/win32/opengl/glteximage2d) ·
[OpenGL 텍스처 부분 갱신](https://learn.microsoft.com/en-us/windows/win32/opengl/gltexsubimage2d)

Qt Quick·Slint는 `software-renderer` 상태와 null 카운터를 기록한다. CSV는 null을 빈 칸으로
보존하고, 지원되는 백엔드의 준비 cycle을 제외한 최소·중앙값·최대를 제공한다. 호출 계측에
드는 CPU 비용은 같은 실행의 시간 지표에 포함된다.

## 화면 밖 예비 측정의 프로세스 반복

2026-11-11 추가 규약 `r4-offscreen-replicates-v1`은 같은 RGB 예비 측정을 조합마다 세 번의
새 프로세스로 실행한다. 각 프로세스는 준비 1 cycle과 측정 2 cycle을 사용한다. 기존 계획
생성기의 순서를 사용해 프레임워크 순서를 회차마다 좌회전하고 카드 수 순서를 회차마다 뒤집는다.
전체 실행은 36개 프로세스, 준비 요청 144개, 측정 요청 288개다.
[추가 규약](../../fixtures/runtime-components-offscreen-replicates.json)

`--offscreen-replicates`는 회차별 디렉터리에 프로세스 기록과 캡처를 저장하며 CSV에 `round`를
기록한다. 원시 표본과 각 프로세스의 통계를 검증한 뒤, 회차 순서대로 세 프로세스의 중앙값을
모아 최소·중앙값·최대를 계산한다. 집계의 `n=3`은 프로세스 수이고 각 프로세스의 중앙값은 준비를
제외한 두 표본에서 계산한다.

프로세스가 누락·중복·실패하거나 같은 조합의 실행 파일, 렌더러 변형, GPU 장치·지원 상태가
바뀌면 반복 집계를 실패 처리한다. 실패한 실행의 원시 기록을 보존한다. 반복 통계는 지원되는
지표에 대해 제공하며, 소프트웨어 경로의 GPU·OpenGL 카운터 상태는 프로세스 기록에서 확인한다.

## RmlUi 뷰포트 geometry 검사 변형

2026-11-11 `rcss-flex-wrap-viewport-culling` 변형은 RmlUi의 DOM과 flex 배치를 생성한 뒤,
렌더러에서 compiled geometry의 모든 정점으로 경계를 계산해 보관한다. 각 draw의 translation을
적용한 경계가 뷰포트 바깥에 완전히 놓이면 draw 제출을 생략한다. 경계에 닿거나 일부가 보이면
기존 GL2 렌더러로 제출하고, transform이 지정된 경우에도 기존 렌더러로 제출한다.

geometry를 해제할 때 보관한 경계와 원본 backend handle을 함께 해제한다. 계측에는 경계 계산과
보관 비용도 포함된다. 원본 렌더러와 픽셀을 대조하고, 기존 개수·배치·상태 관찰 및 세 회차 반복
규약으로 같은 장면을 검증한다.

## 보관 반복 실행의 오프라인 대조

`tools/compare_runtime_components.py`는 `r4-offscreen-replicates-v1`으로 수집한 보관 실행 두 개를
검증하고 지원 지표 전체의 전후 차이를 JSON으로 저장한다. 네이티브 호스트를 실행하지 않으며,
기록에 남은 실행 파일·명령·절대 경로를 열거나 실행하지 않는다. 이전 RmlUi 변형도 해당 실행에
기록된 식별자로 검증하므로 현재 수집기의 변형 이름과 같을 필요는 없다.

```powershell
python tools/compare_runtime_components.py --before benchmarks/results/runtime-components/2026-11-11/offscreen-replicates-01 --after benchmarks/results/runtime-components/2026-11-11/offscreen-rml-viewport-01 --output out/my-r4-comparison.json
```

검증 대상은 등록된 fixture 해시, 36개 프로세스의 순서·성공·기록 해시·일관된 source manifest와
실행 파일 해시, 네이티브 관찰·RGB 계측·자원·GPU·renderer work 표본, 원시 CSV 전체,
프로세스별 통계와 세 회차의 중앙값 집계다. 준비 요청은 통계에서 제외한다. PNG는 실제 파일의
SHA-256과 헤더 크기를 검증하며, 원래 수집 단계의 텍스트·픽셀 내용 검사는 다시 실행하지 않는다.
각 경로는 보관 디렉터리 안의 파일이어야 하며 디렉터리 밖으로 향하는 링크도 거부한다.

두 실행의 workload·backend·GPU 장치/지원 상태·기록된 의존성·환경 조건이 같고 네이티브 관찰과
PNG 바이트가 일치해야 비교를 통과한다. 코드와 실행 파일 해시·변형은 달라도 되며 변경 내역을
출력한다. 지원 지표 집합이 달라지면 실패한다. 소프트웨어 경로의 미지원 지표를 0으로 채우지
않으며 기준 중앙값이 0이면 비율을 `null`로 기록한다. 차이는 `after - before`, 비율은
`after / before`다. 각 지표에 원래 세 프로세스의 중앙값과 min/median/max도 보존한다.

이 검증은 보관 자료의 내부 일관성 검사다. 과거 실행 파일이나 소스 파일의 현재 존재·해시를
확인하지 않고 새 네이티브 측정으로 간주하지 않는다. 수집 시점 차이와 기록되지 않은 환경
변수는 통제하지 못하므로 코드 변경만의 효과나 프레임워크 순위를 판정하지 않는다.
실패 시 새 결과를 만들지 않으며 기존 결과 파일을 덮어쓰지 않는다.
