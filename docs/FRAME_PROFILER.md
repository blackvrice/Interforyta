# P8-04 프레임 프로파일러

Windows Settings에서 `F11`을 누르면 현재 창의 프레임 프로파일러가 열린다. 언어 메뉴를 열면 새 레이아웃 계산 시간이 표시되고, 같은 메뉴를 다시 그리면 `Layout reused`가 표시된다. `F11`을 다시 누르거나 보조 창을 닫으면 수집을 끈다. 각 Settings 창이 프레임 번호와 최근 샘플을 관리한다.

| 항목 | 측정 범위 |
|---|---|
| Update | Settings의 상태 읽기, 스타일 해석, 레이아웃 갱신 여부 계산 |
| Layout | 노드 입력 구성, measure, arrange. 기존 프레임 재사용 시 결측 |
| Display list | 표시할 Settings 도형·텍스트와 선택 장식 구성, DisplayList 생성 |
| Render preparation | DisplayList 재생 및 지오메트리 준비, 글리프 처리, 현재 백버퍼 획득 |
| Upload staging | CPU 측 버퍼 생성·기록과 복사 명령 준비. Geometry·Texture B는 실제 프레임 통계 |
| Command recording | 명령 목록 초기화, 렌더 패스·합성·선택적 타임스탬프 기록 |
| Queue submit · Present call | 각각 CPU의 큐 제출과 DXGI `Present` 호출 경과 시간 |
| GPU render pass | 업로드 명령 뒤부터 UI 렌더 및 합성 resolve가 끝날 때까지의 큐 타임스탬프 차이 |

프로파일러는 처음에 꺼져 있다. CPU 프레임 번호와 GPU 샘플 번호를 함께 표시한다. GPU 결과는 펜스가 완료된 뒤 조회하며, 한 샘플이 대기 중이면 다음 프레임은 CPU 단계만 수집할 수 있다. 타임스탬프 지원이 없는 장치에서는 해당 값이 결측이다. 표는 프레임 내부 단계별 시간이다. Win32 메시지 처리, 표면 크기 변경, 화면에 픽셀이 나타나기까지의 지연은 다른 경계에 속한다.

## SDK 계약

`presentProfiledSurface()`는 CPU 단계, 기존 `FrameStatistics`, 선택적 GPU 티켓을 반환한다. `measure_gpu=false`로 CPU 단계만 수집한다. `pollSurfaceTiming()`은 제출이 진행 중일 때 빈 값을 즉시 반환한다. 완료한 값은 해당 티켓으로 한 번 읽을 수 있다. `discardSurfaceTiming()`은 대기 없이 샘플을 버린다. 표면을 실제로 리사이즈하거나 분리하거나 장치를 교체하면 이전 티켓이 만료된다. 일반 Settings 경로는 `presentSurface()`를 사용한다.

## 재현 및 비용 측정

```powershell
cmake --build build --config Release --target gui_sdk_settings
ctest --test-dir build -C Release -R '^sdk_settings_warp_frame_profiler$' --no-tests=error --output-on-failure
& ./build/Release/gui_sdk_settings.exe --verify-frame-profiler --validation
& ./build/Release/gui_sdk_settings.exe --profile-frames --warp
& ./build/Release/gui_sdk_settings.exe --profile-frames
```

검증은 격리된 데스크톱에서 `F11` 보조 창, 레이아웃 갱신과 재사용, 동일 픽셀, 타임스탬프와 프레임 일치, 티켓 만료를 확인한다. 비용 측정은 같은 숨은 Settings 창에서 `off`, `cpu`, `cpu_gpu`의 순서를 6라운드 동안 순환한다. 각 모드와 라운드의 준비 8프레임 뒤 24프레임을 기록한다. 큐 완료와 타임스탬프 회수는 모든 모드의 `WM_PAINT` 경과 시간 측정 뒤에 수행한다. 동일한 장치·DPI·레이아웃·글리프 캐시를 사용하며 라운드 중앙값 차이를 지표로 삼는다. 이 수치는 보조 창 그리기 비용과 실제 디스플레이 지연을 제외한 계측 경로의 관측값이다.

## Windows 검증 결과

520×236, 96 DPI Settings에서 장치·모드별 144개씩 총 864프레임을 기록했다. 두 장치에서 각각 122,720픽셀이 계측 전후에 일치했다. GTX 1660 SUPER validation 오류는 0건이었다.

| D3D12 장치 | 비활성화 `WM_PAINT` 중앙값 | CPU 전용의 라운드 대응 차이 | CPU·GPU의 라운드 대응 차이 | GPU 렌더 패스 중앙값 |
|---|---:|---:|---:|---:|
| WARP | 2.121 ms | +0.087 ms | −0.045 ms | 1.467 ms |
| GTX 1660 SUPER | 3.844 ms | −0.250 ms | −0.333 ms | 0.031 ms |

차이는 같은 라운드의 비활성화 중앙값을 뺀 뒤 여섯 값을 다시 중앙값으로 집계했다. 차이의 부호가 라운드마다 바뀌어 이 측정에서 계측 고유 비용을 분리하기 어렵다. 원자료에는 각 라운드 중앙값, 단계별 시간, p95를 보존했다.

Release 65개, 설치 소비자 1개와 설치 예제 18개, AddressSanitizer 12개, SDK·Settings 12개가 통과했다. [원자료와 집계](../benchmarks/results/phase8/2026-11-25/frame-profiler-01/summary.json)
