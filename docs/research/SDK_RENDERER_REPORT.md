# P2-11 GraphicsSDK 렌더러 어댑터 검증 결과

2026-11-18에 안정 SDK 공개 API로 실제 UI 기록을 D3D12 출력에 연결했다. Builder의 Settings 프레임과 중첩 레이어 프레임을 인덱스 quad로 변환하고, DirectWrite 영어·한글 글리프와 RGBA 이미지를 atlas에 올렸다. 부모와 자식 clip을 교차했고 인접한 동일 clip·atlas 배치만 병합해 그리기 순서를 보존했다. [등록 규약](SDK_RENDERER_PROTOCOL.md) · [SDK 호환성](../GRAPHICSSDK_COMPATIBILITY.md)

| 실행 모드 | 실제 어댑터 | 프레임 | 전체 RGBA 비교 픽셀 | 확인 결과 |
|---|---|---:|---:|---|
| D3D12 하드웨어 | NVIDIA GeForce GTX 1660 SUPER | 6 | 738,093 | 정확히 일치 |
| D3D12 WARP | Microsoft Basic Render Driver | 6 | 738,093 | 정확히 일치 |
| D3D12 하드웨어 validation | NVIDIA GeForce GTX 1660 SUPER | 6 | 738,093 | 정확히 일치 · validation 오류 0 |
| D3D12 WARP 장치 제거·복구 | Microsoft Basic Render Driver | 7 | 748,442 | 정확히 일치 · 새 세대에서 이전 화면 재현 |
| 합계 | 독립 프로세스 4개 | **25** | **2,962,721** | 네 채널의 차이 0 |

CPU mock은 draw quad의 픽셀 중심에서 atlas texel과 scissor 조건, source-over RGB를 직접 계산했다. 등록한 RGB 반올림 허용치는 1이었고 관찰한 실제 차이는 0이었다. 좌표가 고정된 별도 검사로 반투명 겹침·투명 이미지 texel·중첩 scissor도 확인했다. 131×79 프레임은 6개 배치에 8개 quad를 포함했고, 한글 글리프 2개가 포함된 텍스트에 coverage 픽셀 152개가 생성됐다. 실제 Builder Settings는 1000×700 전체를 검사했다. [하드웨어 readback PNG](../../benchmarks/results/authoring-prototypes/2026-11-18/sdk-renderer-01/hardware-layered.png)

## 동기화와 복구

- 131×79와 113×61 프레임을 각각 다른 타깃에 제출한 뒤 펜스를 대기했다. 호출자는 제출 직후 command list·geometry·atlas·pipeline·target을 놓았다. GPU가 완료한 뒤 각각의 padded `rowPitch`를 따라 readback했고 SDK의 자원과 대기 제출 수가 0이었다.
- clip stack 오류 2가지, 알 수 없는 이미지, 잘못된 색·UTF-8과 배치 한도 초과를 GPU 제출 전에 거부했다. 같은 입력을 다시 제출했을 때 초기 출력이 재현됐다.
- 별도 WARP 프로세스에서 `removeForTesting`으로 장치를 제거했다. 이전 장치의 작업과 readback은 `DeviceLost`를, 새 장치에 전달한 이전 fence는 `WrongDevice`를 반환했다. `recover`가 같은 WARP 선택의 새 세대를 만들었고 CPU에 보존한 계획과 atlas로 초기 화면을 다시 출력했다.
- 별도 timestamp 프레임에서 타깃 전환 후부터 render pass 종료까지 GPU 시간을 조회했다. 네 모드에서 지원을 확인했고 timestamp를 추가한 프레임도 픽셀이 같았다. 업로드·readback·표시 지연과 성능 순위는 별도 실험 범위다.

이 연구에서 검증한 범위는 Windows D3D12 offscreen 및 통제된 WARP 장치 제거다. 현장 하드웨어 장치 손실, swapchain·실제 창 표시, Linux/macOS·Vulkan/Metal, DPI·컬러 글리프·영구 atlas 캐시는 제품 단계에서 검증한다. DirectWrite 글리프 비트맵은 이 실행의 시스템 글꼴을 사용했다. [DirectWrite glyph run 렌더링](https://learn.microsoft.com/en-us/windows/win32/api/dwrite/nf-dwrite-idwritetextrenderer-drawglyphrun) · [DirectWrite coverage](https://learn.microsoft.com/en-us/windows/win32/api/dwrite/nn-dwrite-idwriteglyphrunanalysis)

## 재현과 기록

Release에서 CTest 131개와 Python 430개가 통과했다. 안정 SDK 스냅샷은 실험 전후 모두 같은 잠금 커밋과 빌드 입력 30개의 SHA-256 manifest에 일치했다.

```powershell
# .deps/sdk-stable-verified가 없으면 이 경로에 안정 스냅샷을 한 번 export한다.
python tools/prepare_sdk.py D:/source/GraphicsSDK --destination .deps/sdk-stable-verified
cmake -S . -B out/sdk-renderer-review -G "Visual Studio 17 2022" -A x64 -DBUILD_TESTING=ON -DGUI_BUILD_CPP_BUILDER=ON -DGUI_BUILD_SDK_RENDERER_STUDY=ON -DGUI_SDK_SOURCE=.deps/sdk-stable-verified
cmake --build out/sdk-renderer-review --config Release --target gui_sdk_renderer_study
ctest --test-dir out/sdk-renderer-review -C Release -R '^sdk_renderer_' --output-on-failure
```

[감사 인덱스](../../benchmarks/results/authoring-prototypes/2026-11-18/sdk-renderer-01/audit.json) · [하드웨어](../../benchmarks/results/authoring-prototypes/2026-11-18/sdk-renderer-01/hardware.json) · [WARP](../../benchmarks/results/authoring-prototypes/2026-11-18/sdk-renderer-01/warp.json) · [validation](../../benchmarks/results/authoring-prototypes/2026-11-18/sdk-renderer-01/validation.json) · [장치 복구](../../benchmarks/results/authoring-prototypes/2026-11-18/sdk-renderer-01/recover-warp.json) · [전체 회귀](../../benchmarks/results/authoring-prototypes/2026-11-18/sdk-renderer-01/contracts.json)
