# P1-11 R4 미리보기의 GDI 완료 경계

2026-11-23에 Qt Quick·Slint·Dear ImGui·RmlUi의 R4 미리보기를 Windows 격리 데스크톱에서 실행했다. 대상마다 100카드 조건의 새 프로세스 3개를 실행해 생성·좁은 배치·상태 갱신·제거의 GDI 완료 기록 48개를 검증했다. 컨트롤러는 새 데스크톱에서 자식 프로세스의 창을 찾아 단계 진행 키 메시지를 보냈다. 사용 중인 데스크톱에서 전경을 바꾸지 않았다. [실행 요약과 원자료](../../benchmarks/results/runtime-preview/2026-11-23/isolated-gdi-01/summary.json) · [Windows 데스크톱 연결 규칙](https://learn.microsoft.com/en-us/windows/win32/winstation/thread-connection-to-a-desktop)

## 시간 경계

| 원시 표식 | 기록 위치 |
|---|---|
| `request` | 앱에서 해당 생성·배치·갱신·제거 작업을 호출하기 직전 |
| `rgb_ready` | 같은 단계의 관찰을 검증하고 어댑터가 RGB를 반환한 직후 |
| `gdi_complete` | 표시 상태의 미리보기 창에 `WM_PAINT`와 `StretchDIBits`를 실행하고 `GdiFlush`가 성공한 직후 |

세 표식은 프로세스 진입 이후의 단조 시계 나노초다. RGB→GDI에는 BGRA 변환, 창 생성 또는 제목 갱신, 클라이언트 배율 적용과 GDI 호출이 포함된다. 첫 생성에는 새 창 생성이 포함된다. 원본 RGB의 배경·카드·텍스트와 제거 후 배경 검사는 GDI 표식 이후에 수행했다. 검증기는 단계 순서, 표식의 정수 타입과 단조 증가, GDI 성공과 원본 RGB 검증을 함께 요구한다. 기존 미리보기 보관본은 기존 규약으로 읽을 수 있다.

| 100카드 상태 갱신 | 요청→GDI 중앙값과 범위 (ms) | RGB→GDI 중앙값과 범위 (ms) |
|---|---:|---:|
| Qt Quick | 3.817 (3.664–4.707) | 2.061 (2.060–2.764) |
| Slint | 20.009 (17.888–22.617) | 1.987 (1.716–2.333) |
| Dear ImGui | 5.015 (4.377–5.378) | 2.422 (2.075–2.651) |
| RmlUi | 6.475 (6.096–9.921) | 2.321 (2.196–3.389) |

각 행은 세 독립 프로세스의 관찰이다. 소프트웨어와 OpenGL 프레임버퍼는 RGB를 얻는 작업이 다르다. 이 격리 실험의 종료점은 앱의 GDI 호출 경계다. 물리 모니터에 프레임이 표시된 시각과 실제 입력→표시는 `null`이다. [화면 밖 단계 연구](RUNTIME_COMPONENT_PHASES_REPORT.md) · [표시·입력 규약](RUNTIME_OBSERVER_PROTOCOL.md)

## 검증과 재실행

새 Windows x64 Release 빌드에서 화면 밖 호스트·RGB 프레임·숨긴 미리보기·Python 도구 회귀 CTest 4개와 Python 도구 검사 39개가 통과했다. 격리 실행에는 네 경쟁 프레임워크와 `BUILD_TESTING`을 켠 다중 구성 빌드 및 격리 데스크톱을 생성할 수 있는 Windows 실행 세션이 필요하다. 다음 실행에는 새 출력 디렉터리를 선택한다. [실행기](../../tools/runtime_preview_isolated.py) · [격리 컨트롤러](../../tests/runtime_preview_isolated.cpp)

```powershell
cmake --build out/p111-gdi-build-01 --config Release --target gui_components_qt gui_components_slint gui_components_imgui gui_components_rmlui gui_r4_preview_isolated
python tools/runtime_preview_isolated.py --build out/p111-gdi-build-01 --qt-prefix .deps/Qt/6.8.3/msvc2022_64 --output out/p111-gdi-replay-new
```

P1-11은 진행중이다. 실제 표시 환경에서의 창 관찰과 반복 측정이 남았다. P1-13의 외부 입력→표시도 미측정이다. [로드맵 상세](../ROADMAP_STATUS.md#p1-11)
