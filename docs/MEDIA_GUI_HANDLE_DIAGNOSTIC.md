# P10-02 후속 — Media Editor GUI handle 원인 분리

[Upload Buffer A/B](UPLOAD_BUFFER_REUSE.md)의 Media fresh(WARP 36 cycle·GTX 33 cycle 마지막 정상 checkpoint) 실패는 `GDI or USER handle count changed at a settled checkpoint`로 중단됐다. 실제 두 카운터가 없어서 어느 자원이 변화했는지 판단할 수 없었다. 이 작업은 동일 fixed-surface workload의 엄격한 수명 gate를 유지하면서 진단 범위를 확대한다. 실패를 삭제하거나 tolerance·warmup·판정 기준을 변경하지 않는다.

## 계측 계약

- 실제 `GetGuiResources`의 `GR_GDIOBJECTS`, `GR_USEROBJECTS`를 기존 drained checkpoint에서 읽는다. 새 editor receipt의 `gui_handles_sampled: true` 및 `gdi_handles`, `user_handles`는 초기값과 매 cycle 값을 포함한다. 기존 Settings와 역사 자료의 스키마는 유지한다.
- 수락은 초기의 두 양의 정수 카운터와 모든 settled checkpoint가 정확히 일치해야 한다. 기존 native resource/generation/pending/pixel 검사도 유지한다. `run_product_baseline.py`와 A/B runner는 최신 editor 실행에서 새 필드를 요구한다. 이전 자료는 replay할 수 있다.
- 실패 시 `gui_handle_mismatch` 레코드에 초기/관측 GDI·USER 및 cycle 번호를 남기고 기존대로 종료한다. `gui_window_inventory`에는 현재 프로세스의 top-level/child/message-only HWND 클래스와 관측 ID/thread를 기록한다. 다른 프로세스 창 제목이나 사용자 데이터는 기록하지 않는다. 이는 USER의 모든 객체 유형을 나열하는 API가 아니므로 클래스 일치만으로 USER 총계의 동일성을 보증하지 않는다.
- `--trace-gui-handles`는 Media Editor product baseline 전용 diagnostic 옵션이다. 기존 clip move/restore, seek, readback, effect, mixer, layout, source 복원 단계 순으로 GDI/USER를 관찰하며 메시지 pump·대기·gate는 바꾸지 않는다. 처음 및 변화할 때 HWND 목록을 기록한다. 상세 trace는 stderr로, 정상 baseline receipt는 stdout으로 출력한다. 추적 모드는 타이밍 채택에 사용하지 않는다.

## 진단 프로토콜

WARP/GTX × fresh/reuse 네 조합을 각각 한 번씩 새 프로세스로 실행한다. warmup 8, 80 measured cycles, validation-off, 합성 타깃 reuse off, 기존 viewport reuse 및 fixed surface를 그대로 사용한다. 첫 진단은 실제 수량과 단계, 두 번째 진단은 추가 HWND 클래스 목록까지 기록한다. 미완료 모드는 재시도하여 통과로 대체하지 않고 별도 원자료로 남긴다.

```powershell
# 진단용 (성능 수치로 사용하지 않음). 출력 디렉터리를 새로 지정한다.
$exe = 'out/product/examples/media-editor/Release/gui_media_editor_win32.exe'
& $exe --soak-video out/media-handle-fixture --product-baseline 80 --warmup 8 --warp --trace-gui-handles 1> out/media-run.jsonl 2> out/media-handle-trace.jsonl
```

GTX는 `--warp` 제외, reuse는 `--reuse-upload-buffers` 추가. 정상 비교는 trace 옵션을 제외한다.

## 결과 — 2026-11-27

각 조합의 새 프로세스를 한 번씩 실행했다. 총 8건(2 진단 revision)에서 완료 2건·엄격한 USER gate 실패 6건. 정상 완료 checkpoint만 집계하면 547 cycles, 2,735 Present, 216,795,245 검증 픽셀이다. 이 수치는 제품 A/B 수용이나 타이밍 성과가 아니다.

| 진단 | adapter / mode | 마지막 정상 cycle / 80 | 초기→관측 GDI | 초기→관측 USER | 결과 |
|---|---|---:|---:|---:|---|
| 수량/단계 | WARP fresh | 70 | 1→1 | 7→6 | cycle 71 실패 |
| 수량/단계 | WARP reuse | 80 | 1→1 | 7→7 | 완료 |
| 수량/단계 | GTX fresh | 59 | 5→5 | 8→9 | cycle 60 실패 |
| 수량/단계 | GTX reuse | 61 | 5→5 | 8→9 | cycle 62 실패 |
| HWND 추가 | WARP fresh | 80 | 1→1 | 7→7 | 완료 |
| HWND 추가 | WARP reuse | 72 | 1→1 | 7→6 | cycle 73 실패 |
| HWND 추가 | GTX fresh | 61 | 5→5 | 8→9 | cycle 62 실패 |
| HWND 추가 | GTX reuse | 64 | 5→5 | 8→9 | cycle 65 실패 |

WARP의 변화는 감소, GTX는 증가였다. 두 mode 모두에서 재현되므로 Upload Buffer 재사용만의 영향이라는 결론은 지지되지 않는다. 첫 측정에서는 `restore_effect` 또는 `seek_41`에서 최초 변화가 나타났고, HWND 진단의 세 실패는 모두 `seek_41`가 첫 변화 지점이었다. 실패 당시 SDK native resource set 검사도 원래 순서상 통과했다.

HWND 진단에서 각 실행의 최초/변화/실패 snapshot은 **동일한 3개의 ID·thread·클래스**(`GraphicsUIDockWorkspace`, `GraphicsUIMediaVideoSurface`, `IME`)였다. 새 product HWND 누수·재생성의 증거는 없다. 이는 관측 순간의 창 목록이며 Win32 USER 총계에 포함되는 다른 객체의 유형까지 분류한 결과는 아니다.

### 디코더만 분리한 대조

`--diagnose-decode-handles <fixture directory> 80`은 같은 H.264 fixture, DecodeWorker/Source Reader, 10→24(즉시 대체)→41→monochrome→original→0 경로를 사용한다. 메시지 전용 STATIC sink만 생성하며 Dock host, GraphicsSDK renderer, swapchain, Upload Buffer, GPU readback은 생성하지 않는다. 8 cycle warmup 및 80 cycle(최소 250ms pacing), 독립 프로세스 2회; 5개 frame/cycle에서 fixture 색·방향·RGBA/monochrome을 검사한다. 이 대조에서는 수량 변화를 조사 대상으로 기록하고 제품 수용 기준으로 사용하지 않는다.

| 실행 | GDI | worker 생성 전 USER | warmup 후 USER | 측정 종료 USER | worker join 후 USER | 실제 디코딩/검증 |
|---|---:|---:|---:|---:|---:|---|
| 01 | 0 | 2 | 4 | 3 (cycle 30부터) | 2 | 441 frames / 1,534,720 pixels |
| 02 | 0 | 2 | 4 | 4 | 2 | 441 frames / 1,534,720 pixels |

두 실행 모두 정확성 검사 완료(총 882 decoded frames·3,069,440 검증 픽셀, warmup 포함). HWND는 처음과 마지막에 동일한 자신의 `Static` message-only sink 하나였다. **첫 실행에서 GPU·Dock이 전혀 없는 상황에서도 USER 4→3이 재현됐다.** 따라서 적어도 WARP의 감소 현상에는 Upload Buffer나 product HWND가 필요하지 않다. worker 종료 뒤 두 실행 모두 시작 전 2개로 돌아왔다. 이 결과는 특정 Media Foundation/COM/OS 내부 객체의 종류·수명 또는 GTX의 +1 증가 원인까지 식별한 것은 아니다. 반복 제품 측정의 strict gate는 완화하지 않으며 Media 채택은 보류한다.

```powershell
& $exe --diagnose-decode-handles out/decode-only-fixture 80
```

[두 진단 revision과 디코더 대조 원자료·SHA](../benchmarks/results/phase10/2026-11-27/media-gui-handles-01/manifest.json). 과거 Upload Buffer 비교 원자료는 수정하지 않았다. GraphicsSDK pin 및 기본 옵션 유지.

## 회귀 및 다음 작업

- 세 제품과 SDK lifetime 대상 Release 빌드 성공. 집중 CTest 17/17(26.93초) 통과: 기존 Win32 편집기, Media video/새 decode-only smoke, Game 3D, 양 editor soak, 세 제품 baseline smoke, lifetime/viewport/composition/upload, Python 제품 수락 계약 포함.
- Python receipt 계약 7개(신규 필드 누락/0/bool/증가/감소 거부 포함), comparison 계약 4개. 이전 자료를 현재 실행으로 재귀속하지 않는다.
- 남은 조건: Media의 USER 객체가 어떤 native 객체인지와 GTX +1 증가 원인, 기존 4쌍×양 adapter product gate. Command List 후보는 이미 수용된 독립 Settings/Game에서 별도 진행할 수 있다. P10-02는 계속 **진행중**이다.

- 집중 CTest의 세 제품 smoke 원본 로그도 현재 Python validator로 replay했다. Settings 6·Media 10·Game 18 Present; Media GDI/USER 1/7 및 Game 3/5가 각 3개 checkpoint에서 안정적으로 유지됐다(짧은 smoke, 장시간 수용 대체 아님).
