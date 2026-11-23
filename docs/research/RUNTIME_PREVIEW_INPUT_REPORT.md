# P1-13 단계 전환 키 수신부터 GDI 완료까지

2026-11-23에 Qt Quick·Slint·Dear ImGui·RmlUi의 R4 미리보기를 100카드 조건으로 격리 데스크톱에서 각각 세 번 실행했다. 새 프로세스 12개에서 원본 RGB·GDI 완료 48개와 입력→다음 단계 GDI 완료 36개를 검증했다. Windows 컨트롤러는 사용 중인 데스크톱을 전환하지 않고 해당 자식 창에 키 메시지를 게시했다. [실행 요약과 원자료](../../benchmarks/results/runtime-preview/2026-11-23/isolated-input-gdi-01/summary.json) · [GDI 완료 경계](RUNTIME_PREVIEW_GDI_REPORT.md)

## 시간 경계와 검증 조건

- `advance_accepted`는 미리보기의 `WM_KEYDOWN` 처리기가 유효한 첫 단계 전환 키를 수락한 시점이다. 프로세스 진입 이후의 단조 시계를 사용한다. 같은 단계의 `gdi_complete` 이후부터 다음 단계의 `request` 이전까지에 있어야 한다.
- 앱 내부 입력→GDI는 이전 단계의 `advance_accepted`에서 **다음 단계**의 `gdi_complete`까지다. 입력→요청도 따로 기록한다. 첫 생성에는 선행 단계 전환 키가 없다. 마지막 제거 화면에서의 Esc는 창을 닫으며 입력→GDI 집계에 들어가지 않는다.
- 자동 검증은 Space로 배치, Enter로 상태 갱신, 오른쪽 화살표로 제거, Esc로 닫기를 수행했다. 각 단계 전에 관련 없는 키와 이전 키 누름 비트가 설정된 다른 전환 키를 보냈다. 실제로 수락한 동작이 예상 순서와 다르거나 반복·닫기 메시지가 전환 표식을 남기면 검사를 실패로 판정한다.
- 새 기록은 `r4-win32-preview-gdi-v2`로 식별한다. 기존 GDI 기록은 이전 규약으로 검증하며 새 입력 집계에는 수락 표식이 있는 자료를 사용한다. [검증 도구](../../tools/verify_runtime_components.py) · [격리 실행기](../../tools/runtime_preview_isolated.py)

| 대상 | Space→배치 (ms) | Enter→상태 갱신 (ms) | 오른쪽 화살표→제거 (ms) |
|---|---:|---:|---:|
| Qt Quick | 5.768 | 3.803 | 5.589 |
| Slint | 29.246 | 18.565 | 4.158 |
| Dear ImGui | 4.857 | 4.586 | 4.298 |
| RmlUi | 4.645 | 4.289 | 3.631 |

각 값은 세 독립 프로세스의 중앙값이다. 네이티브 입력 전달 전의 대기, 실제 장치의 입력 신호와 모니터 scanout은 포함되지 않는다. 앱 내부에는 프레임워크마다 다른 관찰·RGB 반환 작업이 포함된다. `input_to_display_ms`와 `display_scanout_ms`는 `null`로 보존했다. [표시·입력 검증 규약](RUNTIME_OBSERVER_PROTOCOL.md)

## 재실행과 후속 범위

새 Windows x64 Release 빌드의 R4 CTest 4개와 Python 도구 검사 39개가 통과했다. 앞선 GDI 실험과 같은 빌드 옵션을 사용하며 출력 경로는 새로 지정한다. [빌드 조건](RUNTIME_PREVIEW_GDI_REPORT.md#검증과-재실행) · [감사와 해시](../../benchmarks/results/runtime-preview/2026-11-23/isolated-input-gdi-01/audit.json)

```powershell
cmake --build out/p113-input-gdi-build-01 --config Release --target gui_components_qt gui_components_slint gui_components_imgui gui_components_rmlui gui_r4_preview_isolated
python tools/runtime_preview_isolated.py --build out/p113-input-gdi-build-01 --qt-prefix .deps/Qt/6.8.3/msvc2022_64 --output out/p113-input-gdi-replay-new
```

P1-13은 진행중이다. 실제 표시 환경의 입력→GDI 반복, 입력 신호→화면 광도 변화 관찰, 드라이버 내부 전송량과 VRAM의 지원 범위 검증이 남았다. [로드맵 상세](../ROADMAP_STATUS.md#p1-13)
