# P9-06 전문 앱 통합·장시간 검증

Media Editor의 실제 H.264 Preview와 Game Editor의 D32 깊이 Viewport를 각각 실제 Win32 프로세스에서 실행한다. 두 데모의 기존 입력·모델·Dock·GraphicsSDK 경로를 통해 반복 편집하며, 테스트 창은 숨겨 놓고 다른 전경 창에 입력을 보내지 않는다.

## 재현

```powershell
cmake -S . -B out/editor-integration -DGUI_BUILD_CORE_EXAMPLES=ON -DGUI_BUILD_SDK_ADAPTER=ON -DBUILD_TESTING=ON
cmake --build out/editor-integration --config Release --target gui_game_editor_win32 gui_media_editor_win32
ctest --test-dir out/editor-integration -C Release -R '^sdk_(media|game)_editor_soak_smoke$' --no-tests=error --output-on-failure
python tools/run_editor_soak.py --build-dir out/editor-integration --output out/editor-soak-01
```

실행기는 두 편집기를 WARP, 하드웨어 순서로 직렬 실행하며 D3D12 검증을 켠다. 각 앱은 24회 워밍업, WARP 60초 또는 하드웨어 300초의 활성 입력, 20초 유휴를 수행한다. 활성 반복 시작 간격은 최소 250ms이고, GPU 작업이 길면 실제 작업 완료를 기다린다. `--adapter`, `--warp-active-seconds`, `--hardware-active-seconds`, `--idle-seconds`, `--warmup`으로 독립 실험을 수행할 수 있다. 새 출력 디렉터리만 사용하며 실행 파일 SHA-256, 명령, 원본 샘플, 오류/종료 상태를 보존한다.

CTest는 WARP에서 4회 워밍업과 3초 활성·2초 유휴의 짧은 회귀를 실행한다. 장시간 측정은 위 실행기로 별도 수행한다.

## 반복하는 사용 과제

- **Media**: 타임라인 클립 이동·복구, 실제 H.264 스크럽과 과거 두 프레임의 역순 회수, 흑백 효과와 모의 믹서의 상태 변경·복구, Preview 리사이즈·분리·Dock 파일 복원, 이전 표면 티켓의 명시적 폐기, 최초 장면 복구 및 GPU 픽셀 대조.
- **Game**: 대규모 Node Graph의 줌·팬과 선택, 3D 객체 피킹·궤도 회전·거리 조절, 속성 변경과 역편집, 자산 객체 생성·삭제, Viewport 리사이즈·분리·Dock 파일 복원, 기준 3D 픽셀의 전체 일치. Graph 입력 중에는 3D 제출이 증가하지 않는다.

모든 반복에서 모델과 Dock 내용을 대조하며, 마지막 종료에서는 회수되지 않은 GPU 표면 티켓을 가진 채 창을 닫는다.

## 계측과 판정 기준

워밍업 뒤 동일한 화면·모델 상태에서 GPU 작업을 모두 완료한다. 활성 구간 동안 약 5초 간격 및 시작·종료 시점에 샘플링한다. `resourceStatistics()`로 SDK의 자원 개수·할당 바이트·미완료 GPU 작업과 프레임 티켓을 기록하고, Windows API로 프로세스 PrivateUsage, WorkingSetSize, CPU 시간, GDI/USER 핸들 수를 읽는다.

| 항목 | 통과 조건 |
|---|---|
| 기능·GPU | 모델 및 GPU 픽셀 대조 통과, 잘못된 이전 표면 티켓 거부, 유효한 창 소유권, 종료 성공 |
| 자원 수명 | 모든 완료된 체크포인트의 SDK 자원 수·바이트·device generation 동일, 미완료 native 및 논리 프레임 0 |
| OS 핸들 | 워밍업 뒤 GDI/USER 핸들 동일 |
| PrivateUsage | 활성 peak 증가 ≤64 MiB, 마지막 1/4 표본의 중간값과 첫 1/4 표본의 중간값 차이 ≤16 MiB, 유휴 종료 시 최초 대비 증가 ≤32 MiB |
| 유휴 | 메시지 대기 중 추가 GPU Present 0, 프로세스 CPU 사용량은 단일 논리 코어 기준 평균 5% 이하 |

위 메모리 판정은 샘플 작업 공간의 반복 편집에 적용한다. SDK 할당 바이트는 GPU 프로세스의 실제 VRAM residency와 별개이며 PrivateUsage는 프로세스 커밋 메모리다. WorkingSetSize도 원본에 기록하되 운영체제에 의한 변동을 별도로 관찰한다.

검증 실행기는 프로그램이 보고한 종료 요약을 신뢰하기 전에 원본 JSONL에서 체크포인트 순서, 독립 메모리 추세 계산, CPU 계산, 자원 수명 및 실제 구동 시간을 다시 검사한다. 사용자 화면 관찰과 실제 입력 장치 측정, 오디오 출력의 정밀한 동기화 및 전체 에디터 제품의 무기한 동작은 별도 수용 범위다.

## 초기 측정에서 발견한 문제

첫 WARP Game 실행은 230회 편집 뒤의 활성 PrivateUsage peak가 22.85 MiB 증가했고, 처음·마지막 1/4의 중간값 차이는 21.59 MiB로 16 MiB 기준을 초과했다. 20초 유휴 종료 시에는 최초 대비 1.88 MiB 증가했으며 SDK 자원과 OS 핸들 수는 유지됐다. 이 실패 기록을 보존한다.

1× DPI에서 불투명 RGBA8/D32 Viewport 또는 모든 실제 픽셀 알파가 255인 RGBA8 업로드가 불투명 clear 위에 UI 오버레이 없이 놓이면 직접 합성한다. 범용 알파 합성의 세 RGBA16Float 중간 타깃과 resolve를 생략한다. 스케일·클리핑·레터박스는 일반 경로의 snapped geometry와 UV 식을 공유하며, 알파가 있는 입력은 일반 경로를 사용한다. 일반 경로와 직접 경로의 64×48 깊이 장면 및 17×13 레터박스 출력 전체, draw call 수(2→1), 반투명 fallback을 검증한다. [SDK 계약](SDK_RENDERER.md#win32-settings와-viewport)


표면 이동 시에는 `retireSurfaceFrames()`로 fence와 이전 표면 티켓만 정리하고, 같은 자식 HWND와 swapchain을 유지한다. 빈 Preview는 이전 영상을 숨기고, 분리 창 파괴 전에 GPU 자식 창을 메인 창에 숨겨 옮긴다. 리사이즈·분리·복원마다 현재 부모와 HWND 동일성을 검증한다. 표면 외 티켓은 계속 회수할 수 있다.

### 물리 GPU 검증 환경에서의 제한

고정 SDK `9ae01bb7cd7d5dae23f1064b20ee6641e0117848`, NVIDIA GeForce GTX 1660 SUPER (드라이버 621.01), 동일 PrivateUsage 기준으로 아래 실패를 관측했다. 자원·핸들 개수와 미완료 작업 조건은 각 체크포인트에서 일치했다.

| Media 빌드 | 활성 구간·반복 | 최초 대비 PrivateUsage | 결과 |
|---|---:|---:|---|
| D32에만 직접 합성 | 5.14초 / 18회 | +232.36 MiB | peak 초과, 실행 중단 |
| HWND·swapchain 유지 추가 | 5.16초 / 17회 | +210.28 MiB | peak 초과, 실행 중단 |
| 불투명 영상 직접 합성 추가 | 15.07초 / 9회 | +23.87 MiB | tail 초과, 유휴 종료 후 실패 |

활성 반복 횟수와 실행 시간이 다르므로 위 결과는 통제된 성능 전후 비교가 아니다. 각 실패를 보존한다. 마지막 실행은 15초 진단으로 300초 수용을 대체하지 않는다.

분리 진단은 GraphicsUI, HWND, 미디어 디코딩 없이 동일 pinned SDK의 D3D12 장치에 512×384 RGBA8 render target을 생성·해제한다. 40회 워밍업 이후 400회까지 같은 프로세스에서 동기 제출·회수 또는 단순 생성·해제를 반복했다. 독립 실행 10개에서 얻은 PrivateUsage 증가는 다음과 같다.

| 단독 SDK 시나리오 | validation on | validation off |
|---|---:|---:|
| 빈 명령 목록 새로 생성·제출·완료 | 0.00 MiB | 0.00 MiB |
| 빈 명령 목록 재사용·제출·완료 | 0.00 MiB | 0.00 MiB |
| 텍스처 생성·즉시 해제 | +122.00 MiB | 0.00 MiB |
| 렌더 타깃 clear·새 명령 목록 | +72.36 MiB | 0.00 MiB |
| 렌더 타깃 clear·재사용 명령 목록 | +72.46 MiB | 0.00 MiB |

모든 시나리오의 종료 자원은 0, 미완료 제출은 0이고, validation 켠 실행에서 오류 카운트는 0이다. SDK 통계는 드라이버·validation 내부 메모리를 포함하지 않는다. 이 증거는 **현재 고정 SDK·D3D12 validation·GPU 드라이버 조합**만의 현상을 재현하며 특정 드라이버 내부 구현의 원인이나 영구 누수임을 단정하지 않는다. validation을 생략하거나 사전 메모리 기준을 변경해서 PASS를 만들지 않는다. 물리 GPU 300초+20초 validation 실행의 완전한 원본과 독립 판정이 확보될 때까지 P9-06 및 G9는 완료 처리하지 않는다.

### 최종 WARP validation 장시간 결과

| 앱 | 활성/유휴(초) | 반복 | 대조 픽셀 | Private peak/tail/final 증가(MiB) | 유휴 CPU/Present |
|---|---:|---:|---:|---:|---:|
| Media | 60.1133 / 20.0146 | 230 | 82,735,600 | 4.23 / 4.16 / 2.32 | 0% / 0 |
| Game | 60.0087 / 20.0080 | 229 | 67,369,968 | 8.44 / 6.27 / 1.30 | 0% / 0 |

두 실행 모두 checkpoint 수명과 핸들, shutdown, validation 픽셀 조건을 통과했다. 실제 적재 VRAM과 사용자 전경 지연은 이 수치에 포함하지 않는다.

### 물리 GPU 추가 대조 — 수용 실행 아님

동일한 최종 소스에서 Game validation-on 15초 진단은 활성 16.65초·8회, peak/tail +51.67 MiB, 5초 유휴 후 +48.55 MiB로 메모리 기준에 실패했다. 두 앱의 validation-off 대조는 동일 반복과 메모리·자원·유휴 조건을 사용했지만 활성 기간은 60초이고 validation을 끈 실험이다.

| 앱 | 활성/유휴(초) | 반복 | 대조 픽셀 | Private peak/tail/final 증가(MiB) | 유휴 CPU/Present |
|---|---:|---:|---:|---:|---:|
| Media | 60.7370 / 20.0101 | 79 | 28,417,880 | 0.02 / -2.30 / -4.11 | 0.234% / 0 |
| Game | 60.0013 / 20.0055 | 227 | 66,781,584 | 2.02 / 2.02 / -15.58 | 0.156% / 0 |

둘 다 프로그램의 기능·자원·메모리·idle 판정을 통과했다. 원래 validation-on 300초 수용을 충족하지 않으며, 실행 간 시스템 부하 차이가 있어 성능 개선 비율은 산출하지 않는다.

[원자료와 실행 증거 manifest](../benchmarks/results/phase9/2026-11-26/editor-integration-01/manifest.json). SDK 단독 분리 실행은 같은 경로의 `native-probe/probe.cpp`를 동일 pinned SDK의 Release 라이브러리(`/MD`, C++23, D3D12/DXGI/D3DCompiler/PSAPI/User32)와 빌드하고 `probe.exe <new|reuse|texture|clear-new|clear-reuse> hardware <on|off>`를 각각 새 프로세스로 실행했다.

## 최종 빌드·회귀 증거

- Release 전체 CTest **108/108**, 집중 SDK·편집기 6/6, 설치 Core-only 독립 소비자 Media 2/2·Game 4/4 통과.
- 기본 MSVC `/fsanitize=address` RelWithDebInfo에서 15개 중 13개 통과. 두 soak smoke는 주소 오류 보고 없이 PrivateUsage 한도로 실패했다(Game 활성 2.23초 +92.12 MiB, Media 활성 1.13초 +72.41 MiB). 기본 ASan 결과를 PASS로 대체하지 않는다.
- 같은 ASan 빌드에 `ASAN_OPTIONS=quarantine_size_mb=16:thread_local_quarantine_size_kb=64`를 적용한 별도 진단에서는 두 smoke가 2/2 통과했다. 원래 메모리 한도는 유지했으나 작은 격리 크기는 use-after-free 탐지 민감도를 낮출 수 있다. 최초 별도 진단 실행은 VS 개발 환경을 불러오지 않아 ASan 런타임 DLL 누락(0xc0000135)으로 시작하지 못했고, VS Developer PowerShell에서 실행한 기록을 따로 보존한다.

P9-06은 **진행중**이다. 완료하려면 SDK/validation/driver 조합의 메모리 현상을 해결 또는 독립적인 정상 물리 GPU 환경에서 재현 조건을 분리하고, 검증 켠 300초+20초 본 시험을 두 앱에서 통과해야 한다.

후속 개발에서는 [Viewport 작업 집합 재사용과 표면 경계 진단](EDITOR_VIEWPORT_REUSE.md)을 수행했다. 고정 표면의 validation-on 장시간은 통과했지만 실제 resize·재도킹을 포함한 이 문서의 원래 수용은 여전히 미완료다. 기존 실행 원본과 판정은 그대로 보존한다.
