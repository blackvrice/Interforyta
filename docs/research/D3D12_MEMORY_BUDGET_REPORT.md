# P1-13 D3D12 프로세스 메모리 예산과 사용량

2026-11-23에 고정 GraphicsSDK 공개 API `Device::queryMemoryBudget`을 기존 화면 밖 UI 렌더러에 연결했다. NVIDIA GeForce GTX 1660 SUPER와 Microsoft Basic Render Driver(WARP)에서 각각 같은 어댑터의 `Local`·`NonLocal` 예산, 현재 프로세스 사용량, 예약 가능량, 현재 예약량을 확인했다. 분류와 단위는 SDK가 선택한 어댑터의 DXGI 노드 0을 따른다. [실행 원자료](../../benchmarks/results/runtime-memory-budget/2026-11-23/budget-01/summary.json) · [DXGI 카운터 정의](https://learn.microsoft.com/en-us/windows/win32/api/dxgi1_4/ns-dxgi1_4-dxgi_query_video_memory_info)

## 계측 범위

- `--memory-budget`을 지정하면 장치 준비, 두 중첩 프레임 제출, 해당 프레임 해제, Builder Settings 제출, 최종 해제에서 스냅샷을 남긴다. 제출 단계는 펜스 대기 호출 전이다. SDK 통계 조회가 이미 완료한 제출을 정리할 수 있어 모든 작업이 여전히 in-flight라고 가정하지 않는다.
- OS 세그먼트 값과 SDK 자원 할당 바이트를 별도 필드에 기록했다. 각 세그먼트의 호스트 호출 경과도 보존했다. 미지원이면 값은 `null`이고 SDK 상태와 네이티브 코드를 남긴다. 정상 반환의 0은 그대로 보존한다. [조회 API](https://learn.microsoft.com/en-us/windows/win32/api/dxgi1_4/nf-dxgi1_4-idxgiadapter3-queryvideomemoryinfo)
- 하드웨어와 WARP에서 각각 세 쌍의 새 프로세스를 실행했다. 대조군과 계측군의 어댑터 ID·빌드 지문을 대조했고, 적용 순서를 회차별로 교대했다. 여섯 쌍의 프레임 증거 36개와 각 쌍의 중첩 프레임 RGBA 파일이 일치했다. 두 세그먼트의 60회 조회는 모두 성공했다.

## 관찰된 값

세 계측 프로세스의 중앙값이며 단위는 바이트다. 하드웨어 실행 시 조회한 NVIDIA 드라이버 버전은 `621.01`이다.

| 대상 | 단계 | SDK 할당 | OS Local 사용량 | OS NonLocal 사용량 |
|---|---|---:|---:|---:|
| GTX 1660 SUPER | 장치 준비 | 0 | 11,755,520 | 24,113,152 |
| GTX 1660 SUPER | Builder 제출 | 6,619,136 | 15,175,680 | 30,633,984 |
| GTX 1660 SUPER | 최종 해제 | 0 | 11,767,808 | 27,668,480 |
| WARP | 장치 준비 | 0 | 0 | 0 |
| WARP | Builder 제출 | 6,291,456 | 6,291,456 | 0 |
| WARP | 최종 해제 | 0 | 0 | 0 |

최종 해제 후 SDK의 자원과 대기 제출은 모두 0이었다. GTX 1660 SUPER의 OS 프로세스 사용량은 남아 있었다. 관찰한 값의 단위와 수명은 프로세스·어댑터·메모리 세그먼트에 해당한다. 전체 VRAM 사용량, 드라이버 내부 전송량, 다른 프레임워크의 OpenGL 메모리 사용량, 실제 입력→표시는 미측정이다.

## 검증과 재실행

Windows x64 Release에서 SDK 렌더러와 WARP 기본 프로브를 새로 빌드했다. CTest 5개와 Python 검사 41개가 통과했다. 기존 WARP 렌더링·장치 복구와 0·미지원·조회 오류·SDK 해제 검증을 포함한다. SDK 스냅샷은 실험 전후 잠금 커밋과 30개 파일 manifest가 일치했다. [감사와 해시](../../benchmarks/results/runtime-memory-budget/2026-11-23/budget-01/audit.json)

```powershell
cmake -S . -B out/sdk-budget-new -G "Ninja Multi-Config" -DBUILD_TESTING=ON -DGUI_BUILD_CPP_BUILDER=ON -DGUI_BUILD_SDK_RENDERER_STUDY=ON -DGUI_BUILD_SDK_PROBE=ON -DGUI_SDK_SOURCE=.deps/sdk-stable-verified
cmake --build out/sdk-budget-new --config Release --target gui_sdk_renderer_study gui_sdk_probe
python tools/run_sdk_memory_budget.py --executable out/sdk-budget-new/prototypes/renderer-adapter/Release/gui_sdk_renderer_study.exe --expect-builder --output out/sdk-budget-results-new
```

P1-13은 진행중이다. 실제 표시·물리 입력 지연 반복과 경쟁 OpenGL 경로의 장치별 메모리 지원, 드라이버 내부 전송량 검증이 남았다. [로드맵 상세](../ROADMAP_STATUS.md#p1-13)
